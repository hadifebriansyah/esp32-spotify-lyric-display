import asyncio
import atexit
import ctypes
import ctypes.wintypes
import glob
import hashlib
import importlib
import io
import os
import re
import struct
import subprocess
import sys
import tempfile
import threading
import time
from datetime import datetime, timezone


def ensure_dependencies():
    required = [
        ("serial", "pyserial"),
        ("requests", "requests"),
        ("PIL", "pillow"),
        ("numpy", "numpy"),
        ("arabic_reshaper", "arabic-reshaper"),
        ("bidi", "python-bidi"),
        ("cv2", "opencv-python"),
        ("yt_dlp", "yt-dlp"),
    ]
    missing = []
    for mod_name, pip_name in required:
        try:
            importlib.import_module(mod_name)
        except ImportError:
            missing.append(pip_name)

    if missing:
        print(f"[SETUP] Memasang library yang belum ada: {', '.join(missing)}...")
        subprocess.run(
            [sys.executable, "-m", "pip", "install", "--quiet", *missing],
            check=False,
        )


ensure_dependencies()

import numpy as np
import requests
import serial
import serial.tools.list_ports
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont, ImageOps, features

HAS_RAQM = features.check("raqm")

try:
    import arabic_reshaper
    from bidi.algorithm import get_display
    HAS_ARABIC_SHAPER = True
except ImportError:
    HAS_ARABIC_SHAPER = False

try:
    import cv2
    import yt_dlp
    HAS_VIDEO_ENGINE = True
except ImportError:
    HAS_VIDEO_ENGINE = False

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
TITLE_VIEW_W = 182
TITLE_MAX_W = 480
TITLE_H = 22
ARTIST_VIEW_W = 182
ARTIST_MAX_W = 420
ARTIST_H = 16
V2_HDR_W = 150
V2_HDR_H = 22
V2_SIDE_W = 210
V2_SIDE_H = 24

# Mode Standar (60x80) & Mode HD JPEG v9.0 (120x160 -> 240x320 tajam & ~20 FPS)
SD_MV_W, SD_MV_H, SD_MV_BANDS = 60, 80, 4
HD_MV_W, HD_MV_H, HD_MV_BANDS = 120, 160, 6

MV_CACHE_DIR = os.path.join(tempfile.gettempdir(), "esp32_mv_cache")
os.makedirs(MV_CACHE_DIR, exist_ok=True)

lyric_cache = {}
bmp_cache = {}
mv_file_cache = {}
font_cache = {}
glyph_ok_cache = {}
INST_MARKERS = {"", "♪", "♫", "...", "instrumental", "(instrumental)", "[instrumental]"}

serial_lock = threading.Lock()
esp_caps = {"hd_mv": False, "jpeg_mv": False}
mv_ack_event = threading.Event()
mv_ack_event.set()

ALL_WINDOWS_FONTS = [
    "tahoma.ttf",
    "segoeui.ttf",
    "arial.ttf",
    "msyh.ttc",
    "YuGothM.ttc",
    "malgun.ttf",
    "Nirmala.ttc",
    "LeelawUI.ttf",
    "seguisym.ttf",
    "seguiemj.ttf",
]


class QuietYtLogger:
    def debug(self, msg):
        pass

    def info(self, msg):
        pass

    def warning(self, msg):
        pass

    def error(self, msg):
        pass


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


def fletcher16(pkt_type: int, payload: bytes) -> int:
    hdr = struct.pack("<BH", pkt_type, len(payload))
    data = hdr + payload
    sum1 = 0
    sum2 = 0
    for b in data:
        sum1 = (sum1 + b) % 255
        sum2 = (sum2 + sum1) % 255
    return (sum2 << 8) | sum1


def send_packet(ser: serial.Serial, pkt_type: int, payload: bytes):
    with serial_lock:
        chk = fletcher16(pkt_type, payload)
        frame = (
            MAGIC_HEADER
            + struct.pack("<BH", pkt_type, len(payload))
            + payload
            + struct.pack("<H", chk)
        )
        ser.write(frame)


def fast_resync_serial(ser: serial.Serial):
    with serial_lock:
        try:
            ser.reset_output_buffer()
        except Exception:
            pass
        ser.write(b"\x00" * 256)
    mv_ack_event.set()


def start_esp_rx_monitor(ser: serial.Serial):
    def _rx_loop():
        buf = b""
        while True:
            try:
                waiting = ser.in_waiting
                if waiting > 0:
                    buf += ser.read(waiting)
                    if b"MV_ACK" in buf:
                        mv_ack_event.set()
                    if b"READY_V9_JPEGMV" in buf:
                        mv_ack_event.set()
                        if not esp_caps["jpeg_mv"]:
                            esp_caps["jpeg_mv"] = True
                            esp_caps["hd_mv"] = True
                            print("[ESP32] Firmware v9.0 terdeteksi -> HD JPEG MV (120x160 @ ~20 FPS) AKTIF!")
                    elif b"READY_V8_HDMV" in buf:
                        mv_ack_event.set()
                        if not esp_caps["hd_mv"]:
                            esp_caps["hd_mv"] = True
                            print("[ESP32] Firmware v8.0 terdeteksi -> HD MV AKTIF!")
                    if len(buf) > 256:
                        buf = buf[-64:]
            except Exception:
                pass
            time.sleep(0.002)

    threading.Thread(target=_rx_loop, daemon=True).start()


def send_mv_frame_jpeg(ser: serial.Serial, jpeg_bytes: bytes, active_check, wait_ack: bool = True) -> bool:
    if wait_ack:
        mv_ack_event.wait(timeout=0.18)
        mv_ack_event.clear()
        if not active_check():
            mv_ack_event.set()
            return False

    send_packet(ser, 0x11, jpeg_bytes)
    return True


def send_mv_frame_sliced(ser: serial.Serial, rgb565_bytes: bytes, is_hd: bool, active_check, wait_ack: bool = True) -> bool:
    if wait_ack:
        mv_ack_event.wait(timeout=0.35)
        mv_ack_event.clear()
        if not active_check():
            mv_ack_event.set()
            return False

    bands = HD_MV_BANDS if is_hd else SD_MV_BANDS
    pkt_type = 0x10 if is_hd else 0x0D
    band_bytes = len(rgb565_bytes) // bands

    for band in range(bands):
        if not active_check():
            mv_ack_event.set()
            return False
        offset = band * band_bytes
        slice_payload = bytes([band]) + rgb565_bytes[offset : offset + band_bytes]
        send_packet(ser, pkt_type, slice_payload)
        time.sleep(0.0015)
    return True


def needs_bitmap_render(text: str) -> bool:
    if text in ("__INST__", "__NOLYR__", ""):
        return False
    return any(ord(ch) > 0x007E for ch in text)


def has_rtl_script(text: str) -> bool:
    return any((0x0590 <= ord(ch) <= 0x08FF) or (0xFB50 <= ord(ch) <= 0xFEFF) for ch in text)


def load_font_file(fname: str, size: int):
    key = (fname, size)
    if key in font_cache:
        return font_cache[key]
    windir = os.environ.get("WINDIR", "C:\\Windows")
    fpath = os.path.join(windir, "Fonts", fname)
    if os.path.exists(fpath):
        try:
            f = ImageFont.truetype(fpath, size)
            font_cache[key] = f
            return f
        except Exception:
            pass
    font_cache[key] = None
    return None


def font_supports_char(fname: str, font_obj, ch: str) -> bool:
    if ch.isspace():
        return True
    ck = (fname, ord(ch))
    if ck in glyph_ok_cache:
        return glyph_ok_cache[ck]
    try:
        mask = font_obj.getmask(ch)
        ok = (mask.size[0] > 0 and mask.size[1] > 0)
    except Exception:
        ok = False
    glyph_ok_cache[ck] = ok
    return ok


def get_font_for_char(ch: str, size: int):
    cp = ord(ch)
    if (0x0590 <= cp <= 0x08FF) or (0xFB50 <= cp <= 0xFEFF):
        preferred = ["tahoma.ttf", "segoeui.ttf", "arial.ttf"]
    elif (0x3040 <= cp <= 0x30FF) or (0x31F0 <= cp <= 0x31FF):
        preferred = ["YuGothM.ttc", "msyh.ttc"]
    elif (0x4E00 <= cp <= 0x9FFF) or (0x3400 <= cp <= 0x4DBF) or (0xF900 <= cp <= 0xFAFF) or (0x3000 <= cp <= 0x303F):
        preferred = ["msyh.ttc", "YuGothM.ttc", "malgun.ttf"]
    elif (0xAC00 <= cp <= 0xD7AF) or (0x1100 <= cp <= 0x11FF) or (0x3130 <= cp <= 0x318F):
        preferred = ["malgun.ttf", "msyh.ttc"]
    elif 0x0E00 <= cp <= 0x0E7F:
        preferred = ["LeelawUI.ttf", "tahoma.ttf"]
    elif 0x0900 <= cp <= 0x0D7F:
        preferred = ["Nirmala.ttc"]
    elif 0x0400 <= cp <= 0x052F:
        preferred = ["segoeui.ttf", "arial.ttf", "tahoma.ttf"]
    elif 0x2000 <= cp <= 0x2BFF or cp >= 0x1F300:
        preferred = ["seguisym.ttf", "seguiemj.ttf", "segoeui.ttf"]
    else:
        preferred = ["segoeui.ttf", "tahoma.ttf", "arial.ttf"]

    search_order = preferred + [f for f in ALL_WINDOWS_FONTS if f not in preferred]
    for fname in search_order:
        fnt = load_font_file(fname, size)
        if fnt is not None and font_supports_char(fname, fnt, ch):
            return fnt

    return ImageFont.load_default()


def shape_for_rendering(text: str) -> str:
    if not text or not has_rtl_script(text):
        return text
    if HAS_RAQM:
        return text
    if HAS_ARABIC_SHAPER:
        try:
            return get_display(arabic_reshaper.reshape(text))
        except Exception:
            return text
    return text


def split_script_runs(text: str, size: int):
    if not text:
        return []
    runs = []
    cur_text = text[0]
    cur_font = get_font_for_char(text[0], size)

    for ch in text[1:]:
        f = get_font_for_char(ch, size)
        if f == cur_font:
            cur_text += ch
        else:
            runs.append((cur_text, cur_font))
            cur_text = ch
            cur_font = f
    runs.append((cur_text, cur_font))
    return runs


def measure_multifont_width(draw: ImageDraw.ImageDraw, text: str, size: int) -> int:
    if not text:
        return 0
    rtl = has_rtl_script(text)
    shaped = shape_for_rendering(text)
    runs = split_script_runs(shaped, size)

    if HAS_RAQM and rtl and len(runs) == 1:
        fnt = runs[0][1]
        try:
            bb = draw.textbbox((0, 0), shaped, font=fnt, direction="rtl", language="ar")
            return max(0, bb[2] - bb[0])
        except Exception:
            pass

    total_w = 0
    for seg, fnt in runs:
        try:
            if HAS_RAQM and has_rtl_script(seg):
                bb = draw.textbbox((0, 0), seg, font=fnt, direction="rtl", language="ar")
            else:
                bb = draw.textbbox((0, 0), seg, font=fnt)
        except Exception:
            bb = draw.textbbox((0, 0), seg, font=fnt)
        total_w += max(0, bb[2] - bb[0])
    return total_w


def draw_multifont_text(draw: ImageDraw.ImageDraw, x: int, y: int, text: str, size: int):
    if not text:
        return
    rtl = has_rtl_script(text)
    shaped = shape_for_rendering(text)
    runs = split_script_runs(shaped, size)

    if HAS_RAQM and rtl and len(runs) == 1:
        fnt = runs[0][1]
        try:
            draw.text((x, y), shaped, fill=255, font=fnt, direction="rtl", language="ar")
            return
        except Exception:
            pass

    if HAS_RAQM and rtl and len(runs) > 1:
        runs = list(reversed(runs))

    cur_x = x
    for seg, fnt in runs:
        try:
            if HAS_RAQM and has_rtl_script(seg):
                draw.text((cur_x, y), seg, fill=255, font=fnt, direction="rtl", language="ar")
                bb = draw.textbbox((0, 0), seg, font=fnt, direction="rtl", language="ar")
            else:
                draw.text((cur_x, y), seg, fill=255, font=fnt)
                bb = draw.textbbox((0, 0), seg, font=fnt)
        except Exception:
            draw.text((cur_x, y), seg, fill=255, font=fnt)
            bb = draw.textbbox((0, 0), seg, font=fnt)
        cur_x += max(0, bb[2] - bb[0])


def render_strip_bitmap(text: str, view_w: int, max_w: int, height: int, font_size: int) -> bytes:
    cache_key = ("strip", text, view_w, max_w, height, font_size)
    if cache_key in bmp_cache:
        return bmp_cache[cache_key]

    rtl = has_rtl_script(text)
    dummy = Image.new("L", (10, 10), 0)
    ddraw = ImageDraw.Draw(dummy)
    raw_w = measure_multifont_width(ddraw, text, font_size)

    actual_w = max(1, min(max_w, raw_w + 6))
    img = Image.new("L", (actual_w, height), 0)
    draw = ImageDraw.Draw(img)
    y = max(0, (height - font_size) // 2 - 2)
    draw_multifont_text(draw, 3, y, text, font_size)

    rtl_byte = b"\x01" if rtl else b"\x00"
    payload = rtl_byte + struct.pack("<H", actual_w) + img.tobytes()
    bmp_cache[cache_key] = payload
    return payload


def wrap_multifont_lines(draw: ImageDraw.ImageDraw, text: str, font_size: int, max_w: int):
    if measure_multifont_width(draw, text, font_size) <= max_w:
        return [text]

    if " " in text:
        words = text.split(" ")
        lines = []
        cur = ""
        for w in words:
            test = f"{cur} {w}".strip()
            if measure_multifont_width(draw, test, font_size) <= max_w or not cur:
                cur = test
            else:
                lines.append(cur)
                cur = w
        if cur:
            lines.append(cur)
        return lines[:2]

    lines = []
    cur = ""
    for ch in text:
        test = cur + ch
        if measure_multifont_width(draw, test, font_size) <= max_w or not cur:
            cur = test
        else:
            lines.append(cur)
            cur = ch
    if cur:
        lines.append(cur)
    return lines[:2]


def render_box_bitmap(text: str, box_w: int, box_h: int, font_size: int, allow_two_lines: bool = True) -> bytes:
    cache_key = ("box", text, box_w, box_h, font_size, allow_two_lines)
    if cache_key in bmp_cache:
        return bmp_cache[cache_key]

    rtl = has_rtl_script(text)
    img = Image.new("L", (box_w, box_h), 0)
    draw = ImageDraw.Draw(img)

    sz = font_size
    if allow_two_lines:
        lines = wrap_multifont_lines(draw, text, sz, box_w - 8)
        if len(lines) > 1:
            sz = max(11, font_size - 2)
            lines = wrap_multifont_lines(draw, text, sz, box_w - 8)
    else:
        lines = [text]

    spacing = 2 if len(lines) > 1 else 0
    total_h = sz * len(lines) + spacing * (len(lines) - 1)
    y = max(0, (box_h - total_h) // 2 - 2)

    for ln in lines:
        w = measure_multifont_width(draw, ln, sz)
        x = max(2, (box_w - w) // 2)
        draw_multifont_text(draw, x, y, ln, sz)
        y += sz + spacing

    rtl_byte = b"\x01" if rtl else b"\x00"
    payload = rtl_byte + img.tobytes()
    bmp_cache[cache_key] = payload
    return payload


def estimate_vocal_duration_ms(text: str) -> int:
    """Menghitung durasi vokal penyanyi asli berdasarkan suku kata & jeda tanda baca."""
    if not text or text in ("__INST__", "__NOLYR__"):
        return 1500
    non_space = sum(1 for ch in text if not ch.isspace())
    spaces = text.count(" ")
    puncts = sum(1 for ch in text if ch in ",.;:!?-—")
    # ~66ms per karakter vokal + ~48ms jeda kata + ~170ms jeda tanda baca + 540ms sustain akhir
    est = 540 + (non_space * 66) + (spaces * 48) + (puncts * 170)
    return max(1150, min(est, 9500))


def parse_lrc(lrc_text: str, total_dur_ms: int):
    raw_entries = []
    line_pat = re.compile(r"\[(\d+):(\d+(?:\.\d+)?)\](.*)")
    word_tag_pat = re.compile(r"<(\d+):(\d+(?:\.\d+)?)>")

    for raw_line in lrc_text.splitlines():
        m = line_pat.match(raw_line.strip())
        if not m:
            continue
        mins = int(m.group(1))
        secs = float(m.group(2))
        body = m.group(3).strip()
        start_ms = int((mins * 60 + secs) * 1000)

        # Ekstrak Enhanced LRC word-timestamps (<mm:ss.xx>) jika tersedia
        word_times = []
        for wm in word_tag_pat.finditer(body):
            w_ms = int((int(wm.group(1)) * 60 + float(wm.group(2))) * 1000)
            word_times.append(w_ms)

        clean_body = word_tag_pat.sub("", body).strip()
        clean_body = re.sub(r"\s{2,}", " ", clean_body)
        clean_text = "__INST__" if clean_body.lower() in INST_MARKERS else clean_body
        raw_entries.append((start_ms, clean_text, word_times))

    raw_entries.sort(key=lambda x: x[0])

    lines = []
    for i, (start_ms, text, word_times) in enumerate(raw_entries):
        next_start = raw_entries[i + 1][0] if (i + 1 < len(raw_entries)) else max(start_ms + 3000, total_dur_ms)
        raw_span = max(450, next_start - start_ms)

        if text == "__INST__":
            lines.append([start_ms, next_start, "__INST__"])
            continue

        # Gunakan timestamp kata terakhir jika Enhanced LRC tersedia, atau estimasi vokal cerdas
        if len(word_times) >= 2 and word_times[-1] > start_ms:
            est_end = word_times[-1] + 420
        else:
            est_end = start_ms + estimate_vocal_duration_ms(text)

        # Jika jeda ke baris berikutnya lebih panjang dari durasi menyanyi, hentikan wipe tepat saat vokal selesai!
        if raw_span > (est_end - start_ms) + 450:
            vocal_end = min(next_start - 120, est_end)
            vocal_end = max(start_ms + 700, vocal_end)
            lines.append([start_ms, vocal_end, text])

            # Jika sisa jeda instrumen cukup panjang (>= 3.2 detik), tampilkan animasi nada musik
            gap_after = next_start - vocal_end
            if gap_after >= 3200:
                lines.append([vocal_end + 700, next_start, "__INST__"])
        else:
            lines.append([start_ms, next_start, text])

    return lines


def build_timed_from_plain(plain_text: str, total_dur_ms: int):
    raw_lines = [ln.strip() for ln in plain_text.splitlines() if ln.strip()]
    if not raw_lines:
        return []
    start_offset = min(8000, int(total_dur_ms * 0.08))
    end_limit = max(start_offset + 5000, int(total_dur_ms * 0.94))
    span = max(1000, end_limit - start_offset)
    step = span / len(raw_lines)
    lines = []
    for i, txt in enumerate(raw_lines):
        s_ms = int(start_offset + i * step)
        next_ms = int(start_offset + (i + 1) * step) if i + 1 < len(raw_lines) else total_dur_ms
        clean_text = "__INST__" if txt.lower() in INST_MARKERS else txt
        est_end = s_ms + estimate_vocal_duration_ms(clean_text)
        e_ms = min(next_ms, max(s_ms + 700, est_end))
        lines.append([s_ms, e_ms, clean_text])
    return lines


def clean_song_title(title: str) -> str:
    t = re.sub(r"\s*[\(\[](?:official|music video|lyric|lyrics|video|audio|mv|hd|4k|live|remaster|feat\.|ft\.).*?[\)\]]", "", title, flags=re.IGNORECASE)
    t = re.sub(r"\s*-\s*(?:remaster|live|acoustic|radio edit|single version).*$", "", t, flags=re.IGNORECASE)
    return t.strip() or title.strip()


def primary_artist_name(artist: str) -> str:
    parts = re.split(r"\s*(?:,|&|\bfeat\.|\bft\.|\bx\b)\s*", artist, flags=re.IGNORECASE)
    return (parts[0].strip() if parts and parts[0].strip() else artist.strip())


def pick_best_lrclib_item(results: list, duration_ms: int):
    if not isinstance(results, list):
        return None
    dur_sec = duration_ms / 1000.0
    synced_items = [it for it in results if isinstance(it, dict) and it.get("syncedLyrics")]
    if synced_items:
        synced_items.sort(key=lambda it: abs((it.get("duration") or dur_sec) - dur_sec))
        return synced_items[0]
    plain_items = [it for it in results if isinstance(it, dict) and it.get("plainLyrics")]
    if plain_items:
        plain_items.sort(key=lambda it: abs((it.get("duration") or dur_sec) - dur_sec))
        return plain_items[0]
    return None


def fetch_synced_lyrics(title: str, artist: str, album: str, duration_ms: int):
    key = f"{artist.lower()}|{title.lower()}"
    if key in lyric_cache:
        return lyric_cache[key]

    dur_sec = max(1, round(duration_ms / 1000))
    clean_t = clean_song_title(title)
    main_a = primary_artist_name(artist)
    headers = {"User-Agent": "ESP32-Spotify-Display/9.0"}
    got_http_ok = False

    get_variants = [
        {"track_name": title, "artist_name": artist, "duration": dur_sec},
        {"track_name": clean_t, "artist_name": main_a, "duration": dur_sec},
    ]
    if album:
        get_variants.insert(0, {"track_name": title, "artist_name": artist, "album_name": album, "duration": dur_sec})

    for params in get_variants:
        try:
            r = requests.get("https://lrclib.net/api/get", params=params, headers=headers, timeout=6)
            if r.status_code == 200:
                got_http_ok = True
                data = r.json()
                if data.get("syncedLyrics"):
                    parsed = parse_lrc(data["syncedLyrics"], duration_ms)
                    if parsed:
                        lyric_cache[key] = parsed
                        return parsed
            elif r.status_code == 404:
                got_http_ok = True
        except Exception:
            pass

    search_variants = [
        {"track_name": title, "artist_name": artist},
        {"track_name": clean_t, "artist_name": main_a},
        {"q": f"{main_a} {clean_t}"},
    ]
    plain_fallback = None

    for params in search_variants:
        try:
            r = requests.get("https://lrclib.net/api/search", params=params, headers=headers, timeout=6)
            if r.status_code == 200:
                got_http_ok = True
                best = pick_best_lrclib_item(r.json(), duration_ms)
                if best:
                    if best.get("syncedLyrics"):
                        parsed = parse_lrc(best["syncedLyrics"], duration_ms)
                        if parsed:
                            lyric_cache[key] = parsed
                            return parsed
                    if not plain_fallback and best.get("plainLyrics"):
                        plain_fallback = build_timed_from_plain(best["plainLyrics"], duration_ms)
        except Exception:
            pass

    if plain_fallback:
        lyric_cache[key] = plain_fallback
        return plain_fallback

    if got_http_ok:
        lyric_cache[key] = []
    return []


def rgb_array_to_rgb565_bytes(arr_uint8: np.ndarray) -> bytes:
    arr16 = arr_uint8.astype(np.uint16)
    rgb565 = ((arr16[:, :, 0] & 0xF8) << 8) | ((arr16[:, :, 1] & 0xFC) << 3) | (arr16[:, :, 2] >> 3)
    return rgb565.astype(">u2").tobytes()


def pil_to_jpeg_bytes(pil_img: Image.Image, quality: int = 75) -> bytes:
    buf = io.BytesIO()
    pil_img.save(buf, format="JPEG", quality=quality, subsampling=0, optimize=False)
    return buf.getvalue()


def encode_cover_images(img_bytes: bytes):
    img = Image.open(io.BytesIO(img_bytes)).convert("RGB")

    main_img = ImageOps.fit(img, (120, 120), method=Image.Resampling.LANCZOS)
    main_img = ImageEnhance.Sharpness(main_img).enhance(1.15)
    main_buf = rgb_array_to_rgb565_bytes(np.asarray(main_img, dtype=np.uint8))

    bg_img = ImageOps.fit(img, (60, 44), method=Image.Resampling.BILINEAR)
    bg_img = bg_img.filter(ImageFilter.GaussianBlur(radius=3.5))
    bg_img = ImageEnhance.Color(bg_img).enhance(1.25)
    bg_buf = bg_img.tobytes()

    mv_fb_sd = ImageOps.fit(img, (SD_MV_W, SD_MV_H), method=Image.Resampling.LANCZOS)
    mv_fb_sd = mv_fb_sd.filter(ImageFilter.GaussianBlur(radius=1.5))
    mv_fb_sd = ImageEnhance.Brightness(mv_fb_sd).enhance(0.68)
    fb_sd_bytes = rgb_array_to_rgb565_bytes(np.asarray(mv_fb_sd, dtype=np.uint8))

    mv_fb_hd = ImageOps.fit(img, (HD_MV_W, HD_MV_H), method=Image.Resampling.LANCZOS)
    mv_fb_hd = mv_fb_hd.filter(ImageFilter.GaussianBlur(radius=2.0))
    mv_fb_hd = ImageEnhance.Brightness(mv_fb_hd).enhance(0.68)
    fb_hd_bytes = rgb_array_to_rgb565_bytes(np.asarray(mv_fb_hd, dtype=np.uint8))
    fb_hd_jpeg = pil_to_jpeg_bytes(mv_fb_hd, quality=78)

    return main_buf, bg_buf, (fb_sd_bytes, fb_hd_bytes, fb_hd_jpeg)


def find_cached_video_file(digest: str):
    pattern = os.path.join(MV_CACHE_DIR, f"mv_{digest}.*")
    for fpath in glob.glob(pattern):
        if fpath.endswith((".part", ".ytdl", ".temp")):
            continue
        if os.path.isfile(fpath) and os.path.getsize(fpath) > 10000:
            return fpath
    return None


def cleanup_mv_cache(keep_files: int = 12):
    try:
        files = [
            os.path.join(MV_CACHE_DIR, f)
            for f in os.listdir(MV_CACHE_DIR)
            if f.startswith("mv_")
        ]
        files.sort(key=os.path.getmtime, reverse=True)
        for old_f in files[keep_files:]:
            try:
                os.remove(old_f)
            except Exception:
                pass
    except Exception:
        pass


atexit.register(lambda: cleanup_mv_cache(0))


def verify_decodable_video(vid_path: str):
    try:
        cap = cv2.VideoCapture(vid_path)
        if not cap.isOpened():
            return False, False
        ret0, f0 = cap.read()
        if not ret0 or f0 is None or f0.size == 0:
            cap.release()
            return False, False
        cap.set(cv2.CAP_PROP_POS_MSEC, 15000.0)
        ret1, f1 = cap.read()
        cap.release()
        if ret1 and f1 is not None:
            s0 = cv2.resize(f0, (32, 32))
            s1 = cv2.resize(f1, (32, 32))
            diff = float(np.mean(np.abs(s0.astype(np.float32) - s1.astype(np.float32))))
            return True, (diff >= 1.5)
        return True, True
    except Exception:
        return False, False


def search_youtube_mv_urls(title: str, artist: str, extra_opts: dict):
    clean_t = clean_song_title(title)
    main_a = primary_artist_name(artist)

    queries = [
        f"ytsearch6:{main_a} {clean_t} official music video",
        f"ytsearch6:{main_a} {clean_t} official video",
        f"ytsearch6:{main_a} {clean_t} lyric visualizer",
        f"ytsearch6:{main_a} {clean_t}",
    ]

    search_opts = {
        "quiet": True,
        "no_warnings": True,
        "noplaylist": True,
        "ignoreerrors": True,
        "extract_flat": "in_playlist",
        "socket_timeout": 8,
        "logger": QuietYtLogger(),
        **extra_opts,
    }

    seen_ids = set()
    scored = []

    for q in queries:
        try:
            with yt_dlp.YoutubeDL(search_opts) as ydl:
                info = ydl.extract_info(q, download=False)
            if not info:
                continue
            for entry in info.get("entries") or []:
                if not entry:
                    continue
                vid_id = entry.get("id")
                if not vid_id or vid_id in seen_ids:
                    continue
                seen_ids.add(vid_id)

                url = entry.get("url") or f"https://www.youtube.com/watch?v={vid_id}"
                dur = entry.get("duration") or 0
                t_low = (entry.get("title") or "").lower()
                ch_low = (entry.get("channel") or entry.get("uploader") or "").lower()

                if dur and dur > 720:
                    continue

                score = 0
                if any(k in t_low for k in ["official music video", "official video", "official mv", "(mv)", "[mv]"]):
                    score += 12
                elif "visualizer" in t_low or "performance" in t_low or "live" in t_low:
                    score += 7
                elif "lyric" in t_low or "lirik" in t_low:
                    score += 4
                if ch_low.endswith("- topic"):
                    score -= 4
                if any(k in t_low for k in ["1 hour", "slowed", "sped up", "karaoke", "cover"]):
                    score -= 6
                scored.append((score, vid_id, url))
        except Exception:
            continue

        if any(s >= 7 for s, _, _ in scored):
            break

    scored.sort(key=lambda x: x[0], reverse=True)
    return [u for _, _, u in scored]


def download_youtube_mv_video(title: str, artist: str, cancel_check):
    if not HAS_VIDEO_ENGINE:
        return None
    key = f"{artist.lower()}|{title.lower()}"
    if key in mv_file_cache:
        cached = mv_file_cache[key]
        if cached and os.path.exists(cached) and os.path.getsize(cached) > 10000:
            try:
                os.utime(cached, None)
            except Exception:
                pass
            return cached

    digest = hashlib.md5(key.encode("utf-8")).hexdigest()[:12]
    existing = find_cached_video_file(digest)
    if existing:
        mv_file_cache[key] = existing
        try:
            os.utime(existing, None)
        except Exception:
            pass
        return existing

    cleanup_mv_cache(12)

    out_tmpl = os.path.join(MV_CACHE_DIR, f"mv_{digest}.%(ext)s")
    strategies = [
        ("Default Client", {}),
        ("AndroidVR/iOS Client", {"extractor_args": {"youtube": {"player_client": ["android_vr", "ios", "android"]}}}),
        ("TV/Web Embedded", {"extractor_args": {"youtube": {"player_client": ["tv_embedded", "web_embedded", "mweb"]}}}),
        ("Edge Cookies", {"cookiesfrombrowser": ("edge",)}),
        ("Chrome Cookies", {"cookiesfrombrowser": ("chrome",)}),
        ("Firefox Cookies", {"cookiesfrombrowser": ("firefox",)}),
    ]

    def abort_hook(d):
        if cancel_check():
            raise yt_dlp.utils.DownloadError("Track changed")

    print(f"  [MV] Mencari MV: {artist} - {title}...")

    for strat_name, extra_opts in strategies:
        if cancel_check():
            return None
        urls = search_youtube_mv_urls(title, artist, extra_opts)
        if not urls:
            continue

        dl_opts = {
            "format": "bestvideo[height<=480][ext=mp4]/bestvideo[height<=480]/best[height<=480][ext=mp4]/best[height<=480]/bestvideo/best",
            "format_sort": ["res:360", "ext:mp4:webm"],
            "outtmpl": out_tmpl,
            "quiet": True,
            "no_warnings": True,
            "noplaylist": True,
            "max_filesize": 35 * 1024 * 1024,
            "socket_timeout": 9,
            "retries": 1,
            "progress_hooks": [abort_hook],
            "logger": QuietYtLogger(),
            **extra_opts,
        }

        for idx, url in enumerate(urls[:5]):
            if cancel_check():
                return None
            try:
                with yt_dlp.YoutubeDL(dl_opts) as ydl:
                    ydl.download([url])
                downloaded = find_cached_video_file(digest)
                if downloaded:
                    decodable, animated = verify_decodable_video(downloaded)
                    if not decodable:
                        try:
                            os.remove(downloaded)
                        except Exception:
                            pass
                        continue

                    if not animated and idx < len(urls) - 1:
                        alt_tmpl = os.path.join(MV_CACHE_DIR, f"mv_{digest}_alt.%(ext)s")
                        alt_opts = dict(dl_opts, outtmpl=alt_tmpl)
                        try:
                            with yt_dlp.YoutubeDL(alt_opts) as ydl:
                                ydl.download([urls[idx + 1]])
                            alt_files = glob.glob(os.path.join(MV_CACHE_DIR, f"mv_{digest}_alt.*"))
                            for af in alt_files:
                                if os.path.isfile(af) and os.path.getsize(af) > 10000:
                                    ok2, anim2 = verify_decodable_video(af)
                                    if ok2 and anim2:
                                        os.remove(downloaded)
                                        os.replace(af, downloaded)
                                    else:
                                        os.remove(af)
                        except Exception:
                            pass

                    mv_file_cache[key] = downloaded
                    cleanup_mv_cache(12)
                    size_mb = os.path.getsize(downloaded) / (1024 * 1024)
                    print(f"  [MV] MV siap via {strat_name} ({size_mb:.1f} MB)! Memutar HD MV...")
                    return downloaded
            except Exception:
                bad_file = find_cached_video_file(digest)
                if bad_file:
                    try:
                        os.remove(bad_file)
                    except Exception:
                        pass
                if cancel_check():
                    return None
                continue

    if not cancel_check():
        print("  [MV] Tidak ada MV tersedia untuk lagu ini, menggunakan latar album.")
    return None


class MusicVideoStreamer:
    def __init__(self, ser: serial.Serial):
        self.ser = ser
        self.active = False
        self.gen = 0
        self.track_key = ""
        self.title = ""
        self.artist = ""
        self.pos_ms = 0
        self.pos_stamp = time.monotonic()
        self.is_playing = False
        self.fallback_tuple = None
        self.video_ready = False
        self.ready_video_path = None
        self.ready_gen = -1
        self.hold_until = 0.0
        self._stop_flag = False
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def current_live_pos_ms(self) -> int:
        if self.is_playing:
            return self.pos_ms + int((time.monotonic() - self.pos_stamp) * 1000.0)
        return self.pos_ms

    def pause_for_control(self, duration_sec: float = 0.10):
        self.hold_until = max(self.hold_until, time.monotonic() + duration_sec)
        mv_ack_event.set()

    def send_fallback_now(self):
        if not self.fallback_tuple:
            return
        if esp_caps["jpeg_mv"]:
            send_mv_frame_jpeg(self.ser, self.fallback_tuple[2], lambda: self.active, wait_ack=False)
        else:
            is_hd = esp_caps["hd_mv"]
            fb_bytes = self.fallback_tuple[1] if is_hd else self.fallback_tuple[0]
            send_mv_frame_sliced(self.ser, fb_bytes, is_hd, lambda: self.active, wait_ack=False)

    def set_active(self, active: bool):
        self.active = active
        if active:
            mv_ack_event.set()
            send_packet(self.ser, 0x0F, b"\x01" if self.video_ready else b"\x00")
            if not self.video_ready:
                self.send_fallback_now()

    def _prepare_video_worker(self, gen: int, title: str, artist: str):
        vid_path = download_youtube_mv_video(
            title,
            artist,
            cancel_check=lambda: self.gen != gen,
        )
        if vid_path and self.gen == gen:
            self.ready_video_path = vid_path
            self.ready_gen = gen

    def update_state(self, track_key: str, title: str, artist: str, pos_ms: int, is_playing: bool, fallback_tuple=None):
        is_new_track = (track_key != self.track_key and track_key != "")
        self.track_key = track_key
        self.title = title
        self.artist = artist
        self.pos_ms = pos_ms
        self.pos_stamp = time.monotonic()
        self.is_playing = is_playing
        if fallback_tuple is not None:
            self.fallback_tuple = fallback_tuple

        if is_new_track:
            self.gen += 1
            cur_gen = self.gen
            self.video_ready = False
            self.ready_video_path = None
            self.ready_gen = -1
            mv_ack_event.set()
            if HAS_VIDEO_ENGINE:
                threading.Thread(
                    target=self._prepare_video_worker,
                    args=(cur_gen, title, artist),
                    daemon=True,
                ).start()

    def _run(self):
        cap = None
        opened_gen = -1
        opened_path = ""
        vid_fps = 24.0
        vid_dur_ms = 0.0
        virtual_vid_ms = 0.0
        frame_accum = 0.0
        last_tick = time.monotonic()

        vig_cache = {}

        def get_vignette(w_px: int, h_px: int):
            key = (w_px, h_px)
            if key not in vig_cache:
                yy = np.linspace(-1.0, 1.0, h_px, dtype=np.float32)[:, None]
                xx = np.linspace(-1.0, 1.0, w_px, dtype=np.float32)[None, :]
                r2 = 0.55 * (xx * xx) + 0.85 * (yy * yy)
                mask = np.clip(1.06 - 0.24 * r2, 0.72, 1.04)[:, :, None]
                vig_cache[key] = mask
            return vig_cache[key]

        while not self._stop_flag:
            if time.monotonic() < self.hold_until:
                last_tick = time.monotonic()
                time.sleep(0.006)
                continue

            cur_gen = self.gen
            if cur_gen != opened_gen and cap is not None:
                cap.release()
                cap = None
                opened_path = ""
                self.video_ready = False

            if self.ready_gen == cur_gen and self.ready_video_path and opened_gen != cur_gen:
                test_cap = cv2.VideoCapture(self.ready_video_path)
                if test_cap.isOpened():
                    fps = test_cap.get(cv2.CAP_PROP_FPS)
                    vid_fps = fps if (fps and 5.0 <= fps <= 60.0) else 24.0
                    total_frames = test_cap.get(cv2.CAP_PROP_FRAME_COUNT)
                    vid_dur_ms = (total_frames / vid_fps * 1000.0) if total_frames > 0 else 0.0

                    exact_ms = float(self.current_live_pos_ms())
                    if vid_dur_ms > 2000.0 and exact_ms >= vid_dur_ms:
                        exact_ms = exact_ms % vid_dur_ms

                    test_cap.set(cv2.CAP_PROP_POS_MSEC, exact_ms)
                    virtual_vid_ms = exact_ms
                    frame_accum = 0.0
                    last_tick = time.monotonic()
                    cap = test_cap
                    opened_gen = cur_gen
                    opened_path = self.ready_video_path
                    self.video_ready = True
                    mv_ack_event.set()
                    if self.active:
                        send_packet(self.ser, 0x0F, b"\x01")
                else:
                    test_cap.release()
                    opened_gen = cur_gen

            if self.active and cap is not None and cap.isOpened():
                if not self.is_playing:
                    last_tick = time.monotonic()
                    time.sleep(0.025)
                    continue

                use_jpeg = esp_caps["jpeg_mv"]
                is_hd = esp_caps["hd_mv"]
                target_w_px = HD_MV_W if (use_jpeg or is_hd) else SD_MV_W
                target_h_px = HD_MV_H if (use_jpeg or is_hd) else SD_MV_H
                min_frame_interval = 0.036 if use_jpeg else 0.045

                t_start = time.monotonic()
                dt_ms = min(250.0, (t_start - last_tick) * 1000.0)
                last_tick = t_start
                virtual_vid_ms += dt_ms

                live_pos = float(self.current_live_pos_ms())
                target_pos = (live_pos % vid_dur_ms) if (vid_dur_ms > 2000.0) else live_pos
                drift = target_pos - virtual_vid_ms

                if abs(drift) > 4500.0:
                    cap.set(cv2.CAP_PROP_POS_MSEC, target_pos)
                    virtual_vid_ms = target_pos
                    frame_accum = 0.0
                else:
                    frame_accum += (dt_ms / 1000.0) * vid_fps
                    steps = max(1, int(frame_accum))
                    frame_accum = max(0.0, frame_accum - steps)
                    steps = min(steps, 10)
                    for _ in range(steps - 1):
                        if not cap.grab():
                            break

                ret, frame = cap.read()
                if (not ret or frame is None) and opened_path:
                    cap.release()
                    cap = cv2.VideoCapture(opened_path)
                    if cap.isOpened():
                        next_ms = target_pos + 350.0
                        if vid_dur_ms > 2000.0 and next_ms >= (vid_dur_ms - 500.0):
                            next_ms = 0.0
                        cap.set(cv2.CAP_PROP_POS_MSEC, next_ms)
                        ret, frame = cap.read()
                        if not ret or frame is None:
                            cap.set(cv2.CAP_PROP_POS_MSEC, 0.0)
                            virtual_vid_ms = 0.0
                            ret, frame = cap.read()
                        else:
                            virtual_vid_ms = next_ms
                        frame_accum = 0.0

                if ret and frame is not None and self.active and self.gen == opened_gen and time.monotonic() >= self.hold_until:
                    h, w, _ = frame.shape
                    crop_w = int(h * (target_w_px / target_h_px))
                    if crop_w < w:
                        x0 = (w - crop_w) // 2
                        frame = frame[:, x0 : x0 + crop_w]
                    small = cv2.resize(frame, (target_w_px, target_h_px), interpolation=cv2.INTER_AREA)

                    # Color grading sinematik + vignette lembut
                    rgb_f = small[:, :, ::-1].astype(np.float32)
                    rgb_f = (rgb_f - 128.0) * 1.18 + 126.0
                    rgb_f *= get_vignette(target_w_px, target_h_px)
                    rgb = np.clip(rgb_f, 0, 255).astype(np.uint8)

                    if use_jpeg:
                        ok_jpg, enc = cv2.imencode(
                            ".jpg",
                            rgb[:, :, ::-1],
                            [int(cv2.IMWRITE_JPEG_QUALITY), 74],
                        )
                        if ok_jpg:
                            send_mv_frame_jpeg(
                                self.ser,
                                enc.tobytes(),
                                lambda: self.active and self.gen == opened_gen and time.monotonic() >= self.hold_until,
                                wait_ack=True,
                            )
                    else:
                        payload = rgb_array_to_rgb565_bytes(rgb)
                        send_mv_frame_sliced(
                            self.ser,
                            payload,
                            is_hd,
                            lambda: self.active and self.gen == opened_gen and time.monotonic() >= self.hold_until,
                            wait_ack=True,
                        )

                elapsed = time.monotonic() - t_start
                if elapsed < min_frame_interval:
                    time.sleep(min_frame_interval - elapsed)
            else:
                last_tick = time.monotonic()
                time.sleep(0.015)


class AltHotkeyWatcher:
    def __init__(self, callback):
        self.callback = callback
        self._stop = False
        self._last_trigger = 0.0
        threading.Thread(target=self._watch_alt_key, daemon=True).start()

    def _watch_alt_key(self):
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        user32.GetAsyncKeyState.argtypes = [ctypes.c_int]
        user32.GetAsyncKeyState.restype = ctypes.c_short
        msg = ctypes.wintypes.MSG()

        VK_MENU = 0x12
        VK_LMENU = 0xA4
        VK_RMENU = 0xA5
        VK_TAB = 0x09
        VK_F4 = 0x73

        alt_was_down = False
        combo_used = False

        while not self._stop:
            while user32.PeekMessageW(ctypes.byref(msg), None, 0, 0, 1):
                pass

            alt_down = (
                ((user32.GetAsyncKeyState(VK_MENU) & 0x8000) != 0)
                or ((user32.GetAsyncKeyState(VK_LMENU) & 0x8000) != 0)
                or ((user32.GetAsyncKeyState(VK_RMENU) & 0x8000) != 0)
            )
            tab_down = (user32.GetAsyncKeyState(VK_TAB) & 0x8000) != 0
            f4_down = (user32.GetAsyncKeyState(VK_F4) & 0x8000) != 0

            if alt_down and (tab_down or f4_down):
                combo_used = True

            if not alt_down and alt_was_down:
                if not combo_used:
                    now = time.monotonic()
                    if (now - self._last_trigger) > 0.16:
                        self._last_trigger = now
                        self.callback()
                combo_used = False

            alt_was_down = alt_down
            time.sleep(0.004)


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
    start_esp_rx_monitor(ser)

    print("============================================================")
    print("ESP32-S3 Spotify Display Bridge v9.0 FINAL (AKTIF)")
    print(f"  - Render Arab  : {'HarfBuzz/Raqm Native (Connected RTL)' if HAS_RAQM else 'Arabic Reshaper + Bidi'}")
    print(f"  - YouTube MV   : {'AKTIF (HD JPEG 120x160 @ ~20 FPS + Vocal-Sync Lyrics)' if HAS_VIDEO_ENGINE else 'Tidak aktif'}")
    print("  - Tekan tombol [Alt] untuk ganti tampilan (Player <-> MV + Lyrics)!")
    print("============================================================\n")

    mv_streamer = MusicVideoStreamer(ser)
    view_state = {"mode": 0}
    song_packets = {"info": None, "title_bmp": None, "artist_bmp": None, "v2_hdr_bmp": None}

    def send_full_track_header():
        if not song_packets["info"]:
            return
        send_packet(ser, 0x01, song_packets["info"])
        if song_packets["title_bmp"]:
            send_packet(ser, 0x07, song_packets["title_bmp"])
        if song_packets["artist_bmp"]:
            send_packet(ser, 0x08, song_packets["artist_bmp"])
        if song_packets["v2_hdr_bmp"]:
            send_packet(ser, 0x0E, song_packets["v2_hdr_bmp"])

    def on_toggle_view():
        view_state["mode"] = 1 - view_state["mode"]
        mode = view_state["mode"]
        mv_streamer.pause_for_control(0.08)
        mv_streamer.active = (mode == 1)

        fast_resync_serial(ser)
        send_packet(ser, 0x09, bytes([mode]))
        send_packet(ser, 0x06, b"MV Lyrics" if mode == 1 else b"Player View")

        if mode == 1:
            mv_ack_event.set()
            send_packet(ser, 0x0F, b"\x01" if mv_streamer.video_ready else b"\x00")
            if not mv_streamer.video_ready:
                mv_streamer.send_fallback_now()

        print(f"[ALT] Tampilan diubah -> {'View 2 (HD MV + Lyrics)' if mode == 1 else 'View 1 (Spotify Player)'}")

    AltHotkeyWatcher(on_toggle_view)
    manager = await MediaManager.request_async()

    last_track_id = ""
    last_pos_ms = 0
    last_end_ms = 180000
    last_playing_state = None
    last_sent_lyric = ""
    last_sent_side_pair = None
    last_sync_send = 0.0
    lyrics_state = {"track": "", "lines": []}
    mv_fallback_tuple = None

    def start_lyrics_fetch(t_id, t_title, t_artist, t_album, t_end_ms):
        def _worker():
            lines = fetch_synced_lyrics(t_title, t_artist, t_album, t_end_ms)
            if lyrics_state["track"] == t_id:
                lyrics_state["lines"] = lines
                print(f"  -> Lirik ditemukan: {len(lines)} segmen (Vocal-Cadence Sync)")
        threading.Thread(target=_worker, daemon=True).start()

    while True:
        try:
            session = get_spotify_session(manager)
            if not session:
                await asyncio.sleep(0.25)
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

            if track_id != last_track_id and title != "Unknown Title":
                was_skipped = (last_track_id != "" and last_pos_ms < (last_end_ms - 3500))
                last_track_id = track_id
                last_sent_lyric = ""
                last_sent_side_pair = None
                lyrics_state["track"] = track_id
                lyrics_state["lines"] = []
                print(f"[NOW PLAYING] {track_id} ({end_ms // 1000}s)")

                mv_streamer.pause_for_control(0.18)
                mv_streamer.update_state(track_id, title, artist, pos_ms, is_playing, None)
                start_lyrics_fetch(track_id, title, artist, album, end_ms)

                fast_resync_serial(ser)
                send_packet(ser, 0x09, bytes([view_state["mode"]]))

                if was_skipped:
                    send_packet(ser, 0x06, b"Skipped")

                title_needs_bmp = needs_bitmap_render(title)
                artist_needs_bmp = needs_bitmap_render(artist)

                t_field = "__BMP__" if title_needs_bmp else title
                a_field = "__BMP__" if artist_needs_bmp else artist

                song_packets["info"] = f"{t_field}\t{a_field}\t{end_ms}\t{1 if is_playing else 0}".encode("utf-8")
                song_packets["title_bmp"] = render_strip_bitmap(title, TITLE_VIEW_W, TITLE_MAX_W, TITLE_H, 16) if title_needs_bmp else None
                song_packets["artist_bmp"] = render_strip_bitmap(artist, ARTIST_VIEW_W, ARTIST_MAX_W, ARTIST_H, 12) if artist_needs_bmp else None
                song_packets["v2_hdr_bmp"] = render_box_bitmap(f"{title} - {artist}", V2_HDR_W, V2_HDR_H, 12, allow_two_lines=False) if (title_needs_bmp or artist_needs_bmp) else None

                send_full_track_header()

                thumb_bytes = await read_thumbnail_bytes(props.thumbnail)
                if thumb_bytes:
                    main_rgb565, bg_rgb888, mv_fallback_tuple = encode_cover_images(thumb_bytes)
                    mv_streamer.update_state(track_id, title, artist, pos_ms, is_playing, mv_fallback_tuple)
                    send_packet(ser, 0x04, bg_rgb888)
                    send_packet(ser, 0x03, main_rgb565)
                    if view_state["mode"] == 1 and not mv_streamer.video_ready:
                        mv_streamer.send_fallback_now()
            else:
                if last_playing_state is not None and is_playing != last_playing_state:
                    send_packet(ser, 0x06, b"Playing" if is_playing else b"Paused")
                elif abs(pos_ms - last_pos_ms) > 4000 and last_track_id != "":
                    send_packet(ser, 0x06, b"Skipped")

            last_playing_state = is_playing
            last_pos_ms = pos_ms
            last_end_ms = end_ms

            mv_streamer.update_state(track_id, title, artist, pos_ms, is_playing, mv_fallback_tuple)

            now = time.monotonic()
            current_lyrics = lyrics_state["lines"]
            if now - last_sync_send >= 0.12:
                last_sync_send = now

                l_start, l_end, l_text = 0, 0, "__NOLYR__"
                prev_text, next_text = "", ""

                if current_lyrics:
                    if pos_ms < current_lyrics[0][0]:
                        l_start = 0
                        l_end = current_lyrics[0][0]
                        l_text = "__INST__"
                        next_text = current_lyrics[0][2] if current_lyrics[0][2] != "__INST__" else ""
                    else:
                        for idx, (start_ms, stop_ms, text) in enumerate(current_lyrics):
                            next_seg_start = current_lyrics[idx + 1][0] if (idx + 1 < len(current_lyrics)) else (end_ms + 5000)
                            if start_ms <= pos_ms < next_seg_start:
                                l_start, l_end, l_text = start_ms, stop_ms, text
                                # Cari baris vokal sebelum & sesudah (lewati segmen __INST__)
                                for p_i in range(idx - 1, -1, -1):
                                    if current_lyrics[p_i][2] != "__INST__":
                                        prev_text = current_lyrics[p_i][2]
                                        break
                                for n_i in range(idx + 1, len(current_lyrics)):
                                    if current_lyrics[n_i][2] != "__INST__":
                                        next_text = current_lyrics[n_i][2]
                                        break
                                break

                side_pair = (prev_text, next_text)
                if side_pair != last_sent_side_pair:
                    last_sent_side_pair = side_pair
                    p_field = prev_text
                    n_field = next_text

                    if needs_bitmap_render(prev_text):
                        send_packet(ser, 0x0B, render_box_bitmap(prev_text, V2_SIDE_W, V2_SIDE_H, 12, False))
                        p_field = "__BMP__"
                    if needs_bitmap_render(next_text):
                        send_packet(ser, 0x0C, render_box_bitmap(next_text, V2_SIDE_W, V2_SIDE_H, 12, False))
                        n_field = "__BMP__"

                    send_packet(ser, 0x0A, f"{p_field}\t{n_field}".encode("utf-8"))

                if needs_bitmap_render(l_text):
                    if l_text != last_sent_lyric:
                        last_sent_lyric = l_text
                        bmp_payload = render_box_bitmap(l_text, BMP_W, BMP_H, 14, True)
                        send_packet(ser, 0x05, bmp_payload)
                    sync_payload = f"{pos_ms}\t{1 if is_playing else 0}\t{l_start}\t{l_end}\t__BMP__".encode("utf-8")
                else:
                    last_sent_lyric = l_text
                    sync_payload = f"{pos_ms}\t{1 if is_playing else 0}\t{l_start}\t{l_end}\t{l_text}".encode("utf-8")

                send_packet(ser, 0x02, sync_payload)

        except Exception as e:
            print(f"[Info] Menunggu sesi Spotify... ({e})")
            await asyncio.sleep(0.4)

        await asyncio.sleep(0.025)


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("\nBridge dihentikan.")