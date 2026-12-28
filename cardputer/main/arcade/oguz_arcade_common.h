// ============================================================================
//  OguzDows rc83: AD-Arcade (ADdevx) oyunlari icin Cardputer ADV sarmali.
//  Orijinal oyunlar M5Stack/M5GFX common.h yuzeyini kullanir; bu baslik ayni
//  isimlerin 240x135 RGB565 kucuk alt kumesini saglar:
//   - canvas      : dogrudan framebuffer'a cizim (present = kare sonu)
//   - M5.BtnA/B/PWR: klavye sanal tuslari (SPACE/ENTER, B/END, P)
//   - tilt::       : ok tuslari / WASD (egim yerine)
//   - Preferences : NVS
//   - sfx         : oguz_audio_beep
//  Oyun kaynaklarinin mantigi degistirilmedi (yalnizca #include + Turkce
//  metinler). Telif/metin notu: bkz. cardputer/README.md + THIRD_PARTY.md.
// ============================================================================
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "esp_random.h"
#include "esp_timer.h"

#define SCR_W   240
#define SCR_H   135
#define SCR_ROT 0
#define AD_VERSION "1.10.5-oguz"

// Arduino zaman uyumu
static inline uint32_t micros(void) { return (uint32_t)esp_timer_get_time(); }
static inline uint32_t millis(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
void oguz_arcade_delay(uint32_t ms);
static inline void delay(uint32_t ms) { oguz_arcade_delay(ms); }

// ----------------------------- temel yardimcilar -----------------------------
static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
extern uint32_t g_rngState; extern bool g_rngSeeded;
static inline uint32_t rawRand() { if (!g_rngSeeded) return esp_random(); uint32_t x = g_rngState; x ^= x << 13; x ^= x >> 17; x ^= x << 5; g_rngState = x; return x; }
static inline void seedRand(uint32_t s) { g_rngState = s ? s : 0x9E3779B9u; g_rngSeeded = true; }
static inline int rnd(int a, int b) { return a + (int)(rawRand() % (uint32_t)(b - a + 1)); }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
// 2 RGB565 rengin karisimi (t = 0..256)
static inline uint16_t mixc(uint16_t a, uint16_t b, int t) {
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31, br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)(((ar + (((br - ar) * t) >> 8)) << 11) | ((ag + (((bg - ag) * t) >> 8)) << 5) | (ab + (((bb - ab) * t) >> 8)));
}

// ----------------------------- fontlar + metin -----------------------------
struct IFont { int id; };
namespace fonts { extern IFont Font0, Font2, Font4; }
enum textdatum_t : int {
  top_left = 0, top_center, top_right,
  middle_left, middle_center, middle_right,
  bottom_left, bottom_center, bottom_right,
};

// ----------------------------- canvas (240x135) -----------------------------
class OgzCanvas {
public:
  uint16_t *fb = nullptr;
  int datum = top_left;
  float textSizeF = 1.0f;
  uint16_t textColor = 0xFFFF;
  const IFont *font = &fonts::Font0;
  void drawPixel(int x, int y, uint16_t c);
  void fillRect(int x, int y, int w, int h, uint16_t c);
  void drawRect(int x, int y, int w, int h, uint16_t c);
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c);
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c);
  void fillCircle(int cx, int cy, int r, uint16_t c);
  void drawCircle(int cx, int cy, int r, uint16_t c);
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c);
  void drawFastHLine(int x, int y, int w, uint16_t c);
  void drawFastVLine(int x, int y, int h, uint16_t c);
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c);
  void drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c);
  void fillScreen(uint16_t c);
  void pushImage(int x, int y, int w, int h, const uint16_t *data);
  int drawString(const char *s, int x, int y);
  void setFont(const IFont *f) { font = f; }
  void setTextSize(float s) { textSizeF = s < 0.25f ? 0.25f : s; }
  void setTextDatum(textdatum_t d) { datum = (int)d; }
  void setTextColor(uint16_t c) { textColor = c; }
  void setTextColor(uint16_t c, uint16_t) { textColor = c; }
  void *getBuffer() { return fb; }
  int width() const { return SCR_W; }
  int height() const { return SCR_H; }
};
extern OgzCanvas canvas;

// paylasilan pixel-art paleti (orijinal common.h ile ayni degerler)
#define P_K rgb(10, 14, 13)
#define P_D rgb(27, 41, 37)
#define P_M rgb(59, 82, 71)
#define P_L rgb(122, 147, 128)
#define P_B rgb(212, 222, 200)
#define P_R rgb(156, 46, 48)
#define P_G rgb(214, 162, 72)
#define P_S rgb(159, 224, 90)
static inline void pxBox(int x, int y, int w, int h, uint16_t c, uint16_t lt, uint16_t dk) {
  canvas.fillRect(x, y, w, h, P_K);
  if (w > 2 && h > 2) { canvas.fillRect(x + 1, y + 1, w - 2, h - 2, c); canvas.drawFastHLine(x + 1, y + 1, w - 2, lt); canvas.drawFastVLine(x + 1, y + 1, h - 2, lt); canvas.drawFastHLine(x + 1, y + h - 2, w - 2, dk); canvas.drawFastVLine(x + w - 2, y + 1, h - 2, dk); }
}
static inline void pxDisc(int cx, int cy, int r, uint16_t c, uint16_t lt, uint16_t dk) {
  canvas.fillCircle(cx, cy, r + 1, P_K); canvas.fillCircle(cx, cy, r, dk); canvas.fillCircle(cx - 1, cy - 1, r > 1 ? r - 1 : 1, c);
  if (r >= 3) canvas.fillRect(cx - r / 2 - 1, cy - r / 2 - 1, 2, 2, lt); else canvas.drawPixel(cx - 1, cy - 1, lt);
}

// TFT_* renkleri (M5GFX uyumu, oyunun kullandigi alt kume)
#define TFT_BLACK   0x0000
#define TFT_WHITE   0xFFFF
#define TFT_RED     0xF800
#define TFT_GREEN   0x07E0
#define TFT_BLUE    0x001F
#define TFT_YELLOW  0xFFE0
#define TFT_CYAN    0x07FF
#define TFT_MAGENTA 0xF81F
#define TFT_ORANGE  0xFD20
#define TFT_NAVY    0x000F
#define TFT_MAROON  0x7800
#define TFT_PURPLE  0x780F
#define TFT_OLIVE   0x7BE0
#define TFT_SILVER  0xC618
#define TFT_GRAY    0x8410
#define TFT_DARKGREY 0x39E7
#define TFT_LIGHTGREY 0xC618

// metin: font + renk + hizalama tek cagri (orijinal txt/txtO semantiği)
void txt(const char *s, int x, int y, const IFont *f, uint16_t col,
         textdatum_t d = textdatum_t::top_left, float size = 1.0f);
void txtO(const char *s, int x, int y, const IFont *f, uint16_t col, uint16_t outline,
          textdatum_t d = textdatum_t::top_left, float size = 1.0f);

// ----------------------------- sanal tuslar / M5 -----------------------------
struct OgzButton {
  bool cur = false, prev = false;
  bool isPressed() const { return cur; }
  bool wasPressed() const { return cur && !prev; }
  bool wasReleased() const { return !cur && prev; }
};
struct OgzImu {
  bool isEnabled() const { return false; }
  void getAccel(float &x, float &y, float &z) const { x = 0; y = -1; z = 0; }
  void getGyroDPS(float &gx, float &gy, float &gz) const { gx = 0; gy = 0; gz = 0; }
};
struct OgzDisplay {
  int width() const { return SCR_W; }
  int height() const { return SCR_H; }
  void setRotation(uint8_t) {}
};
struct OgzM5 {
  OgzButton BtnA, BtnB, BtnC, BtnPWR;
  OgzImu Imu;
  OgzDisplay Display;
};
extern OgzM5 M5;
extern bool g_pwrIsC;
#define BTN_PWR (g_pwrIsC ? M5.BtnC : M5.BtnPWR)
bool aIsLeft();
const char *boardName();
bool bigUpright();
void presentUpright();
int navStep();
void btnUpdate();
void oguz_arcade_buttons_reset();
void present(int ox = 0, int oy = 0);
void sfx(int freq, int ms, bool stopPrev = true);
uint8_t *idxBuffer(); // paylasilan 240x135 indeks tamponu (snake/px16)

// ----------------------------- Preferences -> NVS -----------------------------
typedef struct nvs_handle_s *nvs_handle_fwd_t; // (impl oguz_arcade.cpp)
class Preferences {
public:
  bool begin(const char *ns, bool readOnly = false);
  void end();
  int32_t getInt(const char *key, int32_t def = 0);
  bool putInt(const char *key, int32_t value);
  uint32_t getUInt(const char *key, uint32_t def = 0);
  bool putUInt(const char *key, uint32_t value);
  bool getBool(const char *key, bool def = false);
  bool putBool(const char *key, bool value);
  size_t getString(const char *key, char *out, size_t cap);
  bool putString(const char *key, const char *value);
  void clear();
private:
  uintptr_t handle_ = 0; /* ESP-IDF nvs_handle_t tamsayidir; void* da olabilir */
};

// ----------------------------- global ayarlar -----------------------------
extern int  g_bright;
extern bool g_sound;
extern int  g_theme;
int  themeCount();
const char *themeName(int i);
extern bool g_music;
extern int  g_vol;
extern int  g_diff;          // 0 kolay, 1 normal, 2 zor (bizde sabit 1)
extern int  g_kbdX, g_kbdY;
extern bool g_noIntro, g_crt, g_invert, g_rainbow, g_fps;
extern bool g_unlockAll;
extern int  g_skin;
extern int  g_ctrl;
extern bool g_btnCtrl;
extern bool g_flip;
extern int  g_lang;          // 0 = ilk metin (bizde Turkce ceviri)
static inline const char *L(const char *en, const char *fr) { (void)fr; return en; }
extern bool g_quit;          // oyun true yaparsa arcade dongusu biter
extern int  g_sleepIdx;
void confetti(); void applyFx(); void applyRotation();
void applyBrightness(); void applyVolume(); void saveSettings();
static inline float dif(float easy, float normal, float hard) { return g_diff == 0 ? easy : (g_diff == 2 ? hard : normal); }
static inline int difi(int easy, int normal, int hard) { return g_diff == 0 ? easy : (g_diff == 2 ? hard : normal); }
static inline const char *dnsFor(const char *base, int d) { static char buf[4][20]; static int k = 0; char *o = buf[k = (k + 1) & 3]; snprintf(o, 20, "%s%s", base, d == 0 ? "E" : (d == 2 ? "H" : "")); return o; }
static inline const char *dns(const char *base) { return dnsFor(base, g_diff); }

// ----------------------------- ui kiti -----------------------------
namespace ui {
void art(int x, int y, const char *const *rows, int h, int sc = 1, char from = 0, uint16_t to = 0);
void night(int h);
void tile(int x, int y, uint16_t c);
void skull(int x, int y, int sc = 1); void crown(int x, int y, int sc = 1); void star(int x, int y, int sc = 1);
void heart(int x, int y, int sc = 1); void coin(int x, int y, int sc = 1);
void window(int x, int y, int w, int h, uint16_t bar, const char *title);
void button(int cx, int y, int w, const char *label, uint16_t col);
void gameOver(const char *title, uint32_t score, uint32_t best, bool record, const char *hint = nullptr);
void popText(int cx, int y, const char *s, uint16_t col);
void bg(int t);
void header(const char *title, uint16_t bar);
void footer(const char *hint);
void field(int x, int y, int w, const char *label, const char *value, bool sel);
void pause();
void notice(const char *title, const char *l1, const char *l2, uint16_t bar);
}

// ----------------------------- trophy / skin (stub) -----------------------------
namespace trophy {
enum Id { T_DINO, T_FLAP, T_METEORS, T_MAZE, T_BREAKOUT, T_INVADERS, T_SLALOM, T_STACK, T_RACING, T_FLIGHT, T_RIVER, T_FISH, T_TETRIS, T_SNAKE, T_LANDER, T_EMBER, T_SIEGE, T_PINBALL, T_EMBER2, T_COUNT };
int  total();
int  medalAt(int id, int diff);
void record(int id, uint32_t value);
void banner();
const char *nameOf(int id);
}
namespace skin {
int  count();
const char *name(int i);
int  need(int i);
bool unlocked(int i);
uint16_t c(int slot, uint16_t def);
}

// ----------------------------- muzik (sessiz stub) -----------------------------
namespace bgm { inline void run(int, bool) {} inline void stop() {} inline void onSfx(int) {} }

// ----------------------------- egim -> ok tuslari -----------------------------
namespace ctrl {
  float x(); // breakout vb.: sol/sag (-1..1)
}
namespace tilt {
  void  load();
  bool  valid();
  void  startCalibration();
  bool  calibrating();
  void  calibrationStep();
  void  update();
  bool  adapt();
  int   posture();
  void  zero();
  float x();
  float y();
  bool  shaken();
}

// ----------------------------- oyun girisleri (orijinal imzalar) -----------------------------
namespace dino     { void begin(); void loop(); void icon(int x, int y); }
namespace flap     { void begin(); void loop(); void icon(int x, int y); }
namespace maze     { void begin(); void loop(); void icon(int x, int y); }
namespace breakout { void begin(); void loop(); void icon(int x, int y); }
namespace stack    { void begin(); void loop(); void icon(int x, int y); }
namespace snake    { void begin(); void loop(); void icon(int x, int y); }
