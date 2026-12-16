#include <lvgl.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <math.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#ifdef CONFIG_IDF_TARGET_ESP32S3
  #include <esp32s3/rom/tjpgd.h>
  #define HAS_ROM_TJPGD 1
#else
  #define HAS_ROM_TJPGD 0
#endif

// Definisi pin TFT ST7789 (240x320)
#define TFT_SCLK  12   // SCL
#define TFT_MOSI  11   // SDA
#define TFT_RST   18   // RST
#define TFT_DC    14   // DC
#define TFT_CS    10   // CS

Adafruit_ST7789 tft = Adafruit_ST7789(&SPI, TFT_CS, TFT_DC, TFT_RST);

static const uint16_t screenWidth  = 240;
static const uint16_t screenHeight = 320;

static lv_disp_draw_buf_t draw_buf;
static lv_color_t *buf1 = NULL;
static lv_color_t *buf2 = NULL;

// Kontainer 2 Mode Tampilan + Toast Global
lv_obj_t *view1_container;
lv_obj_t *view2_container;
uint8_t currentViewMode = 0; // 0 = Main Player, 1 = Official MV + Full Lyrics

// === OBJEK VIEW 1 (MAIN PLAYER) ===
lv_obj_t *img_bg_cover;
lv_obj_t *img_spotify_logo;
lv_obj_t *cover_card;
lv_obj_t *img_main_cover;

lv_obj_t *title_clip;
lv_obj_t *lbl_title;
lv_obj_t *img_title_bmp;

lv_obj_t *artist_clip;
lv_obj_t *lbl_artist;
lv_obj_t *img_artist_bmp;

lv_obj_t *lyric_stage;
lv_obj_t *lbl_lyric_dim;
lv_obj_t *img_note_dim;
lv_obj_t *img_bmp_dim;

lv_obj_t *lyric_wipe_clip1;
lv_obj_t *lbl_lyric_bold1_a;
lv_obj_t *lbl_lyric_bold1_b;
lv_obj_t *img_note_bright;
lv_obj_t *img_bmp_bright;

lv_obj_t *lyric_wipe_clip2;
lv_obj_t *lbl_lyric_bold2_a;
lv_obj_t *lbl_lyric_bold2_b;

lv_obj_t *bar_progress;
lv_obj_t *lbl_time_cur;
lv_obj_t *lbl_time_tot;
lv_obj_t *lbl_play_icon;

// === OBJEK VIEW 2 (FULL-SCREEN 240x320 HD MV + SPOTIFY HEADER + CONVEX 3-LINE LYRICS) ===
lv_obj_t *img_mv_bg;
lv_obj_t *v2_top_spotify_pill;
lv_obj_t *img_v2_spotify_logo;
lv_obj_t *lbl_v2_spotify_txt;

lv_obj_t *v2_lyric_card;
lv_obj_t *lbl_v2_prev_shadow;
lv_obj_t *lbl_v2_prev;
lv_obj_t *img_v2_prev_bmp;

lv_obj_t *v2_lyric_stage;
lv_obj_t *lbl_v2_dim_shadow;
lv_obj_t *lbl_v2_dim;
lv_obj_t *img_v2_note_dim;
lv_obj_t *img_v2_bmp_dim;

lv_obj_t *v2_wipe_clip1;
lv_obj_t *lbl_v2_bold1_a;
lv_obj_t *lbl_v2_bold1_b;
lv_obj_t *img_v2_note_bright;
lv_obj_t *img_v2_bmp_bright;

lv_obj_t *v2_wipe_clip2;
lv_obj_t *lbl_v2_bold2_a;
lv_obj_t *lbl_v2_bold2_b;

lv_obj_t *v2_wipe_clip3;
lv_obj_t *lbl_v2_bold3_a;
lv_obj_t *lbl_v2_bold3_b;

lv_obj_t *lbl_v2_next_shadow;
lv_obj_t *lbl_v2_next;
lv_obj_t *img_v2_next_bmp;

// Bottom Spotify Now-Playing Dock di View 2
lv_obj_t *v2_bottom_dock;
lv_obj_t *img_v2_mini_cover;
lv_obj_t *v2_title_clip;
lv_obj_t *lbl_v2_title;
lv_obj_t *img_v2_title_bmp;
lv_obj_t *v2_artist_clip;
lv_obj_t *lbl_v2_artist;
lv_obj_t *img_v2_artist_bmp;
lv_obj_t *bar_v2_progress;
lv_obj_t *lbl_v2_time_cur;
lv_obj_t *lbl_v2_time_tot;

// === OBJEK POP-UP PILL NOTIFIKASI ATAS & INSTAGRAM WATERMARK ===
lv_obj_t *toast_pill;
lv_obj_t *toast_dot;
lv_obj_t *img_toast_ig;
lv_obj_t *lbl_toast;
bool toastVisible = false;
unsigned long toastHideAtMs = 0;
static const uint32_t IG_WATERMARK_INTERVAL_MS = 300000UL; // Setiap 5 menit (300.000 ms)
unsigned long nextIgToastAtMs = 300000UL;

// Deskriptor Gambar LVGL
lv_img_dsc_t main_art_dsc;
lv_img_dsc_t mini_art_dsc;
lv_img_dsc_t bg_art_dsc;
lv_img_dsc_t spotify_logo_dsc;
lv_img_dsc_t v2_spotify_logo_dsc;
lv_img_dsc_t ig_logo_dsc;
lv_img_dsc_t note_dim_dsc;
lv_img_dsc_t note_bright_dsc;
lv_img_dsc_t bmp_dim_dsc;
lv_img_dsc_t bmp_bright_dsc;
lv_img_dsc_t title_bmp_dsc;
lv_img_dsc_t artist_bmp_dsc;

lv_img_dsc_t mv_bg_dsc;
lv_img_dsc_t v2_prev_dsc;
lv_img_dsc_t v2_next_dsc;

// Dimensi Buffer
static const int MAIN_W           = 120;
static const int MAIN_H           = 120;
static const int MINI_W           = 40;
static const int MINI_H           = 40;
static const int BG_W             = 240;
static const int BG_H             = 176;
static const int MAP_W            = 60;
static const int MAP_H            = 44;
static const int IG_W             = 14;
static const int IG_H             = 14;
static const int NOTE_W           = 28;
static const int NOTE_H           = 22;
static const int BMP_W            = 220;
static const int BMP_H            = 34;

static const int TITLE_VIEW_W     = 182;
static const int TITLE_MAX_W      = 480;
static const int TITLE_H          = 22;

static const int ARTIST_VIEW_W    = 182;
static const int ARTIST_MAX_W     = 420;
static const int ARTIST_H         = 16;

static const int V2_TITLE_VIEW_W  = 158;
static const int V2_ARTIST_VIEW_W = 158;

// Dimensi Lirik Cembung View 2
static const int V2_PREV_W        = 166;
static const int V2_NEXT_W        = 174;
static const int V2_ACTIVE_MAX_W  = 224;

// Frame MV Standar 60x80 & HD hingga 240x320
static const int MV_W             = 60;
static const int MV_H             = 80;
static const int MV_BANDS         = 4;
static const int MV_BAND_H        = MV_H / MV_BANDS;

static const int MAX_HD_MV_W      = 240;
static const int MAX_HD_MV_H      = 320;
static const int LEGACY_HD_W      = 120;
static const int LEGACY_HD_H      = 160;
static const int HD_MV_BANDS      = 6;
static const int HD_MV_BAND_H     = 26;

static const int V2_SIDE_W        = 210;
static const int V2_SIDE_H        = 24;

// Pointer Buffer Memori
uint16_t *mainPx           = NULL;
uint16_t *miniCoverPx      = NULL;
uint8_t  *bgCurRGB         = NULL;
uint8_t  *bgTgtRGB         = NULL;
uint16_t *bgFramePx        = NULL;
uint16_t *logoPx           = NULL;
uint16_t *v2LogoPx         = NULL;
uint8_t  *igLogoPx         = NULL;
uint8_t  *noteDimPx        = NULL;
uint8_t  *noteBrightPx     = NULL;
uint8_t  *lyricBmpDimPx    = NULL;
uint8_t  *lyricBmpBrightPx = NULL;
uint8_t  *titleBmpPx       = NULL;
uint8_t  *artistBmpPx      = NULL;

// === DOUBLE-BUFFERED FULL-SCREEN MV ENGINE (ZERO-TEAR & ZERO-CLIP) ===
uint16_t *mvRxSdPx         = NULL;
uint16_t *mvShowSdPx       = NULL;

uint16_t *mvFrontBuf       = NULL;
uint16_t *mvBackBuf        = NULL;
uint16_t *mvDecodeScratch  = NULL;

int mvCanvasW              = MAX_HD_MV_W;
int mvCanvasH              = MAX_HD_MV_H;
uint16_t curDecodeStrideW  = MAX_HD_MV_W;
uint16_t *curDecodeTarget  = NULL;

volatile bool newHdFrameAvailable = false;
volatile bool newSdFrameAvailable = false;

void     *tjpgdWork        = NULL;
bool     mvUsingHd         = false;

portMUX_TYPE mvMux         = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE serialTxMux   = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE uiQueueMux    = portMUX_INITIALIZER_UNLOCKED;

// === RING QUEUE PAKET UI (CORE 0 -> CORE 1 THREAD-SAFE) ===
static const size_t UI_RING_SIZE = 32768; // 32 KB ring buffer hemat SRAM internal
uint8_t *uiRingBuf         = NULL;
volatile size_t uiRingHead = 0;
volatile size_t uiRingTail = 0;
uint8_t *core1PktScratch   = NULL;

uint8_t  *v2PrevBmpPx      = NULL;
uint8_t  *v2NextBmpPx      = NULL;

float wavePhase1 = 0.0f;
float wavePhase2 = 0.0f;
unsigned long lastWaveUpdateMs = 0;
bool bgColorMorphing = false;

// === STATE SMOOTH MARQUEE 60 FPS DENGAN PAUSE DI AWAL & AKHIR ===
enum MarqueePhase {
  MQ_PAUSE_START = 0,
  MQ_SCROLL_FWD  = 1,
  MQ_PAUSE_END   = 2,
  MQ_SCROLL_BACK = 3
};

struct MarqueeState {
  int contentW;
  int viewW;
  bool isRtl;
  float scrollPos;
  unsigned long phaseUntilMs;
  MarqueePhase phase;
};

MarqueeState titleMarquee    = {0, TITLE_VIEW_W, false, 0.0f, 0, MQ_PAUSE_START};
MarqueeState artistMarquee   = {0, ARTIST_VIEW_W, false, 0.0f, 0, MQ_PAUSE_START};
MarqueeState v2TitleMarquee  = {0, V2_TITLE_VIEW_W, false, 0.0f, 0, MQ_PAUSE_START};
MarqueeState v2ArtistMarquee = {0, V2_ARTIST_VIEW_W, false, 0.0f, 0, MQ_PAUSE_START};
bool titleIsBitmap = false;
bool artistIsBitmap = false;

// Mode Tampilan Lirik Aktif
enum LyricMode {
  MODE_TEXT_1LINE,
  MODE_TEXT_2LINE,
  MODE_NOTE_PROG,
  MODE_NOTE_STATIC,
  MODE_BITMAP
};
LyricMode activeLyricMode = MODE_NOTE_STATIC;
uint8_t v2LineCount = 1;
int v2LineW[3] = {224, 224, 224};
int v2LineStartX[3] = {8, 8, 8};
float v2LineEndProg[3] = {1.0f, 1.0f, 1.0f};
int v2StageTargetY = 66;
bool isRtlBitmap = false;
bool hadSungLyricsInTrack = false;

// Variabel Sinkronisasi Real-Time (Zero-Jump Vocal Sync)
bool isPlaying = false;
float smoothSongPosMs = 0.0f;
uint32_t songPosMs = 0;
uint32_t totalSongMs = 180000;
uint32_t lyricStartMs = 0;
uint32_t lyricEndMs = 0;
float effectiveLyricStartMs = 0.0f;
float effectiveLyricEndMs = 0.0f;
String currentLyricRaw = "";
int currentTextWidth = 0;
int v2TextWidth = 0;
bool hasSyncedLyric = false;

unsigned long lastLoopMs = 0;
int lastDisplayedSec = -1;

// Buffer Penerima Serial + Fletcher-16 Checksum (Eksklusif Core 0)
static const uint32_t MAX_PAYLOAD = 32768;
uint8_t *rxPayload = NULL;
uint8_t serialChunk[512];
uint8_t rxState = 0;
uint8_t rxType = 0;
uint16_t rxLen = 0;
uint16_t rxIdx = 0;
uint16_t rxChk = 0;
unsigned long lastRxByteMs = 0;

void* allocMem(size_t bytes) {
  if (psramFound()) {
    void *p = ps_malloc(bytes);
    if (p) return p;
  }
  return malloc(bytes);
}

void* allocInternalMem(size_t bytes) {
  void *p = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (p) return p;
  return malloc(bytes);
}

inline void setAlphaBitmapPixel(uint8_t *buf, int idx, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  uint16_t col = lv_color_make(r, g, b).full;
  int off = idx * 3;
  buf[off]     = (uint8_t)(col & 0xFF);
  buf[off + 1] = (uint8_t)((col >> 8) & 0xFF);
  buf[off + 2] = a;
}

void announceReady() {
  portENTER_CRITICAL(&serialTxMux);
#if HAS_ROM_TJPGD
  Serial.println("READY_V9_JPEGMV");
#else
  Serial.println("READY_V8_HDMV");
#endif
  portEXIT_CRITICAL(&serialTxMux);
}

void sendMvAckNow() {
  portENTER_CRITICAL(&serialTxMux);
  Serial.println("MV_ACK");
  portEXIT_CRITICAL(&serialTxMux);
}

// === RING BUFFER HELPER (CORE 0 PRODUCER -> CORE 1 CONSUMER) ===
size_t uiRingUsedBytes() {
  size_t h = uiRingHead;
  size_t t = uiRingTail;
  return (h >= t) ? (h - t) : (UI_RING_SIZE - t + h);
}

bool pushUiPacketToQueue(uint8_t type, const uint8_t *data, uint16_t len) {
  if (!uiRingBuf) return false;
  size_t totalNeeded = 3 + (size_t)len;
  portENTER_CRITICAL(&uiQueueMux);
  size_t freeSpace = (UI_RING_SIZE - 1) - uiRingUsedBytes();
  if (freeSpace < totalNeeded) {
    portEXIT_CRITICAL(&uiQueueMux);
    return false;
  }
  uint8_t hdr[3] = { type, (uint8_t)(len & 0xFF), (uint8_t)((len >> 8) & 0xFF) };
  size_t h = uiRingHead;
  for (int i = 0; i < 3; i++) {
    uiRingBuf[h] = hdr[i];
    h = (h + 1) % UI_RING_SIZE;
  }
  size_t firstChunk = UI_RING_SIZE - h;
  if (firstChunk >= len) {
    memcpy(uiRingBuf + h, data, len);
    h = (h + len) % UI_RING_SIZE;
  } else {
    memcpy(uiRingBuf + h, data, firstChunk);
    memcpy(uiRingBuf, data + firstChunk, len - firstChunk);
    h = len - firstChunk;
  }
  uiRingHead = h;
  portEXIT_CRITICAL(&uiQueueMux);
  return true;
}

bool popUiPacketFromQueue(uint8_t &type, uint8_t *outBuf, uint16_t &len) {
  if (!uiRingBuf || !outBuf) return false;
  portENTER_CRITICAL(&uiQueueMux);
  size_t used = uiRingUsedBytes();
  if (used < 3) {
    portEXIT_CRITICAL(&uiQueueMux);
    return false;
  }
  size_t t = uiRingTail;
  type = uiRingBuf[t];
  t = (t + 1) % UI_RING_SIZE;
  uint16_t l0 = uiRingBuf[t];
  t = (t + 1) % UI_RING_SIZE;
  uint16_t l1 = uiRingBuf[t];
  t = (t + 1) % UI_RING_SIZE;
  len = l0 | (l1 << 8);

  if (len > MAX_PAYLOAD || used < (3 + (size_t)len)) {
    uiRingTail = uiRingHead;
    portEXIT_CRITICAL(&uiQueueMux);
    return false;
  }

  size_t firstChunk = UI_RING_SIZE - t;
  if (firstChunk >= len) {
    memcpy(outBuf, uiRingBuf + t, len);
    t = (t + len) % UI_RING_SIZE;
  } else {
    memcpy(outBuf, uiRingBuf + t, firstChunk);
    memcpy(outBuf + firstChunk, uiRingBuf, len - firstChunk);
    t = len - firstChunk;
  }
  uiRingTail = t;
  portEXIT_CRITICAL(&uiQueueMux);
  outBuf[len] = 0;
  return true;
}

// === UPSCALE CEPAT FRAME KE UKURAN KANVAS PENUH (240x320 ATAU 120x160) ===
void scaleRgb565ToCanvas(const uint16_t *src, int srcW, int srcH, uint16_t *dst, int dstW, int dstH) {
  if (!src || !dst || srcW <= 0 || srcH <= 0) return;
  if (srcW == dstW && srcH == dstH) {
    memcpy(dst, src, (size_t)dstW * dstH * sizeof(uint16_t));
    return;
  }
  // Jalur cepat 2x integer pixel doubling (misal 120x160 -> 240x320)
  if (srcW * 2 == dstW && srcH * 2 == dstH) {
    for (int sy = 0; sy < srcH; sy++) {
      const uint16_t *sRow = src + sy * srcW;
      uint16_t *dRow0 = dst + (sy * 2) * dstW;
      uint16_t *dRow1 = dRow0 + dstW;
      for (int sx = 0; sx < srcW; sx++) {
        uint16_t px = sRow[sx];
        dRow0[sx * 2]     = px;
        dRow0[sx * 2 + 1] = px;
      }
      memcpy(dRow1, dRow0, (size_t)dstW * sizeof(uint16_t));
    }
    return;
  }
  // General nearest-neighbor fixed-point scaling untuk resolusi bebas
  uint32_t stepX = ((uint32_t)srcW << 16) / (uint32_t)dstW;
  uint32_t stepY = ((uint32_t)srcH << 16) / (uint32_t)dstH;
  uint32_t accY = 0;
  for (int dy = 0; dy < dstH; dy++) {
    int sy = (int)(accY >> 16);
    if (sy >= srcH) sy = srcH - 1;
    const uint16_t *sRow = src + sy * srcW;
    uint16_t *dRow = dst + dy * dstW;
    uint32_t accX = 0;
    for (int dx = 0; dx < dstW; dx++) {
      int sx = (int)(accX >> 16);
      if (sx >= srcW) sx = srcW - 1;
      dRow[dx] = sRow[sx];
      accX += stepX;
    }
    accY += stepY;
  }
}

#if HAS_ROM_TJPGD
struct JpegMemReader {
  const uint8_t *data;
  size_t len;
  size_t pos;
};

UINT tjpgd_in_func(JDEC *jd, BYTE *buff, UINT nbyte) {
  JpegMemReader *rdr = (JpegMemReader *)jd->device;
  size_t rem = rdr->len - rdr->pos;
  if (nbyte > rem) nbyte = (UINT)rem;
  if (buff && nbyte > 0) {
    memcpy(buff, rdr->data + rdr->pos, nbyte);
  }
  rdr->pos += nbyte;
  return nbyte;
}

UINT tjpgd_out_func(JDEC *jd, void *bitmap, JRECT *rect) {
  if (!curDecodeTarget) return 0;
  const uint8_t *src = (const uint8_t *)bitmap;
  const uint16_t stride = curDecodeStrideW;

  for (int y = rect->top; y <= rect->bottom; y++) {
    if (y >= mvCanvasH) {
      src += (rect->right - rect->left + 1) * 3;
      continue;
    }
    uint16_t *dstRow = curDecodeTarget + (y * stride);
    for (int x = rect->left; x <= rect->right; x++) {
      uint8_t r = *src++;
      uint8_t g = *src++;
      uint8_t b = *src++;
      if (x < mvCanvasW) {
        dstRow[x] = lv_color_make(r, g, b).full;
      }
    }
  }
  return 1;
}

bool decodeJpegToBackBuffer(const uint8_t *jpgData, size_t jpgLen) {
  if (!tjpgdWork || !mvBackBuf) return false;
  JDEC jdec;
  JpegMemReader rdr = { jpgData, jpgLen, 0 };
  JRESULT res = jd_prepare(&jdec, tjpgd_in_func, tjpgdWork, 8192, &rdr);
  if (res != JDR_OK || jdec.width == 0 || jdec.height == 0) return false;

  uint8_t scale = 0;
  uint16_t outW = jdec.width;
  uint16_t outH = jdec.height;
  while ((outW > mvCanvasW || outH > mvCanvasH) && scale < 3) {
    scale++;
    outW >>= 1;
    outH >>= 1;
  }
  if (outW == 0 || outH == 0 || outW > mvCanvasW || outH > mvCanvasH) return false;

  if (outW == mvCanvasW && outH == mvCanvasH) {
    curDecodeTarget  = mvBackBuf;
    curDecodeStrideW = (uint16_t)mvCanvasW;
    res = jd_decomp(&jdec, tjpgd_out_func, scale);
    return (res == JDR_OK);
  } else if (mvDecodeScratch) {
    curDecodeTarget  = mvDecodeScratch;
    curDecodeStrideW = outW;
    res = jd_decomp(&jdec, tjpgd_out_func, scale);
    if (res != JDR_OK) return false;
    scaleRgb565ToCanvas(mvDecodeScratch, outW, outH, mvBackBuf, mvCanvasW, mvCanvasH);
    return true;
  }
  return false;
}
#endif

uint16_t calcFletcher16(uint8_t pktType, uint16_t pktLen, const uint8_t *payload) {
  uint32_t sum1 = 0;
  uint32_t sum2 = 0;
  uint8_t hdr[3] = {
    pktType,
    (uint8_t)(pktLen & 0xFF),
    (uint8_t)((pktLen >> 8) & 0xFF)
  };
  for (int i = 0; i < 3; i++) {
    sum1 = (sum1 + hdr[i]) % 255;
    sum2 = (sum2 + sum1) % 255;
  }
  for (uint16_t i = 0; i < pktLen; i++) {
    sum1 = (sum1 + payload[i]) % 255;
    sum2 = (sum2 + sum1) % 255;
  }
  return (uint16_t)((sum2 << 8) | sum1);
}

void my_disp_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p) {
  uint32_t w = (area->x2 - area->x1 + 1);
  uint32_t h = (area->y2 - area->y1 + 1);

  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.writePixels((uint16_t *)&color_p->full, w * h, true, true);
  tft.endWrite();

  lv_disp_flush_ready(disp);
}

void setClipWipeWidth(lv_obj_t *clipObj, int w) {
  if (!clipObj) return;
  if (w <= 0) {
    lv_obj_add_flag(clipObj, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(clipObj, 0);
  } else {
    lv_obj_clear_flag(clipObj, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(clipObj, w);
  }
}

// === 3x3 SUPERSAMPLED + 4x4 ANTI-ALIASED ROUNDED CORNERS MINI COVER ===
void updateMiniCoverFromMain() {
  if (!mainPx || !miniCoverPx) return;

  const float radius = 6.0f;
  const float minC = radius - 0.5f;
  const float maxC = (float)MINI_W - radius - 0.5f;
  const float r2 = radius * radius;
  const float bgR = 18.0f, bgG = 18.0f, bgB = 22.0f;

  for (int dy = 0; dy < MINI_H; dy++) {
    int sy0 = dy * 3;
    for (int dx = 0; dx < MINI_W; dx++) {
      int sx0 = dx * 3;
      uint32_t accR = 0, accG = 0, accB = 0;

      for (int ky = 0; ky < 3; ky++) {
        const uint16_t *rowPtr = mainPx + ((sy0 + ky) * MAIN_W) + sx0;
        for (int kx = 0; kx < 3; kx++) {
          lv_color_t c;
          c.full = rowPtr[kx];
          accR += LV_COLOR_GET_R(c);
          accG += LV_COLOR_GET_G(c);
          accB += LV_COLOR_GET_B(c);
        }
      }

      float imgR = (accR * 255.0f) / (9.0f * 31.0f);
      float imgG = (accG * 255.0f) / (9.0f * 63.0f);
      float imgB = (accB * 255.0f) / (9.0f * 31.0f);

      float alpha = 1.0f;
      if ((dx < 7 || dx >= MINI_W - 7) && (dy < 7 || dy >= MINI_H - 7)) {
        int inside = 0;
        for (int sy = 0; sy < 4; sy++) {
          float py = (float)dy + (sy + 0.5f) * 0.25f - 0.5f;
          float cy = (py < minC) ? minC : ((py > maxC) ? maxC : py);
          float ddy = py - cy;
          for (int sx = 0; sx < 4; sx++) {
            float px = (float)dx + (sx + 0.5f) * 0.25f - 0.5f;
            float cx = (px < minC) ? minC : ((px > maxC) ? maxC : px);
            float ddx = px - cx;
            if ((ddx * ddx + ddy * ddy) <= r2) inside++;
          }
        }
        alpha = inside / 16.0f;
      }

      uint8_t outR = (uint8_t)(imgR * alpha + bgR * (1.0f - alpha) + 0.5f);
      uint8_t outG = (uint8_t)(imgG * alpha + bgG * (1.0f - alpha) + 0.5f);
      uint8_t outB = (uint8_t)(imgB * alpha + bgB * (1.0f - alpha) + 0.5f);

      miniCoverPx[dy * MINI_W + dx] = lv_color_make(outR, outG, outB).full;
    }
  }

  mini_art_dsc.header.always_zero = 0;
  mini_art_dsc.header.w = MINI_W;
  mini_art_dsc.header.h = MINI_H;
  mini_art_dsc.data_size = MINI_W * MINI_H * 2;
  mini_art_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
  mini_art_dsc.data = (const uint8_t *)miniCoverPx;

  if (img_v2_mini_cover) {
    lv_img_cache_invalidate_src(&mini_art_dsc);
    lv_img_set_src(img_v2_mini_cover, &mini_art_dsc);
    lv_obj_invalidate(img_v2_mini_cover);
  }
}

void stepBgColorMorph() {
  if (!bgColorMorphing || !bgCurRGB || !bgTgtRGB) return;
  bool stillDiff = false;
  const int totalBytes = MAP_W * MAP_H * 3;

  for (int i = 0; i < totalBytes; i++) {
    int diff = (int)bgTgtRGB[i] - (int)bgCurRGB[i];
    if (diff != 0) {
      stillDiff = true;
      int step = diff / 6;
      if (step == 0) step = (diff > 0) ? 1 : -1;
      bgCurRGB[i] = (uint8_t)((int)bgCurRGB[i] + step);
    }
  }
  bgColorMorphing = stillDiff;
}

void renderAmbientWaveFrame() {
  if (!bgCurRGB || !bgFramePx) return;

  for (int x = 0; x < BG_W; x++) {
    float waveH = 152.0f + 14.0f * sinf(x * 0.026f + wavePhase1)
                         + 7.0f  * cosf(x * 0.052f + wavePhase2);
    int invWaveH_fp = (int)((1.0f / waveH) * 65536.0f);
    int shimmer_fp = (int)((0.47f + 0.06f * sinf(x * 0.032f - wavePhase1 * 1.25f)) * 256.0f);

    int sx0 = x >> 2;
    int sx1 = (sx0 < MAP_W - 1) ? sx0 + 1 : MAP_W - 1;
    int wx = x & 3;
    int invWx = 4 - wx;

    for (int y = 0; y < BG_H; y++) {
      int idx = y * BG_W + x;
      int t_fp = (y * invWaveH_fp) >> 8;

      if (t_fp >= 256) {
        bgFramePx[idx] = lv_color_make(18, 18, 18).full;
      } else {
        int sy0 = y >> 2;
        int sy1 = (sy0 < MAP_H - 1) ? sy0 + 1 : MAP_H - 1;
        int wy = y & 3;
        int invWy = 4 - wy;

        int w00 = invWx * invWy;
        int w10 = wx * invWy;
        int w01 = invWx * wy;
        int w11 = wx * wy;

        int i00 = (sy0 * MAP_W + sx0) * 3;
        int i10 = (sy0 * MAP_W + sx1) * 3;
        int i01 = (sy1 * MAP_W + sx0) * 3;
        int i11 = (sy1 * MAP_W + sx1) * 3;

        int srcR = (bgCurRGB[i00] * w00 + bgCurRGB[i10] * w10 + bgCurRGB[i01] * w01 + bgCurRGB[i11] * w11) >> 4;
        int srcG = (bgCurRGB[i00 + 1] * w00 + bgCurRGB[i10 + 1] * w10 + bgCurRGB[i01 + 1] * w01 + bgCurRGB[i11 + 1] * w11) >> 4;
        int srcB = (bgCurRGB[i00 + 2] * w00 + bgCurRGB[i10 + 2] * w10 + bgCurRGB[i01 + 2] * w01 + bgCurRGB[i11 + 2] * w11) >> 4;

        int invT = 256 - t_fp;
        int smooth_fp = (invT * invT * (768 - 2 * invT)) >> 16;
        int alpha_fp = (shimmer_fp * smooth_fp) >> 8;
        int invAlpha_fp = 256 - alpha_fp;

        uint8_t r = (uint8_t)((srcR * alpha_fp + 18 * invAlpha_fp) >> 8);
        uint8_t g = (uint8_t)((srcG * alpha_fp + 18 * invAlpha_fp) >> 8);
        uint8_t b = (uint8_t)((srcB * alpha_fp + 18 * invAlpha_fp) >> 8);

        bgFramePx[idx] = lv_color_make(r, g, b).full;
      }
    }
  }
}

void renderSpotifyCircleToBuffer(uint16_t *dstBuf, uint8_t fixedBgR, uint8_t fixedBgG, uint8_t fixedBgB, bool useAmbientMap) {
  const int sz = 18;
  const int posX = 14, posY = 6;
  if (!dstBuf) return;

  const float cx = (sz - 1) * 0.5f;
  const float cy = (sz - 1) * 0.5f;
  const float radius = 8.2f;
  const float tilt = 0.14f;
  const float cosT = cosf(tilt);
  const float sinT = sinf(tilt);

  for (int y = 0; y < sz; y++) {
    for (int x = 0; x < sz; x++) {
      uint8_t bgR = fixedBgR;
      uint8_t bgG = fixedBgG;
      uint8_t bgB = fixedBgB;
      if (useAmbientMap && bgTgtRGB) {
        int mapIdx = (((posY + y) >> 2) * MAP_W + ((posX + x) >> 2)) * 3;
        bgR = (uint8_t)(bgTgtRGB[mapIdx] * 0.46f + 18 * 0.54f);
        bgG = (uint8_t)(bgTgtRGB[mapIdx + 1] * 0.46f + 18 * 0.54f);
        bgB = (uint8_t)(bgTgtRGB[mapIdx + 2] * 0.46f + 18 * 0.54f);
      }

      float accR = 0, accG = 0, accB = 0;
      for (int sy = 0; sy < 4; sy++) {
        for (int sx = 0; sx < 4; sx++) {
          float px = (x + (sx + 0.5f) * 0.25f - cx) / radius;
          float py = (y + (sy + 0.5f) * 0.25f - cy) / radius;
          float dist2 = px * px + py * py;

          if (dist2 <= 1.0f) {
            float rx = px * cosT + py * sinT;
            float ry = -px * sinT + py * cosT;

            float dy = ry - 0.92f;
            float arcR = sqrtf(rx * rx + dy * dy);
            float ang = atan2f(rx, -dy);

            bool isWave = false;
            if (fabsf(arcR - 1.24f) < 0.082f && fabsf(ang) < 0.46f) isWave = true;
            if (fabsf(arcR - 0.95f) < 0.075f && fabsf(ang) < 0.43f) isWave = true;
            if (fabsf(arcR - 0.67f) < 0.068f && fabsf(ang) < 0.39f) isWave = true;

            if (isWave) {
              accR += 18.0f; accG += 24.0f; accB += 20.0f;
            } else {
              accR += 29.0f; accG += 185.0f; accB += 84.0f;
            }
          } else {
            accR += bgR; accG += bgG; accB += bgB;
          }
        }
      }
      dstBuf[y * sz + x] = lv_color_make((uint8_t)(accR / 16.0f), (uint8_t)(accG / 16.0f), (uint8_t)(accB / 16.0f)).full;
    }
  }
}

void updateSpotifyLogo() {
  const int sz = 18;
  renderSpotifyCircleToBuffer(logoPx, 18, 18, 18, true);
  if (logoPx) {
    spotify_logo_dsc.header.always_zero = 0;
    spotify_logo_dsc.header.w = sz;
    spotify_logo_dsc.header.h = sz;
    spotify_logo_dsc.data_size = sz * sz * 2;
    spotify_logo_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    spotify_logo_dsc.data = (const uint8_t *)logoPx;
  }

  renderSpotifyCircleToBuffer(v2LogoPx, 14, 14, 18, false);
  if (v2LogoPx) {
    v2_spotify_logo_dsc.header.always_zero = 0;
    v2_spotify_logo_dsc.header.w = sz;
    v2_spotify_logo_dsc.header.h = sz;
    v2_spotify_logo_dsc.data_size = sz * sz * 2;
    v2_spotify_logo_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    v2_spotify_logo_dsc.data = (const uint8_t *)v2LogoPx;
  }
}

void generateInstagramIcon() {
  igLogoPx = (uint8_t *)allocInternalMem(IG_W * IG_H * 3);
  if (!igLogoPx) return;

  const float cx = (IG_W - 1) * 0.5f;
  const float cy = (IG_H - 1) * 0.5f;
  const float outerHalf = 6.35f;
  const float outerRad  = 3.4f;
  const float innerHalf = 4.45f;
  const float innerRad  = 2.1f;

  for (int y = 0; y < IG_H; y++) {
    for (int x = 0; x < IG_W; x++) {
      float accR = 0.0f, accG = 0.0f, accB = 0.0f, accA = 0.0f;

      for (int sy = 0; sy < 4; sy++) {
        float py = (float)y + (sy + 0.5f) * 0.25f - 0.5f;
        float dy = fabsf(py - cy);
        for (int sx = 0; sx < 4; sx++) {
          float px = (float)x + (sx + 0.5f) * 0.25f - 0.5f;
          float dx = fabsf(px - cx);

          float qx = dx - (outerHalf - outerRad);
          float qy = dy - (outerHalf - outerRad);
          float mx = (qx > 0.0f) ? qx : 0.0f;
          float my = (qy > 0.0f) ? qy : 0.0f;
          float distOuter = sqrtf(mx * mx + my * my) + ((qx > qy ? qx : qy) < 0.0f ? (qx > qy ? qx : qy) : 0.0f) - outerRad;

          if (distOuter <= 0.0f) {
            float u = px / (float)(IG_W - 1);
            float v = 1.0f - (py / (float)(IG_H - 1));
            float t = 0.5f * (u + v);
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;

            float r, g, b;
            if (t < 0.5f) {
              float k = t * 2.0f;
              r = 253.0f + (225.0f - 253.0f) * k;
              g = 175.0f + (48.0f  - 175.0f) * k;
              b = 58.0f  + (108.0f - 58.0f)  * k;
            } else {
              float k = (t - 0.5f) * 2.0f;
              r = 225.0f + (131.0f - 225.0f) * k;
              g = 48.0f  + (58.0f  - 48.0f)  * k;
              b = 108.0f + (180.0f - 108.0f) * k;
            }

            float iqx = dx - (innerHalf - innerRad);
            float iqy = dy - (innerHalf - innerRad);
            float imx = (iqx > 0.0f) ? iqx : 0.0f;
            float imy = (iqy > 0.0f) ? iqy : 0.0f;
            float distInner = sqrtf(imx * imx + imy * imy) + ((iqx > iqy ? iqx : iqy) < 0.0f ? (iqx > iqy ? iqx : iqy) : 0.0f) - innerRad;
            bool isWhite = (fabsf(distInner) <= 0.56f);

            float rLens = sqrtf((px - cx) * (px - cx) + (py - cy) * (py - cy));
            if (fabsf(rLens - 2.15f) <= 0.54f) isWhite = true;

            float dotDx = px - (cx + 2.75f);
            float dotDy = py - (cy - 2.75f);
            if ((dotDx * dotDx + dotDy * dotDy) <= (0.68f * 0.68f)) isWhite = true;

            if (isWhite) {
              r = 255.0f; g = 255.0f; b = 255.0f;
            }

            accR += r;
            accG += g;
            accB += b;
            accA += 255.0f;
          }
        }
      }

      uint8_t outA = (uint8_t)(accA / 16.0f + 0.5f);
      uint8_t outR = (outA > 0) ? (uint8_t)(accR / (accA / 255.0f) + 0.5f) : 0;
      uint8_t outG = (outA > 0) ? (uint8_t)(accG / (accA / 255.0f) + 0.5f) : 0;
      uint8_t outB = (outA > 0) ? (uint8_t)(accB / (accA / 255.0f) + 0.5f) : 0;

      setAlphaBitmapPixel(igLogoPx, y * IG_W + x, outR, outG, outB, outA);
    }
  }

  ig_logo_dsc.header.always_zero = 0;
  ig_logo_dsc.header.w = IG_W;
  ig_logo_dsc.header.h = IG_H;
  ig_logo_dsc.data_size = IG_W * IG_H * 3;
  ig_logo_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
  ig_logo_dsc.data = (const uint8_t *)igLogoPx;
}

void generateModernNoteIcons() {
  noteDimPx    = (uint8_t *)allocInternalMem(NOTE_W * NOTE_H * 3);
  noteBrightPx = (uint8_t *)allocInternalMem(NOTE_W * NOTE_H * 3);
  if (!noteDimPx || !noteBrightPx) return;

  const float tilt = -0.38f;
  const float cosA = cosf(tilt);
  const float sinA = sinf(tilt);

  for (int y = 0; y < NOTE_H; y++) {
    for (int x = 0; x < NOTE_W; x++) {
      int insideCount = 0;

      for (int sy = 0; sy < 4; sy++) {
        for (int sx = 0; sx < 4; sx++) {
          float px = x + (sx + 0.5f) * 0.25f;
          float py = y + (sy + 0.5f) * 0.25f;
          bool hit = false;

          float dx1 = px - 8.5f, dy1 = py - 16.5f;
          float rx1 = dx1 * cosA - dy1 * sinA;
          float ry1 = dx1 * sinA + dy1 * cosA;
          if ((rx1 * rx1) / (3.6f * 3.6f) + (ry1 * ry1) / (2.5f * 2.5f) <= 1.0f) hit = true;

          float dx2 = px - 20.5f, dy2 = py - 14.5f;
          float rx2 = dx2 * cosA - dy2 * sinA;
          float ry2 = dx2 * sinA + dy2 * cosA;
          if ((rx2 * rx2) / (3.6f * 3.6f) + (ry2 * ry2) / (2.5f * 2.5f) <= 1.0f) hit = true;

          if (px >= 10.3f && px <= 12.1f && py >= 5.2f && py <= 16.5f) hit = true;
          if (px >= 22.3f && px <= 24.1f && py >= 3.2f && py <= 14.5f) hit = true;

          if (px >= 10.3f && px <= 24.1f) {
            float topY = 5.2f - (px - 10.3f) * (2.0f / 13.8f);
            if (py >= topY && py <= topY + 2.8f) hit = true;
          }

          if (hit) insideCount++;
        }
      }

      float cov = insideCount / 16.0f;
      uint8_t dimAlpha    = (uint8_t)(cov * 145.0f + 0.5f);
      uint8_t brightAlpha = (uint8_t)(cov * 255.0f + 0.5f);

      setAlphaBitmapPixel(noteDimPx,    y * NOTE_W + x, 190, 190, 200, dimAlpha);
      setAlphaBitmapPixel(noteBrightPx, y * NOTE_W + x, 255, 255, 255, brightAlpha);
    }
  }

  note_dim_dsc.header.always_zero = 0;
  note_dim_dsc.header.w = NOTE_W;
  note_dim_dsc.header.h = NOTE_H;
  note_dim_dsc.data_size = NOTE_W * NOTE_H * 3;
  note_dim_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
  note_dim_dsc.data = (const uint8_t *)noteDimPx;

  note_bright_dsc.header.always_zero = 0;
  note_bright_dsc.header.w = NOTE_W;
  note_bright_dsc.header.h = NOTE_H;
  note_bright_dsc.data_size = NOTE_W * NOTE_H * 3;
  note_bright_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
  note_bright_dsc.data = (const uint8_t *)noteBrightPx;
}

void initAllBuffers() {
  mainPx           = (uint16_t *)allocMem(MAIN_W * MAIN_H * sizeof(uint16_t));
  miniCoverPx      = (uint16_t *)allocInternalMem(MINI_W * MINI_H * sizeof(uint16_t));
  bgCurRGB         = (uint8_t  *)allocMem(MAP_W * MAP_H * 3);
  bgTgtRGB         = (uint8_t  *)allocMem(MAP_W * MAP_H * 3);
  bgFramePx        = (uint16_t *)allocMem(BG_W * BG_H * sizeof(uint16_t));
  logoPx           = (uint16_t *)allocInternalMem(18 * 18 * sizeof(uint16_t));
  v2LogoPx         = (uint16_t *)allocInternalMem(18 * 18 * sizeof(uint16_t));
  lyricBmpDimPx    = (uint8_t  *)allocMem(BMP_W * BMP_H * 3);
  lyricBmpBrightPx = (uint8_t  *)allocMem(BMP_W * BMP_H * 3);
  titleBmpPx       = (uint8_t  *)allocMem(TITLE_MAX_W * TITLE_H * 3);
  artistBmpPx      = (uint8_t  *)allocMem(ARTIST_MAX_W * ARTIST_H * 3);

  mvRxSdPx         = (uint16_t *)allocMem(MV_W * MV_H * sizeof(uint16_t));
  mvShowSdPx       = (uint16_t *)allocMem(MV_W * MV_H * sizeof(uint16_t));
  tjpgdWork        = allocInternalMem(8192);

  // Alokasi Double-Buffer Full-Screen 240x320 jika PSRAM aktif, atau 120x160 jika tanpa PSRAM
  if (psramFound()) {
    mvCanvasW       = MAX_HD_MV_W;
    mvCanvasH       = MAX_HD_MV_H;
    mvFrontBuf      = (uint16_t *)ps_malloc(MAX_HD_MV_W * MAX_HD_MV_H * sizeof(uint16_t));
    mvBackBuf       = (uint16_t *)ps_malloc(MAX_HD_MV_W * MAX_HD_MV_H * sizeof(uint16_t));
    mvDecodeScratch = (uint16_t *)ps_malloc(MAX_HD_MV_W * MAX_HD_MV_H * sizeof(uint16_t));
  }
  if (!mvFrontBuf || !mvBackBuf) {
    if (mvFrontBuf) { free(mvFrontBuf); mvFrontBuf = NULL; }
    if (mvBackBuf)  { free(mvBackBuf);  mvBackBuf  = NULL; }
    if (mvDecodeScratch) { free(mvDecodeScratch); mvDecodeScratch = NULL; }
    mvCanvasW       = LEGACY_HD_W;
    mvCanvasH       = LEGACY_HD_H;
    mvFrontBuf      = (uint16_t *)malloc(LEGACY_HD_W * LEGACY_HD_H * sizeof(uint16_t));
    mvBackBuf       = (uint16_t *)malloc(LEGACY_HD_W * LEGACY_HD_H * sizeof(uint16_t));
    mvDecodeScratch = (uint16_t *)malloc(LEGACY_HD_W * LEGACY_HD_H * sizeof(uint16_t));
  }

  v2PrevBmpPx      = (uint8_t  *)allocMem(V2_SIDE_W * V2_SIDE_H * 3);
  v2NextBmpPx      = (uint8_t  *)allocMem(V2_SIDE_W * V2_SIDE_H * 3);

  if (mainPx) {
    for (int y = 0; y < MAIN_H; y++) {
      for (int x = 0; x < MAIN_W; x++) {
        uint8_t r = map(y, 0, MAIN_H, 24, 18);
        uint8_t g = map(x, 0, MAIN_W, 130, 80);
        uint8_t b = map(y, 0, MAIN_H, 62, 42);
        mainPx[y * MAIN_W + x] = lv_color_make(r, g, b).full;
      }
    }
    main_art_dsc.header.always_zero = 0;
    main_art_dsc.header.w = MAIN_W;
    main_art_dsc.header.h = MAIN_H;
    main_art_dsc.data_size = MAIN_W * MAIN_H * 2;
    main_art_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    main_art_dsc.data = (const uint8_t *)mainPx;

    if (miniCoverPx) {
      updateMiniCoverFromMain();
    }
  }

  if (bgCurRGB && bgTgtRGB && bgFramePx) {
    for (int i = 0; i < MAP_W * MAP_H; i++) {
      bgCurRGB[i * 3]     = bgTgtRGB[i * 3]     = 29;
      bgCurRGB[i * 3 + 1] = bgTgtRGB[i * 3 + 1] = 185;
      bgCurRGB[i * 3 + 2] = bgTgtRGB[i * 3 + 2] = 84;
    }
    renderAmbientWaveFrame();
    bg_art_dsc.header.always_zero = 0;
    bg_art_dsc.header.w = BG_W;
    bg_art_dsc.header.h = BG_H;
    bg_art_dsc.data_size = BG_W * BG_H * 2;
    bg_art_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    bg_art_dsc.data = (const uint8_t *)bgFramePx;
  }

  if (lyricBmpDimPx && lyricBmpBrightPx) {
    memset(lyricBmpDimPx, 0, BMP_W * BMP_H * 3);
    memset(lyricBmpBrightPx, 0, BMP_W * BMP_H * 3);
    bmp_dim_dsc.header.always_zero = 0;
    bmp_dim_dsc.header.w = BMP_W;
    bmp_dim_dsc.header.h = BMP_H;
    bmp_dim_dsc.data_size = BMP_W * BMP_H * 3;
    bmp_dim_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    bmp_dim_dsc.data = (const uint8_t *)lyricBmpDimPx;

    bmp_bright_dsc.header.always_zero = 0;
    bmp_bright_dsc.header.w = BMP_W;
    bmp_bright_dsc.header.h = BMP_H;
    bmp_bright_dsc.data_size = BMP_W * BMP_H * 3;
    bmp_bright_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    bmp_bright_dsc.data = (const uint8_t *)lyricBmpBrightPx;
  }

  if (titleBmpPx) {
    memset(titleBmpPx, 0, TITLE_MAX_W * TITLE_H * 3);
    title_bmp_dsc.header.always_zero = 0;
    title_bmp_dsc.header.w = TITLE_VIEW_W;
    title_bmp_dsc.header.h = TITLE_H;
    title_bmp_dsc.data_size = TITLE_VIEW_W * TITLE_H * 3;
    title_bmp_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    title_bmp_dsc.data = (const uint8_t *)titleBmpPx;
  }

  if (artistBmpPx) {
    memset(artistBmpPx, 0, ARTIST_MAX_W * ARTIST_H * 3);
    artist_bmp_dsc.header.always_zero = 0;
    artist_bmp_dsc.header.w = ARTIST_VIEW_W;
    artist_bmp_dsc.header.h = ARTIST_H;
    artist_bmp_dsc.data_size = ARTIST_VIEW_W * ARTIST_H * 3;
    artist_bmp_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    artist_bmp_dsc.data = (const uint8_t *)artistBmpPx;
  }

  if (mvRxSdPx && mvShowSdPx) {
    for (int i = 0; i < MV_W * MV_H; i++) {
      mvRxSdPx[i] = mvShowSdPx[i] = lv_color_make(12, 14, 20).full;
    }
  }
  if (mvFrontBuf && mvBackBuf) {
    uint16_t darkPx = lv_color_make(12, 14, 20).full;
    for (int i = 0; i < mvCanvasW * mvCanvasH; i++) {
      mvFrontBuf[i] = darkPx;
      mvBackBuf[i]  = darkPx;
    }
    mvUsingHd = true;
    mv_bg_dsc.header.always_zero = 0;
    mv_bg_dsc.header.w = mvCanvasW;
    mv_bg_dsc.header.h = mvCanvasH;
    mv_bg_dsc.data_size = mvCanvasW * mvCanvasH * 2;
    mv_bg_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    mv_bg_dsc.data = (const uint8_t *)mvFrontBuf;
  } else if (mvShowSdPx) {
    mv_bg_dsc.header.always_zero = 0;
    mv_bg_dsc.header.w = MV_W;
    mv_bg_dsc.header.h = MV_H;
    mv_bg_dsc.data_size = MV_W * MV_H * 2;
    mv_bg_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    mv_bg_dsc.data = (const uint8_t *)mvShowSdPx;
  }

  if (v2PrevBmpPx && v2NextBmpPx) {
    memset(v2PrevBmpPx, 0, V2_SIDE_W * V2_SIDE_H * 3);
    memset(v2NextBmpPx, 0, V2_SIDE_W * V2_SIDE_H * 3);
    v2_prev_dsc.header.always_zero = 0;
    v2_prev_dsc.header.w = V2_SIDE_W;
    v2_prev_dsc.header.h = V2_SIDE_H;
    v2_prev_dsc.data_size = V2_SIDE_W * V2_SIDE_H * 3;
    v2_prev_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    v2_prev_dsc.data = (const uint8_t *)v2PrevBmpPx;

    v2_next_dsc.header.always_zero = 0;
    v2_next_dsc.header.w = V2_SIDE_W;
    v2_next_dsc.header.h = V2_SIDE_H;
    v2_next_dsc.data_size = V2_SIDE_W * V2_SIDE_H * 3;
    v2_next_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    v2_next_dsc.data = (const uint8_t *)v2NextBmpPx;
  }

  generateInstagramIcon();
  generateModernNoteIcons();
  updateSpotifyLogo();
}

// === ANIMASI POP-UP PILL NOTIFIKASI ATAS & WATERMARK INSTAGRAM ===
void anim_toast_y_cb(void *var, int32_t v) { lv_obj_set_y((lv_obj_t *)var, v); }
void anim_toast_opa_cb(void *var, int32_t v) { lv_obj_set_style_opa((lv_obj_t *)var, v, 0); }

void startToastSlideIn(uint32_t durationMs) {
  lv_obj_update_layout(toast_pill);
  lv_obj_align(toast_pill, LV_ALIGN_TOP_MID, 0, 34);

  toastVisible = true;
  toastHideAtMs = millis() + durationMs;

  lv_anim_t a_y;
  lv_anim_init(&a_y);
  lv_anim_set_var(&a_y, toast_pill);
  lv_anim_set_values(&a_y, 22, 34);
  lv_anim_set_time(&a_y, 150);
  lv_anim_set_path_cb(&a_y, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a_y, anim_toast_y_cb);
  lv_anim_start(&a_y);

  lv_anim_t a_opa;
  lv_anim_init(&a_opa);
  lv_anim_set_var(&a_opa, toast_pill);
  lv_anim_set_values(&a_opa, LV_OPA_TRANSP, LV_OPA_COVER);
  lv_anim_set_time(&a_opa, 140);
  lv_anim_set_exec_cb(&a_opa, anim_toast_opa_cb);
  lv_anim_start(&a_opa);
}

void showTopToast(const char *msg, uint32_t dotHex) {
  if (!toast_pill || !lbl_toast) return;
  if (img_toast_ig) lv_obj_add_flag(img_toast_ig, LV_OBJ_FLAG_HIDDEN);
  if (toast_dot) {
    lv_obj_clear_flag(toast_dot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(toast_dot, lv_color_hex(dotHex), 0);
  }
  lv_label_set_text(lbl_toast, msg);
  startToastSlideIn(1400);
}

void showInstagramWatermarkToast() {
  if (!toast_pill || !lbl_toast) return;
  if (toast_dot) lv_obj_add_flag(toast_dot, LV_OBJ_FLAG_HIDDEN);
  if (img_toast_ig) lv_obj_clear_flag(img_toast_ig, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(lbl_toast, "@hadi.f.hrp");
  startToastSlideIn(2600);
}

void hideTopToast() {
  if (!toastVisible) return;
  toastVisible = false;

  lv_anim_t a_y;
  lv_anim_init(&a_y);
  lv_anim_set_var(&a_y, toast_pill);
  lv_anim_set_values(&a_y, 34, 20);
  lv_anim_set_time(&a_y, 150);
  lv_anim_set_path_cb(&a_y, lv_anim_path_ease_in);
  lv_anim_set_exec_cb(&a_y, anim_toast_y_cb);
  lv_anim_start(&a_y);

  lv_anim_t a_opa;
  lv_anim_init(&a_opa);
  lv_anim_set_var(&a_opa, toast_pill);
  lv_anim_set_values(&a_opa, LV_OPA_COVER, LV_OPA_TRANSP);
  lv_anim_set_time(&a_opa, 140);
  lv_anim_set_exec_cb(&a_opa, anim_toast_opa_cb);
  lv_anim_start(&a_opa);
}

// === PERGANTIAN MODE TAMPILAN INSTAN (VIEW 1 <-> VIEW 2) ===
void switchViewMode(uint8_t mode) {
  if (mode > 1) mode = 0;
  if (currentViewMode == mode) return;
  currentViewMode = mode;
  if (currentViewMode == 0) {
    lv_obj_clear_flag(view1_container, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(view2_container, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(view1_container, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(view2_container, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(img_mv_bg, 240, 320);
    lv_obj_refresh_ext_draw_size(img_mv_bg);
    lv_obj_invalidate(img_mv_bg);
  }
  lv_obj_invalidate(lv_scr_act());
  lv_refr_now(NULL);
}

// === ANIMASI TRANSISI PERPINDAHAN LAGU ===
void anim_obj_opa_cb(void *var, int32_t v) { lv_obj_set_style_opa((lv_obj_t *)var, v, 0); }

void triggerTrackChangeTransition() {
  lv_anim_t a_to;
  lv_anim_init(&a_to);
  lv_anim_set_var(&a_to, title_clip);
  lv_anim_set_values(&a_to, LV_OPA_20, LV_OPA_COVER);
  lv_anim_set_time(&a_to, 260);
  lv_anim_set_exec_cb(&a_to, anim_obj_opa_cb);
  lv_anim_start(&a_to);

  lv_anim_t a_ao;
  lv_anim_init(&a_ao);
  lv_anim_set_var(&a_ao, artist_clip);
  lv_anim_set_values(&a_ao, LV_OPA_20, LV_OPA_COVER);
  lv_anim_set_time(&a_ao, 300);
  lv_anim_set_exec_cb(&a_ao, anim_obj_opa_cb);
  lv_anim_start(&a_ao);
}

// === INISIALISASI & UPDATE SMOOTH MARQUEE 60 FPS (PAUSE DI AWAL & AKHIR) ===
void initMarqueeState(lv_obj_t *targetObj, MarqueeState &m, int contentW, int viewW, bool rtl, unsigned long now) {
  m.contentW = contentW;
  m.viewW = viewW;
  m.isRtl = rtl;
  m.scrollPos = 0.0f;
  m.phase = MQ_PAUSE_START;
  m.phaseUntilMs = now + 2200;

  if (!targetObj) return;
  if (contentW <= viewW) {
    lv_obj_set_x(targetObj, rtl ? (viewW - contentW) : 0);
  } else {
    lv_obj_set_x(targetObj, rtl ? -(contentW - viewW) : 0);
  }
}

void updateMarquee(lv_obj_t *targetObj, MarqueeState &m, uint32_t dt, unsigned long now, float fwdSpeedPxPerSec) {
  if (!targetObj || m.contentW <= m.viewW) return;

  int maxScroll = m.contentW - m.viewW;

  if (m.phase == MQ_PAUSE_START) {
    if (now >= m.phaseUntilMs) {
      m.phase = MQ_SCROLL_FWD;
    }
    return;
  }

  if (m.phase == MQ_PAUSE_END) {
    if (now >= m.phaseUntilMs) {
      m.phase = MQ_SCROLL_BACK;
    }
    return;
  }

  if (m.phase == MQ_SCROLL_FWD) {
    m.scrollPos += (fwdSpeedPxPerSec * dt) * 0.001f;
    if (m.scrollPos >= (float)maxScroll) {
      m.scrollPos = (float)maxScroll;
      m.phase = MQ_PAUSE_END;
      m.phaseUntilMs = now + 2200;
    }
  } else if (m.phase == MQ_SCROLL_BACK) {
    float backSpeed = fwdSpeedPxPerSec * 1.45f;
    m.scrollPos -= (backSpeed * dt) * 0.001f;
    if (m.scrollPos <= 0.0f) {
      m.scrollPos = 0.0f;
      m.phase = MQ_PAUSE_START;
      m.phaseUntilMs = now + 2200;
    }
  }

  int offset = (int)(m.scrollPos + 0.5f);
  if (!m.isRtl) {
    lv_obj_set_x(targetObj, -offset);
  } else {
    lv_obj_set_x(targetObj, -(maxScroll - offset));
  }
}

void setTitleBitmap(const uint8_t *alphaData, uint16_t w, bool rtl) {
  if (!titleBmpPx || w == 0 || w > TITLE_MAX_W) return;
  const int totalPx = w * TITLE_H;

  for (int i = 0; i < totalPx; i++) {
    setAlphaBitmapPixel(titleBmpPx, i, 255, 255, 255, alphaData[i]);
  }

  title_bmp_dsc.header.w = w;
  title_bmp_dsc.header.h = TITLE_H;
  title_bmp_dsc.data_size = totalPx * 3;
  title_bmp_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;

  lv_img_cache_invalidate_src(&title_bmp_dsc);
  lv_img_set_src(img_title_bmp, &title_bmp_dsc);
  lv_obj_add_flag(lbl_title, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(img_title_bmp, LV_OBJ_FLAG_HIDDEN);

  lv_img_set_src(img_v2_title_bmp, &title_bmp_dsc);
  lv_obj_add_flag(lbl_v2_title, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(img_v2_title_bmp, LV_OBJ_FLAG_HIDDEN);

  titleIsBitmap = true;
  unsigned long now = millis();
  initMarqueeState(img_title_bmp, titleMarquee, w, TITLE_VIEW_W, rtl, now);
  initMarqueeState(img_v2_title_bmp, v2TitleMarquee, w, V2_TITLE_VIEW_W, rtl, now);
}

void setArtistBitmap(const uint8_t *alphaData, uint16_t w, bool rtl) {
  if (!artistBmpPx || w == 0 || w > ARTIST_MAX_W) return;
  const int totalPx = w * ARTIST_H;

  for (int i = 0; i < totalPx; i++) {
    setAlphaBitmapPixel(artistBmpPx, i, 185, 185, 190, alphaData[i]);
  }

  artist_bmp_dsc.header.w = w;
  artist_bmp_dsc.header.h = ARTIST_H;
  artist_bmp_dsc.data_size = totalPx * 3;
  artist_bmp_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;

  lv_img_cache_invalidate_src(&artist_bmp_dsc);
  lv_img_set_src(img_artist_bmp, &artist_bmp_dsc);
  lv_obj_add_flag(lbl_artist, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(img_artist_bmp, LV_OBJ_FLAG_HIDDEN);

  lv_img_set_src(img_v2_artist_bmp, &artist_bmp_dsc);
  lv_obj_add_flag(lbl_v2_artist, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(img_v2_artist_bmp, LV_OBJ_FLAG_HIDDEN);

  artistIsBitmap = true;
  unsigned long now = millis();
  initMarqueeState(img_artist_bmp, artistMarquee, w, ARTIST_VIEW_W, rtl, now);
  initMarqueeState(img_v2_artist_bmp, v2ArtistMarquee, w, V2_ARTIST_VIEW_W, rtl, now);
}

// === KALKULASI LEBAR & PROPORSI PER BARIS UNTUK PROGRESSIVE WIPE VIEW 2 ===
void computeV2WrappedLineMetrics(const char *rawText, const lv_font_t *font, int boxW, int boxStartX) {
  String txt = String(rawText);
  int lineWidths[3] = {0, 0, 0};
  int lineIdx = 0;
  String curLine = "";
  int n = txt.length();
  int i = 0;

  while (i < n && lineIdx < 3) {
    if (txt.charAt(i) == '\n') {
      lv_point_t sz;
      lv_txt_get_size(&sz, curLine.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      lineWidths[lineIdx] = sz.x;
      lineIdx++;
      curLine = "";
      i++;
      continue;
    }

    int wordStart = i;
    while (i < n && txt.charAt(i) != ' ' && txt.charAt(i) != '\n') i++;
    String word = txt.substring(wordStart, i);
    while (i < n && txt.charAt(i) == ' ') i++;

    String cand = (curLine.length() == 0) ? word : (curLine + " " + word);
    lv_point_t sz;
    lv_txt_get_size(&sz, cand.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);

    if (sz.x <= boxW || curLine.length() == 0) {
      curLine = cand;
    } else {
      lv_point_t prevSz;
      lv_txt_get_size(&prevSz, curLine.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      lineWidths[lineIdx] = prevSz.x;
      lineIdx++;
      curLine = word;
    }
  }

  if (lineIdx < 3 && curLine.length() > 0) {
    lv_point_t sz;
    lv_txt_get_size(&sz, curLine.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lineWidths[lineIdx] = sz.x;
    lineIdx++;
  }

  if (lineIdx < 1) lineIdx = 1;
  if (lineIdx > (int)v2LineCount) lineIdx = v2LineCount;

  int totalW = 0;
  for (int k = 0; k < (int)v2LineCount; k++) {
    int w = lineWidths[k];
    if (w < 18) w = 18;
    if (w > boxW) w = boxW;
    v2LineW[k] = w + 2;
    if (v2LineW[k] > boxW) v2LineW[k] = boxW;
    v2LineStartX[k] = boxStartX + (boxW - v2LineW[k]) / 2;
    totalW += v2LineW[k];
  }

  if (totalW <= 0) totalW = 1;
  int cumW = 0;
  for (int k = 0; k < (int)v2LineCount; k++) {
    cumW += v2LineW[k];
    v2LineEndProg[k] = (float)cumW / (float)totalW;
  }
  v2LineEndProg[v2LineCount - 1] = 1.0f;
}

void updateV2ConvexVerticalLayout(int prevY, int stageY, int nextY) {
  v2StageTargetY = stageY;
  lv_obj_set_pos(lbl_v2_prev, (240 - V2_PREV_W) / 2, prevY);
  lv_obj_set_pos(lbl_v2_prev_shadow, ((240 - V2_PREV_W) / 2) + 1, prevY + 1);
  lv_obj_align(img_v2_prev_bmp, LV_ALIGN_TOP_MID, 0, prevY - 2);

  lv_obj_set_pos(lbl_v2_next, (240 - V2_NEXT_W) / 2, nextY);
  lv_obj_set_pos(lbl_v2_next_shadow, ((240 - V2_NEXT_W) / 2) + 1, nextY + 1);
  lv_obj_align(img_v2_next_bmp, LV_ALIGN_TOP_MID, 0, nextY - 2);
}

void anim_lyric_y_cb(void *var, int32_t v) { lv_obj_set_y((lv_obj_t *)var, v); }

void hideAllLyricElements() {
  lv_obj_add_flag(lbl_lyric_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(lbl_lyric_bold1_a, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(lbl_lyric_bold1_b, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_note_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_note_bright, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_bmp_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_bmp_bright, LV_OBJ_FLAG_HIDDEN);
  setClipWipeWidth(lyric_wipe_clip1, 0);
  setClipWipeWidth(lyric_wipe_clip2, 0);

  lv_obj_add_flag(lbl_v2_dim_shadow, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(lbl_v2_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(lbl_v2_bold1_a, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(lbl_v2_bold1_b, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_v2_note_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_v2_note_bright, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_v2_bmp_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_v2_bmp_bright, LV_OBJ_FLAG_HIDDEN);
  setClipWipeWidth(v2_wipe_clip1, 0);
  setClipWipeWidth(v2_wipe_clip2, 0);
  setClipWipeWidth(v2_wipe_clip3, 0);
}

void triggerLyricStageEnter() {
  lv_anim_t a_y;
  lv_anim_init(&a_y);
  lv_anim_set_var(&a_y, lyric_stage);
  lv_anim_set_values(&a_y, 200, 196);
  lv_anim_set_time(&a_y, 140);
  lv_anim_set_path_cb(&a_y, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a_y, anim_lyric_y_cb);
  lv_anim_start(&a_y);

  lv_anim_t a_y2;
  lv_anim_init(&a_y2);
  lv_anim_set_var(&a_y2, v2_lyric_stage);
  lv_anim_set_values(&a_y2, v2StageTargetY + 4, v2StageTargetY);
  lv_anim_set_time(&a_y2, 140);
  lv_anim_set_path_cb(&a_y2, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a_y2, anim_lyric_y_cb);
  lv_anim_start(&a_y2);
}

void updateEffectiveLyricWindow(const char *rawText, uint32_t lStart, uint32_t lEnd) {
  float startF = (float)lStart;
  if (smoothSongPosMs > startF + 120.0f) {
    startF = smoothSongPosMs;
  }
  effectiveLyricStartMs = startF;

  float rawEndF = (float)lEnd;
  int charLen = strlen(rawText);
  if (strcmp(rawText, "__INST__") == 0 || strcmp(rawText, "__NOLYR__") == 0 || strcmp(rawText, "__BMP__") == 0) {
    charLen = 14;
  }

  float minNaturalDur = 1900.0f;
  float charBasedDur  = (float)charLen * 115.0f;
  if (charBasedDur > minNaturalDur) minNaturalDur = charBasedDur;
  if (minNaturalDur > 5200.0f) minNaturalDur = 5200.0f;

  float endF = rawEndF;
  if (endF < startF + minNaturalDur) {
    endF = startF + minNaturalDur;
  }
  if (totalSongMs > 1000 && endF > (float)totalSongMs) {
    endF = (float)totalSongMs;
  }
  effectiveLyricEndMs = endF;
}

void setLyricLineSmooth(const char *rawText, bool synced) {
  hideAllLyricElements();

  if (strcmp(rawText, "__INST__") == 0) {
    activeLyricMode = MODE_NOTE_PROG;
    v2LineCount = 1;
    currentTextWidth = NOTE_W;
    v2TextWidth = NOTE_W;
    int startX1 = (240 - NOTE_W) / 2;
    int startX2 = (240 - NOTE_W) / 2;

    lv_obj_clear_flag(img_note_dim, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(img_note_dim, startX1, 8);
    lv_obj_clear_flag(img_note_bright, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(img_note_bright, 0, 0);
    lv_obj_set_pos(lyric_wipe_clip1, startX1, 8);
    lv_obj_set_height(lyric_wipe_clip1, NOTE_H);
    setClipWipeWidth(lyric_wipe_clip1, 0);

    updateV2ConvexVerticalLayout(42, 66, 98);
    lv_obj_clear_flag(img_v2_note_dim, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(img_v2_note_dim, startX2, 2);
    lv_obj_clear_flag(img_v2_note_bright, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(img_v2_note_bright, 0, 0);
    lv_obj_set_pos(v2_wipe_clip1, startX2, 2);
    lv_obj_set_height(v2_wipe_clip1, NOTE_H);
    setClipWipeWidth(v2_wipe_clip1, 0);

    triggerLyricStageEnter();
    return;
  }

  if (strcmp(rawText, "__NOLYR__") == 0 || strlen(rawText) == 0) {
    activeLyricMode = MODE_NOTE_STATIC;
    v2LineCount = 1;
    currentTextWidth = NOTE_W;
    v2TextWidth = NOTE_W;
    int startX1 = (240 - NOTE_W) / 2;
    int startX2 = (240 - NOTE_W) / 2;

    lv_obj_clear_flag(img_note_bright, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(img_note_bright, 0, 0);
    lv_obj_set_pos(lyric_wipe_clip1, startX1, 8);
    lv_obj_set_height(lyric_wipe_clip1, NOTE_H);
    setClipWipeWidth(lyric_wipe_clip1, NOTE_W);

    updateV2ConvexVerticalLayout(42, 66, 98);
    lv_obj_clear_flag(img_v2_note_bright, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(img_v2_note_bright, 0, 0);
    lv_obj_set_pos(v2_wipe_clip1, startX2, 2);
    lv_obj_set_height(v2_wipe_clip1, NOTE_H);
    setClipWipeWidth(v2_wipe_clip1, NOTE_W);

    triggerLyricStageEnter();
    return;
  }

  hadSungLyricsInTrack = true;

  const lv_font_t *font = &lv_font_montserrat_14;
  lv_point_t singleSize;
  lv_txt_get_size(&singleSize, rawText, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);

  if (singleSize.x > 214) {
    font = &lv_font_montserrat_12;
    lv_txt_get_size(&singleSize, rawText, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  }

  lv_obj_clear_flag(lbl_lyric_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(lbl_lyric_bold1_a, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(lbl_lyric_bold1_b, LV_OBJ_FLAG_HIDDEN);

  lv_obj_clear_flag(lbl_v2_dim_shadow, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(lbl_v2_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(lbl_v2_bold1_a, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(lbl_v2_bold1_b, LV_OBJ_FLAG_HIDDEN);

  if (singleSize.x <= 214) {
    activeLyricMode = MODE_TEXT_1LINE;
    currentTextWidth = singleSize.x + 2;
    int startX = (240 - currentTextWidth) / 2;
    if (startX < 10) startX = 10;

    lv_label_set_long_mode(lbl_lyric_dim, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_lyric_dim, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(lbl_lyric_dim, font, 0);
    lv_obj_set_style_text_align(lbl_lyric_dim, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(lbl_lyric_dim, rawText);
    lv_obj_set_pos(lbl_lyric_dim, startX, 10);

    lv_label_set_long_mode(lbl_lyric_bold1_a, LV_LABEL_LONG_WRAP);
    lv_label_set_long_mode(lbl_lyric_bold1_b, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_lyric_bold1_a, LV_SIZE_CONTENT);
    lv_obj_set_width(lbl_lyric_bold1_b, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(lbl_lyric_bold1_a, font, 0);
    lv_obj_set_style_text_font(lbl_lyric_bold1_b, font, 0);
    lv_obj_set_style_text_align(lbl_lyric_bold1_a, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_align(lbl_lyric_bold1_b, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(lbl_lyric_bold1_a, rawText);
    lv_label_set_text(lbl_lyric_bold1_b, rawText);
    lv_obj_set_pos(lbl_lyric_bold1_a, 0, 0);
    lv_obj_set_pos(lbl_lyric_bold1_b, 1, 0);

    lv_obj_set_pos(lyric_wipe_clip1, startX, 10);
    lv_obj_set_height(lyric_wipe_clip1, 22);
    setClipWipeWidth(lyric_wipe_clip1, synced ? 0 : currentTextWidth);

    v2LineCount = 1;
    updateV2ConvexVerticalLayout(44, 66, 96);

    const lv_font_t *v2Font = &lv_font_montserrat_16;
    lv_point_t v2Size;
    lv_txt_get_size(&v2Size, rawText, v2Font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (v2Size.x > V2_ACTIVE_MAX_W) {
      v2Font = &lv_font_montserrat_14;
      lv_txt_get_size(&v2Size, rawText, v2Font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    }
    v2TextWidth = v2Size.x + 2;
    int v2StartX = (240 - v2TextWidth) / 2;
    if (v2StartX < 8) v2StartX = 8;

    lv_label_set_long_mode(lbl_v2_dim_shadow, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_v2_dim_shadow, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(lbl_v2_dim_shadow, v2Font, 0);
    lv_obj_set_style_text_align(lbl_v2_dim_shadow, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(lbl_v2_dim_shadow, rawText);
    lv_obj_set_pos(lbl_v2_dim_shadow, v2StartX + 1, 3);

    lv_label_set_long_mode(lbl_v2_dim, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_v2_dim, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(lbl_v2_dim, v2Font, 0);
    lv_obj_set_style_text_align(lbl_v2_dim, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(lbl_v2_dim, rawText);
    lv_obj_set_pos(lbl_v2_dim, v2StartX, 2);

    lv_label_set_long_mode(lbl_v2_bold1_a, LV_LABEL_LONG_WRAP);
    lv_label_set_long_mode(lbl_v2_bold1_b, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_v2_bold1_a, LV_SIZE_CONTENT);
    lv_obj_set_width(lbl_v2_bold1_b, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(lbl_v2_bold1_a, v2Font, 0);
    lv_obj_set_style_text_font(lbl_v2_bold1_b, v2Font, 0);
    lv_obj_set_style_text_align(lbl_v2_bold1_a, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_align(lbl_v2_bold1_b, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(lbl_v2_bold1_a, rawText);
    lv_label_set_text(lbl_v2_bold1_b, rawText);
    lv_obj_set_pos(lbl_v2_bold1_a, 0, 0);
    lv_obj_set_pos(lbl_v2_bold1_b, 1, 0);

    lv_obj_set_pos(v2_wipe_clip1, v2StartX, 2);
    lv_obj_set_height(v2_wipe_clip1, 24);
    setClipWipeWidth(v2_wipe_clip1, synced ? 0 : v2TextWidth);
  } else {
    activeLyricMode = MODE_TEXT_2LINE;
    const int boxW = 216;
    const int startX = 12;
    currentTextWidth = boxW;

    lv_label_set_long_mode(lbl_lyric_dim, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_lyric_dim, boxW);
    lv_obj_set_style_text_font(lbl_lyric_dim, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_line_space(lbl_lyric_dim, 2, 0);
    lv_obj_set_style_text_align(lbl_lyric_dim, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lbl_lyric_dim, rawText);
    lv_obj_set_pos(lbl_lyric_dim, startX, 2);

    lv_label_set_long_mode(lbl_lyric_bold1_a, LV_LABEL_LONG_WRAP);
    lv_label_set_long_mode(lbl_lyric_bold1_b, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_lyric_bold1_a, boxW);
    lv_obj_set_width(lbl_lyric_bold1_b, boxW);
    lv_obj_set_style_text_font(lbl_lyric_bold1_a, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_font(lbl_lyric_bold1_b, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_line_space(lbl_lyric_bold1_a, 2, 0);
    lv_obj_set_style_text_line_space(lbl_lyric_bold1_b, 2, 0);
    lv_obj_set_style_text_align(lbl_lyric_bold1_a, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_align(lbl_lyric_bold1_b, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lbl_lyric_bold1_a, rawText);
    lv_label_set_text(lbl_lyric_bold1_b, rawText);
    lv_obj_set_pos(lbl_lyric_bold1_a, 0, 0);
    lv_obj_set_pos(lbl_lyric_bold1_b, 1, 0);

    lv_label_set_long_mode(lbl_lyric_bold2_a, LV_LABEL_LONG_WRAP);
    lv_label_set_long_mode(lbl_lyric_bold2_b, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_lyric_bold2_a, boxW);
    lv_obj_set_width(lbl_lyric_bold2_b, boxW);
    lv_obj_set_style_text_font(lbl_lyric_bold2_a, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_font(lbl_lyric_bold2_b, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_line_space(lbl_lyric_bold2_a, 2, 0);
    lv_obj_set_style_text_line_space(lbl_lyric_bold2_b, 2, 0);
    lv_obj_set_style_text_align(lbl_lyric_bold2_a, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_align(lbl_lyric_bold2_b, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lbl_lyric_bold2_a, rawText);
    lv_label_set_text(lbl_lyric_bold2_b, rawText);
    lv_obj_set_pos(lbl_lyric_bold2_a, 0, -16);
    lv_obj_set_pos(lbl_lyric_bold2_b, 1, -16);

    lv_obj_set_pos(lyric_wipe_clip1, startX, 2);
    lv_obj_set_height(lyric_wipe_clip1, 16);
    setClipWipeWidth(lyric_wipe_clip1, synced ? 0 : boxW);

    lv_obj_set_pos(lyric_wipe_clip2, startX, 18);
    lv_obj_set_height(lyric_wipe_clip2, 22);
    setClipWipeWidth(lyric_wipe_clip2, synced ? 0 : boxW);

    const int v2BoxW = V2_ACTIVE_MAX_W;
    const int v2StartX = (240 - v2BoxW) / 2;
    v2TextWidth = v2BoxW;

    lv_point_t wrapSz16;
    lv_txt_get_size(&wrapSz16, rawText, &lv_font_montserrat_16, 0, 2, v2BoxW, LV_TEXT_FLAG_NONE);

    const lv_font_t *v2MultiFont = &lv_font_montserrat_16;
    int lineStepY = 21;
    if (wrapSz16.y <= 44) {
      v2LineCount = 2;
      v2MultiFont = &lv_font_montserrat_16;
      lineStepY = 21;
      updateV2ConvexVerticalLayout(34, 56, 106);
    } else {
      v2LineCount = 3;
      v2MultiFont = &lv_font_montserrat_14;
      lineStepY = 19;
      updateV2ConvexVerticalLayout(26, 48, 114);
    }

    computeV2WrappedLineMetrics(rawText, v2MultiFont, v2BoxW, v2StartX);

    lv_label_set_long_mode(lbl_v2_dim_shadow, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_v2_dim_shadow, v2BoxW);
    lv_obj_set_style_text_font(lbl_v2_dim_shadow, v2MultiFont, 0);
    lv_obj_set_style_text_line_space(lbl_v2_dim_shadow, 2, 0);
    lv_obj_set_style_text_align(lbl_v2_dim_shadow, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lbl_v2_dim_shadow, rawText);
    lv_obj_set_pos(lbl_v2_dim_shadow, v2StartX + 1, 3);

    lv_label_set_long_mode(lbl_v2_dim, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_v2_dim, v2BoxW);
    lv_obj_set_style_text_font(lbl_v2_dim, v2MultiFont, 0);
    lv_obj_set_style_text_line_space(lbl_v2_dim, 2, 0);
    lv_obj_set_style_text_align(lbl_v2_dim, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lbl_v2_dim, rawText);
    lv_obj_set_pos(lbl_v2_dim, v2StartX, 2);

    lv_label_set_long_mode(lbl_v2_bold1_a, LV_LABEL_LONG_WRAP);
    lv_label_set_long_mode(lbl_v2_bold1_b, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_v2_bold1_a, v2BoxW);
    lv_obj_set_width(lbl_v2_bold1_b, v2BoxW);
    lv_obj_set_style_text_font(lbl_v2_bold1_a, v2MultiFont, 0);
    lv_obj_set_style_text_font(lbl_v2_bold1_b, v2MultiFont, 0);
    lv_obj_set_style_text_line_space(lbl_v2_bold1_a, 2, 0);
    lv_obj_set_style_text_line_space(lbl_v2_bold1_b, 2, 0);
    lv_obj_set_style_text_align(lbl_v2_bold1_a, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_align(lbl_v2_bold1_b, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lbl_v2_bold1_a, rawText);
    lv_label_set_text(lbl_v2_bold1_b, rawText);

    lv_label_set_long_mode(lbl_v2_bold2_a, LV_LABEL_LONG_WRAP);
    lv_label_set_long_mode(lbl_v2_bold2_b, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_v2_bold2_a, v2BoxW);
    lv_obj_set_width(lbl_v2_bold2_b, v2BoxW);
    lv_obj_set_style_text_font(lbl_v2_bold2_a, v2MultiFont, 0);
    lv_obj_set_style_text_font(lbl_v2_bold2_b, v2MultiFont, 0);
    lv_obj_set_style_text_line_space(lbl_v2_bold2_a, 2, 0);
    lv_obj_set_style_text_line_space(lbl_v2_bold2_b, 2, 0);
    lv_obj_set_style_text_align(lbl_v2_bold2_a, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_align(lbl_v2_bold2_b, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lbl_v2_bold2_a, rawText);
    lv_label_set_text(lbl_v2_bold2_b, rawText);

    lv_label_set_long_mode(lbl_v2_bold3_a, LV_LABEL_LONG_WRAP);
    lv_label_set_long_mode(lbl_v2_bold3_b, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_v2_bold3_a, v2BoxW);
    lv_obj_set_width(lbl_v2_bold3_b, v2BoxW);
    lv_obj_set_style_text_font(lbl_v2_bold3_a, v2MultiFont, 0);
    lv_obj_set_style_text_font(lbl_v2_bold3_b, v2MultiFont, 0);
    lv_obj_set_style_text_line_space(lbl_v2_bold3_a, 2, 0);
    lv_obj_set_style_text_line_space(lbl_v2_bold3_b, 2, 0);
    lv_obj_set_style_text_align(lbl_v2_bold3_a, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_align(lbl_v2_bold3_b, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lbl_v2_bold3_a, rawText);
    lv_label_set_text(lbl_v2_bold3_b, rawText);

    int offX0 = v2StartX - v2LineStartX[0];
    lv_obj_set_pos(lbl_v2_bold1_a, offX0, 0);
    lv_obj_set_pos(lbl_v2_bold1_b, offX0 + 1, 0);
    lv_obj_set_pos(v2_wipe_clip1, v2LineStartX[0], 2);
    lv_obj_set_height(v2_wipe_clip1, lineStepY);
    setClipWipeWidth(v2_wipe_clip1, synced ? 0 : v2LineW[0]);

    int offX1 = v2StartX - v2LineStartX[1];
    lv_obj_set_pos(lbl_v2_bold2_a, offX1, -lineStepY);
    lv_obj_set_pos(lbl_v2_bold2_b, offX1 + 1, -lineStepY);
    lv_obj_set_pos(v2_wipe_clip2, v2LineStartX[1], 2 + lineStepY);
    lv_obj_set_height(v2_wipe_clip2, lineStepY);
    setClipWipeWidth(v2_wipe_clip2, synced ? 0 : v2LineW[1]);

    int offX2 = v2StartX - v2LineStartX[2];
    lv_obj_set_pos(lbl_v2_bold3_a, offX2, -2 * lineStepY);
    lv_obj_set_pos(lbl_v2_bold3_b, offX2 + 1, -2 * lineStepY);
    lv_obj_set_pos(v2_wipe_clip3, v2LineStartX[2], 2 + 2 * lineStepY);
    lv_obj_set_height(v2_wipe_clip3, lineStepY + 4);
    setClipWipeWidth(v2_wipe_clip3, (v2LineCount == 3 && !synced) ? v2LineW[2] : 0);
  }

  triggerLyricStageEnter();
}

void setLyricBitmap(const uint8_t *alphaData, bool rtl) {
  if (!lyricBmpDimPx || !lyricBmpBrightPx) return;
  const int totalPx = BMP_W * BMP_H;

  for (int i = 0; i < totalPx; i++) {
    uint8_t a = alphaData[i];
    uint8_t dimA = (uint8_t)((a * 165) / 255);
    setAlphaBitmapPixel(lyricBmpDimPx,    i, 195, 195, 205, dimA);
    setAlphaBitmapPixel(lyricBmpBrightPx, i, 255, 255, 255, a);
  }

  bmp_dim_dsc.header.cf    = LV_IMG_CF_TRUE_COLOR_ALPHA;
  bmp_bright_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;

  hadSungLyricsInTrack = true;
  hideAllLyricElements();
  activeLyricMode = MODE_BITMAP;
  v2LineCount = 1;
  isRtlBitmap = rtl;
  currentTextWidth = BMP_W;
  v2TextWidth = BMP_W;

  lv_img_cache_invalidate_src(&bmp_dim_dsc);
  lv_img_cache_invalidate_src(&bmp_bright_dsc);

  lv_obj_clear_flag(img_bmp_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_pos(img_bmp_dim, 10, 3);
  lv_obj_invalidate(img_bmp_dim);

  lv_obj_clear_flag(img_bmp_bright, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_pos(img_bmp_bright, 0, 0);
  lv_obj_invalidate(img_bmp_bright);

  lv_obj_set_pos(lyric_wipe_clip1, 10, 3);
  lv_obj_set_height(lyric_wipe_clip1, BMP_H);
  setClipWipeWidth(lyric_wipe_clip1, 0);

  updateV2ConvexVerticalLayout(36, 60, 98);

  lv_obj_clear_flag(img_v2_bmp_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_pos(img_v2_bmp_dim, 10, 2);
  lv_obj_invalidate(img_v2_bmp_dim);

  lv_obj_clear_flag(img_v2_bmp_bright, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_pos(img_v2_bmp_bright, 0, 0);
  lv_obj_invalidate(img_v2_bmp_bright);

  lv_obj_set_pos(v2_wipe_clip1, 10, 2);
  lv_obj_set_height(v2_wipe_clip1, BMP_H);
  setClipWipeWidth(v2_wipe_clip1, 0);

  triggerLyricStageEnter();
}

void setSideLyricBitmap(uint8_t *dstBuf, lv_img_dsc_t *dsc, lv_obj_t *imgObj, lv_obj_t *lblObj, lv_obj_t *shadowObj, const uint8_t *alphaData, uint8_t brightness) {
  if (!dstBuf || !imgObj || !lblObj) return;
  const int totalPx = V2_SIDE_W * V2_SIDE_H;
  for (int i = 0; i < totalPx; i++) {
    uint8_t a = alphaData[i];
    uint8_t outA = (uint8_t)((a * brightness) / 255);
    setAlphaBitmapPixel(dstBuf, i, 240, 240, 248, outA);
  }
  if (dsc) {
    dsc->header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    lv_img_cache_invalidate_src(dsc);
  }
  lv_obj_add_flag(lblObj, LV_OBJ_FLAG_HIDDEN);
  if (shadowObj) lv_obj_add_flag(shadowObj, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(imgObj, LV_OBJ_FLAG_HIDDEN);
  lv_obj_invalidate(imgObj);
}

String getField(const String &data, int index) {
  int found = 0;
  int strIndex[] = {0, -1};
  int maxIndex = data.length() - 1;

  for (int i = 0; i <= maxIndex && found <= index; i++) {
    if (data.charAt(i) == '\t' || i == maxIndex) {
      found++;
      strIndex[0] = strIndex[1] + 1;
      strIndex[1] = (i == maxIndex) ? i + 1 : i;
    }
  }
  return found > index ? data.substring(strIndex[0], strIndex[1]) : "";
}

// === DIPANGGIL EKSKLUSIF DI CORE 1 UNTUK UPDATE OBJEK LVGL ===
void handleUiPacketOnCore1(uint8_t type, const uint8_t *data, uint16_t len) {
  if (type == 0x01) {
    String msg = String((const char *)data).substring(0, len);
    String title = getField(msg, 0);
    String artist = getField(msg, 1);
    uint32_t dur = (uint32_t)getField(msg, 2).toInt();
    bool playing = (getField(msg, 3).toInt() == 1);

    if (dur < 1000) dur = 1000;
    totalSongMs = dur;
    isPlaying = playing;
    hadSungLyricsInTrack = false;
    unsigned long now = millis();

    if (title == "__BMP__") {
      lv_obj_add_flag(lbl_title, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(lbl_v2_title, LV_OBJ_FLAG_HIDDEN);
    } else {
      titleIsBitmap = false;
      lv_obj_add_flag(img_title_bmp, LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(lbl_title, LV_OBJ_FLAG_HIDDEN);
      lv_label_set_text(lbl_title, title.c_str());

      lv_obj_add_flag(img_v2_title_bmp, LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(lbl_v2_title, LV_OBJ_FLAG_HIDDEN);
      lv_label_set_text(lbl_v2_title, title.c_str());

      lv_point_t sz1, sz2;
      lv_txt_get_size(&sz1, title.c_str(), &lv_font_montserrat_16, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      lv_txt_get_size(&sz2, title.c_str(), &lv_font_montserrat_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      initMarqueeState(lbl_title, titleMarquee, sz1.x, TITLE_VIEW_W, false, now);
      initMarqueeState(lbl_v2_title, v2TitleMarquee, sz2.x, V2_TITLE_VIEW_W, false, now);
    }

    if (artist == "__BMP__") {
      lv_obj_add_flag(lbl_artist, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(lbl_v2_artist, LV_OBJ_FLAG_HIDDEN);
    } else {
      artistIsBitmap = false;
      lv_obj_add_flag(img_artist_bmp, LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(lbl_artist, LV_OBJ_FLAG_HIDDEN);
      lv_label_set_text(lbl_artist, artist.c_str());

      lv_obj_add_flag(img_v2_artist_bmp, LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(lbl_v2_artist, LV_OBJ_FLAG_HIDDEN);
      lv_label_set_text(lbl_v2_artist, artist.c_str());

      lv_point_t szA;
      lv_txt_get_size(&szA, artist.c_str(), &lv_font_montserrat_12, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      initMarqueeState(lbl_artist, artistMarquee, szA.x, ARTIST_VIEW_W, false, now);
      initMarqueeState(lbl_v2_artist, v2ArtistMarquee, szA.x, V2_ARTIST_VIEW_W, false, now);
    }

    lv_bar_set_range(bar_progress, 0, totalSongMs);
    lv_bar_set_range(bar_v2_progress, 0, totalSongMs);

    int totSec = totalSongMs / 1000;
    char totBuf[12];
    sprintf(totBuf, "%d:%02d", totSec / 60, totSec % 60);
    lv_label_set_text(lbl_time_tot, totBuf);
    lv_label_set_text(lbl_v2_time_tot, totBuf);

    lv_label_set_text(lbl_play_icon, isPlaying ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    triggerTrackChangeTransition();
    announceReady();
  }
  else if (type == 0x02) {
    String msg = String((const char *)data).substring(0, len);
    uint32_t incomingPosMs = (uint32_t)getField(msg, 0).toInt();
    bool playing = (getField(msg, 1).toInt() == 1);
    uint32_t lStart = (uint32_t)getField(msg, 2).toInt();
    uint32_t lEnd = (uint32_t)getField(msg, 3).toInt();
    String lText = getField(msg, 4);

    int32_t clockDelta = (int32_t)incomingPosMs - (int32_t)smoothSongPosMs;
    bool didSeek = (abs(clockDelta) > 450);
    if (!playing || didSeek) {
      smoothSongPosMs = (float)incomingPosMs;
    } else {
      smoothSongPosMs += (float)clockDelta * 0.35f;
    }
    songPosMs = (uint32_t)(smoothSongPosMs + 0.5f);

    if (playing != isPlaying) {
      isPlaying = playing;
      lv_label_set_text(lbl_play_icon, isPlaying ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    }

    uint32_t spanMs = (lEnd > lStart) ? (lEnd - lStart) : 0;
    if (lText == "__INST__" && hadSungLyricsInTrack && spanMs > 0 && spanMs < 6500) {
      return;
    }

    bool lineChanged = (lText != "__BMP__" && lText != currentLyricRaw);
    bool timestampChanged = (lStart != lyricStartMs);

    lyricStartMs = lStart;
    lyricEndMs = lEnd;
    hasSyncedLyric = (lEnd > lStart);

    if (lineChanged) {
      currentLyricRaw = lText;
      updateEffectiveLyricWindow(currentLyricRaw.c_str(), lyricStartMs, lyricEndMs);
      setLyricLineSmooth(currentLyricRaw.c_str(), hasSyncedLyric);
    } else if (timestampChanged || didSeek) {
      updateEffectiveLyricWindow(currentLyricRaw.c_str(), lyricStartMs, lyricEndMs);
    }
  }
  else if (type == 0x03 && len == MAIN_W * MAIN_H * 2) {
    if (mainPx) {
      memcpy(mainPx, data, len);
      updateMiniCoverFromMain();
      lv_img_cache_invalidate_src(&main_art_dsc);
      lv_obj_invalidate(img_main_cover);

      lv_anim_t a_cov;
      lv_anim_init(&a_cov);
      lv_anim_set_var(&a_cov, img_main_cover);
      lv_anim_set_values(&a_cov, LV_OPA_30, LV_OPA_COVER);
      lv_anim_set_time(&a_cov, 220);
      lv_anim_set_exec_cb(&a_cov, anim_obj_opa_cb);
      lv_anim_start(&a_cov);
    }
  }
  else if (type == 0x04 && len == MAP_W * MAP_H * 3) {
    if (bgTgtRGB) {
      memcpy(bgTgtRGB, data, len);
      bgColorMorphing = true;
      updateSpotifyLogo();
      if (img_spotify_logo) lv_obj_invalidate(img_spotify_logo);
    }
  }
  else if (type == 0x05 && len == (1 + BMP_W * BMP_H)) {
    currentLyricRaw = "__BMP__";
    updateEffectiveLyricWindow("__BMP__", lyricStartMs, lyricEndMs);
    bool rtl = (data[0] == 1);
    setLyricBitmap(data + 1, rtl);
  }
  else if (type == 0x06) {
    String msg = String((const char *)data).substring(0, len);
    uint32_t dotColor = 0x1DB954;
    if (msg.indexOf("Pause") >= 0) dotColor = 0xB3B3B3;
    else if (msg.indexOf("MV") >= 0) dotColor = 0x38BDF8;
    showTopToast(msg.c_str(), dotColor);
  }
  else if (type == 0x07 && len > 3) {
    bool rtl = (data[0] == 1);
    uint16_t w = (uint16_t)data[1] | ((uint16_t)data[2] << 8);
    if (len == 3 + w * TITLE_H) {
      setTitleBitmap(data + 3, w, rtl);
    }
  }
  else if (type == 0x08 && len > 3) {
    bool rtl = (data[0] == 1);
    uint16_t w = (uint16_t)data[1] | ((uint16_t)data[2] << 8);
    if (len == 3 + w * ARTIST_H) {
      setArtistBitmap(data + 3, w, rtl);
    }
  }
  else if (type == 0x09 && len == 1) {
    switchViewMode(data[0]);
    announceReady();
    if (data[0] == 1) sendMvAckNow();
  }
  else if (type == 0x0A) {
    String msg = String((const char *)data).substring(0, len);
    String prevTxt = getField(msg, 0);
    String nextTxt = getField(msg, 1);

    if (prevTxt == "__INST__" || prevTxt == "__NOLYR__") prevTxt = "";
    if (nextTxt == "__INST__" || nextTxt == "__NOLYR__") nextTxt = "";

    if (prevTxt != "__BMP__") {
      lv_obj_add_flag(img_v2_prev_bmp, LV_OBJ_FLAG_HIDDEN);
      if (prevTxt.length() == 0) {
        lv_obj_add_flag(lbl_v2_prev, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_v2_prev_shadow, LV_OBJ_FLAG_HIDDEN);
      } else {
        lv_obj_clear_flag(lbl_v2_prev_shadow, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(lbl_v2_prev, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lbl_v2_prev_shadow, prevTxt.c_str());
        lv_label_set_text(lbl_v2_prev, prevTxt.c_str());
      }
    }

    if (nextTxt != "__BMP__") {
      lv_obj_add_flag(img_v2_next_bmp, LV_OBJ_FLAG_HIDDEN);
      if (nextTxt.length() == 0) {
        lv_obj_add_flag(lbl_v2_next, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_v2_next_shadow, LV_OBJ_FLAG_HIDDEN);
      } else {
        lv_obj_clear_flag(lbl_v2_next_shadow, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(lbl_v2_next, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lbl_v2_next_shadow, nextTxt.c_str());
        lv_label_set_text(lbl_v2_next, nextTxt.c_str());
      }
    }
  }
  else if (type == 0x0B && len == (1 + V2_SIDE_W * V2_SIDE_H)) {
    setSideLyricBitmap(v2PrevBmpPx, &v2_prev_dsc, img_v2_prev_bmp, lbl_v2_prev, lbl_v2_prev_shadow, data + 1, 185);
  }
  else if (type == 0x0C && len == (1 + V2_SIDE_W * V2_SIDE_H)) {
    setSideLyricBitmap(v2NextBmpPx, &v2_next_dsc, img_v2_next_bmp, lbl_v2_next, lbl_v2_next_shadow, data + 1, 205);
  }
}

// === DIPANGGIL DI CORE 0: DECODE FRAME MV LANGSUNG & ANTREKAN PAKET UI ===
void handlePacketOnCore0(uint8_t type, const uint8_t *data, uint16_t len) {
  if (type == 0x0D && len == (1 + MV_W * MV_BAND_H * 2)) {
    uint8_t band = data[0];
    if (band < MV_BANDS && mvRxSdPx && mvShowSdPx) {
      const size_t bandBytes = MV_W * MV_BAND_H * 2;
      memcpy(((uint8_t *)mvRxSdPx) + band * bandBytes, data + 1, bandBytes);
      if (band == (MV_BANDS - 1)) {
        portENTER_CRITICAL(&mvMux);
        uint16_t *tmp = mvShowSdPx;
        mvShowSdPx = mvRxSdPx;
        mvRxSdPx = tmp;
        newSdFrameAvailable = true;
        portEXIT_CRITICAL(&mvMux);
        sendMvAckNow();
      }
    }
    return;
  }

  if (type == 0x10 && len == (1 + LEGACY_HD_W * HD_MV_BAND_H * 2)) {
    uint8_t band = data[0];
    if (band < HD_MV_BANDS && mvDecodeScratch && mvBackBuf) {
      const size_t bandBytes = LEGACY_HD_W * HD_MV_BAND_H * 2;
      memcpy(((uint8_t *)mvDecodeScratch) + band * bandBytes, data + 1, bandBytes);
      if (band == (HD_MV_BANDS - 1)) {
        scaleRgb565ToCanvas(mvDecodeScratch, LEGACY_HD_W, LEGACY_HD_H, mvBackBuf, mvCanvasW, mvCanvasH);
        portENTER_CRITICAL(&mvMux);
        newHdFrameAvailable = true;
        portEXIT_CRITICAL(&mvMux);
        sendMvAckNow();
      }
    }
    return;
  }

#if HAS_ROM_TJPGD
  if (type == 0x11 && len > 32) {
    if (decodeJpegToBackBuffer(data, len)) {
      portENTER_CRITICAL(&mvMux);
      newHdFrameAvailable = true;
      portEXIT_CRITICAL(&mvMux);
      sendMvAckNow();
    }
    return;
  }
#endif

  pushUiPacketToQueue(type, data, len);
}

void pollSerialOnCore0() {
  if (!rxPayload) return;

  unsigned long now = millis();
  if (Serial.available() == 0 && rxState != 0 && (now - lastRxByteMs) > 120) {
    rxState = 0;
  }

  int maxChunks = 64;
  while (Serial.available() > 0 && maxChunks-- > 0) {
    int avail = Serial.available();
    if (avail > (int)sizeof(serialChunk)) avail = sizeof(serialChunk);
    size_t nRead = Serial.readBytes((char *)serialChunk, avail);
    if (nRead == 0) break;
    lastRxByteMs = millis();

    for (size_t k = 0; k < nRead; k++) {
      uint8_t b = serialChunk[k];
      switch (rxState) {
        case 0: if (b == 0xAA) rxState = 1; break;
        case 1: rxState = (b == 0x55) ? 2 : (b == 0xAA ? 1 : 0); break;
        case 2: rxState = (b == 0x7E) ? 3 : (b == 0xAA ? 1 : 0); break;
        case 3:
          rxType = b;
          rxState = 4;
          break;
        case 4:
          rxLen = b;
          rxState = 5;
          break;
        case 5:
          rxLen |= ((uint16_t)b << 8);
          if (rxLen > 0 && rxLen <= MAX_PAYLOAD) {
            rxIdx = 0;
            rxState = 6;
          } else {
            rxState = 0;
          }
          break;
        case 6:
          rxPayload[rxIdx++] = b;
          if (rxIdx >= rxLen) {
            rxState = 7;
          }
          break;
        case 7:
          rxChk = b;
          rxState = 8;
          break;
        case 8:
          rxChk |= ((uint16_t)b << 8);
          rxPayload[rxLen] = 0;
          if (rxChk == calcFletcher16(rxType, rxLen, rxPayload)) {
            handlePacketOnCore0(rxType, rxPayload, rxLen);
          }
          rxState = 0;
          break;
      }
    }
  }
}

void serialDecoderTask(void *pvParameters) {
  (void)pvParameters;
  for (;;) {
    pollSerialOnCore0();
    vTaskDelay(1);
  }
}

void buildView1MainPlayer(lv_obj_t *parent) {
  img_bg_cover = lv_img_create(parent);
  lv_img_set_src(img_bg_cover, &bg_art_dsc);
  lv_obj_align(img_bg_cover, LV_ALIGN_TOP_MID, 0, 0);

  img_spotify_logo = lv_img_create(parent);
  lv_img_set_src(img_spotify_logo, &spotify_logo_dsc);
  lv_obj_set_pos(img_spotify_logo, 14, 6);

  lv_obj_t *lbl_spot = lv_label_create(parent);
  lv_label_set_text(lbl_spot, "Spotify");
  lv_obj_set_style_text_color(lbl_spot, lv_color_white(), 0);
  lv_obj_set_style_text_opa(lbl_spot, LV_OPA_90, 0);
  lv_obj_set_style_text_font(lbl_spot, &lv_font_montserrat_12, 0);
  lv_obj_set_pos(lbl_spot, 36, 8);

  cover_card = lv_obj_create(parent);
  lv_obj_remove_style_all(cover_card);
  lv_obj_set_size(cover_card, 120, 120);
  lv_obj_align(cover_card, LV_ALIGN_TOP_MID, 0, 28);
  lv_obj_set_style_radius(cover_card, 10, 0);
  lv_obj_set_style_clip_corner(cover_card, true, 0);

  img_main_cover = lv_img_create(cover_card);
  lv_img_set_src(img_main_cover, &main_art_dsc);
  lv_obj_center(img_main_cover);

  title_clip = lv_obj_create(parent);
  lv_obj_remove_style_all(title_clip);
  lv_obj_set_size(title_clip, TITLE_VIEW_W, TITLE_H);
  lv_obj_set_pos(title_clip, 16, 158);

  lbl_title = lv_label_create(title_clip);
  lv_label_set_text(lbl_title, "Ready v12.0");
  lv_label_set_long_mode(lbl_title, LV_LABEL_LONG_CLIP);
  lv_obj_set_width(lbl_title, LV_SIZE_CONTENT);
  lv_obj_set_style_text_color(lbl_title, lv_color_white(), 0);
  lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_16, 0);
  lv_obj_set_pos(lbl_title, 0, 0);

  img_title_bmp = lv_img_create(title_clip);
  lv_img_set_src(img_title_bmp, &title_bmp_dsc);
  lv_obj_set_pos(img_title_bmp, 0, 0);
  lv_obj_add_flag(img_title_bmp, LV_OBJ_FLAG_HIDDEN);

  artist_clip = lv_obj_create(parent);
  lv_obj_remove_style_all(artist_clip);
  lv_obj_set_size(artist_clip, ARTIST_VIEW_W, ARTIST_H);
  lv_obj_set_pos(artist_clip, 16, 181);

  lbl_artist = lv_label_create(artist_clip);
  lv_label_set_text(lbl_artist, "Press [Alt] for Full-Screen HD MV");
  lv_label_set_long_mode(lbl_artist, LV_LABEL_LONG_CLIP);
  lv_obj_set_width(lbl_artist, LV_SIZE_CONTENT);
  lv_obj_set_style_text_color(lbl_artist, lv_color_hex(0xB3B3B3), 0);
  lv_obj_set_style_text_font(lbl_artist, &lv_font_montserrat_12, 0);
  lv_obj_set_pos(lbl_artist, 0, 0);

  img_artist_bmp = lv_img_create(artist_clip);
  lv_img_set_src(img_artist_bmp, &artist_bmp_dsc);
  lv_obj_set_pos(img_artist_bmp, 0, 0);
  lv_obj_add_flag(img_artist_bmp, LV_OBJ_FLAG_HIDDEN);

  lv_obj_t *lbl_liked = lv_label_create(parent);
  lv_label_set_text(lbl_liked, LV_SYMBOL_OK);
  lv_obj_set_style_text_color(lbl_liked, lv_color_hex(0x1DB954), 0);
  lv_obj_set_style_text_font(lbl_liked, &lv_font_montserrat_16, 0);
  lv_obj_align(lbl_liked, LV_ALIGN_TOP_RIGHT, -16, 166);

  lyric_stage = lv_obj_create(parent);
  lv_obj_remove_style_all(lyric_stage);
  lv_obj_set_size(lyric_stage, 240, 40);
  lv_obj_set_pos(lyric_stage, 0, 196);

  lbl_lyric_dim = lv_label_create(lyric_stage);
  lv_obj_set_style_text_color(lbl_lyric_dim, lv_color_hex(0x6E6E6E), 0);
  lv_obj_set_style_text_font(lbl_lyric_dim, &lv_font_montserrat_14, 0);

  img_note_dim = lv_img_create(lyric_stage);
  lv_img_set_src(img_note_dim, &note_dim_dsc);

  img_bmp_dim = lv_img_create(lyric_stage);
  lv_img_set_src(img_bmp_dim, &bmp_dim_dsc);

  lyric_wipe_clip1 = lv_obj_create(lyric_stage);
  lv_obj_remove_style_all(lyric_wipe_clip1);
  lv_obj_set_size(lyric_wipe_clip1, 0, 22);

  lbl_lyric_bold1_a = lv_label_create(lyric_wipe_clip1);
  lv_obj_set_style_text_color(lbl_lyric_bold1_a, lv_color_white(), 0);
  lv_obj_set_pos(lbl_lyric_bold1_a, 0, 0);

  lbl_lyric_bold1_b = lv_label_create(lyric_wipe_clip1);
  lv_obj_set_style_text_color(lbl_lyric_bold1_b, lv_color_white(), 0);
  lv_obj_set_pos(lbl_lyric_bold1_b, 1, 0);

  img_note_bright = lv_img_create(lyric_wipe_clip1);
  lv_img_set_src(img_note_bright, &note_bright_dsc);

  img_bmp_bright = lv_img_create(lyric_wipe_clip1);
  lv_img_set_src(img_bmp_bright, &bmp_bright_dsc);

  lyric_wipe_clip2 = lv_obj_create(lyric_stage);
  lv_obj_remove_style_all(lyric_wipe_clip2);
  lv_obj_set_size(lyric_wipe_clip2, 0, 22);

  lbl_lyric_bold2_a = lv_label_create(lyric_wipe_clip2);
  lv_obj_set_style_text_color(lbl_lyric_bold2_a, lv_color_white(), 0);
  lv_obj_set_pos(lbl_lyric_bold2_a, 0, 0);

  lbl_lyric_bold2_b = lv_label_create(lyric_wipe_clip2);
  lv_obj_set_style_text_color(lbl_lyric_bold2_b, lv_color_white(), 0);
  lv_obj_set_pos(lbl_lyric_bold2_b, 1, 0);

  bar_progress = lv_bar_create(parent);
  lv_obj_set_size(bar_progress, 208, 4);
  lv_obj_align(bar_progress, LV_ALIGN_TOP_MID, 0, 238);
  lv_bar_set_range(bar_progress, 0, totalSongMs);
  lv_bar_set_value(bar_progress, 0, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(bar_progress, lv_color_hex(0x404040), LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar_progress, lv_color_white(), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar_progress, 2, LV_PART_MAIN);
  lv_obj_set_style_radius(bar_progress, 2, LV_PART_INDICATOR);

  lbl_time_cur = lv_label_create(parent);
  lv_label_set_text(lbl_time_cur, "0:00");
  lv_obj_set_style_text_color(lbl_time_cur, lv_color_hex(0xA7A7A7), 0);
  lv_obj_set_style_text_font(lbl_time_cur, &lv_font_montserrat_12, 0);
  lv_obj_align(lbl_time_cur, LV_ALIGN_TOP_LEFT, 16, 246);

  lbl_time_tot = lv_label_create(parent);
  lv_label_set_text(lbl_time_tot, "0:00");
  lv_obj_set_style_text_color(lbl_time_tot, lv_color_hex(0xA7A7A7), 0);
  lv_obj_set_style_text_font(lbl_time_tot, &lv_font_montserrat_12, 0);
  lv_obj_align(lbl_time_tot, LV_ALIGN_TOP_RIGHT, -16, 246);

  int y_btn = 282;

  lv_obj_t *b_shuf = lv_label_create(parent);
  lv_label_set_text(b_shuf, LV_SYMBOL_SHUFFLE);
  lv_obj_set_style_text_color(b_shuf, lv_color_hex(0x1DB954), 0);
  lv_obj_set_style_text_font(b_shuf, &lv_font_montserrat_14, 0);
  lv_obj_align(b_shuf, LV_ALIGN_TOP_LEFT, 22, y_btn);

  lv_obj_t *b_prev = lv_label_create(parent);
  lv_label_set_text(b_prev, LV_SYMBOL_PREV);
  lv_obj_set_style_text_color(b_prev, lv_color_white(), 0);
  lv_obj_set_style_text_font(b_prev, &lv_font_montserrat_16, 0);
  lv_obj_align(b_prev, LV_ALIGN_TOP_LEFT, 65, y_btn - 1);

  lv_obj_t *btn_circle = lv_obj_create(parent);
  lv_obj_set_size(btn_circle, 36, 36);
  lv_obj_align(btn_circle, LV_ALIGN_TOP_MID, 0, y_btn - 11);
  lv_obj_set_style_radius(btn_circle, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(btn_circle, lv_color_white(), 0);
  lv_obj_set_style_border_width(btn_circle, 0, 0);
  lv_obj_clear_flag(btn_circle, LV_OBJ_FLAG_SCROLLABLE);

  lbl_play_icon = lv_label_create(btn_circle);
  lv_label_set_text(lbl_play_icon, LV_SYMBOL_PLAY);
  lv_obj_set_style_text_color(lbl_play_icon, lv_color_black(), 0);
  lv_obj_set_style_text_font(lbl_play_icon, &lv_font_montserrat_14, 0);
  lv_obj_center(lbl_play_icon);

  lv_obj_t *b_next = lv_label_create(parent);
  lv_label_set_text(b_next, LV_SYMBOL_NEXT);
  lv_obj_set_style_text_color(b_next, lv_color_white(), 0);
  lv_obj_set_style_text_font(b_next, &lv_font_montserrat_16, 0);
  lv_obj_align(b_next, LV_ALIGN_TOP_RIGHT, -65, y_btn - 1);

  lv_obj_t *b_rep = lv_label_create(parent);
  lv_label_set_text(b_rep, LV_SYMBOL_LOOP);
  lv_obj_set_style_text_color(b_rep, lv_color_hex(0xB3B3B3), 0);
  lv_obj_set_style_text_font(b_rep, &lv_font_montserrat_14, 0);
  lv_obj_align(b_rep, LV_ALIGN_TOP_RIGHT, -22, y_btn);
}

void buildView2MvLyrics(lv_obj_t *parent) {
  img_mv_bg = lv_img_create(parent);
  lv_img_set_src(img_mv_bg, &mv_bg_dsc);
  lv_obj_set_pos(img_mv_bg, 0, 0);
  lv_obj_set_size(img_mv_bg, 240, 320);
  lv_img_set_pivot(img_mv_bg, 0, 0);
  if (mvUsingHd && mvCanvasW == MAX_HD_MV_W) {
    lv_img_set_zoom(img_mv_bg, 256);
  } else if (mvUsingHd && mvCanvasW == LEGACY_HD_W) {
    lv_img_set_zoom(img_mv_bg, 512);
  } else {
    lv_img_set_zoom(img_mv_bg, 1024);
  }
  lv_img_set_antialias(img_mv_bg, false);
  lv_obj_refresh_ext_draw_size(img_mv_bg);

  v2_top_spotify_pill = lv_obj_create(parent);
  lv_obj_set_size(v2_top_spotify_pill, LV_SIZE_CONTENT, 22);
  lv_obj_set_pos(v2_top_spotify_pill, 10, 4);
  lv_obj_set_style_radius(v2_top_spotify_pill, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(v2_top_spotify_pill, lv_color_hex(0x0E0E12), 0);
  lv_obj_set_style_bg_opa(v2_top_spotify_pill, LV_OPA_50, 0);
  lv_obj_set_style_border_width(v2_top_spotify_pill, 0, 0);
  lv_obj_set_style_pad_left(v2_top_spotify_pill, 4, 0);
  lv_obj_set_style_pad_right(v2_top_spotify_pill, 9, 0);
  lv_obj_set_style_pad_top(v2_top_spotify_pill, 2, 0);
  lv_obj_set_style_pad_bottom(v2_top_spotify_pill, 2, 0);
  lv_obj_set_style_pad_column(v2_top_spotify_pill, 4, 0);
  lv_obj_set_flex_flow(v2_top_spotify_pill, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(v2_top_spotify_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(v2_top_spotify_pill, LV_OBJ_FLAG_SCROLLABLE);

  img_v2_spotify_logo = lv_img_create(v2_top_spotify_pill);
  lv_img_set_src(img_v2_spotify_logo, &v2_spotify_logo_dsc);

  lbl_v2_spotify_txt = lv_label_create(v2_top_spotify_pill);
  lv_label_set_text(lbl_v2_spotify_txt, "Spotify");
  lv_obj_set_style_text_color(lbl_v2_spotify_txt, lv_color_white(), 0);
  lv_obj_set_style_text_opa(lbl_v2_spotify_txt, LV_OPA_90, 0);
  lv_obj_set_style_text_font(lbl_v2_spotify_txt, &lv_font_montserrat_12, 0);

  v2_lyric_card = lv_obj_create(parent);
  lv_obj_remove_style_all(v2_lyric_card);
  lv_obj_set_size(v2_lyric_card, 240, 192);
  lv_obj_set_pos(v2_lyric_card, 0, 32);

  lbl_v2_prev_shadow = lv_label_create(v2_lyric_card);
  lv_label_set_text(lbl_v2_prev_shadow, "");
  lv_label_set_long_mode(lbl_v2_prev_shadow, LV_LABEL_LONG_DOT);
  lv_obj_set_width(lbl_v2_prev_shadow, V2_PREV_W);
  lv_obj_set_style_text_align(lbl_v2_prev_shadow, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(lbl_v2_prev_shadow, lv_color_hex(0x06060A), 0);
  lv_obj_set_style_text_opa(lbl_v2_prev_shadow, LV_OPA_70, 0);
  lv_obj_set_style_text_font(lbl_v2_prev_shadow, &lv_font_montserrat_12, 0);
  lv_obj_set_pos(lbl_v2_prev_shadow, ((240 - V2_PREV_W) / 2) + 1, 45);
  lv_obj_add_flag(lbl_v2_prev_shadow, LV_OBJ_FLAG_HIDDEN);

  lbl_v2_prev = lv_label_create(v2_lyric_card);
  lv_label_set_text(lbl_v2_prev, "");
  lv_label_set_long_mode(lbl_v2_prev, LV_LABEL_LONG_DOT);
  lv_obj_set_width(lbl_v2_prev, V2_PREV_W);
  lv_obj_set_style_text_align(lbl_v2_prev, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(lbl_v2_prev, lv_color_hex(0xD4D4DE), 0);
  lv_obj_set_style_text_opa(lbl_v2_prev, LV_OPA_70, 0);
  lv_obj_set_style_text_font(lbl_v2_prev, &lv_font_montserrat_12, 0);
  lv_obj_set_pos(lbl_v2_prev, (240 - V2_PREV_W) / 2, 44);
  lv_obj_add_flag(lbl_v2_prev, LV_OBJ_FLAG_HIDDEN);

  img_v2_prev_bmp = lv_img_create(v2_lyric_card);
  lv_img_set_src(img_v2_prev_bmp, &v2_prev_dsc);
  lv_obj_align(img_v2_prev_bmp, LV_ALIGN_TOP_MID, 0, 42);
  lv_obj_add_flag(img_v2_prev_bmp, LV_OBJ_FLAG_HIDDEN);

  v2_lyric_stage = lv_obj_create(v2_lyric_card);
  lv_obj_remove_style_all(v2_lyric_stage);
  lv_obj_set_size(v2_lyric_stage, 240, 76);
  lv_obj_set_pos(v2_lyric_stage, 0, 66);

  lbl_v2_dim_shadow = lv_label_create(v2_lyric_stage);
  lv_obj_set_style_text_color(lbl_v2_dim_shadow, lv_color_hex(0x06060A), 0);
  lv_obj_set_style_text_opa(lbl_v2_dim_shadow, LV_OPA_80, 0);
  lv_obj_set_style_text_font(lbl_v2_dim_shadow, &lv_font_montserrat_16, 0);

  lbl_v2_dim = lv_label_create(v2_lyric_stage);
  lv_obj_set_style_text_color(lbl_v2_dim, lv_color_hex(0x9A9AA8), 0);
  lv_obj_set_style_text_opa(lbl_v2_dim, LV_OPA_80, 0);
  lv_obj_set_style_text_font(lbl_v2_dim, &lv_font_montserrat_16, 0);

  img_v2_note_dim = lv_img_create(v2_lyric_stage);
  lv_img_set_src(img_v2_note_dim, &note_dim_dsc);

  img_v2_bmp_dim = lv_img_create(v2_lyric_stage);
  lv_img_set_src(img_v2_bmp_dim, &bmp_dim_dsc);

  v2_wipe_clip1 = lv_obj_create(v2_lyric_stage);
  lv_obj_remove_style_all(v2_wipe_clip1);
  lv_obj_set_size(v2_wipe_clip1, 0, 24);

  lbl_v2_bold1_a = lv_label_create(v2_wipe_clip1);
  lv_obj_set_style_text_color(lbl_v2_bold1_a, lv_color_white(), 0);
  lv_obj_set_pos(lbl_v2_bold1_a, 0, 0);

  lbl_v2_bold1_b = lv_label_create(v2_wipe_clip1);
  lv_obj_set_style_text_color(lbl_v2_bold1_b, lv_color_white(), 0);
  lv_obj_set_pos(lbl_v2_bold1_b, 1, 0);

  img_v2_note_bright = lv_img_create(v2_wipe_clip1);
  lv_img_set_src(img_v2_note_bright, &note_bright_dsc);

  img_v2_bmp_bright = lv_img_create(v2_wipe_clip1);
  lv_img_set_src(img_v2_bmp_bright, &bmp_bright_dsc);

  v2_wipe_clip2 = lv_obj_create(v2_lyric_stage);
  lv_obj_remove_style_all(v2_wipe_clip2);
  lv_obj_set_size(v2_wipe_clip2, 0, 24);

  lbl_v2_bold2_a = lv_label_create(v2_wipe_clip2);
  lv_obj_set_style_text_color(lbl_v2_bold2_a, lv_color_white(), 0);
  lv_obj_set_pos(lbl_v2_bold2_a, 0, 0);

  lbl_v2_bold2_b = lv_label_create(v2_wipe_clip2);
  lv_obj_set_style_text_color(lbl_v2_bold2_b, lv_color_white(), 0);
  lv_obj_set_pos(lbl_v2_bold2_b, 1, 0);

  v2_wipe_clip3 = lv_obj_create(v2_lyric_stage);
  lv_obj_remove_style_all(v2_wipe_clip3);
  lv_obj_set_size(v2_wipe_clip3, 0, 24);

  lbl_v2_bold3_a = lv_label_create(v2_wipe_clip3);
  lv_obj_set_style_text_color(lbl_v2_bold3_a, lv_color_white(), 0);
  lv_obj_set_pos(lbl_v2_bold3_a, 0, 0);

  lbl_v2_bold3_b = lv_label_create(v2_wipe_clip3);
  lv_obj_set_style_text_color(lbl_v2_bold3_b, lv_color_white(), 0);
  lv_obj_set_pos(lbl_v2_bold3_b, 1, 0);

  lbl_v2_next_shadow = lv_label_create(v2_lyric_card);
  lv_label_set_text(lbl_v2_next_shadow, "");
  lv_label_set_long_mode(lbl_v2_next_shadow, LV_LABEL_LONG_DOT);
  lv_obj_set_width(lbl_v2_next_shadow, V2_NEXT_W);
  lv_obj_set_style_text_align(lbl_v2_next_shadow, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(lbl_v2_next_shadow, lv_color_hex(0x06060A), 0);
  lv_obj_set_style_text_opa(lbl_v2_next_shadow, LV_OPA_80, 0);
  lv_obj_set_style_text_font(lbl_v2_next_shadow, &lv_font_montserrat_12, 0);
  lv_obj_set_pos(lbl_v2_next_shadow, ((240 - V2_NEXT_W) / 2) + 1, 97);
  lv_obj_add_flag(lbl_v2_next_shadow, LV_OBJ_FLAG_HIDDEN);

  lbl_v2_next = lv_label_create(v2_lyric_card);
  lv_label_set_text(lbl_v2_next, "");
  lv_label_set_long_mode(lbl_v2_next, LV_LABEL_LONG_DOT);
  lv_obj_set_width(lbl_v2_next, V2_NEXT_W);
  lv_obj_set_style_text_align(lbl_v2_next, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(lbl_v2_next, lv_color_hex(0xE2E2EC), 0);
  lv_obj_set_style_text_opa(lbl_v2_next, LV_OPA_80, 0);
  lv_obj_set_style_text_font(lbl_v2_next, &lv_font_montserrat_12, 0);
  lv_obj_set_pos(lbl_v2_next, (240 - V2_NEXT_W) / 2, 96);
  lv_obj_add_flag(lbl_v2_next, LV_OBJ_FLAG_HIDDEN);

  img_v2_next_bmp = lv_img_create(v2_lyric_card);
  lv_img_set_src(img_v2_next_bmp, &v2_next_dsc);
  lv_obj_align(img_v2_next_bmp, LV_ALIGN_TOP_MID, 0, 94);
  lv_obj_add_flag(img_v2_next_bmp, LV_OBJ_FLAG_HIDDEN);

  v2_bottom_dock = lv_obj_create(parent);
  lv_obj_set_size(v2_bottom_dock, 228, 84);
  lv_obj_align(v2_bottom_dock, LV_ALIGN_BOTTOM_MID, 0, -6);
  lv_obj_set_style_radius(v2_bottom_dock, 14, 0);
  lv_obj_set_style_bg_color(v2_bottom_dock, lv_color_hex(0x121216), 0);
  lv_obj_set_style_bg_opa(v2_bottom_dock, LV_OPA_90, 0);
  lv_obj_set_style_border_width(v2_bottom_dock, 0, 0);
  lv_obj_set_style_pad_all(v2_bottom_dock, 0, 0);
  lv_obj_clear_flag(v2_bottom_dock, LV_OBJ_FLAG_SCROLLABLE);

  img_v2_mini_cover = lv_img_create(v2_bottom_dock);
  lv_img_set_src(img_v2_mini_cover, &mini_art_dsc);
  lv_obj_set_pos(img_v2_mini_cover, 10, 8);
  lv_img_set_antialias(img_v2_mini_cover, false);

  v2_title_clip = lv_obj_create(v2_bottom_dock);
  lv_obj_remove_style_all(v2_title_clip);
  lv_obj_set_size(v2_title_clip, V2_TITLE_VIEW_W, TITLE_H);
  lv_obj_set_pos(v2_title_clip, 58, 9);

  lbl_v2_title = lv_label_create(v2_title_clip);
  lv_label_set_text(lbl_v2_title, "Ready v12.0");
  lv_label_set_long_mode(lbl_v2_title, LV_LABEL_LONG_CLIP);
  lv_obj_set_width(lbl_v2_title, LV_SIZE_CONTENT);
  lv_obj_set_style_text_color(lbl_v2_title, lv_color_white(), 0);
  lv_obj_set_style_text_font(lbl_v2_title, &lv_font_montserrat_14, 0);
  lv_obj_set_pos(lbl_v2_title, 0, 1);

  img_v2_title_bmp = lv_img_create(v2_title_clip);
  lv_img_set_src(img_v2_title_bmp, &title_bmp_dsc);
  lv_obj_set_pos(img_v2_title_bmp, 0, 0);
  lv_obj_add_flag(img_v2_title_bmp, LV_OBJ_FLAG_HIDDEN);

  v2_artist_clip = lv_obj_create(v2_bottom_dock);
  lv_obj_remove_style_all(v2_artist_clip);
  lv_obj_set_size(v2_artist_clip, V2_ARTIST_VIEW_W, ARTIST_H);
  lv_obj_set_pos(v2_artist_clip, 58, 30);

  lbl_v2_artist = lv_label_create(v2_artist_clip);
  lv_label_set_text(lbl_v2_artist, "Spotify Canvas");
  lv_label_set_long_mode(lbl_v2_artist, LV_LABEL_LONG_CLIP);
  lv_obj_set_width(lbl_v2_artist, LV_SIZE_CONTENT);
  lv_obj_set_style_text_color(lbl_v2_artist, lv_color_hex(0xB3B3B3), 0);
  lv_obj_set_style_text_font(lbl_v2_artist, &lv_font_montserrat_12, 0);
  lv_obj_set_pos(lbl_v2_artist, 0, 0);

  img_v2_artist_bmp = lv_img_create(v2_artist_clip);
  lv_img_set_src(img_v2_artist_bmp, &artist_bmp_dsc);
  lv_obj_set_pos(img_v2_artist_bmp, 0, 0);
  lv_obj_add_flag(img_v2_artist_bmp, LV_OBJ_FLAG_HIDDEN);

  bar_v2_progress = lv_bar_create(v2_bottom_dock);
  lv_obj_set_size(bar_v2_progress, 208, 4);
  lv_obj_align(bar_v2_progress, LV_ALIGN_TOP_MID, 0, 54);
  lv_bar_set_range(bar_v2_progress, 0, totalSongMs);
  lv_bar_set_value(bar_v2_progress, 0, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(bar_v2_progress, lv_color_hex(0x3E3E48), LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar_v2_progress, lv_color_hex(0x1DB954), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar_v2_progress, 2, LV_PART_MAIN);
  lv_obj_set_style_radius(bar_v2_progress, 2, LV_PART_INDICATOR);

  lbl_v2_time_cur = lv_label_create(v2_bottom_dock);
  lv_label_set_text(lbl_v2_time_cur, "0:00");
  lv_obj_set_style_text_color(lbl_v2_time_cur, lv_color_hex(0xA7A7A7), 0);
  lv_obj_set_style_text_font(lbl_v2_time_cur, &lv_font_montserrat_12, 0);
  lv_obj_align(lbl_v2_time_cur, LV_ALIGN_BOTTOM_LEFT, 10, -4);

  lbl_v2_time_tot = lv_label_create(v2_bottom_dock);
  lv_label_set_text(lbl_v2_time_tot, "0:00");
  lv_obj_set_style_text_color(lbl_v2_time_tot, lv_color_hex(0xA7A7A7), 0);
  lv_obj_set_style_text_font(lbl_v2_time_tot, &lv_font_montserrat_12, 0);
  lv_obj_align(lbl_v2_time_tot, LV_ALIGN_BOTTOM_RIGHT, -10, -4);
}

void buildAllUI() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x121212), 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  view1_container = lv_obj_create(scr);
  lv_obj_remove_style_all(view1_container);
  lv_obj_set_size(view1_container, 240, 320);
  lv_obj_set_pos(view1_container, 0, 0);
  lv_obj_set_style_bg_color(view1_container, lv_color_hex(0x121212), 0);
  lv_obj_set_style_bg_opa(view1_container, LV_OPA_COVER, 0);
  buildView1MainPlayer(view1_container);

  view2_container = lv_obj_create(scr);
  lv_obj_remove_style_all(view2_container);
  lv_obj_set_size(view2_container, 240, 320);
  lv_obj_set_pos(view2_container, 0, 0);
  lv_obj_set_style_bg_color(view2_container, lv_color_hex(0x0A0A0E), 0);
  lv_obj_set_style_bg_opa(view2_container, LV_OPA_COVER, 0);
  buildView2MvLyrics(view2_container);
  lv_obj_add_flag(view2_container, LV_OBJ_FLAG_HIDDEN);

  toast_pill = lv_obj_create(scr);
  lv_obj_set_size(toast_pill, LV_SIZE_CONTENT, 20);
  lv_obj_align(toast_pill, LV_ALIGN_TOP_MID, 0, 20);
  lv_obj_set_style_radius(toast_pill, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(toast_pill, lv_color_hex(0x1E1E24), 0);
  lv_obj_set_style_bg_opa(toast_pill, LV_OPA_90, 0);
  lv_obj_set_style_border_width(toast_pill, 1, 0);
  lv_obj_set_style_border_color(toast_pill, lv_color_hex(0x3E3E48), 0);
  lv_obj_set_style_pad_left(toast_pill, 8, 0);
  lv_obj_set_style_pad_right(toast_pill, 10, 0);
  lv_obj_set_style_pad_top(toast_pill, 2, 0);
  lv_obj_set_style_pad_bottom(toast_pill, 2, 0);
  lv_obj_set_style_pad_column(toast_pill, 5, 0);
  lv_obj_set_style_opa(toast_pill, LV_OPA_TRANSP, 0);
  lv_obj_set_flex_flow(toast_pill, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(toast_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_clear_flag(toast_pill, LV_OBJ_FLAG_SCROLLABLE);

  toast_dot = lv_obj_create(toast_pill);
  lv_obj_set_size(toast_dot, 6, 6);
  lv_obj_set_style_radius(toast_dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(toast_dot, lv_color_hex(0x1DB954), 0);
  lv_obj_set_style_border_width(toast_dot, 0, 0);
  lv_obj_clear_flag(toast_dot, LV_OBJ_FLAG_SCROLLABLE);

  img_toast_ig = lv_img_create(toast_pill);
  lv_img_set_src(img_toast_ig, &ig_logo_dsc);
  lv_obj_add_flag(img_toast_ig, LV_OBJ_FLAG_HIDDEN);

  lbl_toast = lv_label_create(toast_pill);
  lv_label_set_text(lbl_toast, "Ready");
  lv_obj_set_style_text_color(lbl_toast, lv_color_white(), 0);
  lv_obj_set_style_text_font(lbl_toast, &lv_font_montserrat_12, 0);

  currentLyricRaw = "__NOLYR__";
  setLyricLineSmooth(currentLyricRaw.c_str(), false);
}

void setup() {
  Serial.setRxBufferSize(65536);
  Serial.begin(921600);
  delay(200);

  rxPayload       = (uint8_t *)allocMem(MAX_PAYLOAD + 4);
  uiRingBuf       = (uint8_t *)allocMem(UI_RING_SIZE);
  core1PktScratch = (uint8_t *)allocMem(MAX_PAYLOAD + 4);

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.init(240, 320);
  tft.setSPISpeed(40000000); // 40 MHz stabil & bebas gangguan sinyal kabel jumper
  tft.setRotation(2);
  tft.fillScreen(ST77XX_BLACK);

  lv_init();

  // Dual DMA Internal SRAM Draw Buffers (hemat SRAM internal & anti-panic)
  size_t drawBufPixels = screenWidth * 40;
  size_t drawBufBytes  = drawBufPixels * sizeof(lv_color_t);
  buf1 = (lv_color_t *)heap_caps_malloc(drawBufBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  buf2 = (lv_color_t *)heap_caps_malloc(drawBufBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!buf1) {
    drawBufPixels = screenWidth * 24;
    drawBufBytes  = drawBufPixels * sizeof(lv_color_t);
    buf1 = (lv_color_t *)malloc(drawBufBytes);
  }
  lv_disp_draw_buf_init(&draw_buf, buf1, buf2, drawBufPixels);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = screenWidth;
  disp_drv.ver_res = screenHeight;
  disp_drv.flush_cb = my_disp_flush;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  initAllBuffers();
  buildAllUI();

  // Jalankan task Serial + JPEG ROM Decoder di Core 0 secara paralel dengan LVGL di Core 1
  xTaskCreatePinnedToCore(
    serialDecoderTask,
    "SerialJpegTask",
    8192,
    NULL,
    2,
    NULL,
    0
  );

  lastLoopMs = millis();
  lastWaveUpdateMs = lastLoopMs;
  nextIgToastAtMs = lastLoopMs + IG_WATERMARK_INTERVAL_MS;
  announceReady();
}

void loop() {
  // 1. Proses seluruh paket UI yang masuk dari Core 0 secara thread-safe
  if (core1PktScratch) {
    uint8_t pktType = 0;
    uint16_t pktLen = 0;
    int maxDrain = 16;
    while (maxDrain-- > 0 && popUiPacketFromQueue(pktType, core1PktScratch, pktLen)) {
      handleUiPacketOnCore1(pktType, core1PktScratch, pktLen);
    }
  }

  // 2. Tukar Front & Back Buffer MV secara aman saat frame baru selesai di-decode
  bool gotHdFrame = false;
  bool gotSdFrame = false;

  portENTER_CRITICAL(&mvMux);
  if (newHdFrameAvailable && mvFrontBuf && mvBackBuf) {
    newHdFrameAvailable = false;
    uint16_t *tmp = mvFrontBuf;
    mvFrontBuf = mvBackBuf;
    mvBackBuf = tmp;
    gotHdFrame = true;
  } else if (newSdFrameAvailable && mvShowSdPx) {
    newSdFrameAvailable = false;
    gotSdFrame = true;
  }
  portEXIT_CRITICAL(&mvMux);

  if (gotHdFrame && mvFrontBuf) {
    if (!mvUsingHd) {
      mvUsingHd = true;
      mv_bg_dsc.header.w = mvCanvasW;
      mv_bg_dsc.header.h = mvCanvasH;
      mv_bg_dsc.data_size = mvCanvasW * mvCanvasH * 2;
      lv_img_set_src(img_mv_bg, &mv_bg_dsc);
      lv_obj_set_size(img_mv_bg, 240, 320);
      lv_img_set_zoom(img_mv_bg, (mvCanvasW == MAX_HD_MV_W) ? 256 : 512);
      lv_obj_refresh_ext_draw_size(img_mv_bg);
    }
    mv_bg_dsc.data = (const uint8_t *)mvFrontBuf;
    if (currentViewMode == 1) {
      lv_obj_invalidate(img_mv_bg);
    }
  } else if (gotSdFrame && mvShowSdPx) {
    if (mvUsingHd) {
      mvUsingHd = false;
      mv_bg_dsc.header.w = MV_W;
      mv_bg_dsc.header.h = MV_H;
      mv_bg_dsc.data_size = MV_W * MV_H * 2;
      lv_img_set_src(img_mv_bg, &mv_bg_dsc);
      lv_obj_set_size(img_mv_bg, 240, 320);
      lv_img_set_zoom(img_mv_bg, 1024);
      lv_obj_refresh_ext_draw_size(img_mv_bg);
    }
    mv_bg_dsc.data = (const uint8_t *)mvShowSdPx;
    if (currentViewMode == 1) {
      lv_obj_invalidate(img_mv_bg);
    }
  }

  unsigned long now = millis();
  uint32_t dt = now - lastLoopMs;
  lastLoopMs = now;

  lv_tick_inc(dt);
  lv_timer_handler();

  if (toastVisible && now >= toastHideAtMs) {
    hideTopToast();
  }

  // Pop-up Instagram "@hadi.f.hrp" setiap 5 menit (300.000 ms)
  if (!toastVisible && now >= nextIgToastAtMs) {
    showInstagramWatermarkToast();
    nextIgToastAtMs = now + IG_WATERMARK_INTERVAL_MS;
  }

  if (currentViewMode == 0) {
    updateMarquee(titleIsBitmap ? img_title_bmp : lbl_title, titleMarquee, dt, now, 24.0f);
    updateMarquee(artistIsBitmap ? img_artist_bmp : lbl_artist, artistMarquee, dt, now, 22.0f);

    if (now - lastWaveUpdateMs >= 35) {
      float waveDt = (now - lastWaveUpdateMs) * 0.001f;
      lastWaveUpdateMs = now;

      stepBgColorMorph();

      wavePhase1 += waveDt * 1.45f;
      wavePhase2 -= waveDt * 0.95f;
      if (wavePhase1 > 6.28318f) wavePhase1 -= 6.28318f;
      if (wavePhase2 < -6.28318f) wavePhase2 += 6.28318f;

      renderAmbientWaveFrame();
      lv_obj_invalidate(img_bg_cover);
    }
  } else {
    updateMarquee(titleIsBitmap ? img_v2_title_bmp : lbl_v2_title, v2TitleMarquee, dt, now, 24.0f);
    updateMarquee(artistIsBitmap ? img_v2_artist_bmp : lbl_v2_artist, v2ArtistMarquee, dt, now, 22.0f);
  }

  if (isPlaying) {
    smoothSongPosMs += (float)dt;
    if (smoothSongPosMs > (float)totalSongMs) smoothSongPosMs = (float)totalSongMs;
    songPosMs = (uint32_t)(smoothSongPosMs + 0.5f);
  }

  lv_bar_set_value(bar_progress, songPosMs, LV_ANIM_OFF);
  lv_bar_set_value(bar_v2_progress, songPosMs, LV_ANIM_OFF);

  int curSec = songPosMs / 1000;
  if (curSec != lastDisplayedSec) {
    lastDisplayedSec = curSec;
    char timeBuf[12];
    sprintf(timeBuf, "%d:%02d", curSec / 60, curSec % 60);
    lv_label_set_text(lbl_time_cur, timeBuf);
    lv_label_set_text(lbl_v2_time_cur, timeBuf);
  }

  if (hasSyncedLyric && effectiveLyricEndMs > effectiveLyricStartMs && activeLyricMode != MODE_NOTE_STATIC) {
    float span = effectiveLyricEndMs - effectiveLyricStartMs;
    float elapsed = smoothSongPosMs - effectiveLyricStartMs;
    float t = elapsed / span;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;

    float progress = (activeLyricMode == MODE_NOTE_PROG) ? t : powf(t, 1.16f);
    if (progress > 1.0f) progress = 1.0f;

    if (activeLyricMode == MODE_TEXT_1LINE || activeLyricMode == MODE_NOTE_PROG) {
      setClipWipeWidth(lyric_wipe_clip1, (int)(currentTextWidth * progress + 0.5f));
      setClipWipeWidth(lyric_wipe_clip2, 0);

      setClipWipeWidth(v2_wipe_clip1, (int)(v2TextWidth * progress + 0.5f));
      setClipWipeWidth(v2_wipe_clip2, 0);
      setClipWipeWidth(v2_wipe_clip3, 0);
    }
    else if (activeLyricMode == MODE_TEXT_2LINE) {
      if (progress < 0.5f) {
        setClipWipeWidth(lyric_wipe_clip1, (int)(currentTextWidth * (progress * 2.0f) + 0.5f));
        setClipWipeWidth(lyric_wipe_clip2, 0);
      } else {
        setClipWipeWidth(lyric_wipe_clip1, currentTextWidth);
        setClipWipeWidth(lyric_wipe_clip2, (int)(currentTextWidth * ((progress - 0.5f) * 2.0f) + 0.5f));
      }

      lv_obj_t *v2Clips[3] = { v2_wipe_clip1, v2_wipe_clip2, v2_wipe_clip3 };
      for (int k = 0; k < 3; k++) {
        if (k >= (int)v2LineCount) {
          setClipWipeWidth(v2Clips[k], 0);
          continue;
        }
        float prevT = (k == 0) ? 0.0f : v2LineEndProg[k - 1];
        float curT  = v2LineEndProg[k];
        int wipeW = 0;
        if (progress <= prevT) {
          wipeW = 0;
        } else if (progress >= curT) {
          wipeW = v2LineW[k];
        } else {
          float lineSpan = curT - prevT;
          float localP = (lineSpan > 0.0001f) ? ((progress - prevT) / lineSpan) : 1.0f;
          wipeW = (int)(v2LineW[k] * localP + 0.5f);
        }
        setClipWipeWidth(v2Clips[k], wipeW);
      }
    }
    else if (activeLyricMode == MODE_BITMAP) {
      int wipeW = (int)(BMP_W * progress + 0.5f);
      if (!isRtlBitmap) {
        lv_obj_set_pos(lyric_wipe_clip1, 10, 3);
        setClipWipeWidth(lyric_wipe_clip1, wipeW);
        lv_obj_set_pos(img_bmp_bright, 0, 0);

        lv_obj_set_pos(v2_wipe_clip1, 10, 2);
        setClipWipeWidth(v2_wipe_clip1, wipeW);
        lv_obj_set_pos(img_v2_bmp_bright, 0, 0);
      } else {
        int offset = BMP_W - wipeW;
        lv_obj_set_pos(lyric_wipe_clip1, 10 + offset, 3);
        setClipWipeWidth(lyric_wipe_clip1, wipeW);
        lv_obj_set_pos(img_bmp_bright, -offset, 0);

        lv_obj_set_pos(v2_wipe_clip1, 10 + offset, 2);
        setClipWipeWidth(v2_wipe_clip1, wipeW);
        lv_obj_set_pos(img_v2_bmp_bright, -offset, 0);
      }
    }
  }

  if (currentViewMode == 0) {
    delay(1);
  }
}