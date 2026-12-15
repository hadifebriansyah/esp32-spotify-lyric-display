<div align="center">



\# 🎵 ESP32-S3 Spotify Lyric Display 📟



\*\*Sistem Tampilan Pemutar Spotify Real-Time Berbasis Mikrokontroler (ESP32-S3) dengan Gelombang Ambient Dinamis, Lirik Sinkron Multibahasa, dan Notifikasi Toast\*\*



!\[Version](https://img.shields.io/badge/VERSION-3.0.0-1DB954?style=for-the-badge\&logo=spotify\&logoColor=white)

!\[MCU](https://img.shields.io/badge/MCU-ESP32--S3%20N16R8-1E293B?style=for-the-badge\&logo=espressif\&logoColor=white)

!\[Bridge](https://img.shields.io/badge/BRIDGE-PYTHON%20WINRT-0EA5E9?style=for-the-badge\&logo=python\&logoColor=white)

!\[UI Engine](https://img.shields.io/badge/UI%20ENGINE-LVGL%20v8-8B5CF6?style=for-the-badge)

!\[Lyrics](https://img.shields.io/badge/LYRICS%20API-LRCLIB-F59E0B?style=for-the-badge)



\[✨ Fitur](#-fitur-utama-v30) • \[🔌 Arsitektur](#-arsitektur-sistem--hardware) • \[⚙️ Instalasi](#️-panduan-instalasi) • \[🚀 Cara Pakai](#-cara-mengaktifkan--mengoperasikan) • \[🗺️ Roadmap](#️-roadmap-pengembangan)



</div>



\---



\## 🎧 Ringkasan Proyek



\*\*ESP32-S3 Spotify Lyric Display\*\* adalah proyek \*embedded desktop companion\* yang mengubah layar \*\*TFT IPS 2.0" ST7789 (240×320)\*\* menjadi \*mini player\* Spotify interaktif secara \*real-time\*. Sistem ini menghubungkan sesi media Windows (`Windows Media Transport Controls`) dengan mikrokontroler \*\*ESP32-S3\*\* melalui komunikasi serial berkecepatan tinggi (`921600 bps`).



Selain menampilkan sampul album resolusi tajam dan bilah progres durasi lagu, layar ini dilengkapi animasi \*\*Ambient Wave\*\* yang warnanya bergradasi otomatis mengikuti palet warna sampul album (\*Color Morphing\*), efek sapuan lirik \*karaoke-style\* yang sinkron per baris, serta dukungan rendering \*bitmap\* untuk aksara non-Latin.



> \[!TIP]

> \*\*Tanpa Spotify Premium maupun API Key berbayar!\*\* Skrip \*bridge\* membaca metadata pemutaran langsung dari sistem operasi Windows secara lokal dan mengambil lirik sinkron (`.lrc`) secara otomatis dari API publik \*\*LRCLIB\*\*.



\---



\## ✨ Fitur Utama (v3.0)



\- 🎨 \*\*Dynamic Ambient Wave \& Color Morphing\*\* — Latar belakang gelombang gradasi hitam lembut (\~28 FPS) yang melakukan interpolasi warna secara halus (\*smooth color transition\*) setiap kali palet warna sampul album berganti.

\- 🎤 \*\*Real-Time Karaoke Synced Lyrics\*\* — Lirik berganti dan tersapu warna putih terang secara progresif mengikuti ketukan waktu lagu, lengkap dengan \*auto-wrap\* 2 baris untuk lirik panjang.

\- 🌏 \*\*Dukungan Lirik Multibahasa (Bitmap Engine)\*\* — Skrip Python mendeteksi otomatis lirik beraksara non-Latin (Arab, Mandarin, Jepang, Korea, Kiril) dan merendernya menggunakan font tajam sistem Windows menjadi \*bitmap\* ringan dengan arah sapuan RTL otomatis untuk teks Arab.

\- 🎶 \*\*Modern Instrumental Note Indicator\*\* — Menampilkan ikon not musik ganda \*anti-aliased\* dengan pengisian progresif dari kiri ke kanan selama jeda instrumental lagu.

\- 🔔 \*\*Dynamic Top Toast Pill\*\* — Kapsul notifikasi mini di tepi atas layar yang muncul halus saat lagu di-`Skipped`, `Paused`, atau `Playing` tanpa menutupi sampul album.

\- ⚡ \*\*Protokol Serial Biner Berkecepatan Tinggi\*\* — Menggunakan \*framing\* paket biner khusus (`0xAA 0x55 0x7E`) pada `921600 bps` untuk pengiriman gambar sampul RGB565, palet latar RGB888, dan \*bitmap\* lirik tanpa \*flicker\*.



\---



\## 🔌 Arsitektur Sistem \& Hardware



\### Alur Data Sistem



```mermaid

graph LR

&#x20;   A\[🎵 Spotify Desktop<br/>Windows Media Session] -->|WinRT API| B\[🐍 Python Serial Bridge<br/>spotify\_bridge.py]

&#x20;   C\[☁️ LRCLIB API<br/>Synced LRC] -->|HTTPS GET| B

&#x20;   B -->|Protokol Biner<br/>USB Serial 921600 bps| D\[📟 ESP32-S3 N16R8<br/>LVGL v8 Engine]

&#x20;   D -->|SPI 40 MHz| E\[🖥️ TFT IPS 2.0\&quot;<br/>ST7789 240x320]

```



\### Struktur Monorepo



```text

esp32-spotify-lyric-display/

├── 📂 firmware/

│   └── 📂 esp32s3-spotify-display/

│       └── 📄 esp32s3\_spotify\_display.ino   # Firmware ESP32-S3 (LVGL v8 + Ambient Wave + Serial Parser)

├── 📂 bridge/

│   ├── 📄 spotify\_bridge.py                 # Windows Media listener, LRC fetcher \& Unicode bitmap renderer

│   └── 📄 requirements.txt                  # Daftar pustaka Python

├── 📄 .gitignore

└── 📄 README.md

```



\### Daftar Komponen Hardware \& Pinout



| Komponen | Pin ESP32-S3 | Fungsi dalam Sistem | Status |

| :--- | :--- | :--- | :---: |

| \*\*ESP32-S3 N16R8\*\* | USB OTG / UART | Mikrokontroler utama (Dual-Core, PSRAM, pengolah LVGL \& protokol serial) | 🟢 Aktif |

| \*\*TFT 2.0" ST7789\*\* | `3V3` \& `GND` | Catu daya panel layar IPS 240×320 piksel | 🟢 Aktif |

| \*\*SPI Clock (SCL)\*\* | `GPIO 12` | Jalur \*clock\* SPI berkecepatan 40 MHz | 🟢 Aktif |

| \*\*SPI Data (SDA)\*\* | `GPIO 11` | Jalur data MOSI ke driver ST7789 | 🟢 Aktif |

| \*\*Reset (RST)\*\* | `GPIO 18` | Kontrol \*hardware reset\* layar TFT | 🟢 Aktif |

| \*\*Data/Command (DC)\*\* | `GPIO 14` | Pemilih mode perintah atau data piksel | 🟢 Aktif |

| \*\*Chip Select (CS)\*\* | `GPIO 10` | Pemilihan perangkat SPI aktif | 🟢 Aktif |



\---



\## ⚙️ Panduan Instalasi



\### 📋 Prasyarat



\- \*\*Python 3.10+\*\* (disarankan Python 3.12 pada Windows 10/11)

\- \*\*Arduino IDE 2.x\*\* dengan board package \*\*esp32 by Espressif Systems\*\*

\- Pustaka Arduino: \*\*`lvgl` (v8.3.x)\*\*, \*\*`Adafruit GFX Library`\*\*, dan \*\*`Adafruit ST7789 Library`\*\*

\- \*\*Git\*\*



\### 1️⃣ Clone Repositori



```bash

git clone \[https://github.com/hadifebriansyah/esp32-spotify-lyric-display.git](https://github.com/hadifebriansyah/esp32-spotify-lyric-display.git)

cd esp32-spotify-lyric-display

```



\### 2️⃣ Instalasi Python Serial Bridge



```bash

cd bridge

python -m venv .venv

.\\.venv\\Scripts\\Activate.ps1

pip install -r requirements.txt

```



\### 3️⃣ Upload Firmware ESP32-S3



1\. Buka file `firmware/esp32s3-spotify-display/esp32s3\_spotify\_display.ino` menggunakan \*\*Arduino IDE\*\*.

2\. Pilih board \*\*ESP32S3 Dev Module\*\* (aktifkan \*\*PSRAM: OPI PSRAM\*\* jika tersedia) dan pilih port \*\*COM\*\* yang sesuai.

3\. Klik tombol \*\*Upload\*\* dan tunggu hingga proses \*flashing\* selesai.



\---



\## 🚀 Cara Mengaktifkan \& Mengoperasikan



1\. Hubungkan \*\*ESP32-S3\*\* ke port USB laptop/PC (pastikan Arduino Serial Monitor dalam keadaan tertutup agar port `COM` tidak terkunci).

2\. Buka aplikasi \*\*Spotify Desktop\*\* di Windows dan putar lagu apa saja.

3\. Jalankan skrip \*bridge\* dari terminal di dalam folder `bridge/`:



```bash

cd bridge

.\\.venv\\Scripts\\Activate.ps1

python spotify\_bridge.py

```



4\. Layar TFT akan otomatis menampilkan sampul album, gelombang \*ambient\* sesuai warna lagu, judul, artis, dan lirik sinkron secara \*real-time\*.



\---



\## 🗺️ Roadmap Pengembangan



\- \[x] \*\*v1.0\*\* — Integrasi dasar ESP32-S3 + ST7789 (LVGL v8), transfer sampul album RGB565, dan progres durasi lagu.

\- \[x] \*\*v2.0\*\* — Latar belakang \*Ambient Wave\* dinamis, logo Spotify \*anti-aliased\*, dan lirik karaoke sinkron dari LRCLIB.

\- \[x] \*\*v3.0\*\* — Ikon nada instrumental modern progresif, \*Dynamic Top Toast Pill\*, \*Color Morphing\* antar lagu, dan rendering \*bitmap\* lirik multibahasa.

\- \[ ] \*\*v4.0\*\* — Penyambungan huruf Arab (`arabic-reshaper` + `python-bidi`), dukungan font multibahasa untuk Judul \& Artis, \*smooth marquee scrolling\*, serta \*\*Mode Tampilan Kedua (Full Karaoke Lyrics + Latar Video Musik Resmi YouTube)\*\* yang dapat diganti langsung lewat tombol pintas keyboard (`R`).



\---



\## 👨‍💻 Pengembang



Dikembangkan oleh \*\*Hadi Febriansyah\*\*  

🎓 Mahasiswa S1 Teknik Informatika — \*\*Universitas Negeri Malang (UM)\*\*, Angkatan 2026

