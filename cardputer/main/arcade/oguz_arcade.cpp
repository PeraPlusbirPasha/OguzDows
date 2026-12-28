// ============================================================================
//  OguzDows rc83: AD-Arcade sarmal uygulamasi (bkz. oguz_arcade_common.h).
//  Canvas dogrudan heap'teki 240x135 RGB565 framebuffer'a cizer; LVGL
//  tarafindaki lv_canvas bu tamponu gosterir (sifir kopya). FB oyun baslarken
//  ayrilir, bitince birakilir (oturum kapilari icin kalici tutma yok).
// ============================================================================
#include "oguz_arcade_common.h"
#include "oguz_arcade.h"
#include "oguz_games_v3.h"
#include "oguz_input.h"
#include "esp_err.h"
extern "C" esp_err_t oguz_audio_beep(uint16_t freq_hz, uint16_t duration_ms);

#include "esp_log.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdlib.h>

// oguz_lvgl.c tarafindan saglanan 5x7 piksel font (0-9, A-Z; sutun-major)
extern "C" const uint8_t *oguz_px_font_glyph(int idx36);

// ------------------------------------------------------------------ globals
OgzCanvas canvas;
OgzM5 M5;
bool g_pwrIsC = false;
uint32_t g_rngState = 0x9E3779B9u;
bool g_rngSeeded = false;
int  g_bright = 4;
bool g_sound = true;
int  g_theme = 0;
bool g_music = false;
int  g_vol = 3;
int  g_diff = 1;
int  g_kbdX = 0, g_kbdY = 0;
bool g_noIntro = false, g_crt = false, g_invert = false, g_rainbow = false, g_fps = false;
bool g_unlockAll = false;
int  g_skin = 0;
int  g_ctrl = 2;
bool g_btnCtrl = false;
bool g_flip = false;
int  g_lang = 0;
int  g_sleepIdx = 4;
bool g_quit = false;
namespace fonts { IFont Font0{0}, Font2{2}, Font4{4}; }

// ------------------------------------------------------------------ canvas
static inline void px_put(int x, int y, uint16_t c) {
  if ((unsigned)x < 240u && (unsigned)y < 135u && canvas.fb) canvas.fb[y * 240 + x] = c;
}
void OgzCanvas::drawPixel(int x, int y, uint16_t c) { px_put(x, y, c); }
void OgzCanvas::fillRect(int x, int y, int w, int h, uint16_t c) {
  if (w <= 0 || h <= 0 || !fb) return;
  int x1 = x + w - 1, y1 = y + h - 1;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x1 > 239) x1 = 239;
  if (y1 > 134) y1 = 134;
  if (x1 < x || y1 < y) return;
  for (int yy = y; yy <= y1; ++yy) {
    uint16_t *row = fb + yy * 240;
    for (int xx = x; xx <= x1; ++xx) row[xx] = c;
  }
}
void OgzCanvas::drawRect(int x, int y, int w, int h, uint16_t c) {
  if (w <= 0 || h <= 0) return;
  drawFastHLine(x, y, w, c);
  drawFastHLine(x, y + h - 1, w, c);
  drawFastVLine(x, y, h, c);
  drawFastVLine(x + w - 1, y, h, c);
}
void OgzCanvas::fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
  if (w <= 0 || h <= 0 || !fb) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  if (r <= 0) { fillRect(x, y, w, h, c); return; }
  fillRect(x + r, y, w - 2 * r, h, c);
  fillRect(x, y + r, w, h - 2 * r, c);
  const int cx[2] = {x + r, x + w - 1 - r};
  const int cy[2] = {y + r, y + h - 1 - r};
  for (int yy = -r; yy <= r; ++yy)
    for (int xx = -r; xx <= r; ++xx) {
      if (xx * xx + yy * yy > r * r) continue;
      for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) px_put(cx[i] + xx, cy[j] + yy, c);
    }
}
void OgzCanvas::drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
  if (w <= 0 || h <= 0) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  if (r <= 0) { drawRect(x, y, w, h, c); return; }
  drawFastHLine(x + r, y, w - 2 * r, c);
  drawFastHLine(x + r, y + h - 1, w - 2 * r, c);
  drawFastVLine(x, y + r, h - 2 * r, c);
  drawFastVLine(x + w - 1, y + r, h - 2 * r, c);
  const int cx[2] = {x + r, x + w - 1 - r};
  const int cy[2] = {y + r, y + h - 1 - r};
  for (int dy = -r; dy <= r; ++dy)
    for (int dx = -r; dx <= r; ++dx) {
      const int d2 = dx * dx + dy * dy;
      if (d2 > r * r || d2 <= (r - 1) * (r - 1)) continue;
      for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) px_put(cx[i] + dx, cy[j] + dy, c);
    }
}
void OgzCanvas::fillCircle(int cx, int cy, int r, uint16_t c) {
  if (r < 0 || !fb) return;
  for (int yy = cy - r; yy <= cy + r; ++yy) {
    const int dy = yy - cy;
    int dx = r;
    while (dx * dx + dy * dy > r * r) --dx;
    drawFastHLine(cx - dx, yy, dx * 2 + 1, c);
  }
}
void OgzCanvas::drawCircle(int cx, int cy, int r, uint16_t c) {
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    px_put(cx + x, cy + y, c); px_put(cx + y, cy + x, c);
    px_put(cx - x, cy + y, c); px_put(cx - y, cy + x, c);
    px_put(cx - x, cy - y, c); px_put(cx - y, cy - x, c);
    px_put(cx + x, cy - y, c); px_put(cx + y, cy - x, c);
    ++y;
    if (err < 0) err += 2 * y + 1; else { --x; err += 2 * (y - x) + 1; }
  }
}
void OgzCanvas::drawLine(int x0, int y0, int x1, int y1, uint16_t c) {
  const int dx = x1 >= x0 ? x1 - x0 : x0 - x1;
  const int sx = x0 < x1 ? 1 : -1;
  const int dy = y1 >= y0 ? y0 - y1 : y1 - y0;
  const int sy = y0 < y1 ? 1 : -1;
  int err = dx + dy, x = x0, y = y0;
  for (;;) {
    px_put(x, y, c);
    if (x == x1 && y == y1) break;
    const int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x += sx; }
    if (e2 <= dx) { err += dx; y += sy; }
  }
}
void OgzCanvas::drawFastHLine(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
void OgzCanvas::drawFastVLine(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
void OgzCanvas::fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
  int ymin = y0 < y1 ? y0 : y1; if (y2 < ymin) ymin = y2;
  int ymax = y0 > y1 ? y0 : y1; if (y2 > ymax) ymax = y2;
  int xmin = x0 < x1 ? x0 : x1; if (x2 < xmin) xmin = x2;
  int xmax = x0 > x1 ? x0 : x1; if (x2 > xmax) xmax = x2;
  const int d = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2);
  if (!d) return;
  for (int yy = ymin; yy <= ymax; ++yy)
    for (int xx = xmin; xx <= xmax; ++xx) {
      const int w0 = (y1 - y2) * (xx - x2) + (x2 - x1) * (yy - y2);
      const int w1 = (y2 - y0) * (xx - x2) + (x0 - x2) * (yy - y2);
      const int w2 = d - w0 - w1;
      if ((w0 >= 0 && w1 >= 0 && w2 >= 0) || (w0 <= 0 && w1 <= 0 && w2 <= 0)) px_put(xx, yy, c);
    }
}
void OgzCanvas::drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
  drawLine(x0, y0, x1, y1, c); drawLine(x1, y1, x2, y2, c); drawLine(x2, y2, x0, y0, c);
}
void OgzCanvas::fillScreen(uint16_t c) { fillRect(0, 0, 240, 135, c); }
void OgzCanvas::pushImage(int x, int y, int w, int h, const uint16_t *data) {
  if (!data) return;
  for (int yy = 0; yy < h; ++yy)
    for (int xx = 0; xx < w; ++xx) px_put(x + xx, y + yy, data[yy * w + xx]);
}

// ------------------------------------------------------------------ font
// Noktalama glifleri (sutun-major, bit0 = ust sira) - harf/rakamlar lvgl'da.
static const uint8_t kPunct[][5] = {
  {0x00,0x00,0x00,0x00,0x00}, // space
  {0x00,0x00,0x7D,0x00,0x00}, // !
  {0x03,0x03,0x00,0x00,0x00}, // "
  {0x14,0x7F,0x14,0x7F,0x14}, // #
  {0x23,0x13,0x08,0x64,0x62}, // %
  {0x00,0x02,0x01,0x00,0x00}, // '
  {0x00,0x1C,0x22,0x41,0x00}, // (
  {0x00,0x41,0x22,0x1C,0x00}, // )
  {0x00,0x49,0x2A,0x49,0x00}, // *
  {0x08,0x08,0x7F,0x08,0x08}, // +
  {0x00,0x00,0x40,0x60,0x30}, // ,
  {0x00,0x00,0x08,0x00,0x00}, // -
  {0x00,0x00,0x40,0x00,0x00}, // .
  {0x00,0x00,0x44,0x00,0x00}, // :
  {0x00,0x00,0x44,0x20,0x10}, // ;
  {0x08,0x14,0x22,0x41,0x00}, // <
  {0x14,0x14,0x14,0x14,0x14}, // =
  {0x00,0x41,0x22,0x14,0x08}, // >
  {0x02,0x01,0x51,0x09,0x06}, // ?
  {0x20,0x10,0x08,0x04,0x02}, // /
  {0x7F,0x41,0x41,0x41,0x7F}, // [
  {0x02,0x04,0x08,0x10,0x20}, // backslash
  {0x7F,0x41,0x41,0x41,0x7F}, // ]
  {0x40,0x40,0x40,0x40,0x40}, // _
};
static const uint8_t *glyph_for(char ch) {
  if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
  if (ch >= '0' && ch <= '9') return oguz_px_font_glyph(ch - '0');
  if (ch >= 'A' && ch <= 'Z') return oguz_px_font_glyph(10 + (ch - 'A'));
  int idx = -1;
  switch (ch) {
    case '!': idx = 1; break;  case '"': idx = 2; break;  case '#': idx = 3; break;
    case '%': idx = 4; break;  case '\'': idx = 5; break; case '(': idx = 6; break;
    case ')': idx = 7; break;  case '*': idx = 8; break;  case '+': idx = 9; break;
    case ',': idx = 10; break; case '-': idx = 11; break; case '.': idx = 12; break;
    case ':': idx = 13; break; case ';': idx = 14; break; case '<': idx = 15; break;
    case '=': idx = 16; break; case '>': idx = 17; break; case '?': idx = 18; break;
    case '/': idx = 19; break; case '[': idx = 20; break; case '\\': idx = 21; break;
    case ']': idx = 22; break; case '_': idx = 23; break;
    default: return kPunct[0];
  }
  return kPunct[idx];
}
static int text_scale_of(const OgzCanvas &cv) {
  int sc = (int)(cv.textSizeF + 0.5f);
  return sc < 1 ? 1 : sc;
}
int OgzCanvas::drawString(const char *s, int x, int y) {
  if (!s || !fb) return 0;
  const int sc = text_scale_of(*this);
  const int adv = 6 * sc;
  int len = 0; while (s[len]) ++len;
  const int tw = len ? adv * len - sc : 0;
  const int th = 7 * sc;
  int ox = x, oy = y;
  switch (datum) {
    case top_center: case middle_center: case bottom_center: ox = x - tw / 2; break;
    case top_right: case middle_right: case bottom_right: ox = x - tw; break;
    default: break;
  }
  switch (datum) {
    case middle_left: case middle_center: case middle_right: oy = y - th / 2; break;
    case bottom_left: case bottom_center: case bottom_right: oy = y - th; break;
    default: break;
  }
  for (int i = 0; i < len; ++i) {
    const uint8_t *g = glyph_for(s[i]);
    if (g) {
      for (int cx = 0; cx < 5; ++cx) {
        const uint8_t bits = g[cx];
        if (!bits) continue;
        for (int cy = 0; cy < 7; ++cy)
          if (bits & (uint8_t)(1u << cy)) fillRect(ox + i * adv + cx * sc, oy + cy * sc, sc, sc, textColor);
      }
    }
  }
  return tw;
}
void txt(const char *s, int x, int y, const IFont *f, uint16_t col, textdatum_t d, float size) {
  // Orijinal semantige yakin olcek: Font2 -> size yuvarla; Font4 -> 2x; Font0 -> size.
  float sc = size;
  if (f == &fonts::Font2) { sc = (float)(int)(size + 0.5f); if (sc < 1) sc = 1; }
  else if (f == &fonts::Font4) { sc = size * 2.0f; }
  canvas.setFont(f); canvas.setTextSize(sc); canvas.setTextDatum(d); canvas.setTextColor(col);
  canvas.drawString(s, x, y);
  canvas.setTextSize(1.0f);
}
void txtO(const char *s, int x, int y, const IFont *f, uint16_t col, uint16_t outline, textdatum_t d, float size) {
  for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (dx || dy) txt(s, x + dx, y + dy, f, outline, d, size);
  txt(s, x, y, f, col, d, size);
}

// ------------------------------------------------------------------ tuslar
static void sample_button(OgzButton &b, bool now) { b.prev = b.cur; b.cur = now; }
void btnUpdate() {
  sample_button(M5.BtnA, oguz_input_nav_down(OGUZ_SHELL_KEY_ENTER) || oguz_input_char_down(' '));
  sample_button(M5.BtnB, oguz_input_char_down('b') || oguz_input_nav_down(OGUZ_SHELL_KEY_END));
  /* P = duraklat (orijinaldeki PWR). BACK (`) launcher'da cikis oldugu icin
   * oyun ici duraklatmayla cakistirilmadi. */
  const bool pwr = oguz_input_char_down('p');
  sample_button(M5.BtnPWR, pwr);
  sample_button(M5.BtnC, pwr);
}
void oguz_arcade_buttons_reset() {
  M5.BtnA = OgzButton(); M5.BtnB = OgzButton(); M5.BtnC = OgzButton(); M5.BtnPWR = OgzButton();
}
bool aIsLeft() { return false; }
const char *boardName() { return "Cardputer ADV"; }
bool bigUpright() { return false; }
void presentUpright() {}
int navStep() { return 0; }
void present(int, int) {} // FB dogrudan lv_canvas tamponu; tick invalidate eder
void oguz_arcade_delay(uint32_t ms) { if (ms) vTaskDelay(pdMS_TO_TICKS(ms)); }

static uint8_t *s_idx_buf = nullptr;
uint8_t *idxBuffer() {
  if (!s_idx_buf) s_idx_buf = (uint8_t *)malloc(240u * 135u);
  return s_idx_buf;
}

// ------------------------------------------------------------------ ses
void sfx(int freq, int ms, bool) {
  if (!g_sound || freq <= 0) return;
  if (freq < 40) freq = 40;
  if (freq > 4000) freq = 4000;
  if (ms < 10) ms = 10;
  if (ms > 500) ms = 500;
  (void)oguz_audio_beep((uint16_t)freq, (uint16_t)ms);
}

// ------------------------------------------------------------------ tilt
namespace ctrl {
float x() {
  float v = tilt::x();
  if (M5.BtnA.isPressed()) v += 1.0f;
  if (M5.BtnB.isPressed()) v -= 1.0f;
  return v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v);
}
} // namespace ctrl
namespace tilt {
void load() {}
bool valid() { return false; }
void startCalibration() {}
bool calibrating() { return false; }
void calibrationStep() {}
void update() {}
bool adapt() { return false; }
int posture() { return 1; }
void zero() {}
bool shaken() { return false; }
float x() {
  float v = 0;
  if (oguz_input_nav_down(OGUZ_SHELL_KEY_RIGHT) || oguz_input_char_down('d')) v += 1.0f;
  if (oguz_input_nav_down(OGUZ_SHELL_KEY_LEFT) || oguz_input_char_down('a')) v -= 1.0f;
  return v;
}
float y() { // + = yukari egim (snake/maze -tilt::y() ile ekran yonune cevirir)
  float v = 0;
  if (oguz_input_nav_down(OGUZ_SHELL_KEY_UP) || oguz_input_char_down('w')) v += 1.0f;
  if (oguz_input_nav_down(OGUZ_SHELL_KEY_DOWN) || oguz_input_char_down('s')) v -= 1.0f;
  return v;
}
} // namespace tilt

// ------------------------------------------------------------------ Preferences
bool Preferences::begin(const char *ns, bool readOnly) {
  end();
  nvs_handle_t h = 0;
  if (nvs_open(ns, readOnly ? NVS_READONLY : NVS_READWRITE, &h) != ESP_OK) { handle_ = 0; return false; }
  handle_ = (uintptr_t)h;
  return true;
}
void Preferences::end() {
  if (handle_) { nvs_close((nvs_handle_t)handle_); handle_ = 0; }
}
int32_t Preferences::getInt(const char *key, int32_t def) {
  if (!handle_) return def;
  int32_t v = def;
  return nvs_get_i32((nvs_handle_t)handle_, key, &v) == ESP_OK ? v : def;
}
bool Preferences::putInt(const char *key, int32_t value) {
  if (!handle_) return false;
  if (nvs_set_i32((nvs_handle_t)handle_, key, value) != ESP_OK) return false;
  return nvs_commit((nvs_handle_t)handle_) == ESP_OK;
}
uint32_t Preferences::getUInt(const char *key, uint32_t def) {
  if (!handle_) return def;
  uint32_t v = def;
  return nvs_get_u32((nvs_handle_t)handle_, key, &v) == ESP_OK ? v : def;
}
bool Preferences::putUInt(const char *key, uint32_t value) {
  if (!handle_) return false;
  if (nvs_set_u32((nvs_handle_t)handle_, key, value) != ESP_OK) return false;
  return nvs_commit((nvs_handle_t)handle_) == ESP_OK;
}
bool Preferences::getBool(const char *key, bool def) { return getInt(key, def ? 1 : 0) != 0; }
bool Preferences::putBool(const char *key, bool value) { return putInt(key, value ? 1 : 0); }
size_t Preferences::getString(const char *key, char *out, size_t cap) {
  if (!handle_ || !out || !cap) return 0;
  size_t n = cap;
  return nvs_get_str((nvs_handle_t)handle_, key, out, &n) == ESP_OK ? n : 0;
}
bool Preferences::putString(const char *key, const char *value) {
  if (!handle_ || !value) return false;
  if (nvs_set_str((nvs_handle_t)handle_, key, value) != ESP_OK) return false;
  return nvs_commit((nvs_handle_t)handle_) == ESP_OK;
}
void Preferences::clear() { if (handle_) { (void)nvs_erase_all((nvs_handle_t)handle_); (void)nvs_commit((nvs_handle_t)handle_); } }

// ------------------------------------------------------------------ ui kiti
namespace ui {
static void barTitle(const char *title, int cx, int y, uint16_t bar) {
  txt(title, cx, y + 1, &fonts::Font2, bar == P_B ? P_K : P_B, textdatum_t::middle_center, 0.75f);
}
void window(int x, int y, int w, int h, uint16_t bar, const char *title) {
  canvas.fillRect(x + 3, y + 3, w, h, P_K);
  canvas.fillRect(x, y, w, h, P_K);
  canvas.fillRect(x + 1, y + 1, w - 2, h - 2, P_L);
  canvas.fillRect(x + 2, y + 2, w - 4, h - 4, P_K);
  canvas.fillRect(x + 3, y + 3, w - 6, 16, bar);
  canvas.fillRect(x + 3, y + 3, w - 6, 1, P_B);
  canvas.fillRect(x + 3, y + 18, w - 6, 1, P_K);
  canvas.fillRect(x + 3, y + 19, w - 6, h - 22, P_B);
  canvas.fillRect(x + 3, y + h - 4, w - 6, 1, P_L);
  if (title && *title) barTitle(title, x + w / 2, y + 2, bar);
}
void button(int cx, int y, int w, const char *label, uint16_t col) {
  canvas.fillRect(cx - w / 2, y, w, 18, P_K);
  canvas.fillRect(cx - w / 2 + 1, y + 1, w - 2, 16, col);
  canvas.fillRect(cx - w / 2 + 1, y + 1, w - 2, 1, P_B);
  if (label) txt(label, cx, y + 5, &fonts::Font2, P_B, textdatum_t::top_center, 0.75f);
}
void star(int x, int y, int sc) {
  canvas.fillRect(x + 3 * sc, y, sc, 3 * sc, P_G);
  canvas.fillRect(x, y + 3 * sc, 9 * sc, sc, P_G);
  canvas.fillRect(x + 2 * sc, y + 2 * sc, 5 * sc, 5 * sc, P_G);
}
void skull(int x, int y, int sc) {
  canvas.fillRect(x + 2 * sc, y, 5 * sc, 6 * sc, P_B);
  canvas.fillRect(x + 3 * sc, y + 6 * sc, 3 * sc, 2 * sc, P_B);
  canvas.fillRect(x + 3 * sc, y + 2 * sc, sc, 2 * sc, P_K);
  canvas.fillRect(x + 5 * sc, y + 2 * sc, sc, 2 * sc, P_K);
  canvas.fillRect(x + 4 * sc, y + 5 * sc, sc, sc, P_K);
}
void crown(int x, int y, int sc) {
  canvas.fillRect(x, y + 3 * sc, 9 * sc, 4 * sc, P_G);
  canvas.fillRect(x, y + sc, 2 * sc, 3 * sc, P_G);
  canvas.fillRect(x + 4 * sc, y, sc, 2 * sc, P_G);
  canvas.fillRect(x + 7 * sc, y + sc, 2 * sc, 3 * sc, P_G);
}
void heart(int x, int y, int sc) {
  canvas.fillRect(x + sc, y, 2 * sc, 2 * sc, P_R);
  canvas.fillRect(x + 4 * sc, y, 2 * sc, 2 * sc, P_R);
  canvas.fillRect(x, y + sc, 7 * sc, 3 * sc, P_R);
  canvas.fillRect(x + sc, y + 4 * sc, 5 * sc, sc, P_R);
  canvas.fillRect(x + 2 * sc, y + 5 * sc, 3 * sc, sc, P_R);
  canvas.fillRect(x + 3 * sc, y + 6 * sc, sc, sc, P_R);
}
void coin(int x, int y, int sc) {
  canvas.fillCircle(x + 3 * sc, y + 3 * sc, 3 * sc, P_G);
  canvas.fillRect(x + 3 * sc, y + sc, sc, 4 * sc, P_B);
}
void gameOver(const char *title, uint32_t score, uint32_t best, bool record, const char *hint) {
  const int W = 192, H = 108, X = (SCR_W - W) / 2, Y = 13;
  window(X, Y, W, H, P_R, title);
  skull(X + 8, Y + 6, 1); skull(X + W - 17, Y + 6, 1);
  const int by = Y + 20;
  char b[24];
  txt("SKOR", SCR_W / 2, by + 1, &fonts::Font0, P_M, textdatum_t::top_center);
  snprintf(b, sizeof b, "%lu", (unsigned long)score);
  txt(b, SCR_W / 2 + 2, by + 11, &fonts::Font4, P_L, textdatum_t::top_center, 1.5f);
  txt(b, SCR_W / 2, by + 9, &fonts::Font4, P_K, textdatum_t::top_center, 1.5f);
  canvas.fillRect(X + 12, by + 42, W - 24, 1, P_L); canvas.fillRect(X + 12, by + 43, W - 24, 1, P_M);
  if (record && score > 0) {
    const bool on = (millis() / 350) & 1;
    canvas.fillRect(X + 20, by + 47, W - 40, 15, P_K); canvas.fillRect(X + 21, by + 48, W - 42, 13, on ? P_G : P_B);
    txt("YENI REKOR!", SCR_W / 2, by + 48, &fonts::Font2, P_K, textdatum_t::top_center);
    star(X + 8, by + 49, 1); star(X + W - 17, by + 49, 1);
  } else {
    crown(SCR_W / 2 - 42, by + 50, 1);
    snprintf(b, sizeof b, "REKOR %lu", (unsigned long)best);
    txt(b, SCR_W / 2 - 26, by + 47, &fonts::Font2, P_D, textdatum_t::top_left);
  }
  button(SCR_W / 2, Y + H - 21, 120, hint ? hint : "SPACE: TEKRAR", P_R);
}
void pause() {
  const int W = 112, H = 54, X = (SCR_W - W) / 2, Y = 36;
  window(X, Y, W, H, P_M, "DURAKLATILDI");
  canvas.fillRect(X + 40, Y + 26, 6, 16, P_K); canvas.fillRect(X + 41, Y + 27, 4, 14, P_R);
  canvas.fillRect(X + 66, Y + 26, 6, 16, P_K); canvas.fillRect(X + 67, Y + 27, 4, 14, P_R);
}
void notice(const char *title, const char *l1, const char *l2, uint16_t bar) {
  const int H = l2 ? 72 : 56, Y = (SCR_H - H) / 2, W = 176, X = (SCR_W - W) / 2;
  window(X, Y, W, H, bar, title);
  if (l1) txt(l1, SCR_W / 2, Y + 24, &fonts::Font2, P_K, textdatum_t::top_center);
  if (l2) txt(l2, SCR_W / 2, Y + 44, &fonts::Font0, P_D, textdatum_t::top_center);
  star(X + 6, Y + 5, 1); star(X + W - 15, Y + 5, 1);
}
void popText(int cx, int y, const char *s, uint16_t col) {
  if (!s) return;
  txt(s, cx + 1, y + 1, &fonts::Font2, P_K, textdatum_t::top_center);
  txt(s, cx, y, &fonts::Font2, col, textdatum_t::top_center);
}
void art(int x, int y, const char *const *rows, int h, int sc, char from, uint16_t to) {
  for (int r = 0; r < h; ++r) {
    const char *row = rows ? rows[r] : nullptr;
    if (!row) continue;
    for (int c = 0; row[c]; ++c) {
      uint16_t col = 0;
      bool solid = true;
      switch (row[c]) {
        case 'K': col = P_K; break; case 'D': col = P_D; break; case 'M': col = P_M; break;
        case 'L': col = P_L; break; case 'B': col = P_B; break; case 'R': col = P_R; break;
        case 'G': col = P_G; break; case 'S': col = P_S; break;
        default: solid = false; break;
      }
      if (!solid) continue;
      if (from && row[c] == from) col = to;
      canvas.fillRect(x + c * sc, y + r * sc, sc, sc, col);
    }
  }
}
void night(int h) {
  for (int y = 0; y < h && y < SCR_H; ++y) {
    const int t = h > 0 ? y * 255 / h : 0;
    canvas.drawFastHLine(0, y, SCR_W, mixc(rgb(38, 24, 74), rgb(10, 14, 32), t));
  }
}
void tile(int x, int y, uint16_t c) {
  canvas.fillRoundRect(x, y, 64, 64, 6, P_D);
  canvas.drawRoundRect(x, y, 64, 64, 6, c);
}
void bg(int t) {
  canvas.fillScreen(P_D);
  const int off = ((t / 4) % 16 + 16) % 16;
  for (int y = 0; y < SCR_H; y += 16)
    for (int x = -off; x < SCR_W; x += 32) {
      canvas.fillRect(x, y, 16, 16, P_M);
      canvas.fillRect(x + 16, y + 16, 16, 16, P_M);
    }
}
void header(const char *title, uint16_t bar) {
  canvas.fillRect(0, 0, SCR_W, 20, bar);
  canvas.fillRect(0, 0, SCR_W, 1, P_B);
  if (title) txt(title, 4, 6, &fonts::Font2, P_B, textdatum_t::top_left);
}
void footer(const char *hint) {
  canvas.fillRect(0, SCR_H - 16, SCR_W, 16, P_K);
  if (hint) txt(hint, SCR_W / 2, SCR_H - 12, &fonts::Font0, P_L, textdatum_t::top_center);
}
void field(int x, int y, int w, const char *label, const char *value, bool sel) {
  canvas.fillRect(x, y, w, 18, sel ? P_B : P_K);
  canvas.fillRect(x + 1, y + 1, w - 2, 16, P_D);
  if (label) txt(label, x + 4, y + 1, &fonts::Font0, P_L, textdatum_t::top_left);
  if (value) txt(value, x + w - 4, y + 1, &fonts::Font0, P_B, textdatum_t::top_right);
}
} // namespace ui

// ------------------------------------------------------------------ trophy
namespace trophy {
static const char *const kNames[T_COUNT] = {
  "Dino", "Flap", "Meteors", "Maze", "Breakout", "Invaders", "Slalom", "Stack",
  "Racing", "Flight", "River", "Fish", "Tetris", "Snake", "Lander", "Ember",
  "Siege", "Pinball", "Ember2",
};
int total() { return 0; }
int medalAt(int, int) { return 0; }
const char *nameOf(int id) { return (id >= 0 && id < T_COUNT) ? kNames[id] : "?"; }
void banner() {}
void record(int id, uint32_t value) {
  if (id < 0 || id >= T_COUNT) return;
  nvs_handle_t h = 0;
  if (nvs_open("oguzarc", NVS_READWRITE, &h) != ESP_OK) return;
  char key[8];
  snprintf(key, sizeof key, "m%d", id);
  uint32_t best = 0;
  (void)nvs_get_u32(h, key, &best);
  if (value > best) { (void)nvs_set_u32(h, key, value); (void)nvs_commit(h); }
  nvs_close(h);
}
} // namespace trophy

namespace skin {
int count() { return 1; }
const char *name(int) { return "Klasik"; }
int need(int) { return 0; }
bool unlocked(int i) { return i <= 0; }
uint16_t c(int, uint16_t def) { return def; }
} // namespace skin

// diger stub'lar (orijinal common.h yuzeyi)
int themeCount() { return 1; }
const char *themeName(int) { return "Varsayilan"; }
void confetti() {}
void applyFx() {}
void applyRotation() {}
void applyBrightness() {}
void applyVolume() {}
void saveSettings() {}

// ------------------------------------------------------------------ kayit
namespace {
void (*const kBegin[6])() = { dino::begin, flap::begin, breakout::begin, maze::begin, stack::begin, snake::begin };
void (*const kLoop[6])()  = { dino::loop,  flap::loop,  breakout::loop,  maze::loop,  stack::loop,  snake::loop };
int s_slot = -1;
uint16_t *s_fb = nullptr;
} // namespace

extern "C" bool oguz_arcade_is_id(int v3_id) {
  return v3_id >= OGUZ_V3_GAME_ARCADE_FIRST && v3_id <= OGUZ_V3_GAME_SNAKE;
}
extern "C" bool oguz_arcade_begin(int v3_id) {
  if (!oguz_arcade_is_id(v3_id)) return false;
  if (!s_fb) {
    s_fb = (uint16_t *)malloc(240u * 135u * sizeof(uint16_t));
    if (!s_fb) return false;
  }
  if (!idxBuffer()) { oguz_arcade_stop(); return false; }
  canvas.fb = s_fb;
  canvas.fillScreen(0x0000);
  g_quit = false;
  oguz_arcade_buttons_reset();
  s_slot = v3_id - OGUZ_V3_GAME_ARCADE_FIRST;
  kBegin[s_slot]();
  return true;
}
extern "C" bool oguz_arcade_tick(void) {
  if (s_slot < 0 || !s_fb) return false;
  btnUpdate();
  kLoop[s_slot]();
  return !g_quit;
}
extern "C" void oguz_arcade_stop(void) {
  s_slot = -1;
  canvas.fb = nullptr;
  free(s_fb); s_fb = nullptr;
  free(s_idx_buf); s_idx_buf = nullptr;
  g_quit = false;
}
extern "C" uint16_t *oguz_arcade_fb(void) { return s_fb; }
