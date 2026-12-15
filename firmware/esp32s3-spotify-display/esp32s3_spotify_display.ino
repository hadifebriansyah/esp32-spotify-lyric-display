#include <lvgl.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <math.h>

// Definisi pin sesuai susunan 7 kabel di breadboard
#define TFT_SCLK  12   // SCL (Kabel Oranye)
#define TFT_MOSI  11   // SDA (Kabel Kuning)
#define TFT_RST   18   // RST (Kabel Oranye)
#define TFT_DC    14   // DC  (Kabel Abu-abu)
#define TFT_CS    10   // CS  (Kabel Ungu)

Adafruit_ST7789 tft = Adafruit_ST7789(&SPI, TFT_CS, TFT_DC, TFT_RST);

static const uint16_t screenWidth  = 240;
static const uint16_t screenHeight = 320;

static lv_disp_draw_buf_t draw_buf;
static lv_color_t *buf1;

// Objek UI Utama
lv_obj_t *img_bg_cover;
lv_obj_t *img_spotify_logo;
lv_obj_t *cover_card;
lv_obj_t *img_main_cover;
lv_obj_t *lbl_title;
lv_obj_t *lbl_artist;

// Objek Pop-Up Pill Notifikasi Atas
lv_obj_t *toast_pill;
lv_obj_t *toast_dot;
lv_obj_t *lbl_toast;
bool toastVisible = false;
unsigned long toastHideAtMs = 0;

// Objek Zona Lirik & Ikon Nada Modern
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

// Deskriptor Gambar LVGL
lv_img_dsc_t main_art_dsc;
lv_img_dsc_t bg_art_dsc;
lv_img_dsc_t spotify_logo_dsc;
lv_img_dsc_t note_dim_dsc;
lv_img_dsc_t note_bright_dsc;
lv_img_dsc_t bmp_dim_dsc;
lv_img_dsc_t bmp_bright_dsc;

// Dimensi & Buffer Memori Efisien
static const int MAIN_W = 120;
static const int MAIN_H = 120;
static const int BG_W   = 240;
static const int BG_H   = 176;
static const int MAP_W  = 60;
static const int MAP_H  = 44;
static const int NOTE_W = 28;
static const int NOTE_H = 22;
static const int BMP_W  = 220;
static const int BMP_H  = 34;

uint16_t *mainPx           = NULL;
uint8_t  *bgCurRGB         = NULL; // Palet warna latar aktif (60x44x3)
uint8_t  *bgTgtRGB         = NULL; // Palet warna target lagu baru (60x44x3)
uint16_t *bgFramePx        = NULL;
uint16_t *logoPx           = NULL;
uint16_t *noteDimPx        = NULL;
uint16_t *noteBrightPx     = NULL;
uint16_t *lyricBmpDimPx    = NULL;
uint16_t *lyricBmpBrightPx = NULL;

float wavePhase1 = 0.0f;
float wavePhase2 = 0.0f;
unsigned long lastWaveUpdateMs = 0;
bool bgColorMorphing = false;

// Mode Tampilan Lirik Aktif
enum LyricMode {
  MODE_TEXT_1LINE,
  MODE_TEXT_2LINE,
  MODE_NOTE_PROG,
  MODE_NOTE_STATIC,
  MODE_BITMAP
};
LyricMode activeLyricMode = MODE_NOTE_STATIC;
bool isRtlBitmap = false;

// Variabel Sinkronisasi Real-Time
bool isPlaying = false;
uint32_t songPosMs = 0;
uint32_t totalSongMs = 180000;
uint32_t lyricStartMs = 0;
uint32_t lyricEndMs = 0;
String currentLyricRaw = "";
int currentTextWidth = 0;
bool hasSyncedLyric = false;

unsigned long lastLoopMs = 0;
int lastDisplayedSec = -1;

// Buffer Penerima Serial
static const uint32_t MAX_PAYLOAD = 29000;
uint8_t *rxPayload = NULL;
uint8_t rxState = 0;
uint8_t rxType = 0;
uint16_t rxLen = 0;
uint16_t rxIdx = 0;

void* allocMem(size_t bytes) {
  if (psramFound()) {
    void *p = ps_malloc(bytes);
    if (p) return p;
  }
  return malloc(bytes);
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

// Interpolasi halus warna latar belakang saat lagu berganti (Color Morphing)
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

// Merender 1 frame gelombang gradasi hitam lembut (Ambient Wave)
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

// Menggambar Logo Spotify Asli (18x18 px, 4x4 Anti-Aliased)
void updateSpotifyLogo() {
  const int sz = 18;
  const int posX = 14, posY = 6;
  if (!logoPx || !bgTgtRGB) return;

  const float cx = (sz - 1) * 0.5f;
  const float cy = (sz - 1) * 0.5f;
  const float radius = 8.2f;
  const float tilt = 0.14f;
  const float cosT = cosf(tilt);
  const float sinT = sinf(tilt);

  for (int y = 0; y < sz; y++) {
    for (int x = 0; x < sz; x++) {
      int mapIdx = (((posY + y) >> 2) * MAP_W + ((posX + x) >> 2)) * 3;
      uint8_t bgR = (uint8_t)(bgTgtRGB[mapIdx] * 0.46f + 18 * 0.54f);
      uint8_t bgG = (uint8_t)(bgTgtRGB[mapIdx + 1] * 0.46f + 18 * 0.54f);
      uint8_t bgB = (uint8_t)(bgTgtRGB[mapIdx + 2] * 0.46f + 18 * 0.54f);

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
      logoPx[y * sz + x] = lv_color_make((uint8_t)(accR / 16.0f), (uint8_t)(accG / 16.0f), (uint8_t)(accB / 16.0f)).full;
    }
  }

  spotify_logo_dsc.header.always_zero = 0;
  spotify_logo_dsc.header.w = sz;
  spotify_logo_dsc.header.h = sz;
  spotify_logo_dsc.data_size = sz * sz * 2;
  spotify_logo_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
  spotify_logo_dsc.data = (const uint8_t *)logoPx;
}

// Membuat Ikon Nada Instrumental Modern (Beamed Eighth Note 28x22, Anti-Aliased)
void generateModernNoteIcons() {
  noteDimPx    = (uint16_t *)allocMem(NOTE_W * NOTE_H * sizeof(uint16_t));
  noteBrightPx = (uint16_t *)allocMem(NOTE_W * NOTE_H * sizeof(uint16_t));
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
      uint8_t dr = (uint8_t)(18 + (110 - 18) * cov);
      uint8_t dg = (uint8_t)(18 + (110 - 18) * cov);
      uint8_t db = (uint8_t)(18 + (110 - 18) * cov);
      noteDimPx[y * NOTE_W + x] = lv_color_make(dr, dg, db).full;

      uint8_t br = (uint8_t)(18 + (255 - 18) * cov);
      uint8_t bg = (uint8_t)(18 + (255 - 18) * cov);
      uint8_t bb = (uint8_t)(18 + (255 - 18) * cov);
      noteBrightPx[y * NOTE_W + x] = lv_color_make(br, bg, bb).full;
    }
  }

  note_dim_dsc.header.always_zero = 0;
  note_dim_dsc.header.w = NOTE_W;
  note_dim_dsc.header.h = NOTE_H;
  note_dim_dsc.data_size = NOTE_W * NOTE_H * 2;
  note_dim_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
  note_dim_dsc.data = (const uint8_t *)noteDimPx;

  note_bright_dsc.header.always_zero = 0;
  note_bright_dsc.header.w = NOTE_W;
  note_bright_dsc.header.h = NOTE_H;
  note_bright_dsc.data_size = NOTE_W * NOTE_H * 2;
  note_bright_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
  note_bright_dsc.data = (const uint8_t *)noteBrightPx;
}

void initAllBuffers() {
  mainPx           = (uint16_t *)allocMem(MAIN_W * MAIN_H * sizeof(uint16_t));
  bgCurRGB         = (uint8_t  *)allocMem(MAP_W * MAP_H * 3);
  bgTgtRGB         = (uint8_t  *)allocMem(MAP_W * MAP_H * 3);
  bgFramePx        = (uint16_t *)allocMem(BG_W * BG_H * sizeof(uint16_t));
  logoPx           = (uint16_t *)allocMem(18 * 18 * sizeof(uint16_t));
  lyricBmpDimPx    = (uint16_t *)allocMem(BMP_W * BMP_H * sizeof(uint16_t));
  lyricBmpBrightPx = (uint16_t *)allocMem(BMP_W * BMP_H * sizeof(uint16_t));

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
    memset(lyricBmpDimPx, 0, BMP_W * BMP_H * 2);
    memset(lyricBmpBrightPx, 0, BMP_W * BMP_H * 2);
    bmp_dim_dsc.header.always_zero = 0;
    bmp_dim_dsc.header.w = BMP_W;
    bmp_dim_dsc.header.h = BMP_H;
    bmp_dim_dsc.data_size = BMP_W * BMP_H * 2;
    bmp_dim_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    bmp_dim_dsc.data = (const uint8_t *)lyricBmpDimPx;

    bmp_bright_dsc.header.always_zero = 0;
    bmp_bright_dsc.header.w = BMP_W;
    bmp_bright_dsc.header.h = BMP_H;
    bmp_bright_dsc.data_size = BMP_W * BMP_H * 2;
    bmp_bright_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    bmp_bright_dsc.data = (const uint8_t *)lyricBmpBrightPx;
  }

  generateModernNoteIcons();
  updateSpotifyLogo();
}

// === ANIMASI POP-UP PILL NOTIFIKASI ATAS ===
void anim_toast_y_cb(void *var, int32_t v) { lv_obj_set_y((lv_obj_t *)var, v); }
void anim_toast_opa_cb(void *var, int32_t v) { lv_obj_set_style_opa((lv_obj_t *)var, v, 0); }

void showTopToast(const char *msg, uint32_t dotHex) {
  if (!toast_pill || !lbl_toast) return;
  lv_label_set_text(lbl_toast, msg);
  lv_obj_set_style_bg_color(toast_dot, lv_color_hex(dotHex), 0);
  lv_obj_update_layout(toast_pill);
  lv_obj_align(toast_pill, LV_ALIGN_TOP_MID, 0, 6);

  toastVisible = true;
  toastHideAtMs = millis() + 1650;

  lv_anim_t a_y;
  lv_anim_init(&a_y);
  lv_anim_set_var(&a_y, toast_pill);
  lv_anim_set_values(&a_y, -22, 6);
  lv_anim_set_time(&a_y, 220);
  lv_anim_set_path_cb(&a_y, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a_y, anim_toast_y_cb);
  lv_anim_start(&a_y);

  lv_anim_t a_opa;
  lv_anim_init(&a_opa);
  lv_anim_set_var(&a_opa, toast_pill);
  lv_anim_set_values(&a_opa, LV_OPA_TRANSP, LV_OPA_COVER);
  lv_anim_set_time(&a_opa, 200);
  lv_anim_set_exec_cb(&a_opa, anim_toast_opa_cb);
  lv_anim_start(&a_opa);
}

void hideTopToast() {
  if (!toastVisible) return;
  toastVisible = false;

  lv_anim_t a_y;
  lv_anim_init(&a_y);
  lv_anim_set_var(&a_y, toast_pill);
  lv_anim_set_values(&a_y, 6, -22);
  lv_anim_set_time(&a_y, 220);
  lv_anim_set_path_cb(&a_y, lv_anim_path_ease_in);
  lv_anim_set_exec_cb(&a_y, anim_toast_y_cb);
  lv_anim_start(&a_y);

  lv_anim_t a_opa;
  lv_anim_init(&a_opa);
  lv_anim_set_var(&a_opa, toast_pill);
  lv_anim_set_values(&a_opa, LV_OPA_COVER, LV_OPA_TRANSP);
  lv_anim_set_time(&a_opa, 200);
  lv_anim_set_exec_cb(&a_opa, anim_toast_opa_cb);
  lv_anim_start(&a_opa);
}

// === ANIMASI TRANSISI PERPINDAHAN LAGU ===
void anim_obj_opa_cb(void *var, int32_t v) { lv_obj_set_style_opa((lv_obj_t *)var, v, 0); }
void anim_title_x_cb(void *var, int32_t v) { lv_obj_set_x((lv_obj_t *)var, v); }

void triggerTrackChangeTransition() {
  lv_anim_t a_tx;
  lv_anim_init(&a_tx);
  lv_anim_set_var(&a_tx, lbl_title);
  lv_anim_set_values(&a_tx, 24, 16);
  lv_anim_set_time(&a_tx, 280);
  lv_anim_set_path_cb(&a_tx, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a_tx, anim_title_x_cb);
  lv_anim_start(&a_tx);

  lv_anim_t a_to;
  lv_anim_init(&a_to);
  lv_anim_set_var(&a_to, lbl_title);
  lv_anim_set_values(&a_to, LV_OPA_30, LV_OPA_COVER);
  lv_anim_set_time(&a_to, 280);
  lv_anim_set_exec_cb(&a_to, anim_obj_opa_cb);
  lv_anim_start(&a_to);

  lv_anim_t a_ao;
  lv_anim_init(&a_ao);
  lv_anim_set_var(&a_ao, lbl_artist);
  lv_anim_set_values(&a_ao, LV_OPA_20, LV_OPA_COVER);
  lv_anim_set_time(&a_ao, 320);
  lv_anim_set_exec_cb(&a_ao, anim_obj_opa_cb);
  lv_anim_start(&a_ao);
}

// === PENGATURAN TAMPILAN LIRIK & IKON NADA MODERN ===
void anim_lyric_y_cb(void *var, int32_t v) { lv_obj_set_y((lv_obj_t *)var, v); }

void hideAllLyricElements() {
  lv_obj_add_flag(lbl_lyric_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(lbl_lyric_bold1_a, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(lbl_lyric_bold1_b, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_note_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_note_bright, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_bmp_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(img_bmp_bright, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_width(lyric_wipe_clip1, 0);
  lv_obj_set_width(lyric_wipe_clip2, 0);
}

void triggerLyricStageEnter() {
  lv_anim_t a_y;
  lv_anim_init(&a_y);
  lv_anim_set_var(&a_y, lyric_stage);
  lv_anim_set_values(&a_y, 202, 196);
  lv_anim_set_time(&a_y, 220);
  lv_anim_set_path_cb(&a_y, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a_y, anim_lyric_y_cb);
  lv_anim_start(&a_y);

  lv_anim_t a_opa;
  lv_anim_init(&a_opa);
  lv_anim_set_var(&a_opa, lyric_stage);
  lv_anim_set_values(&a_opa, LV_OPA_30, LV_OPA_COVER);
  lv_anim_set_time(&a_opa, 220);
  lv_anim_set_exec_cb(&a_opa, anim_obj_opa_cb);
  lv_anim_start(&a_opa);
}

void setLyricLineSmooth(const char *rawText, bool synced) {
  hideAllLyricElements();

  // 1. Mode Instrumental: Ikon Nada Modern + Efek Progresif
  if (strcmp(rawText, "__INST__") == 0) {
    activeLyricMode = MODE_NOTE_PROG;
    currentTextWidth = NOTE_W;
    int startX = (240 - NOTE_W) / 2;
    int yOff = 8;

    lv_obj_clear_flag(img_note_dim, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(img_note_dim, startX, yOff);

    lv_obj_clear_flag(img_note_bright, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(img_note_bright, 0, 0);

    lv_obj_set_pos(lyric_wipe_clip1, startX, yOff);
    lv_obj_set_height(lyric_wipe_clip1, NOTE_H);
    lv_obj_set_width(lyric_wipe_clip1, 0);

    triggerLyricStageEnter();
    return;
  }

  // 2. Mode Lagu Tanpa Lirik Sinkron: Ikon Nada Modern Tenang
  if (strcmp(rawText, "__NOLYR__") == 0 || strlen(rawText) == 0) {
    activeLyricMode = MODE_NOTE_STATIC;
    currentTextWidth = NOTE_W;
    int startX = (240 - NOTE_W) / 2;
    int yOff = 8;

    lv_obj_clear_flag(img_note_bright, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(img_note_bright, 0, 0);
    lv_obj_set_pos(lyric_wipe_clip1, startX, yOff);
    lv_obj_set_height(lyric_wipe_clip1, NOTE_H);
    lv_obj_set_width(lyric_wipe_clip1, NOTE_W);

    triggerLyricStageEnter();
    return;
  }

  // 3. Mode Teks Latin (1 Baris atau 2 Baris Auto-Wrap)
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

  if (singleSize.x <= 214) {
    activeLyricMode = MODE_TEXT_1LINE;
    currentTextWidth = singleSize.x + 2;
    int startX = (240 - currentTextWidth) / 2;
    if (startX < 10) startX = 10;
    int yOff = 10;

    lv_label_set_long_mode(lbl_lyric_dim, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_lyric_dim, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(lbl_lyric_dim, font, 0);
    lv_obj_set_style_text_align(lbl_lyric_dim, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(lbl_lyric_dim, rawText);
    lv_obj_set_pos(lbl_lyric_dim, startX, yOff);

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

    lv_obj_set_pos(lyric_wipe_clip1, startX, yOff);
    lv_obj_set_height(lyric_wipe_clip1, 22);
    lv_obj_set_width(lyric_wipe_clip1, synced ? 0 : currentTextWidth);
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
    lv_obj_set_pos(lbl_lyric_bold2_a, 0, -15);
    lv_obj_set_pos(lbl_lyric_bold2_b, 1, -15);

    lv_obj_set_pos(lyric_wipe_clip1, startX, 2);
    lv_obj_set_height(lyric_wipe_clip1, 15);
    lv_obj_set_width(lyric_wipe_clip1, synced ? 0 : boxW);

    lv_obj_set_pos(lyric_wipe_clip2, startX, 17);
    lv_obj_set_height(lyric_wipe_clip2, 22);
    lv_obj_set_width(lyric_wipe_clip2, synced ? 0 : boxW);
  }

  triggerLyricStageEnter();
}

// 4. Mode Bitmap Lirik Multibahasa (Arab, Jepang, Cina, Korea)
void setLyricBitmap(const uint8_t *alphaData, bool rtl) {
  if (!lyricBmpDimPx || !lyricBmpBrightPx) return;
  const int totalPx = BMP_W * BMP_H;

  for (int i = 0; i < totalPx; i++) {
    uint8_t a = alphaData[i];
    uint8_t dr = (uint8_t)(18 + ((110 - 18) * a) / 255);
    lyricBmpDimPx[i] = lv_color_make(dr, dr, dr).full;

    uint8_t br = (uint8_t)(18 + ((255 - 18) * a) / 255);
    lyricBmpBrightPx[i] = lv_color_make(br, br, br).full;
  }

  hideAllLyricElements();
  activeLyricMode = MODE_BITMAP;
  isRtlBitmap = rtl;
  currentTextWidth = BMP_W;

  lv_obj_clear_flag(img_bmp_dim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_pos(img_bmp_dim, 10, 3);
  lv_obj_invalidate(img_bmp_dim);

  lv_obj_clear_flag(img_bmp_bright, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_pos(img_bmp_bright, 0, 0);
  lv_obj_invalidate(img_bmp_bright);

  lv_obj_set_pos(lyric_wipe_clip1, 10, 3);
  lv_obj_set_height(lyric_wipe_clip1, BMP_H);
  lv_obj_set_width(lyric_wipe_clip1, 0);

  triggerLyricStageEnter();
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

void handleIncomingPacket(uint8_t type, const uint8_t *data, uint16_t len) {
  if (type == 0x01) {
    // Info Lagu Baru
    String msg = String((const char *)data).substring(0, len);
    String title = getField(msg, 0);
    String artist = getField(msg, 1);
    uint32_t dur = (uint32_t)getField(msg, 2).toInt();
    bool playing = (getField(msg, 3).toInt() == 1);

    if (dur < 1000) dur = 1000;
    totalSongMs = dur;
    isPlaying = playing;

    lv_label_set_text(lbl_title, title.c_str());
    lv_label_set_text(lbl_artist, artist.c_str());
    lv_bar_set_range(bar_progress, 0, totalSongMs);

    int totSec = totalSongMs / 1000;
    char totBuf[12];
    sprintf(totBuf, "%d:%02d", totSec / 60, totSec % 60);
    lv_label_set_text(lbl_time_tot, totBuf);

    lv_label_set_text(lbl_play_icon, isPlaying ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    triggerTrackChangeTransition();
  }
  else if (type == 0x02) {
    // Sinkronisasi Waktu & Lirik
    String msg = String((const char *)data).substring(0, len);
    songPosMs = (uint32_t)getField(msg, 0).toInt();
    bool playing = (getField(msg, 1).toInt() == 1);
    uint32_t lStart = (uint32_t)getField(msg, 2).toInt();
    uint32_t lEnd = (uint32_t)getField(msg, 3).toInt();
    String lText = getField(msg, 4);

    if (playing != isPlaying) {
      isPlaying = playing;
      lv_label_set_text(lbl_play_icon, isPlaying ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    }

    lyricStartMs = lStart;
    lyricEndMs = lEnd;
    hasSyncedLyric = (lEnd > lStart);

    // Jika lText == "__BMP__", tampilan lirik diurus oleh paket 0x05
    if (lText != "__BMP__" && lText != currentLyricRaw) {
      currentLyricRaw = lText;
      setLyricLineSmooth(currentLyricRaw.c_str(), hasSyncedLyric);
    }
  }
  else if (type == 0x03 && len == MAIN_W * MAIN_H * 2) {
    // Cover Utama 120x120 dengan animasi fade-in lembut
    if (mainPx) {
      memcpy(mainPx, data, len);
      lv_obj_invalidate(img_main_cover);

      lv_anim_t a_cov;
      lv_anim_init(&a_cov);
      lv_anim_set_var(&a_cov, img_main_cover);
      lv_anim_set_values(&a_cov, LV_OPA_30, LV_OPA_COVER);
      lv_anim_set_time(&a_cov, 260);
      lv_anim_set_exec_cb(&a_cov, anim_obj_opa_cb);
      lv_anim_start(&a_cov);
    }
  }
  else if (type == 0x04 && len == MAP_W * MAP_H * 3) {
    // Palet warna baru -> aktifkan Color Morphing bertahap pada Ambient Wave
    if (bgTgtRGB) {
      memcpy(bgTgtRGB, data, len);
      bgColorMorphing = true;
      updateSpotifyLogo();
      if (img_spotify_logo) lv_obj_invalidate(img_spotify_logo);
    }
  }
  else if (type == 0x05 && len == (1 + BMP_W * BMP_H)) {
    // Bitmap Lirik Multibahasa (Arab / Jepang / Cina / Korea)
    currentLyricRaw = "__BMP__";
    bool rtl = (data[0] == 1);
    setLyricBitmap(data + 1, rtl);
  }
  else if (type == 0x06) {
    // Notifikasi Pop-Up Pill di Atas Layar
    String msg = String((const char *)data).substring(0, len);
    uint32_t dotColor = 0x1DB954;
    if (msg.indexOf("Pause") >= 0) dotColor = 0xB3B3B3;
    showTopToast(msg.c_str(), dotColor);
  }
}

void pollSerialProtocol() {
  if (!rxPayload) return;

  while (Serial.available() > 0) {
    uint8_t b = (uint8_t)Serial.read();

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
          rxPayload[rxIdx] = 0;
          handleIncomingPacket(rxType, rxPayload, rxLen);
          rxState = 0;
        }
        break;
    }
  }
}

void buildSpotifyUI() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x121212), 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  // 1. LAYER BELAKANG: Cover Redup dengan Gelombang Gradasi Hitam
  img_bg_cover = lv_img_create(scr);
  lv_img_set_src(img_bg_cover, &bg_art_dsc);
  lv_obj_align(img_bg_cover, LV_ALIGN_TOP_MID, 0, 0);

  // LOGO SPOTIFY ASLI DI POJOK KIRI ATAS
  img_spotify_logo = lv_img_create(scr);
  lv_img_set_src(img_spotify_logo, &spotify_logo_dsc);
  lv_obj_set_pos(img_spotify_logo, 14, 6);

  lv_obj_t *lbl_spot = lv_label_create(scr);
  lv_label_set_text(lbl_spot, "Spotify");
  lv_obj_set_style_text_color(lbl_spot, lv_color_white(), 0);
  lv_obj_set_style_text_opa(lbl_spot, LV_OPA_90, 0);
  lv_obj_set_style_text_font(lbl_spot, &lv_font_montserrat_12, 0);
  lv_obj_set_pos(lbl_spot, 36, 8);

  // 2. LAYER DEPAN: Cover Album Utama Tajam (Sudut Rounded)
  cover_card = lv_obj_create(scr);
  lv_obj_set_size(cover_card, 120, 120);
  lv_obj_align(cover_card, LV_ALIGN_TOP_MID, 0, 28);
  lv_obj_set_style_radius(cover_card, 10, 0);
  lv_obj_set_style_border_width(cover_card, 0, 0);
  lv_obj_set_style_pad_all(cover_card, 0, 0);
  lv_obj_set_style_bg_opa(cover_card, LV_OPA_TRANSP, 0);
  lv_obj_set_style_clip_corner(cover_card, true, 0);
  lv_obj_clear_flag(cover_card, LV_OBJ_FLAG_SCROLLABLE);

  img_main_cover = lv_img_create(cover_card);
  lv_img_set_src(img_main_cover, &main_art_dsc);
  lv_obj_center(img_main_cover);

  // 3. JUDUL LAGU, ARTIS & IKON CENTANG HIJAU
  lbl_title = lv_label_create(scr);
  lv_label_set_text(lbl_title, "Spotify Connect");
  lv_label_set_long_mode(lbl_title, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_width(lbl_title, 180);
  lv_obj_set_style_text_color(lbl_title, lv_color_white(), 0);
  lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_18, 0);
  lv_obj_align(lbl_title, LV_ALIGN_TOP_LEFT, 16, 158);

  lbl_artist = lv_label_create(scr);
  lv_label_set_text(lbl_artist, "Lenovo LOQ");
  lv_obj_set_style_text_color(lbl_artist, lv_color_hex(0xB3B3B3), 0);
  lv_obj_set_style_text_font(lbl_artist, &lv_font_montserrat_12, 0);
  lv_obj_align(lbl_artist, LV_ALIGN_TOP_LEFT, 16, 180);

  lv_obj_t *lbl_liked = lv_label_create(scr);
  lv_label_set_text(lbl_liked, LV_SYMBOL_OK);
  lv_obj_set_style_text_color(lbl_liked, lv_color_hex(0x1DB954), 0);
  lv_obj_set_style_text_font(lbl_liked, &lv_font_montserrat_16, 0);
  lv_obj_align(lbl_liked, LV_ALIGN_TOP_RIGHT, -16, 166);

  // 4. ZONA LIRIK MENGALIR (Teks Latin + Ikon Nada Modern + Bitmap Multibahasa)
  lyric_stage = lv_obj_create(scr);
  lv_obj_set_size(lyric_stage, 240, 40);
  lv_obj_set_pos(lyric_stage, 0, 196);
  lv_obj_set_style_bg_opa(lyric_stage, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(lyric_stage, 0, 0);
  lv_obj_set_style_pad_all(lyric_stage, 0, 0);
  lv_obj_clear_flag(lyric_stage, LV_OBJ_FLAG_SCROLLABLE);

  // Layer Dasar Redup
  lbl_lyric_dim = lv_label_create(lyric_stage);
  lv_obj_set_style_text_color(lbl_lyric_dim, lv_color_hex(0x6E6E6E), 0);
  lv_obj_set_style_text_font(lbl_lyric_dim, &lv_font_montserrat_14, 0);

  img_note_dim = lv_img_create(lyric_stage);
  lv_img_set_src(img_note_dim, &note_dim_dsc);

  img_bmp_dim = lv_img_create(lyric_stage);
  lv_img_set_src(img_bmp_dim, &bmp_dim_dsc);

  // Clip 1 (Baris 1 / Ikon Nada / Bitmap Multibahasa)
  lyric_wipe_clip1 = lv_obj_create(lyric_stage);
  lv_obj_set_size(lyric_wipe_clip1, 0, 22);
  lv_obj_set_style_bg_opa(lyric_wipe_clip1, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(lyric_wipe_clip1, 0, 0);
  lv_obj_set_style_pad_all(lyric_wipe_clip1, 0, 0);
  lv_obj_clear_flag(lyric_wipe_clip1, LV_OBJ_FLAG_SCROLLABLE);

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

  // Clip 2 (Baris 2 saat lirik Latin panjang di-wrap)
  lyric_wipe_clip2 = lv_obj_create(lyric_stage);
  lv_obj_set_size(lyric_wipe_clip2, 0, 22);
  lv_obj_set_style_bg_opa(lyric_wipe_clip2, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(lyric_wipe_clip2, 0, 0);
  lv_obj_set_style_pad_all(lyric_wipe_clip2, 0, 0);
  lv_obj_clear_flag(lyric_wipe_clip2, LV_OBJ_FLAG_SCROLLABLE);

  lbl_lyric_bold2_a = lv_label_create(lyric_wipe_clip2);
  lv_obj_set_style_text_color(lbl_lyric_bold2_a, lv_color_white(), 0);
  lv_obj_set_pos(lbl_lyric_bold2_a, 0, 0);

  lbl_lyric_bold2_b = lv_label_create(lyric_wipe_clip2);
  lv_obj_set_style_text_color(lbl_lyric_bold2_b, lv_color_white(), 0);
  lv_obj_set_pos(lbl_lyric_bold2_b, 1, 0);

  // 5. PROGRESS BAR & WAKTU DURASI
  bar_progress = lv_bar_create(scr);
  lv_obj_set_size(bar_progress, 208, 4);
  lv_obj_align(bar_progress, LV_ALIGN_TOP_MID, 0, 238);
  lv_bar_set_range(bar_progress, 0, totalSongMs);
  lv_bar_set_value(bar_progress, 0, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(bar_progress, lv_color_hex(0x404040), LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar_progress, lv_color_white(), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar_progress, 2, LV_PART_MAIN);
  lv_obj_set_style_radius(bar_progress, 2, LV_PART_INDICATOR);

  lbl_time_cur = lv_label_create(scr);
  lv_label_set_text(lbl_time_cur, "0:00");
  lv_obj_set_style_text_color(lbl_time_cur, lv_color_hex(0xA7A7A7), 0);
  lv_obj_set_style_text_font(lbl_time_cur, &lv_font_montserrat_12, 0);
  lv_obj_align(lbl_time_cur, LV_ALIGN_TOP_LEFT, 16, 246);

  lbl_time_tot = lv_label_create(scr);
  lv_label_set_text(lbl_time_tot, "0:00");
  lv_obj_set_style_text_color(lbl_time_tot, lv_color_hex(0xA7A7A7), 0);
  lv_obj_set_style_text_font(lbl_time_tot, &lv_font_montserrat_12, 0);
  lv_obj_align(lbl_time_tot, LV_ALIGN_TOP_RIGHT, -16, 246);

  // 6. DERETAN 5 TOMBOL KONTROL PAJANGAN ALA SPOTIFY
  int y_btn = 282;

  lv_obj_t *b_shuf = lv_label_create(scr);
  lv_label_set_text(b_shuf, LV_SYMBOL_SHUFFLE);
  lv_obj_set_style_text_color(b_shuf, lv_color_hex(0x1DB954), 0);
  lv_obj_set_style_text_font(b_shuf, &lv_font_montserrat_14, 0);
  lv_obj_align(b_shuf, LV_ALIGN_TOP_LEFT, 22, y_btn);

  lv_obj_t *b_prev = lv_label_create(scr);
  lv_label_set_text(b_prev, LV_SYMBOL_PREV);
  lv_obj_set_style_text_color(b_prev, lv_color_white(), 0);
  lv_obj_set_style_text_font(b_prev, &lv_font_montserrat_16, 0);
  lv_obj_align(b_prev, LV_ALIGN_TOP_LEFT, 65, y_btn - 1);

  lv_obj_t *btn_circle = lv_obj_create(scr);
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

  lv_obj_t *b_next = lv_label_create(scr);
  lv_label_set_text(b_next, LV_SYMBOL_NEXT);
  lv_obj_set_style_text_color(b_next, lv_color_white(), 0);
  lv_obj_set_style_text_font(b_next, &lv_font_montserrat_16, 0);
  lv_obj_align(b_next, LV_ALIGN_TOP_RIGHT, -65, y_btn - 1);

  lv_obj_t *b_rep = lv_label_create(scr);
  lv_label_set_text(b_rep, LV_SYMBOL_LOOP);
  lv_obj_set_style_text_color(b_rep, lv_color_hex(0xB3B3B3), 0);
  lv_obj_set_style_text_font(b_rep, &lv_font_montserrat_14, 0);
  lv_obj_align(b_rep, LV_ALIGN_TOP_RIGHT, -22, y_btn);

  // 7. POP-UP PILL NOTIFIKASI KECIL DI TEPI ATAS LAYAR (Dynamic Toast)
  toast_pill = lv_obj_create(scr);
  lv_obj_set_size(toast_pill, LV_SIZE_CONTENT, 20);
  lv_obj_align(toast_pill, LV_ALIGN_TOP_MID, 0, -22);
  lv_obj_set_style_radius(toast_pill, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(toast_pill, lv_color_hex(0x202020), 0);
  lv_obj_set_style_bg_opa(toast_pill, LV_OPA_90, 0);
  lv_obj_set_style_border_width(toast_pill, 1, 0);
  lv_obj_set_style_border_color(toast_pill, lv_color_hex(0x3A3A3A), 0);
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

  lbl_toast = lv_label_create(toast_pill);
  lv_label_set_text(lbl_toast, "Skipped");
  lv_obj_set_style_text_color(lbl_toast, lv_color_white(), 0);
  lv_obj_set_style_text_font(lbl_toast, &lv_font_montserrat_12, 0);

  currentLyricRaw = "__NOLYR__";
  setLyricLineSmooth(currentLyricRaw.c_str(), false);
}

void setup() {
  Serial.setRxBufferSize(32768);
  Serial.begin(921600);
  delay(200);

  rxPayload = (uint8_t *)allocMem(MAX_PAYLOAD + 4);

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.init(240, 320);
  tft.setSPISpeed(40000000);
  tft.setRotation(2);
  tft.fillScreen(ST77XX_BLACK);

  lv_init();

  buf1 = (lv_color_t *)malloc(screenWidth * 20 * sizeof(lv_color_t));
  lv_disp_draw_buf_init(&draw_buf, buf1, NULL, screenWidth * 20);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = screenWidth;
  disp_drv.ver_res = screenHeight;
  disp_drv.flush_cb = my_disp_flush;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  initAllBuffers();
  buildSpotifyUI();
  lastLoopMs = millis();
  lastWaveUpdateMs = lastLoopMs;
}

void loop() {
  pollSerialProtocol();

  unsigned long now = millis();
  uint32_t dt = now - lastLoopMs;
  lastLoopMs = now;

  lv_tick_inc(dt);
  lv_timer_handler();

  // Auto-hide pop-up pill setelah durasinya selesai
  if (toastVisible && now >= toastHideAtMs) {
    hideTopToast();
  }

  // Animasi gelombang gradasi hitam + Color Morphing (~28 FPS)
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

  if (isPlaying) {
    songPosMs += dt;
    if (songPosMs > totalSongMs) songPosMs = totalSongMs;
  }

  lv_bar_set_value(bar_progress, songPosMs, LV_ANIM_OFF);

  int curSec = songPosMs / 1000;
  if (curSec != lastDisplayedSec) {
    lastDisplayedSec = curSec;
    char timeBuf[12];
    sprintf(timeBuf, "%d:%02d", curSec / 60, curSec % 60);
    lv_label_set_text(lbl_time_cur, timeBuf);
  }

  // Sapuan Progresif (Teks Latin 1/2 Baris, Ikon Nada Modern, atau Bitmap Multibahasa)
  if (hasSyncedLyric && lyricEndMs > lyricStartMs && activeLyricMode != MODE_NOTE_STATIC) {
    float progress = (float)((int32_t)songPosMs - (int32_t)lyricStartMs) /
                     (float)(lyricEndMs - lyricStartMs);
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    if (activeLyricMode == MODE_TEXT_1LINE || activeLyricMode == MODE_NOTE_PROG) {
      int wipeW = (int)(currentTextWidth * progress);
      lv_obj_set_width(lyric_wipe_clip1, wipeW);
      lv_obj_set_width(lyric_wipe_clip2, 0);
    }
    else if (activeLyricMode == MODE_TEXT_2LINE) {
      if (progress < 0.5f) {
        float p1 = progress * 2.0f;
        lv_obj_set_width(lyric_wipe_clip1, (int)(currentTextWidth * p1));
        lv_obj_set_width(lyric_wipe_clip2, 0);
      } else {
        float p2 = (progress - 0.5f) * 2.0f;
        lv_obj_set_width(lyric_wipe_clip1, currentTextWidth);
        lv_obj_set_width(lyric_wipe_clip2, (int)(currentTextWidth * p2));
      }
    }
    else if (activeLyricMode == MODE_BITMAP) {
      int wipeW = (int)(BMP_W * progress);
      if (!isRtlBitmap) {
        lv_obj_set_pos(lyric_wipe_clip1, 10, 3);
        lv_obj_set_width(lyric_wipe_clip1, wipeW);
        lv_obj_set_pos(img_bmp_bright, 0, 0);
      } else {
        // Sapuan Kanan-ke-Kiri untuk lirik berbahasa Arab
        int offset = BMP_W - wipeW;
        lv_obj_set_pos(lyric_wipe_clip1, 10 + offset, 3);
        lv_obj_set_width(lyric_wipe_clip1, wipeW);
        lv_obj_set_pos(img_bmp_bright, -offset, 0);
      }
    }
  }

  delay(4);
}