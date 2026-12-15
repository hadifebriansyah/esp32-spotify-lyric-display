import asyncio
import io
import os
import re
import struct
import time
from datetime import datetime, timezone

import requests
import serial
import serial.tools.list_ports
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont, ImageOps, features

try:
    from winrt.windows.media.control import (
        GlobalSystemMediaTransportControlsSessionManager as MediaManager,
        GlobalSystemMediaTransportControlsSessionPlaybackStatus as PlaybackStatus,
    )
    from winrt.windows.storage.streams import DataReader
except ImportError:
    from winsdk.windows.media.control import (
        GlobalSystemMediaTransportControlsSessionManager as MediaManager,
        GlobalSystemMediaTransportControlsSessionPlaybackStatus as PlaybackStatus,
    )
    from winsdk.windows.storage.streams import DataReader

DEFAULT_PORT = "COM8"
BAUD_RATE = 921600
MAGIC_HEADER = b"\xAA\x55\x7E"

BMP_W = 220
BMP_H = 34

lyric_cache = {}
bmp_cache = {}
INST_MARKERS = {"", "♪", "♫", "...", "instrumental", "(instrumental)", "[instrumental]"}
HAS_RAQM = features.check("raqm")


def find_esp32_port():
    ports = list(serial.tools.list_ports.comports())
    for p in ports:
        if p.device.upper() == DEFAULT_PORT:
            return p.device
    for p in ports:
        desc = (p.description or "").lower()
        if any(k in desc for k in ["usb serial", "ch340", "ch343", "cp210", "jtag", "esp32"]):
            return p.device
    return DEFAULT_PORT


def send_packet(ser: serial.Serial, pkt_type: int, payload: bytes):
    header = MAGIC_HEADER + struct.pack("<BH", pkt_type, len(payload))
    ser.write(header)
    chunk_size = 1024
    for i in range(0, len(payload), chunk_size):
        ser.write(payload[i : i + chunk_size])
        if len(payload) > 2048:
            time.sleep(0.002)
    ser.flush()


def is_non_latin_script(text: str) -> bool:
    if text in ("__INST__", "__NOLYR__", ""):
        return False
    # Deteksi aksara Arab, Cina, Jepang, Korea, Thailand, Rusia, dll.
    return any(ord(ch) > 0x024F for ch in text)


def is_arabic_text(text: str) -> bool:
    return any(0x0590 <= ord(ch) <= 0x08FF for ch in text)


def load_system_font(is_arabic: bool, size: int):
    windir = os.environ.get("WINDIR", "C:\\Windows")
    fonts_dir = os.path.join(windir, "Fonts")

    if is_arabic:
        candidates = ["segoeui.ttf", "tahoma.ttf", "arial.ttf"]
    else:
        candidates = ["YuGothM.ttc", "meiryo.ttc", "msyh.ttc", "malgun.ttf", "segoeui.ttf", "arial.ttf"]

    for fname in candidates:
        fpath = os.path.join(fonts_dir, fname)
        if os.path.exists(fpath):
            try:
                return ImageFont.truetype(fpath, size)
            except Exception:
                continue
    return ImageFont.load_default()


def wrap_unicode_lines(draw: ImageDraw.ImageDraw, text: str, font, max_w: int):
    # Jika muat 1 baris penuh
    bbox = draw.textbbox((0, 0), text, font=font)
    if (bbox[2] - bbox[0]) <= max_w:
        return [text]

    # Jika teks punya spasi (misal Arab / Korea), bungkus per kata
    if " " in text:
        words = text.split(" ")
        lines = []
        cur = ""
        for w in words:
            test = f"{cur} {w}".strip()
            tb = draw.textbbox((0, 0), test, font=font)
            if (tb[2] - tb[0]) <= max_w or not cur:
                cur = test
            else:
                lines.append(cur)
                cur = w
        if cur:
            lines.append(cur)
        return lines[:2]

    # Jika teks tanpa spasi (misal Jepang / Mandarin), bungkus per karakter
    lines = []
    cur = ""
    for ch in text:
        test = cur + ch
        tb = draw.textbbox((0, 0), test, font=font)
        if (tb[2] - tb[0]) <= max_w or not cur:
            cur = test
        else:
            lines.append(cur)
            cur = ch
    if cur:
        lines.append(cur)
    return lines[:2]


def render_multilingual_bitmap(text: str) -> bytes:
    if text in bmp_cache:
        return bmp_cache[text]

    arabic = is_arabic_text(text)
    font = load_system_font(arabic, 14)

    img = Image.new("L", (BMP_W, BMP_H), 0)
    draw = ImageDraw.Draw(img)

    lines = wrap_unicode_lines(draw, text, font, BMP_W - 8)
    if len(lines) > 1:
        font = load_system_font(arabic, 12)
        lines = wrap_unicode_lines(draw, text, font, BMP_W - 8)

    line_heights = []
    line_widths = []
    for ln in lines:
        bb = draw.textbbox((0, 0), ln, font=font)
        line_widths.append(bb[2] - bb[0])
        line_heights.append(bb[3] - bb[1])

    spacing = 3 if len(lines) > 1 else 0
    total_h = sum(line_heights) + spacing * (len(lines) - 1)
    y = max(0, (BMP_H - total_h) // 2 - 1)

    draw_kwargs = {"direction": "rtl"} if (arabic and HAS_RAQM) else {}

    for idx, ln in enumerate(lines):
        w = line_widths[idx]
        x = max(2, (BMP_W - w) // 2)
        try:
            draw.text((x, y), ln, fill=255, font=font, **draw_kwargs)
        except Exception:
            draw.text((x, y), ln, fill=255, font=font)
        y += line_heights[idx] + spacing

    is_rtl_byte = b"\x01" if arabic else b"\x00"
    payload = is_rtl_byte + img.tobytes()
    bmp_cache[text] = payload
    return payload


def parse_lrc(lrc_text: str, total_dur_ms: int):
    lines = []
    pattern = re.compile(r"\[(\d+):(\d+(?:\.\d+)?)\](.*)")
    for raw_line in lrc_text.splitlines():
        m = pattern.match(raw_line.strip())
        if m:
            mins = int(m.group(1))
            secs = float(m.group(2))
            text = m.group(3).strip()
            start_ms = int((mins * 60 + secs) * 1000)
            clean_text = "__INST__" if text.lower() in INST_MARKERS else text
            lines.append([start_ms, 0, clean_text])

    lines.sort(key=lambda x: x[0])
    for i in range(len(lines)):
        if i + 1 < len(lines):
            lines[i][1] = max(lines[i][0] + 400, lines[i + 1][0])
        else:
            lines[i][1] = max(lines[i][0] + 3000, total_dur_ms)
    return lines


def fetch_synced_lyrics(title: str, artist: str, album: str, duration_ms: int):
    key = f"{artist.lower()}|{title.lower()}"
    if key in lyric_cache:
        return lyric_cache[key]

    dur_sec = max(1, round(duration_ms / 1000))
    headers = {"User-Agent": "ESP32-Spotify-Display/3.0"}

    try:
        r = requests.get(
            "https://lrclib.net/api/get",
            params={
                "track_name": title,
                "artist_name": artist,
                "album_name": album,
                "duration": dur_sec,
            },
            headers=headers,
            timeout=4,
        )
        if r.status_code == 200:
            data = r.json()
            if data.get("syncedLyrics"):
                parsed = parse_lrc(data["syncedLyrics"], duration_ms)
                if parsed:
                    lyric_cache[key] = parsed
                    return parsed

        r2 = requests.get(
            "https://lrclib.net/api/search",
            params={"track_name": title, "artist_name": artist},
            headers=headers,
            timeout=4,
        )
        if r2.status_code == 200:
            results = r2.json()
            for item in results:
                if item.get("syncedLyrics"):
                    parsed = parse_lrc(item["syncedLyrics"], duration_ms)
                    if parsed:
                        lyric_cache[key] = parsed
                        return parsed
    except Exception:
        pass

    lyric_cache[key] = []
    return []


def encode_cover_images(img_bytes: bytes):
    img = Image.open(io.BytesIO(img_bytes)).convert("RGB")

    main_img = ImageOps.fit(img, (120, 120), method=Image.Resampling.LANCZOS)
    main_img = ImageEnhance.Sharpness(main_img).enhance(1.15)
    main_buf = bytearray(120 * 120 * 2)
    idx = 0
    for r, g, b in main_img.getdata():
        rgb565 = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
        main_buf[idx] = (rgb565 >> 8) & 0xFF
        main_buf[idx + 1] = rgb565 & 0xFF
        idx += 2

    bg_img = ImageOps.fit(img, (60, 44), method=Image.Resampling.BILINEAR)
    bg_img = bg_img.filter(ImageFilter.GaussianBlur(radius=3.5))
    bg_img = ImageEnhance.Color(bg_img).enhance(1.25)
    bg_buf = bg_img.tobytes()

    return bytes(main_buf), bg_buf


async def read_thumbnail_bytes(thumb_ref):
    if not thumb_ref:
        return None
    try:
        stream = await thumb_ref.open_read_async()
        size = stream.size
        if size == 0:
            return None
        reader = DataReader(stream.get_input_stream_at(0))
        await reader.load_async(size)
        buf = bytearray(size)
        reader.read_bytes(buf)
        return bytes(buf)
    except Exception:
        return None


def get_spotify_session(manager):
    sessions = manager.get_sessions()
    for s in sessions:
        app_id = (s.source_app_user_model_id or "").lower()
        if "spotify" in app_id:
            return s
    return manager.get_current_session()


async def main():
    port = find_esp32_port()
    print(f"Menghubungkan ke ESP32-S3 di {port} ({BAUD_RATE} baud)...")
    ser = serial.Serial(port, BAUD_RATE, timeout=0.1)
    time.sleep(1.5)
    print("Terhubung! Versi 3 siap (Multibahasa + Dynamic Toast + Color Morphing).\n")

    manager = await MediaManager.request_async()
    last_track_id = ""
    last_pos_ms = 0
    last_end_ms = 180000
    last_playing_state = None
    last_sent_lyric = ""
    last_sync_send = 0.0
    current_lyrics = []

    while True:
        try:
            session = get_spotify_session(manager)
            if not session:
                await asyncio.sleep(0.5)
                continue

            props = await session.try_get_media_properties_async()
            playback = session.get_playback_info()
            timeline = session.get_timeline_properties()

            title = (props.title or "Unknown Title").strip()
            artist = (props.artist or "Unknown Artist").strip()
            album = (props.album_title or "").strip()

            is_playing = playback.playback_status == PlaybackStatus.PLAYING
            end_ms = int(timeline.end_time.total_seconds() * 1000)
            if end_ms < 1000:
                end_ms = 180000

            pos_ms = int(timeline.position.total_seconds() * 1000)
            if is_playing and timeline.last_updated_time:
                elapsed_since_update = (
                    datetime.now(timezone.utc) - timeline.last_updated_time
                ).total_seconds() * 1000
                if elapsed_since_update > 0:
                    pos_ms += int(elapsed_since_update)
            pos_ms = max(0, min(pos_ms, end_ms))

            track_id = f"{artist} - {title}"

            # Deteksi Perpindahan Lagu
            if track_id != last_track_id and title != "Unknown Title":
                was_skipped = (last_track_id != "" and last_pos_ms < (last_end_ms - 3500))
                last_track_id = track_id
                last_sent_lyric = ""
                print(f"[NOW PLAYING] {track_id} ({end_ms // 1000}s)")

                if was_skipped:
                    send_packet(ser, 0x06, b"Skipped")

                info_payload = f"{title}\t{artist}\t{end_ms}\t{1 if is_playing else 0}".encode("utf-8")
                send_packet(ser, 0x01, info_payload)

                thumb_bytes = await read_thumbnail_bytes(props.thumbnail)
                if thumb_bytes:
                    main_rgb565, bg_rgb888 = encode_cover_images(thumb_bytes)
                    send_packet(ser, 0x04, bg_rgb888)
                    send_packet(ser, 0x03, main_rgb565)

                current_lyrics = await asyncio.to_thread(
                    fetch_synced_lyrics, title, artist, album, end_ms
                )
                print(f"  -> Lirik sinkron ditemukan: {len(current_lyrics)} baris")
            else:
                # Deteksi Play / Pause atau Seek pada lagu yang sedang berjalan
                if last_playing_state is not None and is_playing != last_playing_state:
                    send_packet(ser, 0x06, b"Playing" if is_playing else b"Paused")
                elif abs(pos_ms - last_pos_ms) > 4000 and last_track_id != "":
                    send_packet(ser, 0x06, b"Skipped")

            last_playing_state = is_playing
            last_pos_ms = pos_ms
            last_end_ms = end_ms

            # Kirim update waktu & lirik tiap ~120 ms
            now = time.monotonic()
            if now - last_sync_send >= 0.12:
                last_sync_send = now

                l_start, l_end, l_text = 0, 0, "__NOLYR__"
                if current_lyrics:
                    if pos_ms < current_lyrics[0][0]:
                        l_start = 0
                        l_end = current_lyrics[0][0]
                        l_text = "__INST__"
                    else:
                        for start_ms, stop_ms, text in current_lyrics:
                            if start_ms <= pos_ms < stop_ms:
                                l_start, l_end, l_text = start_ms, stop_ms, text
                                break

                if is_non_latin_script(l_text):
                    if l_text != last_sent_lyric:
                        last_sent_lyric = l_text
                        bmp_payload = render_multilingual_bitmap(l_text)
                        send_packet(ser, 0x05, bmp_payload)
                    sync_payload = f"{pos_ms}\t{1 if is_playing else 0}\t{l_start}\t{l_end}\t__BMP__".encode("utf-8")
                else:
                    last_sent_lyric = l_text
                    sync_payload = f"{pos_ms}\t{1 if is_playing else 0}\t{l_start}\t{l_end}\t{l_text}".encode("utf-8")

                send_packet(ser, 0x02, sync_payload)

        except Exception as e:
            print(f"[Info] Menunggu sesi Spotify... ({e})")
            await asyncio.sleep(0.5)

        await asyncio.sleep(0.05)


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("\nBridge dihentikan.")