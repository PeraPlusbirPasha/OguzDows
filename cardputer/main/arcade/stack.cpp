// ============================================================================
//  STACK - un bloc glisse, M5 (A) ou B = le poser sur la tour.
//  Ce qui depasse tombe dans le vide : le bloc retrecit. Rate completement = fin.
//  Pose parfaite (a 3 px pres) = pas de perte, 3 parfaits de suite = le bloc regrandit.
//  HAUT (PWR) = pause
// ============================================================================
#include "oguz_arcade_common.h"
#include "px16.h"
#include <stdlib.h>

namespace stack {

static const uint32_t STEP_US = 20000;
static const int BH = 9, START_W = 84, MAX_W = 96, MAXL = 220;
enum State { TITLE, PLAY, PAUSED, OVER };
static State state = TITLE;
static Preferences pr;
static uint32_t last = 0, acc = 0;

struct Layer { float x, w; uint8_t hue; };
/* rc83: katman listesi heap'te (DIRAM butcesini korumak icin). */
static Layer *LY = nullptr; static int n = 0;             // blocs poses (LY[0] = base)
static bool ensureLayers() {
  if (!LY) { LY = (Layer *)malloc(MAXL * sizeof(Layer)); if (!LY) return false; }
  return true;
}
static int cut = 0;                                      // blocs du bas retires du tableau (tres longue partie) : comptent toujours dans le score
static inline int floors() { return cut + n - 1; }       // etages poses = score
static float mx, mw, mdir; static uint8_t mhue;         // bloc qui glisse
static float cam = 0;
static int combo = 0, perfectT = 0, endT = 0, animT = 0;
static float perfX, perfW; static int perfN;
static uint32_t best = 0;
struct Chunk { float x, y, w, vy; uint8_t col; bool on; }; static Chunk chunks[8];

static inline float layerY(int i) { return SCR_H - (i + 1) * BH + cam; }          // y ecran du haut du bloc i
static inline uint8_t hueOf(int i) { return (uint8_t)((i / 3) % 5); }                 // couleur : change tous les 3 etages

static void newBlock() {
  mhue = hueOf(cut + n);
  mw = LY[n - 1].w;
  bool fromLeft = (n & 1) == 0;
  mx = fromLeft ? 0 : SCR_W - mw; mdir = fromLeft ? 1 : -1;
}
static float spd() { float m = dif(0.8f, 1.0f, 1.2f); float v = (1.7f + n * 0.05f) * m; return v > 5.0f * m ? 5.0f * m : v; }

static void reset() {
  if (!ensureLayers()) return;
  n = 1; cut = 0; LY[0] = {(SCR_W - START_W) / 2.f, (float)START_W, hueOf(0)};
  combo = 0; perfectT = 0; endT = 0; animT = 0; cam = 0;
  for (auto &c : chunks) c.on = false;
  newBlock();
}
void begin() {
  pr.begin(dns("stack"), false); best = pr.getInt("best", 0);
  px16::init();
  reset(); state = TITLE; last = 0; acc = 0;
}

static void addChunk(float x, float y, float w, uint8_t col) {
  if (w < 1) return;
  for (auto &c : chunks) if (!c.on) { c = {x, y, w, 0.5f, col, true}; return; }
}
static void gameOver() {
  state = OVER; endT = 0;
  uint32_t sc = floors();
  trophy::record(trophy::T_STACK, sc); if (sc > best) { best = sc; pr.putInt("best", best); }
  sfx(300, 120); sfx(120, 320, false);
}

static void drop() {
  const Layer &t = LY[n - 1];
  float y = layerY(n);
  uint8_t col = mhue;
  float left = fmaxf(mx, t.x), right = fminf(mx + mw, t.x + t.w), ov = right - left;
  if (ov <= 0) {                                 // rate completement : le bloc entier tombe
    addChunk(mx, y, mw, col); sfx(200, 100); sfx(120, 250, false); gameOver(); return;
  }
  if (fabsf(mx - t.x) <= 3.0f) {                 // pose parfaite
    mx = t.x; ov = mw = fminf(mw, t.w); combo++; left = mx;
    if (combo >= 3) { float nw = fminf(MAX_W, mw + 3); float grow = nw - mw; mx -= grow / 2; if (mx < 0) mx = 0; if (mx + nw > SCR_W) mx = SCR_W - nw; mw = nw; ov = nw; left = mx; }
    perfectT = 18; perfX = left; perfW = ov; perfN = n;
    int cb = combo > 8 ? 8 : combo; sfx(880 + cb * 110, 50); sfx(1320 + cb * 110, 70, false);
  } else {                                       // on coupe ce qui depasse
    combo = 0;
    if (mx < t.x) addChunk(mx, y, t.x - mx, col);                       // depasse a gauche
    if (mx + mw > t.x + t.w) addChunk(t.x + t.w, y, mx + mw - (t.x + t.w), col);   // depasse a droite
    sfx(220, 40);
  }
  if (n < MAXL) { LY[n] = {left, ov, mhue}; n++; }
  else { memmove(&LY[0], &LY[MAXL / 2], sizeof(Layer) * (MAXL / 2)); n = MAXL / 2; LY[n++] = {left, ov, mhue}; cut += MAXL / 2; cam -= (MAXL / 2) * BH; perfN -= MAXL / 2; }   // tres longue partie : on recycle sans perdre d'etages ni bouger l'image
  newBlock();
}

static void step() {
  animT++;
  for (auto &c : chunks) if (c.on) { c.vy += 0.35f; c.y += c.vy; if (c.y > SCR_H + 12) c.on = false; }
  if (perfectT > 0) perfectT--;
  float camT = fmaxf(0, (n + 1) * BH - (SCR_H - 42));
  cam += (camT - cam) * 0.12f;
  if (state == TITLE) { mx += mdir * 1.8f; if (mx < 0) { mx = 0; mdir = 1; } if (mx + mw > SCR_W) { mx = SCR_W - mw; mdir = -1; } return; }
  if (state == OVER) { endT++; return; }
  mx += mdir * spd();
  if (mx < 0) { mx = 0; mdir = 1; }
  if (mx + mw > SCR_W) { mx = SCR_W - mw; mdir = -1; }
}

// ---------------------------------------------------------------------------- dessin (remaster 16 bits, planche : tools/art/arcade4.py)
using namespace px16;
static void drawBlock(float x, float y, float w, uint8_t hue, bool line = false) {   // bloc simple : une couleur, biseau clair en haut, sombre en bas
  static const uint8_t RAMP[5] = {IT, IE, IG, IB, IF_};
  int ix = (int)floorf(x + 0.5f), iy = (int)floorf(y + 0.5f), iw = (int)(w + 0.5f); if (iw < 1) return;
  uint8_t r = RAMP[hue % 5];
  for (int j = 0; j < BH; j++) for (int i = 0; i < iw; i++) pset(ix + i, iy + j, r + (j == 0 ? 4 : (j == 1 || i == 0) ? 3 : j == BH - 1 ? 0 : (j == BH - 2 || i == iw - 1) ? 1 : 2));
  if (line) { for (int i = 0; i < iw; i++) { pset(ix + i, iy - 1, r); pset(ix + i, iy + BH, r); } for (int j = 0; j < BH; j++) { pset(ix - 1, iy + j, r); pset(ix + iw, iy + j, r); } }
}
static void cloud(int cx, int cy, int w, int sd, uint8_t hi, uint8_t lo) {
  for (int i = 0; i < 5; i++) {
    float u = (i - 2) / 2.0f; int r = (int)(w * (0.30f - 0.09f * fabsf(u))) + (int)(hsh(i, sd, 1) % 3), ox = cx + (int)(u * w * 0.36f);
    for (int y = -r; y < 4 && y <= r / 2; y++) for (int x = -r; x <= r; x++) if (x * x + y * y * 3 / 2 <= r * r) pset(ox + x, cy + y, y < r * 0.05f - ((x + y) & 1) ? hi : lo);
  }
}
static void drawSky(int stage) {               // matin -> coucher de soleil -> nuit
  static const uint8_t COL[3][4] = {{IB + 2, IB + 3, IB + 4, IP + 4}, {IB + 1, IB + 2, IT + 3, CGD}, {CBK, IB, IB + 1, IT + 1}};
  static const uint8_t ST[3][4] = {{0, 30, 72, 112}, {0, 34, 74, 108}, {0, 40, 84, 122}};
  sky4(COL[stage], ST[stage]);
  if (stage == 2) {
    for (int i = 0; i < 60; i++) { uint32_t h = hsh(i, 5, 31); int x = h % 240, y = (h >> 5) % 95; bool tw = (animT / 12 + i) % 12 == 0; pset(x, y, tw || i % 4 == 0 ? CWH : IS + 2); if (tw) { pset(x + 1, y, IB + 3); pset(x - 1, y, IB + 3); pset(x, y + 1, IB + 3); pset(x, y - 1, IB + 3); } }
    for (int y = 0; y <= 22; y++) for (int x = 0; x <= 22; x++) if ((x - 11) * (x - 11) + (y - 11) * (y - 11) <= 121 && (x - 16) * (x - 16) + (y - 7) * (y - 7) > 100) pset(194 + x, 16 + y, x < 7 ? CWH : IP + 3);
  } else {
    int cx = stage ? 190 : 196, cy = stage ? 88 : 30;
    for (int y = -19; y <= 19; y++) for (int x = -19; x <= 19; x++) { float d = sqrtf((float)(x * x + y * y));
      if (d < 11) pset(cx + x, cy + y, d < 8 ? CWH : stage ? CGD : IP + 4);
      else if (d < 19 && (19 - d) * 1.6f > BAYER[(cy + y) & 3][(cx + x) & 3] + 0.5f) pset(cx + x, cy + y, stage ? IT + 4 : IP + 4); }
  }
  static const uint8_t HI[3] = {CWH, IT + 4, IB + 1}, LO[3] = {IB + 4, IT + 3, IB};
  static const int CX[4] = {40, 150, 226, 20}, CY[4] = {46, 66, 100, 108}, CW[4] = {46, 60, 50, 60};
  float drop_ = (cam + cut * BH) * 0.35f;                                          // les nuages descendent quand la tour monte
  for (int i = 0; i < 4; i++) cloud(((int)(CX[i] + animT * (0.15f + i * 0.06f)) % 300) - 30, (int)(CY[i] + drop_) % 170 - 14, CW[i], i, HI[stage], LO[stage]);
}
static void drawGround() {
  int g = (int)cam; if (g + 98 >= SCR_H) return;
  for (int x = 0; x < 240; x++) {
    int h1 = (int)(104 + 6 * sinf(x * 0.03f) + 3 * sinf(x * 0.09f)) + g, h2 = (int)(117 + 4 * sinf(x * 0.04f + 2) + (hsh(x / 3, 1, 1) & 3)) + g;
    for (int y = h1; y < h2 && y < SCR_H; y++) pset(x, y, y > h1 ? IF_ + 2 : IF_ + 3);
    for (int y = h2; y < 128 + g && y < SCR_H; y++) pset(x, y, y > h2 + 1 || (x & 1) ? IF_ + 1 : IF_ + 2);
    for (int y = 128 + g; y < SCR_H; y++) pset(x, y, y == 128 + g ? IG + 3 : hsh(x, y - g, 2) % 5 ? IG + 2 : IG + 1);
  }
}
static void bigText(const char* s, int y, uint8_t col) {          // chiffres 3x5 doubles, avec ombre (police de px16 agrandie sur place)
  int w = (int)strlen(s) * 8, x0 = SCR_W / 2 - w / 2; uint8_t keep[7][60]; int hw = w / 2 + 1; if (hw > 60) hw = 60;
  for (int j = 0; j < 7; j++) memcpy(keep[j], fb + j * 240, hw);
  for (int j = 0; j < 7; j++) memset(fb + j * 240, 255, hw);
  text(s, 0, 0, col); uint8_t g[7][60];
  for (int j = 0; j < 7; j++) { memcpy(g[j], fb + j * 240, hw); memcpy(fb + j * 240, keep[j], hw); }
  for (int j = 0; j < 7; j++) for (int i = 0; i < hw; i++) if (g[j][i] != 255) { int x = x0 + i * 2, yy = y + j * 2; pset(x, yy, g[j][i]); pset(x + 1, yy, g[j][i]); pset(x, yy + 1, g[j][i]); pset(x + 1, yy + 1, g[j][i]); }
}
static void render() {
  if (!fb) { canvas.fillScreen(P_K); return; }
  drawSky(floors() > 30 ? 2 : floors() > 12 ? 1 : 0); drawGround();
  for (int i = 0; i < n; i++) { float y = layerY(i); if (y > SCR_H || y < -BH) continue; drawBlock(LY[i].x, y, LY[i].w, LY[i].hue); }
  if (perfectT > 0 && perfN > 0) {             // effet "parfait" : cadre blanc qui s'agrandit
    int k = 18 - perfectT, x0 = (int)perfX - k, x1 = (int)(perfX + perfW) + k, y0 = (int)layerY(perfN) - k, y1 = (int)layerY(perfN) + BH - 1 + k;
    for (int x = x0; x <= x1; x++) { pset(x, y0, CWH); pset(x, y1, CWH); } for (int y = y0; y <= y1; y++) { pset(x0, y, CWH); pset(x1, y, CWH); }
  }
  for (auto &c : chunks) if (c.on) drawBlock(c.x, c.y, c.w, c.col);
  if (state != OVER) drawBlock(mx, layerY(n), mw, mhue, true);
  char b[32];
  if (state != TITLE) { snprintf(b, sizeof b, "%d", floors()); bigText(b, 4, CWH); }
  if (state != TITLE && combo >= 2) { snprintf(b, sizeof b, L("SUPER X%d","PARFAIT X%d"), combo); text(b, SCR_W / 2 - (int)strlen(b) * 2, 24, CWH); }
  convert();
  if (state == TITLE) {
    txtO("STACK", SCR_W / 2, 14, &fonts::Font4, PAL[CWH], PAL[IB], textdatum_t::top_center, 1.4f);
    txtO(L("Bloku birak, yuksel!", "Empile le plus haut !"), SCR_W / 2, 50, &fonts::Font0, PAL[CWH], PAL[IB], textdatum_t::top_center);
    if (best > 0) { snprintf(b, sizeof b, L("REKOR %lu","REKOR %lu"), (unsigned long)best); txtO(b, SCR_W / 2, 66, &fonts::Font2, PAL[CWH], PAL[CBK], textdatum_t::top_center); }
    else if ((animT / 25) & 1) txtO(L("SPACE: BASLA", "APPUIE SUR A"), SCR_W / 2, 70, &fonts::Font0, PAL[CWH], PAL[CBK], textdatum_t::top_center);
  }
  if (state == PAUSED) ui::pause();
  if (state == OVER) ui::gameOver("OYUN BITTI", (uint32_t)floors(), best, floors() > 0 && (uint32_t)floors() >= best);
}

void loop() {
  uint32_t now = micros();
  if (last == 0) last = now;
  acc += now - last; last = now; if (acc > 100000) acc = 100000;
  bool a = M5.BtnA.wasPressed() || M5.BtnB.wasPressed(), p = BTN_PWR.wasPressed();
  switch (state) {
    case TITLE: if (a) { reset(); state = PLAY; sfx(660, 40); } break;
    case PLAY: if (p) { state = PAUSED; sfx(440, 50); } else if (a) drop(); break;
    case PAUSED: if (p || a) { state = PLAY; sfx(660, 50); } break;
    case OVER: if (a && endT > 40) { reset(); state = PLAY; sfx(660, 40); } break;
  }
  while (acc >= STEP_US) { if (state != PAUSED) step(); acc -= STEP_US; }
  render();
  bgm::run(3, state == PLAY);
  present(0, 0);
}

void icon(int x, int y) {                       // secours : le menu affiche l'icone de icons_art.h
  canvas.fillRoundRect(x, y, 64, 64, 6, PAL[IB + 3]);
  static const uint8_t C[4] = {IT, IE, IG, IB};
  for (int i = 0; i < 4; i++) { canvas.fillRect(x + 8 + i * 3, y + 48 - i * 13, 44 - i * 5, 12, PAL[C[i] + 2]); canvas.fillRect(x + 8 + i * 3, y + 48 - i * 13, 44 - i * 5, 2, PAL[C[i] + 4]); }
}

}  // namespace stack
