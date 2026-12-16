<div align="center">

# 🎵 ESP32-S3 Spotify Lyric Display 📟

**Sistem Tampilan Pemutar Spotify Real-Time Berbasis Mikrokontroler (ESP32-S3) dengan Dual-Mode UI (Ambient Player & Full-Screen HD YouTube MV), Lirik Sinkron Multibahasa, dan Notifikasi Toast**

![Firmware](https://img.shields.io/badge/FIRMWARE-v12.0-1DB954?style=for-the-badge&logo=spotify&logoColor=white)
![Bridge](https://img.shields.io/badge/BRIDGE-v9.0%20PYTHON-0EA5E9?style=for-the-badge&logo=python&logoColor=white)
![MCU](https://img.shields.io/badge/MCU-ESP32--S3%20N16R8-1E293B?style=for-the-badge&logo=espressif&logoColor=white)
![UI Engine](https://img.shields.io/badge/UI%20ENGINE-LVGL%20v8-8B5CF6?style=for-the-badge)
![Media](https://img.shields.io/badge/MEDIA-LRCLIB%20%2B%20YT--DLP-F59E0B?style=for-the-badge)

[✨ Fitur](#-fitur-utama-firmware-v120--bridge-v90) • [🔌 Arsitektur](#-arsitektur-sistem--hardware) • [⚙️ Instalasi](#️-panduan-instalasi) • [🚀 Cara Pakai](#-cara-mengaktifkan--mengoperasikan) • [🗺️ Roadmap](#️-roadmap-pengembangan)

</div>

---

## 🎧 Ringkasan Proyek

**ESP32-S3 Spotify Lyric Display** adalah proyek *embedded desktop companion* yang mengubah layar **TFT IPS 2.0" ST7789 (240×320)** menjadi *mini player* Spotify interaktif secara *real-time*. Sistem ini menghubungkan sesi media Windows (`Windows Media Transport Controls`) dengan mikrokontroler **ESP32-S3** melalui komunikasi serial biner berkecepatan tinggi (`921600 bps`) yang dilindungi validasi *checksum* **Fletcher-16**.

Perangkat memiliki **2 Mode Tampilan** yang dapat diganti secara instan menggunakan tombol pintas **`[Alt]`** pada keyboard: tampilan pemutar musik dengan latar gelombang *ambient* dinamis, serta tampilan layar penuh **Official YouTube Music Video (HD JPEG)** dengan lirik karaoke 3 baris cembung (*convex lyrics*).

> [!TIP]
> **Tanpa Spotify Premium maupun API Key berbayar!** Skrip *bridge* membaca metadata pemutaran langsung dari sistem operasi Windows secara lokal, mengambil lirik sinkron (`.lrc` / Enhanced LRC) dari **LRCLIB**, serta mengunduh dan melakukan *streaming* video musik resmi secara otomatis.

---

## ✨ Fitur Utama (Firmware v12.0 & Bridge v9.0)

- 🔄 **Dual-View Mode dengan Pintasan `[Alt]`** — Tekan tombol **`[Alt]`** kapan saja di Windows (aman dari bentrok `Alt+Tab` maupun `Alt+F4`) untuk berpindah seketika antara **View 1 (Spotify Main Player)** dan **View 2 (Full-Screen HD MV + Convex Lyrics)**.
- 🎬 **Full-Screen HD YouTube MV Engine (~20 FPS)** — Skrip Python otomatis mencari dan men-*streaming* video musik resmi dari YouTube menggunakan `yt-dlp` dan `OpenCV` dengan sentuhan *vignette* sinematik. Di sisi ESP32-S3, frame didekode secara hardware menggunakan **ROM TJpgDec** ke *double-buffer* (240×320 pada PSRAM) tanpa *screen tearing*, lengkap dengan *fallback* sampul album blur jika lagu tidak memiliki MV.
- 🎨 **Dynamic Ambient Wave & Color Morphing** — Latar belakang gelombang gradasi halus pada View 1 yang melakukan interpolasi warna otomatis mengikuti palet sampul album setiap kali lagu berganti.
- 🎤 **Vocal-Cadence Karaoke Synced Lyrics** — Mendukung *word-level timestamps* (Enhanced LRC) maupun estimasi durasi vokal berbasis suku kata & tanda baca sehingga sapuan lirik berhenti tepat saat penyanyi selesai bernyanyi, lengkap dengan *auto-wrap* hingga 3 baris pada View 2.
- 🌏 **Rendering Judul, Artis & Lirik Multibahasa (RTL/LTR)** — Mendeteksi otomatis aksara non-Latin (Arab, Mandarin, Jepang, Korea, Thailand, Devanagari, Kiril, serta simbol/emoji) dan merendernya menggunakan font sistem Windows dengan pembentukan huruf sambung Arab (`HarfBuzz/Raqm` atau `arabic-reshaper` + `python-bidi`).
- 📜 **60 FPS Smooth Marquee Scrolling** — Judul lagu dan nama artis yang panjang bergulir mulus pada 60 FPS dengan jeda otomatis di titik awal dan akhir teks, baik untuk teks biasa maupun *bitmap* non-Latin.
- ⚙️ **Arsitektur Dual-Core FreeRTOS** — **Core 0** menangani penerimaan serial `921600 bps`, verifikasi Fletcher-16, dan dekode JPEG ROM secara paralel, sementara **Core 1** fokus merender antarmuka **LVGL v8** melalui *ring buffer* 32 KB yang *thread-safe*.
- 🔔 **Dynamic Top Toast Pill & Auto-Setup** — Notifikasi kapsul mini di atas layar untuk status `Playing`, `Paused`, `Skipped`, `MV Lyrics`, dan `Player View`, disertai deteksi port `COM` otomatis serta instalasi pustaka Python yang belum terpasang secara otomatis.

---

## 🔌 Arsitektur Sistem & Hardware

### Alur Data Sistem

```mermaid
graph LR
    A[🎵 Spotify Desktop<br/>Windows Media Session] -->|WinRT API| B[🐍 Python Serial Bridge<br/>spotify_bridge.py v9.0]
    C[☁️ LRCLIB & YouTube<br/>LRC + yt-dlp / OpenCV] -->|HTTPS / Stream| B
    B -->|Protokol Biner + Fletcher-16<br/>USB Serial 921600 bps| D[📟 ESP32-S3 Core 0<br/>Serial RX + ROM TJpgDec]
    D -->|Ring Buffer & Ping-Pong Frame| E[⚡ ESP32-S3 Core 1<br/>LVGL v8 UI Engine]
    E -->|SPI 40 MHz| F[🖥️ TFT IPS 2.0&quot;<br/>ST7789 240x320]
```

### Struktur Monorepo

```text
esp32-spotify-lyric-display/
├── 📂 firmware/
│   └── 📂 esp32s3-spotify-display/
│       └── 📄 esp32s3_spotify_display.ino   # Firmware v12.0 (Dual-Core FreeRTOS, LVGL v8, ROM TJpgDec)
├── 📂 bridge/
│   ├── 📄 spotify_bridge.py                 # Bridge v9.0 (WinRT listener, LRC vocal-sync, YouTube MV streamer)
│   └── 📄 requirements.txt                  # Daftar pustaka Python
├── 📄 .gitignore
└── 📄 README.md
```

### Daftar Komponen Hardware & Pinout

| Komponen | Pin ESP32-S3 | Fungsi dalam Sistem | Status |
| :--- | :--- | :--- | :---: |
| **ESP32-S3 N16R8** | USB OTG / UART | Mikrokontroler utama (Dual-Core, OPI PSRAM, pengolah LVGL & dekoder JPEG) | 🟢 Aktif |
| **TFT 2.0" ST7789** | `3V3` & `GND` | Catu daya panel layar IPS 240×320 piksel | 🟢 Aktif |
| **SPI Clock (SCL)** | `GPIO 12` | Jalur *clock* SPI berkecepatan 40 MHz | 🟢 Aktif |
| **SPI Data (SDA)** | `GPIO 11` | Jalur data MOSI ke driver ST7789 | 🟢 Aktif |
| **Reset (RST)** | `GPIO 18` | Kontrol *hardware reset* layar TFT | 🟢 Aktif |
| **Data/Command (DC)** | `GPIO 14` | Pemilih mode perintah atau data piksel | 🟢 Aktif |
| **Chip Select (CS)** | `GPIO 10` | Pemilihan perangkat SPI aktif | 🟢 Aktif |

---

## ⚙️ Panduan Instalasi

### 📋 Prasyarat

- **Python 3.10+** (disarankan Python 3.12 pada Windows 10/11)
- **Arduino IDE 2.x** dengan board package **esp32 by Espressif Systems**
- Pustaka Arduino: **`lvgl` (v8.3.x)**, **`Adafruit GFX Library`**, dan **`Adafruit ST7789 Library`**
- **Git**

### 1️⃣ Clone Repositori

```bash
git clone [https://github.com/hadifebriansyah/esp32-spotify-lyric-display.git](https://github.com/hadifebriansyah/esp32-spotify-lyric-display.git)
cd esp32-spotify-lyric-display
```

### 2️⃣ Instalasi Python Serial Bridge

```bash
cd bridge
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
```

*(Catatan: Jika dijalankan langsung tanpa `pip install -r requirements.txt`, skrip `spotify_bridge.py` juga memiliki fitur pengecekan otomatis untuk menginstal pustaka yang dibutuhkan seperti `pyserial`, `requests`, `pillow`, `numpy`, `arabic-reshaper`, `python-bidi`, `opencv-python`, dan `yt-dlp`.)*

### 3️⃣ Upload Firmware ESP32-S3

1. Buka file `firmware/esp32s3-spotify-display/esp32s3_spotify_display.ino` menggunakan **Arduino IDE**.
2. Pilih board **ESP32S3 Dev Module** dan pastikan opsi **PSRAM: OPI PSRAM** diaktifkan agar *double-buffer* HD MV berjalan pada resolusi penuh 240×320.
3. Pilih port **COM** yang terhubung, lalu klik **Upload** hingga proses *flashing* selesai.

---

## 🚀 Cara Mengaktifkan & Mengoperasikan

1. Hubungkan **ESP32-S3** ke port USB laptop/PC (pastikan Arduino Serial Monitor tertutup agar port `COM` tidak terkunci).
2. Buka aplikasi **Spotify Desktop** di Windows dan putar lagu apa saja.
3. Jalankan skrip *bridge* dari terminal di dalam folder `bridge/` (port `COM` ESP32-S3 akan dideteksi secara otomatis):

```bash
cd bridge
.\.venv\Scripts\Activate.ps1
python spotify_bridge.py
```

4. **Kontrol Tampilan:**
   - Secara default layar menampilkan **View 1 (Spotify Player)** dengan gelombang *ambient* dinamis.
   - Tekan tombol **`[Alt]`** pada keyboard untuk beralih ke **View 2 (Full-Screen HD YouTube MV + 3-Line Convex Lyrics)**, dan tekan **`[Alt]`** kembali untuk kembali ke tampilan awal.

---

## 🗺️ Roadmap Pengembangan

- [x] **v1.0** — Integrasi dasar ESP32-S3 + ST7789 (LVGL v8), transfer sampul album RGB565, dan progres durasi lagu.
- [x] **v2.0** — Latar belakang *Ambient Wave* dinamis, logo Spotify *anti-aliased*, dan lirik karaoke sinkron dari LRCLIB.
- [x] **v3.0** — Ikon nada instrumental modern progresif, *Dynamic Top Toast Pill*, *Color Morphing* antar lagu, dan rendering *bitmap* lirik multibahasa.
- [x] **v4.0 (Firmware v12.0 & Bridge v9.0)** — Penyambungan huruf Arab (`HarfBuzz/Raqm` + `arabic-reshaper` + `python-bidi`), font multibahasa untuk Judul & Artis, *60 FPS smooth marquee scrolling*, validasi Fletcher-16, serta **Mode Tampilan Kedua (Full-Screen HD YouTube MV via ROM TJpgDec + 3-Line Convex Vocal-Sync Lyrics)** dengan pintasan tombol **`[Alt]`**.

---

## 👨‍💻 Pengembang

Dikembangkan oleh **Hadi Febriansyah**  
🎓 Mahasiswa S1 Teknik Informatika — **Universitas Negeri Malang (UM)**, Angkatan 2026
