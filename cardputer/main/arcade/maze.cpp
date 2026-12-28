// ============================================================================
//  LABYRINTHE A BILLE - penche le M5 pour faire rouler la bille jusqu'a la sortie verte
//  M5 (A) = jouer ; B (cote) = recalibrer ; HAUT (PWR) = pause
// ============================================================================
#include "oguz_arcade_common.h"
#include "px16.h"
#include <stdlib.h>

namespace maze {

static const uint32_t STEP_US = 20000;
static const int COLS = 16, ROWS = 8, CELL = 15, WT = 2;     // 16*15 = 240 ; 8*15 = 120 ; bande du bas = infos
static const float BALL_R = 4.0f;
enum State { TITLE, READY, PLAY, PAUSED, WIN };
static State state = TITLE;
static Preferences pr;
static uint32_t last = 0, acc = 0;
static uint8_t wallR[ROWS][COLS], wallB[ROWS][COLS];       // mur a droite / en bas de chaque case
struct Rect { int16_t x, y, w, h; };
static Rect walls[COLS * ROWS * 2 + 8]; static int nWalls = 0;
struct Hole { int cx, cy; }; static Hole holes[8]; static int nHoles = 0;
static float bx, by, vx, vy;
static int level = 1, bestLevel = 1, winT = 0, fallT = 0, animT = 0;
static uint32_t levelStart = 0, elapsed = 0;

static void addWall(int x, int y, int w, int h) { if (nWalls < (int)(sizeof(walls) / sizeof(walls[0]))) walls[nWalls++] = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h}; }

static void generate() {
  static uint8_t vis[ROWS][COLS];
  memset(wallR, 1, sizeof wallR); memset(wallB, 1, sizeof wallB); memset(vis, 0, sizeof vis);
  int stack[COLS * ROWS][2], sp = 0;
  stack[sp][0] = 0; stack[sp][1] = 0; sp++; vis[0][0] = 1;
  while (sp > 0) {
    int cx = stack[sp - 1][0], cy = stack[sp - 1][1];
    int dirs[4][2], n = 0;
    if (cx > 0 && !vis[cy][cx - 1]) { dirs[n][0] = -1; dirs[n++][1] = 0; }
    if (cx < COLS - 1 && !vis[cy][cx + 1]) { dirs[n][0] = 1; dirs[n++][1] = 0; }
    if (cy > 0 && !vis[cy - 1][cx]) { dirs[n][0] = 0; dirs[n++][1] = -1; }
    if (cy < ROWS - 1 && !vis[cy + 1][cx]) { dirs[n][0] = 0; dirs[n++][1] = 1; }
    if (!n) { sp--; continue; }
    int k = rnd(0, n - 1), dx = dirs[k][0], dy = dirs[k][1], nx = cx + dx, ny = cy + dy;
    if (dx == 1) wallR[cy][cx] = 0; else if (dx == -1) wallR[cy][nx] = 0;
    else if (dy == 1) wallB[cy][cx] = 0; else wallB[ny][cx] = 0;
    vis[ny][nx] = 1; stack[sp][0] = nx; stack[sp][1] = ny; sp++;
  }
  // quelques passages en plus pour que ce soit moins lineaire
  for (int i = 0; i < 6 + level; i++) {
    int cx = rnd(0, COLS - 2), cy = rnd(0, ROWS - 2);
    if (rnd(0, 1)) wallR[cy][cx] = 0; else wallB[cy][cx] = 0;
  }
  nWalls = 0;
  addWall(0, 0, COLS * CELL, WT); addWall(0, ROWS * CELL - WT, COLS * CELL, WT);
  addWall(0, 0, WT, ROWS * CELL); addWall(COLS * CELL - WT, 0, WT, ROWS * CELL);
  for (int cy = 0; cy < ROWS; cy++) for (int cx = 0; cx < COLS; cx++) {
    if (cx < COLS - 1 && wallR[cy][cx]) addWall((cx + 1) * CELL - WT / 2, cy * CELL, WT, CELL + 1);
    if (cy < ROWS - 1 && wallB[cy][cx]) addWall(cx * CELL, (cy + 1) * CELL - WT / 2, CELL + 1, WT);
  }
  // chemin le plus court depart -> sortie (BFS) : on n'y met jamais de trou, sinon le niveau serait impossible
  static int8_t par[ROWS][COLS]; static uint8_t onPath[ROWS][COLS];
  memset(par, -1, sizeof par); memset(onPath, 0, sizeof onPath);
  { int q[COLS * ROWS][2], qh = 0, qt = 0; q[qt][0] = 0; q[qt++][1] = 0; par[0][0] = 4;
    while (qh < qt) {
      int cx = q[qh][0], cy = q[qh][1]; qh++;
      if (cx < COLS - 1 && !wallR[cy][cx] && par[cy][cx + 1] < 0) { par[cy][cx + 1] = 2; q[qt][0] = cx + 1; q[qt++][1] = cy; }
      if (cx > 0 && !wallR[cy][cx - 1] && par[cy][cx - 1] < 0) { par[cy][cx - 1] = 0; q[qt][0] = cx - 1; q[qt++][1] = cy; }
      if (cy < ROWS - 1 && !wallB[cy][cx] && par[cy + 1][cx] < 0) { par[cy + 1][cx] = 3; q[qt][0] = cx; q[qt++][1] = cy + 1; }
      if (cy > 0 && !wallB[cy - 1][cx] && par[cy - 1][cx] < 0) { par[cy - 1][cx] = 1; q[qt][0] = cx; q[qt++][1] = cy - 1; }
    }
    int cx = COLS - 1, cy = ROWS - 1;      // remonte : 0 = vient de gauche, 1 = du haut, 2 = de droite, 3 = du bas
    while (!(cx == 0 && cy == 0)) { onPath[cy][cx] = 1; int d = par[cy][cx]; if (d == 0) cx++; else if (d == 2) cx--; else if (d == 1) cy++; else cy--; }
    onPath[0][0] = 1; }
  nHoles = 0;
  int want = level - 1 + difi(-1, 0, 1); if (want < 0) want = 0; if (want > 7) want = 7;
  for (int tries = 0; nHoles < want && tries < 100; tries++) {
    int cx = rnd(0, COLS - 1), cy = rnd(0, ROWS - 1);
    if (cx + cy < 3 || (cx >= COLS - 2 && cy >= ROWS - 2) || onPath[cy][cx]) continue;
    bool dup = false; for (int i = 0; i < nHoles; i++) if (holes[i].cx == cx && holes[i].cy == cy) dup = true;
    if (dup) continue;
    holes[nHoles++] = {cx, cy};
  }
}
/* rc83: Buyuk tamponlar BSS yerine heap'te (DIRAM butcesini korumak icin). */
static uint8_t (*wl)[30] = nullptr;              // plan des murs, 1 bit par pixel (dessin)
static bool ensureWl() {
  if (!wl) { wl = (uint8_t (*)[30])malloc(120u * 30u); if (!wl) return false; memset(wl, 0, 120u * 30u); }
  return true;
}
static inline bool isWall(int x, int y) { return wl && (unsigned)x < 240 && (unsigned)y < 120 && (wl[y][x >> 3] >> (x & 7) & 1); }
static bool baked = false;                       // decor fixe deja dessine dans le tampon ?
static void wallMap() {
  baked = false;
  if (!ensureWl()) return;
  memset(wl, 0, 120u * 30u);
  for (int i = 0; i < nWalls; i++) { const Rect& r = walls[i]; for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) if (x < 240 && y < 120) wl[y][x >> 3] |= 1 << (x & 7); }
}
static void placeBall() { bx = CELL / 2; by = CELL / 2; vx = vy = 0; fallT = 0; }
static void newLevel() { generate(); wallMap(); placeBall(); levelStart = millis(); elapsed = 0; }

void begin() {
  pr.begin(dns("maze"), false); bestLevel = pr.getInt("lvl", 1);
  tilt::load();
  level = 1; state = TITLE; px16::init(); generate(); wallMap(); placeBall(); last = 0; acc = 0; animT = 0;
}

static void moveAxis(bool horiz, float d) {
  if (horiz) bx += d; else by += d;
  for (int i = 0; i < nWalls; i++) {
    const Rect &r = walls[i];
    float cx = clampf(bx, r.x, r.x + r.w), cy = clampf(by, r.y, r.y + r.h);
    float dx = bx - cx, dy = by - cy;
    if (dx * dx + dy * dy < BALL_R * BALL_R) {
      if (horiz) { bx = (d > 0) ? r.x - BALL_R : r.x + r.w + BALL_R; vx = -vx * 0.3f; }
      else       { by = (d > 0) ? r.y - BALL_R : r.y + r.h + BALL_R; vy = -vy * 0.3f; }
    }
  }
}

static void step() {
  animT++;
  if (state == TITLE || state == WIN) { if (state == WIN) winT++; return; }
  tilt::update();
  if (fallT > 0) { if (--fallT == 0) placeBall(); return; }
  float tx = tilt::x(), ty = -tilt::y();
  if (fabsf(tx) < 0.06f) tx = 0;
  if (fabsf(ty) < 0.06f) ty = 0;
  vx += tx * 0.20f; vy += ty * 0.20f;
  vx *= 0.96f; vy *= 0.96f;
  vx = clampf(vx, -3.5f, 3.5f); vy = clampf(vy, -3.5f, 3.5f);
  for (int s = 0; s < 2; s++) { moveAxis(true, vx * 0.5f); moveAxis(false, vy * 0.5f); }
  elapsed = millis() - levelStart;
  for (int i = 0; i < nHoles; i++) {
    float dx = bx - (holes[i].cx * CELL + CELL / 2), dy = by - (holes[i].cy * CELL + CELL / 2);
    if (dx * dx + dy * dy < 3.2f * 3.2f) { fallT = 40; vx = vy = 0; bx = holes[i].cx * CELL + CELL / 2; by = holes[i].cy * CELL + CELL / 2; sfx(300, 80); sfx(120, 200, false); return; }
  }
  float gx = (COLS - 1) * CELL + CELL / 2, gy = (ROWS - 1) * CELL + CELL / 2;
  if ((bx - gx) * (bx - gx) + (by - gy) * (by - gy) < 4.5f * 4.5f) {
    state = WIN; winT = 0; sfx(988, 80); sfx(1318, 80, false); sfx(1760, 160, false);
    trophy::record(trophy::T_MAZE, level + 1); if (level + 1 > bestLevel) { bestLevel = level + 1; pr.putInt("lvl", bestLevel); }
  }
}

// ---------------------------------------------------------------------------- dessin (remaster 16 bits, planche : tools/art/arcade4.py)
using namespace px16;
static void drawFloor() {                      // dalles sombres et calmes : seuls les murs sont clairs
  for (int y = 0; y < 120; y++) {
    int cy = y / CELL, fy = y % CELL; uint8_t* row = fb + y * 240;
    for (int cx = 0; cx < COLS; cx++) {
      uint32_t h = hsh(cx, cy, 7); bool dark = h % 5 < 2, rose = h % 9 == 0, moss = h % 7 == 3;
      for (int fx = 0; fx < CELL; fx++) {
        int x = cx * CELL + fx; uint32_t n = hsh(x, y, 3); uint8_t v = IS + 1;
        if (dark && !(((x + y) & 1) || h % 5)) v = IS;
        if (fx == 14 || fy == 14) v = ((x + y) & 1) ? IS : IS + 1;
        else if (rose) { int d = abs(fx - 7) + abs(fy - 7); if (d == 3 || d == 4) v = IB + 1; else if (d == 0) v = IE + 1; else if (n % 23 == 0) v = IS; }
        else if (n % 23 == 0) v = IS; else if (n % 61 == 0) v = IS + 2;
        if (moss && fx && fy && fx + fy < 6 + (int)(n & 3)) v = IF_ + 1 + (n & 1);
        row[x] = v;
      }
    }
  }
}
static void drawTorch(int tx, int ty) {
  glow(tx, ty, 13.5f + sinf(animT * 0.25f + tx), IS, IE);
  static const int8_t WD[5] = {0, 1, 1, 2, 1};
  for (int j = 0; j < 5; j++) for (int x = -WD[j]; x <= WD[j]; x++)
    pset(tx + x + ((animT / 6 + j) % 4 == 0 && j < 2 ? 1 : 0), ty + j, j == 3 && x == 0 ? CWH : (abs(x) < WD[j] || j == 1) ? CGD : IT + 3);
}
// Le decor ne bouge pas : dessine une seule fois par niveau (bake), puis seules les zones animees sont refaites a chaque image.
static const int TX[4] = {60, 180, 1, 238}, TY[4] = {0, 0, 62, 40};
static const int TW_ = 31, TH_ = 31; static uint8_t (*under)[TH_ * TW_] = nullptr;      // decor sous chaque torche (halo compris)
static bool ensureUnder() {
  if (!under) { under = (uint8_t (*)[TH_ * TW_])malloc(4u * TH_ * TW_); if (!under) return false; memset(under, 0, 4u * TH_ * TW_); }
  return true;
}
static uint8_t shU[12 * 12]; static int shX, shY; static bool shOn = false;   // decor sous l'ombre de la bille
static void grab(uint8_t* d, int x0, int y0, int w, int h, bool put) {
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { int a = x0 + x, b = y0 + y; if ((unsigned)a < 240 && (unsigned)b < 120) { uint8_t& v = fb[b * 240 + a]; if (put) v = d[y * w + x]; else d[y * w + x] = v; } }
}
static void bake() {
  drawFloor();
  for (int i = 0; i < nHoles; i++) {           // puits : rebord eclaire, eau noire
    int cx = holes[i].cx * CELL + 7, cy = holes[i].cy * CELL + 7;
    for (int y = -6; y <= 6; y++) for (int x = -6; x <= 6; x++) { int d = x * x + y * y; if (d > 39) continue; pset(cx + x, cy + y, d > 25 ? (y > 1 ? IS + 3 : IS) : (d < 14 || y < 0) ? CBK : IB); }
  }
  for (int y = 0; y < 120; y++) for (int x = 0; x < 240; x++) if (isWall(x, y) && !isWall(x, y + 1)) {        // ombre portee sous les murs
    for (int k = 3; k <= 4; k++) if (y + k < 120 && !isWall(x, y + k) && (k < 4 || ((x + y) & 1))) shade(x, y + k); }
  for (int y = 0; y < 120; y++) for (int x = 0; x < 240; x++) if (isWall(x, y)) {                              // dessus clair + face sombre de 2 px
    pset(x, y, !isWall(x, y - 1) ? IE + 4 : (hsh(x, y, 5) & 3) ? IE + 3 : IE + 2);
    if (!isWall(x, y + 1)) for (int k = 1; k <= 2; k++) if (y + k < 120) pset(x, y + k, k == 1 && x % 5 ? IW + 1 : IW); }
  if (!ensureUnder()) { baked = true; return; }
  for (int i = 0; i < 4; i++) grab(under[i], TX[i] - 15, TY[i] - 15, TW_, TH_, false);
  shOn = false; baked = true;
}
static void render() {
  if (!fb) { canvas.fillScreen(P_K); return; }
  if (!baked) bake();
  if (shOn) { grab(shU, shX, shY, 12, 12, true); shOn = false; }
  for (int i = 0; i < nHoles; i++) { int cx = holes[i].cx * CELL + 7, cy = holes[i].cy * CELL + 7; uint8_t v = (animT / 16 + i) % 3 == 0 ? IB + 2 : CBK; pset(cx - 1, cy + 3, v); pset(cx, cy + 3, v); }
  int gx = (COLS - 1) * CELL + 7, gy = (ROWS - 1) * CELL + 7;                       // sortie : portail en spirale
  for (int y = -6; y <= 6; y++) for (int x = -6; x <= 6; x++) {
    float d = sqrtf((float)(x * x + y * y)); if (d > 6.4f || isWall(gx + x, gy + y) || isWall(gx + x, gy + y - 1) || isWall(gx + x, gy + y - 2)) continue;
    float k = sinf((atan2f((float)y, (float)x) + d * 0.9f - animT * 0.11f) * 2);
    pset(gx + x, gy + y, d > 5.6f ? IF_ : d < 1.3f ? CWH : k > 0.55f ? IG + 4 : k > 0 ? IG + 3 : k > -0.5f ? IF_ + 3 : IF_ + 1);
  }
  for (int i = 0; i < 4; i++) { if (under) grab(under[i], TX[i] - 15, TY[i] - 15, TW_, TH_, true); drawTorch(TX[i], TY[i]); }
  // bandeau bois
  for (int y = 0; y < 15; y++) for (int x = 0; x < 240; x++) {
    uint8_t v = y == 0 ? IW + 2 : y == 14 ? IW : IW + 1; if (y > 0 && y < 14 && (x + y * 3 + hsh(x / 9, y, 2) % 3) % 9 == 0) v = IW; pset(x, 120 + y, v); }
  char b[48]; snprintf(b, sizeof b, L("BOLUM %d", "NIVEAU %d"), level); text(b, 6, 125, CWH);
  snprintf(b, sizeof b, "%02lu:%02lu", (unsigned long)(elapsed / 60000), (unsigned long)((elapsed / 1000) % 60)); text(b, 110, 125, CGD);
  snprintf(b, sizeof b, "MAX %d", bestLevel); text(b, 234 - textW((int)strlen(b)), 125, IG + 4);
  int ix = (int)bx, iy = (int)by, rad = fallT > 0 ? (int)(BALL_R * fallT / 40.f) : (int)BALL_R; bool show = state != TITLE && rad > 0;
  if (show) { shX = ix - 4; shY = iy - 4; grab(shU, shX, shY, 12, 12, false); shOn = true; }
  if (show) for (int y = -rad; y <= rad; y++) for (int x = -rad; x <= rad; x++) if (x * x + y * y <= rad * rad) shade(ix + x + 2, iy + y + 2);
  convert();
  if (show) ballSkin(ix, iy, rad, IT);
  if (state == TITLE) {
    canvas.fillRoundRect(30, 22, 180, 72, 6, PAL[CBK]); canvas.fillRoundRect(32, 24, 176, 68, 5, PAL[IW + 1]); canvas.drawRoundRect(33, 25, 174, 66, 4, PAL[IE + 3]);
    txtO(L("MAZE", "LABYRINTHE"), SCR_W / 2, 30, &fonts::Font4, PAL[CGD], PAL[CBK], textdatum_t::top_center, 1.1f);
    txt(L("Topu yon tuslariyla cevir", "Penche pour rouler"), SCR_W / 2, 60, &fonts::Font0, PAL[CWH], textdatum_t::top_center);
    txt(L("Yesil portala ulas!", "Atteins le portail vert !"), SCR_W / 2, 75, &fonts::Font0, PAL[IG + 4], textdatum_t::top_center);
  }
  if (state == PAUSED) ui::pause();
  if (state == WIN) { snprintf(b, sizeof b, L("bolum %d - %lu sn","niveau %d en %lu s"), level, (unsigned long)(elapsed / 1000)); ui::notice(L("AFERIN!", "BRAVO !"), b, nullptr, P_S); }
}

void loop() {
  uint32_t now = micros();
  if (last == 0) last = now;
  acc += now - last; last = now; if (acc > 100000) acc = 100000;
  bool a = M5.BtnA.wasPressed(), p = BTN_PWR.wasPressed();
  switch (state) {
    case TITLE: if (a) { level = 1; newLevel(); state = PLAY; sfx(660, 40); } break;
        case PLAY: if (p) { state = PAUSED; sfx(440, 50); } break;
    case PAUSED: if (p || a) { state = PLAY; sfx(660, 50); levelStart = millis() - elapsed; } break;
    case WIN: if (a && winT > 40) { level++; newLevel(); state = PLAY; sfx(660, 40); } break;
    default: break;
  }
  while (acc >= STEP_US) { if (state != PAUSED) step(); acc -= STEP_US; }
  render();
  bgm::run(9, state == PLAY);
  present(0, 0);
}

void icon(int x, int y) {
  canvas.fillRoundRect(x, y, 64, 64, 6, P_D);
  auto wl = [&](int a, int b, int w, int h) { canvas.fillRect(a + 2, b + 2, w, h, P_K); canvas.fillRect(a, b, w, h, P_L); canvas.fillRect(a, b, w, 1, P_B); };
  wl(x + 3, y + 3, 58, 3); wl(x + 3, y + 58, 58, 3); wl(x + 3, y + 3, 3, 58); wl(x + 58, y + 3, 3, 58);
  wl(x + 3, y + 18, 34, 3); wl(x + 36, y + 18, 3, 24); wl(x + 18, y + 34, 34, 3); wl(x + 18, y + 34, 3, 20); wl(x + 18, y + 48, 26, 3); wl(x + 48, y + 3, 3, 20);
  pxDisc(x + 12, y + 12, 4, P_R, P_B, P_D);
  canvas.fillCircle(x + 51, y + 51, 6, P_K); canvas.fillCircle(x + 51, y + 51, 5, P_S); canvas.fillCircle(x + 51, y + 51, 2, P_B);
  canvas.fillCircle(x + 28, y + 26, 5, P_M); canvas.fillCircle(x + 28, y + 26, 4, P_K);
}

}  // namespace maze
