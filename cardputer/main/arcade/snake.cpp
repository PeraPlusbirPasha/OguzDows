// ============================================================================
//  SNAKE - grille 26x13, rendu lisse (le serpent glisse entre les cases), pomme + pomme doree
//  chronometree, rochers aux niveaux superieurs, bosse qui parcourt le corps quand il mange.
//  Inclinaison = direction (axe dominant, pas de demi-tour) ; M5 (A) = tourner a droite,
//  B (cote) = tourner a gauche ; HAUT (PWR) = pause
// ============================================================================
#include "oguz_arcade_common.h"
#include "snake_art.h"
#include <stdlib.h>

namespace snake {

static const uint32_t STEP_US = 20000;
static const int GW = 26, GH = 13, CS = 9, X0 = 3, Y0 = 17, MAXN = GW * GH + 2;
enum State { TITLE, PLAY, PAUSED, DYING, OVER };
static State state = TITLE;
static Preferences pr;
static uint32_t last = 0, acc = 0;

static const int DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};
/* rc83: buyuk durum dizileri BSS yerine heap'te (DIRAM butcesi). */
static int8_t *sx = nullptr, *sy = nullptr, *px_ = nullptr, *py_ = nullptr;       // serpent : cases actuelles et cases au tick precedent
static int n = 0, dir = 0, pdir = 0;
static int q[2], qn = 0, lastWant = -1;
static float tickAcc = 0, interval = 9;
static int level = 1, eaten = 0, animT = 0, deadT = 0, shake = 0;
static uint32_t score = 0, best = 0;
static float bulge = 99;
static int ax = -1, ay = -1;                                  // pomme
static int gx = -1, gy = -1, gT = 0;                          // pomme doree + temps restant
static const int GOLD_TIME = 330;
struct Rock { int8_t x, y; uint8_t pop; };
static Rock rocks[16]; static int nrocks = 0;
static float hitDx = 0, hitDy = 0;                            // direction du choc quand on meurt
static bool hitWall = false;
struct Part { float x, y, vx, vy; int life; uint16_t c; };
static Part parts[40];
static float *fx = nullptr, *fy = nullptr;                    // positions ecran du dessin
static int16_t *qx = nullptr, *qy = nullptr; static uint8_t *qr = nullptr; /* drawBody ara noktalari */
static bool ensureBuffers() {
  if (!sx) sx = (int8_t *)malloc(MAXN);
  if (!sy) sy = (int8_t *)malloc(MAXN);
  if (!px_) px_ = (int8_t *)malloc(MAXN);
  if (!py_) py_ = (int8_t *)malloc(MAXN);
  if (!fx) fx = (float *)malloc(MAXN * sizeof(float));
  if (!fy) fy = (float *)malloc(MAXN * sizeof(float));
  if (!qx) qx = (int16_t *)malloc((MAXN * 3 + 2) * sizeof(int16_t));
  if (!qy) qy = (int16_t *)malloc((MAXN * 3 + 2) * sizeof(int16_t));
  if (!qr) qr = (uint8_t *)malloc(MAXN * 3 + 2);
  return sx && sy && px_ && py_ && fx && fy && qx && qy && qr;
}
static uint8_t* fb = nullptr; static bool swap16 = true;      // tampon d'indices partage (remaster 16 bits)

static void spark(float x, float y, uint16_t c, int k, float spd) {
  for (int i = 0; i < k; i++) for (auto &p : parts) if (p.life <= 0) {
    float a = rnd(0, 628) / 100.f, v = rnd(4, 14) / 10.f * spd;
    p = {x, y, cosf(a) * v, sinf(a) * v - 0.3f, (int)rnd(12, 26), c}; break;
  }
}

static bool onSnake(int x, int y, int skipTail = 0) { for (int i = 0; i < n - skipTail; i++) if (sx[i] == x && sy[i] == y) return true; return false; }
static bool isRock(int x, int y) { for (int i = 0; i < nrocks; i++) if (rocks[i].x == x && rocks[i].y == y) return true; return false; }
static bool freeCell(int x, int y) { return !onSnake(x, y) && !isRock(x, y) && !(x == ax && y == ay) && !(x == gx && y == gy); }

static bool pickFree(int &ox, int &oy, int minHead = 0) {
  for (int tries = 0; tries < 200; tries++) {
    int x = rnd(0, GW - 1), y = rnd(0, GH - 1);
    if (!freeCell(x, y)) continue;
    if (minHead && abs(x - sx[0]) + abs(y - sy[0]) < minHead) continue;
    ox = x; oy = y; return true;
  }
  return false;
}
static int fruitKind_next() { return rnd(0, 9) < 6 ? 0 : rnd(1, 2); }   // surtout des pommes, parfois cerises / poire
static int fruitPick = 0;                                     // 0 pomme, 1 cerises, 2 poire (cosmetique)
static void newApple() { if (!pickFree(ax, ay)) ax = ay = -1; fruitPick = fruitKind_next(); }

static void addRock() {                                       // rochers isoles, jamais contre un mur ni contre un autre : toujours un passage
  if (nrocks >= 16) return;
  for (int tries = 0; tries < 300; tries++) {
    int x = rnd(1, GW - 2), y = rnd(1, GH - 2);
    if (!freeCell(x, y)) continue;
    if (abs(x - sx[0]) + abs(y - sy[0]) < 5) continue;
    if (y == sy[0] && ((x - sx[0]) * DX[dir]) > 0) continue;  // pas droit devant
    if (x == sx[0] && ((y - sy[0]) * DY[dir]) > 0) continue;
    bool ok = true;
    for (int i = 0; i < nrocks; i++) if (abs(rocks[i].x - x) <= 1 && abs(rocks[i].y - y) <= 1) ok = false;
    if (abs(x - ax) <= 1 && abs(y - ay) <= 1) ok = false;
    if (!ok) continue;
    rocks[nrocks++] = {(int8_t)x, (int8_t)y, 0}; return;
  }
}

static void reset() {
  if (!ensureBuffers()) return;
  n = 4; dir = pdir = 0; qn = 0; lastWant = -1; tickAcc = 0; level = 1; eaten = 0; score = 0; bulge = 99; deadT = 0; shake = 0; hitWall = false;
  for (int i = 0; i < n; i++) { sx[i] = 8 - i; sy[i] = GH / 2; px_[i] = sx[i]; py_[i] = sy[i]; }
  nrocks = 0; gx = gy = -1; gT = 0; ax = ay = -1;
  for (auto &p : parts) p.life = 0;
  interval = dif(11.0f, 9.0f, 7.2f);
  newApple();
}
void begin() {
  fb = idxBuffer();
  canvas.drawPixel(0, 0, 0x1234); swap16 = ((uint16_t*)canvas.getBuffer())[0] != 0x1234;
  pr.begin(dns("snake"), false); best = pr.getInt("best", 0);
  tilt::load();
  reset(); state = TITLE; last = 0; acc = 0; animT = 0;
}

static void die(int nx, int ny) {
  state = DYING; deadT = 0; shake = 14;
  hitDx = (float)(nx - sx[0]); hitDy = (float)(ny - sy[0]);
  trophy::record(trophy::T_SNAKE, score); if (score > best) { best = score; pr.putInt("best", best); }
  sfx(330, 80); sfx(220, 120, false); sfx(110, 260, false);
}

static void tick() {
  pdir = dir;                                                   // v1.10.0 : sans ca, apres un virage la tete revenait vers l'ancienne direction au debut de chaque case (micro-mouvements)
  if (qn > 0) { int nd = q[0]; q[0] = q[1]; qn--; if (nd != ((dir + 2) & 3)) { dir = nd; sfx(1500, 6); } }
  int nx = sx[0] + DX[dir], ny = sy[0] + DY[dir];
  bool eat = (nx == ax && ny == ay), gold = (nx == gx && ny == gy);
  bool bad = nx < 0 || ny < 0 || nx >= GW || ny >= GH || isRock(nx, ny) || onSnake(nx, ny, (eat || gold) ? 0 : 1);
  if (bad) { die(nx, ny); return; }
  for (int i = 0; i < n; i++) { px_[i] = sx[i]; py_[i] = sy[i]; }
  bool grow = eat || gold;
  if (grow) { px_[n] = sx[n - 1]; py_[n] = sy[n - 1]; }       // le nouveau bout de queue sort de la derniere case
  int last_ = grow ? n : n - 1;
  for (int i = last_; i > 0; i--) { sx[i] = sx[i - 1]; sy[i] = sy[i - 1]; }
  sx[0] = nx; sy[0] = ny;
  if (grow) n++;
  if (eat || gold) {
    float cx = X0 + nx * CS + 4.5f, cy = Y0 + ny * CS + 4.5f;
    bulge = 0;
    if (gold) { score += 50; gx = gy = -1; gT = 0; spark(cx, cy, rgb(255, 220, 80), 14, 1.5f); sfx(988, 40); sfx(1318, 40, false); sfx(1760, 80, false); }
    else {
      score += 10; eaten++; spark(cx, cy, rgb(255, 90, 70), 8, 1.0f); sfx(880, 30); sfx(1320, 50, false);
      newApple();
      if (eaten % 4 == 3 && gx < 0) { if (pickFree(gx, gy)) gT = GOLD_TIME; }
      int nl = eaten / 5 + 1;
      if (nl > level) { level = nl; interval = fmaxf(dif(5.0f, 4.0f, 3.2f), dif(11.0f, 9.0f, 7.2f) - 0.7f * (level - 1)); if (level >= 2) { addRock(); addRock(); } sfx(660, 50); sfx(990, 80, false); }
    }
    if (score > best) best = score;
  }
}

static void step() {
  animT++;
  for (auto &p : parts) if (p.life > 0) { p.x += p.vx; p.y += p.vy; p.vy += 0.04f; p.life--; }
  for (int i = 0; i < nrocks; i++) if (rocks[i].pop < 12) rocks[i].pop++;
  if (shake > 0) shake--;
  if (state == TITLE || state == PAUSED) return;
  if (state == DYING) { if (++deadT > 55) { state = OVER; deadT = 0; } return; }
  if (state == OVER) { deadT++; return; }
  if (gT > 0) { if (--gT == 0) { gx = gy = -1; } }
  if (bulge < 90) bulge += 1.0f / interval;
  // direction par inclinaison (axe dominant)
  tilt::update();
  float tx = tilt::x(), ty = -tilt::y();
  float mx = fabsf(tx), my = fabsf(ty); int want = -1;
  if (!g_btnCtrl && (mx > 0.35f || my > 0.35f)) want = mx >= my ? (tx > 0 ? 0 : 2) : (ty > 0 ? 1 : 3);   // mode boutons : seulement A / B
  if (want >= 0 && want != lastWant) {
    int basis = qn > 0 ? q[qn - 1] : dir;
    if (want != basis && want != ((basis + 2) & 3) && qn < 2) q[qn++] = want;
  }
  lastWant = want;
  tickAcc += 1.0f;
  if (tickAcc >= interval) { tickAcc -= interval; tick(); }
}

// ----------------------------------------------------------------------------- dessin (remaster 16 bits, art : tools/art/snake.py)
// Pelouse, haie et bandeau : indices de palette dans idxBuffer() puis conversion en RGB565.
// Serpent (tube + tete), fruits et particules : dessines ensuite sur le canvas (les apparences recolorent le serpent).
using namespace snkart;
enum { IG = 0, IF_ = 5, IE = 10, IW = 15, IP = 20, IT = 25, IB = 30, IS = 35 };   // debut de chaque rampe (5 tons)
static const uint8_t CWH = 45, CBK = 46, CGD = 47;
static inline uint16_t sw(uint16_t c) { return swap16 ? (uint16_t)((c >> 8) | (c << 8)) : c; }
static inline uint32_t hsh(int x, int y, int sd) { return (((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u) ^ ((uint32_t)sd * 83492791u)) & 0xffff; }
static inline void pset(int x, int y, uint8_t c) { if ((unsigned)x < 240 && (unsigned)y < 135) fb[y * 240 + x] = c; }

template <typename Fn> static void forPix(uint8_t id, Fn fn) {
  const Spr& s = SPR[id]; const int w = s.w, h = s.h; const uint8_t* d = BLOB + s.off;
  if (s.fmt == 0) {
    const uint8_t* lut = d; const uint8_t* px = d + s.nlut; int n = 0;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++, n++) { uint8_t b = px[n >> 1]; uint8_t v = (n & 1) ? (b & 15) : (b >> 4); if (v) fn(i, j, lut[v - 1]); }
  } else {
    int n = 0, tot = w * h; const uint8_t* p = d;
    while (n < tot) { int run = p[0]; uint8_t c = p[1]; p += 2; if (c != 255) for (int k = 0; k < run; k++) { int m = n + k, j = m / w; fn(m - j * w, j, c); } n += run; }
  }
}
static void blit(uint8_t id, int x, int y) { forPix(id, [&](int i, int j, uint8_t c) { pset(x + i, y + j, c); }); }
// sprite direct sur le canvas ; la rampe bleue (serpent) est remplacee par 'ramp'
static void blit565(uint8_t id, int x, int y, const uint16_t* ramp) {
  forPix(id, [&](int i, int j, uint8_t c) { canvas.drawPixel(x + i, y + j, (c >= IB && c < IB + 5) ? ramp[c - IB] : PAL[c]); });
}
static void convert() {
  uint16_t* out = (uint16_t*)canvas.getBuffer(); uint16_t lut[48];
  for (int i = 0; i < 48; i++) lut[i] = sw(PAL[i]);
  for (int i = 0; i < 240 * 135; i++) out[i] = lut[fb[i]];
}

// pelouse (damier doux, touffes, fleurs) : meme regle que lawn_tile() de snake.py
static void drawLawn(int ox) {
  for (int cy = 0; cy < GH; cy++) for (int cx = 0; cx < GW; cx++) {
    bool st = (cx + cy) & 1; uint8_t base = st ? IG + 2 : IG + 1;
    int bx0 = ox + X0 + cx * CS, by0 = Y0 + cy * CS;
    for (int j = 0; j < CS; j++) for (int i = 0; i < CS; i++) {
      uint32_t h = hsh(cx * CS + i, cy * CS + j, 7); uint8_t v = base;
      if (h % 29 == 0) v = st ? IG + 3 : IG + 2; else if (h % 31 == 0) v = st ? IG + 1 : IG + 0;
      pset(bx0 + i, by0 + j, v);
    }
    uint32_t k = hsh(cx, cy, 3);
    if (k % 7 == 0) {
      int bx = bx0 + 2 + k % 4, by = by0 + 3 + (k >> 3) % 3;
      pset(bx, by, IG + 3); pset(bx + 1, by - 1, IG + 4); pset(bx + 2, by, IG + 3); pset(bx + 1, by + 1, IG + 3);
    } else if (k % 11 == 1) {
      int bx = bx0 + 3 + k % 3, by = by0 + 3 + (k >> 4) % 3;
      static const uint8_t PET[3] = {IP + 4, IT + 4, IB + 4}; uint8_t pc = PET[(k >> 6) % 3];
      pset(bx, by - 1, pc); pset(bx - 1, by, pc); pset(bx + 1, by, pc); pset(bx, by + 1, pc); pset(bx, by, CGD);
    }
  }
}
// haie taillee autour du terrain + ombre portee sur la pelouse
static void drawHedge(int ox) {
  const int x0 = ox + X0 - 3, y0 = Y0 - 3, x1 = ox + X0 + GW * CS + 2, y1 = Y0 + GH * CS + 2;
  for (int y = y0; y <= y1 && y < 135; y++) for (int x = 0; x < 240; x++) {
    bool inner = x >= ox + X0 && x < ox + X0 + GW * CS && y >= Y0 && y < Y0 + GH * CS;
    if (inner) continue;
    int d = x - x0; if (y - y0 < d) d = y - y0; if (x1 - x < d) d = x1 - x; if (y1 - y < d) d = y1 - y; if (d < 0) d = 0;
    uint32_t h = hsh(x - ox, y, 11);
    uint8_t v = d == 0 ? IF_ : d == 1 ? IF_ + 1 : IF_ + 2;
    if (d == 2 && h % 5 == 0) v = IF_ + 3;
    if (d == 1 && h % 7 == 0) v = IF_ + 2;
    if (d == 2 && h % 41 == 0) v = IT + 3;
    pset(x, y, v);
  }
  for (int x = ox + X0; x < ox + X0 + GW * CS; x++) { uint8_t& v = fb[Y0 * 240 + x]; if (v == IG + 1 || v == IG + 2) v = IG; }
  for (int y = Y0; y < Y0 + GH * CS; y++) { int x = ox + X0; if ((unsigned)x < 240) { uint8_t& v = fb[y * 240 + x]; if (v == IG + 1 || v == IG + 2) v = IG; } }
}
static inline void grassShade(int x, int y) { if ((unsigned)x < 240 && y >= Y0 && y < 135) { uint8_t& v = fb[y * 240 + x]; if (v < IG + 5) v = IG; } }
static void shadowDisc(int cx, int cy, int r) {
  for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) if (dx * dx + dy * dy <= r * r + r) grassShade(cx + dx, cy + dy);
}

// chiffres pixel 3x5 doubles (bandeau)
static const uint16_t DIG[10] = {0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7292, 0x7BEF, 0x7BCF};
static int digitsW(const char* s) { return (int)strlen(s) * 8 - 2; }
static void digits(const char* s, int x, int y, uint8_t col) {
  for (; *s; s++, x += 8) {
    if (*s < '0' || *s > '9') continue;
    uint16_t g = DIG[*s - '0'];
    for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) if (g & (1 << (14 - (j * 3 + i))))
      for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) { pset(x + i * 2 + a + 1, y + j * 2 + b + 1, CBK); }
    for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) if (g & (1 << (14 - (j * 3 + i))))
      for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) pset(x + i * 2 + a, y + j * 2 + b, col);
  }
}
static void drawHud() {
  for (int y = 0; y < 14; y++) for (int x = 0; x < 240; x++) fb[y * 240 + x] = y == 0 ? IW + 3 : y == 13 ? IW : ((x + y * 2) % 7 ? IW + 1 : IW);
  memset(fb + 14 * 240, IF_, 3 * 240);
  blit(S_APPLE, 4, 2);
  char b[16]; snprintf(b, sizeof b, "%lu", (unsigned long)score); digits(b, 16, 2, CWH);
  snprintf(b, sizeof b, "%lu", (unsigned long)best); int bx = 236 - digitsW(b); digits(b, bx, 2, CGD);
  int cx = bx - 10;                                            // couronne du record
  static const int8_t CR[7][2] = {{0, 4}, {1, 3}, {2, 4}, {3, 2}, {4, 4}, {5, 3}, {6, 4}};
  for (auto& c : CR) pset(cx + c[0], 2 + c[1], CGD);
  for (int dx = 0; dx < 7; dx++) { pset(cx + dx, 7, CGD); pset(cx + dx, 8, IW + 4); }
  for (int i = 0; i < 5; i++) {                                // pommes vers le niveau suivant
    bool on = i < eaten % 5;
    for (int a = 0; a < 4; a++) for (int c = 0; c < 4; c++) pset(108 + i * 6 + a, 5 + c, on ? IG + 4 : IW);
  }
  if (gx >= 0 && state == PLAY) {                              // temps restant de la pomme doree
    int w = gT * 28 / GOLD_TIME;
    for (int x = 0; x < 30; x++) for (int y = 0; y < 4; y++) pset(140 + x, 5 + y, (x == 0 || x == 29 || y == 0 || y == 3) ? IW : (x - 1 < w ? CGD : IW + 1));
  }
}

// couleurs du serpent : rampe bleue de la palette, ou l'apparence choisie (skins)
static void snakeRamp(uint16_t* r, bool dead, bool blink) {
  int base = dead ? IS : blink ? IT : -1;
  if (base >= 0) { for (int i = 0; i < 5; i++) r[i] = PAL[base + i]; return; }
  if (skin::c(0, 1) == 1) { for (int i = 0; i < 5; i++) r[i] = PAL[IB + i]; return; }
  uint16_t a = skin::c(0, 0), s = skin::c(1, 0), h = skin::c(2, 0);
  r[0] = mixc(s, 0, 150); r[1] = s; r[2] = a; r[3] = mixc(a, h, 128); r[4] = h;
}

static float radAt(float idx, int cnt, float bg) {
  float r = 3.9f;
  float tl = fminf(7.0f, cnt * 0.4f);
  if (idx > cnt - tl) r = fminf(r, 1.6f + (cnt - 1 - idx) * (2.3f / tl));
  if (r < 1.2f) r = 1.2f;
  float d = fabsf(idx - bg); if (d < 2.2f) r += 1.7f * (1 - d / 2.2f);
  return r;
}

// px,py : positions ecran (centres), 0 = tete. hdx,hdy : direction de la tete (unitaire)
static void drawBody(const float* px, const float* py, int cnt, float hdx, float hdy, float bg, bool dead, bool blink, int anim, int tongue, bool shadow = false) {
  (void)anim;
  uint16_t R[5]; snakeRamp(R, dead, blink);
  if (!ensureBuffers()) return;
  int m = 0;
  for (int i = cnt - 1; i >= 1; i--) for (int s = 0; s < 3; s++) {        // points tous les 1/3 de case, de la queue vers la tete
    float t = s / 3.0f, idx = i - t;
    qx[m] = (int16_t)lroundf(px[i] + (px[i - 1] - px[i]) * t); qy[m] = (int16_t)lroundf(py[i] + (py[i - 1] - py[i]) * t);
    qr[m] = (uint8_t)lroundf(radAt(idx, cnt, bg)); m++;
  }
  if (shadow) for (int k = 0; k < m; k++) shadowDisc(qx[k] + 1, qy[k] + 2, qr[k]);
  if (shadow) convert();
  for (int k = 0; k < m; k++) canvas.fillCircle(qx[k], qy[k], qr[k] + 1, R[0]);           // contour
  for (int k = 0; k < m; k++) canvas.fillCircle(qx[k], qy[k], qr[k], R[1]);               // flancs
  for (int k = 0; k < m; k++) if (qr[k] >= 2) canvas.fillCircle(qx[k], qy[k] - 1, qr[k] - 1, R[2]);   // dos
  for (int k = 0; k < m; k++) if (qr[k] >= 3) {                                           // arete lumineuse
    canvas.drawPixel(qx[k] - 1, qy[k] - 2, R[3]); canvas.drawPixel(qx[k], qy[k] - 2, R[3]);
    if (k % 3 == 1) canvas.drawPixel(qx[k] - 1, qr[k] >= 4 ? qy[k] - 3 : qy[k] - 2, R[4]);
  }
  for (int i = 2; i < cnt - 1; i++) {                                                      // ecailles : losange dore une case sur deux
    int x = (int)lroundf(px[i]), y = (int)lroundf(py[i]);
    if (radAt(i, cnt, bg) < 3.0f) continue;
    if (!(i & 1)) {
      uint16_t ring = dead ? PAL[IS + 1] : PAL[IW + 1], gold = dead ? PAL[IS + 3] : PAL[CGD], ctr = dead ? PAL[IS + 4] : PAL[IP + 4];
      static const int8_t RG[8][2] = {{0, -2}, {-1, -1}, {1, -1}, {-2, 0}, {2, 0}, {-1, 1}, {1, 1}, {0, 2}};
      for (auto& d : RG) canvas.drawPixel(x + d[0], y + d[1], ring);
      canvas.drawPixel(x, y - 1, gold); canvas.drawPixel(x - 1, y, gold); canvas.drawPixel(x + 1, y, gold); canvas.drawPixel(x, y + 1, gold);
      canvas.drawPixel(x, y, ctr);
    } else { canvas.drawPixel(x - 1, y + 1, R[0]); canvas.drawPixel(x + 1, y + 1, R[0]); }
  }
  // tete : sprite selon l'axe dominant (0 droite, 1 bas, 2 gauche, 3 haut)
  int hx = (int)lroundf(px[0]), hy = (int)lroundf(py[0]);
  int d = fabsf(hdx) >= fabsf(hdy) ? (hdx >= 0 ? 0 : 2) : (hdy >= 0 ? 1 : 3);
  if (tongue > 0) {                                                                        // langue fourchue
    float L = tongue < 8 ? 2 + tongue * 0.6f : 7 - (tongue - 8) * 0.4f; if (L < 1) L = 1;
    float nx = DX[d], ny = DY[d], perx = -ny, pery = nx;
    float bx = hx + nx * 9, by = hy + ny * 9, ex = hx + nx * (9 + L), ey = hy + ny * (9 + L);
    uint16_t tc = PAL[IT + 3];
    canvas.drawLine((int)bx, (int)by, (int)ex, (int)ey, tc);
    canvas.drawPixel((int)(ex + nx + perx), (int)(ey + ny + pery), tc); canvas.drawPixel((int)(ex + nx - perx), (int)(ey + ny - pery), tc);
  }
  uint8_t id = (dead || blink ? S_HEADB0 : S_HEAD0) + d;
  static const int8_t OFF[4][2] = {{-7, -7}, {-7, -7}, {-11, -7}, {-7, -11}};
  blit565(id, hx + OFF[d][0], hy + OFF[d][1], R);
}

static void drawFruit(int cx, int cy, int kind, int t) {          // cx,cy = centre de la case ; dans fb
  int bob = (t / 8) & 1;
  for (int dx = -3; dx <= 3; dx++) grassShade(cx + dx, cy + 5);
  static const uint8_t K[4] = {S_APPLE, S_CHERRY, S_PEAR, S_GOLDEN};
  blit(K[kind], cx - 4, cy - 5 - bob);
  if (kind == 3) {                                                 // eclat de la pomme doree
    int k = (t / 4) % 8; if (k < 5) { int r = k < 3 ? k + 1 : 5 - k;
      for (int i = -r; i <= r; i++) { uint8_t c = abs(i) < 2 ? CWH : CGD; pset(cx + 4 + i, cy - 6, c); pset(cx + 4, cy - 6 + i, c); } }
  }
}

static void drawRock(int x, int y, int pop, int ox) {
  int cx = ox + X0 + x * CS + 4, cy = Y0 + y * CS + 4;
  for (int dx = -4; dx <= 4; dx++) grassShade(cx + dx, cy + 5);
  int lift = pop < 12 ? (12 - pop) / 2 : 0;                        // le rocher tombe en place
  if (pop < 12 && (pop & 2)) return;
  blit(S_ROCK, cx - 5, cy - 4 - lift);
}

static void renderTitle() {
  if (fb) {
    drawLawn(0); drawHedge(0);
    for (int y = 0; y < 17; y++) for (int x = 0; x < 240; x++) fb[y * 240 + x] = (x + y) % 7 ? IF_ + 1 : IF_;
    drawFruit(206, 96, 0, animT);
  }
  int N = 46; float t = animT * 0.05f;
  for (int i = 0; i < N; i++) {                                 // serpent qui ondule en travers de l'ecran
    float hx_ = fmodf(t * 52.0f, 500.0f) - 30.0f, xx = hx_ - i * 4.6f;
    fx[i] = xx; fy[i] = 104 + sinf(xx * 0.045f + t) * 12;
  }
  float hdx = fx[0] - fx[1], hdy = fy[0] - fy[1], hl = sqrtf(hdx * hdx + hdy * hdy); if (hl < 0.01f) hl = 1; hdx /= hl; hdy /= hl;
  if (fb) drawBody(fx, fy, N, hdx, hdy, 99, false, false, animT, (animT % 70) < 16 ? (animT % 70) : 0, true);
  else { canvas.fillScreen(PAL[IG + 1]); drawBody(fx, fy, N, hdx, hdy, 99, false, false, animT, (animT % 70) < 16 ? (animT % 70) : 0); }
  canvas.fillRoundRect(28, 6, 184, 74, 6, PAL[IW]); canvas.fillRoundRect(30, 8, 180, 70, 5, PAL[IW + 1]);
  canvas.drawRoundRect(30, 8, 180, 70, 5, PAL[IW + 3]);
  static const char* TT = "SNAKE";
  for (int i = 0; i < 5; i++) {
    int x = 48 + i * 30, y = 14 + (int)(sinf(animT * 0.08f + i * 0.8f) * 3); char ch[2] = {TT[i], 0};
    txt(ch, x + 2, y + 3, &fonts::Font4, PAL[CBK], textdatum_t::top_left, 1.6f);
    txt(ch, x, y, &fonts::Font4, i & 1 ? PAL[CGD] : PAL[IB + 3], textdatum_t::top_left, 1.6f);
  }
  char b[24];
  if (best > 0) { snprintf(b, sizeof b, L("REKOR %lu", "REKOR %lu"), (unsigned long)best); txt(b, SCR_W / 2, 50, &fonts::Font2, PAL[CGD], textdatum_t::top_center); }
  if ((animT / 25) & 1) txtO(L("SPACE: BASLA", "APPUIE SUR A"), SCR_W / 2, 64, &fonts::Font0, TFT_WHITE, PAL[CBK], textdatum_t::top_center);
}

static void render() {
  if (state == TITLE) { renderTitle(); return; }
  int ox = shake > 0 ? ((shake & 1) ? 2 : -2) : 0;
  if (!fb) { canvas.fillScreen(PAL[IG + 1]); }
  else {
    drawLawn(ox); drawHedge(ox);
    for (int i = 0; i < nrocks; i++) drawRock(rocks[i].x, rocks[i].y, rocks[i].pop, ox);
    if (ax >= 0) drawFruit(ox + X0 + ax * CS + 4, Y0 + ay * CS + 4, fruitPick, animT);
    if (gx >= 0 && (gT > 90 || (gT / 5) & 1)) drawFruit(ox + X0 + gx * CS + 4, Y0 + gy * CS + 4, 3, animT);
    drawHud();
  }
  // serpent : positions interpolees entre le tick precedent et l'actuel
  float p = state == PLAY ? tickAcc / interval : 1.0f; if (p > 1) p = 1;
  int cnt = n;
  for (int i = 0; i < cnt; i++) {
    float a = px_[i], b = sx[i], c = py_[i], d = sy[i];
    if (state == PAUSED || state == DYING || state == OVER) { p = state == PAUSED ? p : 1.0f; }
    fx[i] = ox + X0 + (a + (b - a) * p) * CS + 4.5f; fy[i] = Y0 + (c + (d - c) * p) * CS + 4.5f;
  }
  bool dead = state == DYING || state == OVER;
  if (dead) {                                                   // la tete avance dans l'obstacle puis s'arrete
    float k = fminf(0.5f, deadT * 0.1f);
    fx[0] = ox + X0 + sx[0] * CS + 4.5f + hitDx * CS * k; fy[0] = Y0 + sy[0] * CS + 4.5f + hitDy * CS * k;
    for (int i = 1; i < cnt; i++) { fx[i] = ox + X0 + sx[i] * CS + 4.5f; fy[i] = Y0 + sy[i] * CS + 4.5f; }
  }
  float hdx, hdy;
  if (dead) { hdx = hitDx; hdy = hitDy; }
  else {
    float tx_ = DX[dir] * fminf(1.f, p * 2.5f) + DX[pdir] * (1 - fminf(1.f, p * 2.5f)), ty_ = DY[dir] * fminf(1.f, p * 2.5f) + DY[pdir] * (1 - fminf(1.f, p * 2.5f));
    float l = sqrtf(tx_ * tx_ + ty_ * ty_); if (l < 0.01f) l = 1; hdx = tx_ / l; hdy = ty_ / l;
  }
  int tg = (animT % 110) < 18 ? (animT % 110) : 0;
  drawBody(fx, fy, cnt, hdx, hdy, bulge, dead, state == DYING && (deadT / 4) % 2 == 0, animT, tg, fb != nullptr);
  for (auto &pp : parts) if (pp.life > 0) canvas.fillRect((int)pp.x, (int)pp.y, 2, 2, pp.life > 8 ? pp.c : mixc(pp.c, PAL[IG + 2], 128));
  if (!fb) {                                                    // repli sans tampon : bandeau simple
    canvas.fillRect(0, 0, SCR_W, 14, PAL[IW + 1]);
    char b[24]; snprintf(b, sizeof b, "%lu", (unsigned long)score); txt(b, 16, -1, &fonts::Font2, TFT_WHITE);
    snprintf(b, sizeof b, "%lu", (unsigned long)best); txt(b, SCR_W - 4, -1, &fonts::Font2, PAL[CGD], textdatum_t::top_right);
  }
  char b[16]; snprintf(b, sizeof b, "LV%d", level); txt(b, 102, 4, &fonts::Font0, PAL[IP + 3], textdatum_t::top_right);
  if (state == PAUSED) ui::pause();
  if (state == OVER) ui::gameOver("OYUN BITTI", score, best, (score) > 0 && (uint32_t)(score) >= (uint32_t)(best));
}

static void turn(int d) {
  if (qn >= 2) return;
  int basis = qn > 0 ? q[qn - 1] : dir;
  q[qn++] = (basis + d + 4) & 3;
}

void loop() {
  uint32_t now = micros();
  if (last == 0) last = now;
  acc += now - last; last = now; if (acc > 100000) acc = 100000;
  bool a = M5.BtnA.wasPressed(), b = M5.BtnB.wasPressed(), p = BTN_PWR.wasPressed();
  switch (state) {
    case TITLE: if (a || b) { reset(); state = PLAY; sfx(660, 40); } break;
    case PLAY: if (p) { state = PAUSED; sfx(440, 50); } else { bool aL = aIsLeft(); if (a) turn(aL ? 3 : 1); if (b) turn(aL ? 1 : 3); } break;   // bouton de gauche = tourner a gauche (#16)
    case PAUSED: if (p || a || b) { state = PLAY; sfx(660, 50); } break;
    case OVER: if ((a || b) && deadT > 40) { reset(); state = PLAY; sfx(660, 40); } break;
    default: break;
  }
  while (acc >= STEP_US) { step(); acc -= STEP_US; }
  render();
  bgm::run(1, state == PLAY);
  present(0, 0);
}

void icon(int x, int y) {
  for (int j = 0; j < 7; j++) for (int i = 0; i < 7; i++) canvas.fillRect(x + 4 + i * 8, y + 4 + j * 8, 8, 8, ((i + j) & 1) ? PAL[IG + 2] : PAL[IG + 1]);   // pelouse
  for (int k = 0; k < 4; k++) canvas.drawRect(x + k, y + k, 64 - 2 * k, 64 - 2 * k, k == 0 ? PAL[IF_] : k == 3 ? PAL[IG] : PAL[IF_ + 2]);   // haie
  canvas.drawPixel(x + 12, y + 20, PAL[IP + 4]); canvas.drawPixel(x + 46, y + 14, PAL[IT + 4]); canvas.drawPixel(x + 20, y + 50, PAL[IB + 4]);
  static float ix[40], iy[40]; int N = 34;
  for (int i = 0; i < N; i++) {                                 // un S : la tete en haut a droite
    float u = i / (float)(N - 1);
    ix[i] = x + 48 - u * 34 + (u > 0.5f ? 0 : 0); iy[i] = y + 16 + u * 32;
    float ang = u * 6.2832f * 1.0f; ix[i] = x + 32 + cosf(ang + 1.2f) * (18 - u * 4); iy[i] = y + 32 - sinf(ang + 1.2f) * 14 + (u - 0.5f) * 8;
  }
  float hdx = ix[0] - ix[1], hdy = iy[0] - iy[1], l = sqrtf(hdx * hdx + hdy * hdy); if (l < 0.01f) l = 1; hdx /= l; hdy /= l;
  drawBody(ix, iy, N, hdx, hdy, 99, false, false, 0, 6);
  blit565(S_APPLE, x + 48, y + 45, PAL + IB);
}

void preview(int cx, int cy) {
  float px[8], py[8]; int n = 8; float t = millis() * 0.004f;
  for (int i = 0; i < n; i++) { px[i] = cx + 18 - i * 5.0f; py[i] = cy + sinf(t - i * 0.8f) * 4.0f; }
  drawBody(px, py, n, 1.0f, 0.0f, -9.0f, false, false, (int)(millis() / 50), 0);
}

}  // namespace snake
