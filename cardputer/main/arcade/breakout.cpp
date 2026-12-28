// ============================================================================
//  CASSE-BRIQUES - M5 a l'horizontale : pencher a droite / a gauche = la raquette suit
//  M5 (A) = jouer / lancer la balle ; B (cote) = recalibrer ; HAUT (PWR) = pause
// ============================================================================
#include "oguz_arcade_common.h"
#include "breakout_art.h"

namespace breakout {

static const uint32_t STEP_US = 20000;               // 50 Hz
static const int COLS = 12, MAXROWS = 7, BW = 18, BH = 7, PITCH_X = 20, PITCH_Y = 9, TOP = 20;
static const int PAD_Y = 124, PAD_H = 4, PAD_W = 52, HUD_H = 15;
static const float BALL_R = 3.0f;
enum State { TITLE, READY, PLAY, PAUSED, LEVELUP, OVER };
static State state = TITLE;
static Preferences pr;
static uint32_t last = 0, acc = 0;
static uint8_t hp[MAXROWS][COLS];
static int rows = 4, bricksLeft = 0;
static float padX = 120, padV = 0;
static float bx, by, vx, vy;
static bool stuck = true;
static int lives = 3, level = 1, endT = 0, animT = 0, hits = 0;
static uint32_t score = 0, best = 0;
// ---- effets visuels
struct Part { float x, y, vx, vy; uint8_t life; uint8_t col; };      // col = indice de palette
static Part parts[48]; static float trx[7], try_[7]; static int flashT = 0, padFlash = 0, shake = 0;
static void burst(float x, float y, uint8_t col, int n) {
  for (int i = 0; i < n; i++) for (auto& p : parts) if (!p.life) { p.x = x + rnd(0, 16) - 8; p.y = y + rnd(0, 6) - 3; p.vx = ((int)rnd(0, 100) - 50) * 0.03f; p.vy = -((int)rnd(0, 100)) * 0.025f - 0.4f; p.life = 22 + rnd(0, 14); p.col = col; break; }
}

static const uint8_t ROWCOL[MAXROWS] = {px16::IT, px16::IE, px16::IG, px16::IB, px16::IF_, px16::IT, px16::IE};      // rampe de gemme par rangee

static void buildLevel() {
  rows = 4 + (level - 1); if (rows > MAXROWS) rows = MAXROWS;
  bricksLeft = 0;
  memset(hp, 0, sizeof hp);
  for (int r = 0; r < rows; r++) for (int c = 0; c < COLS; c++) {
    if (level > 1 && rnd(0, 99) < 8 + level * 2) continue;          // quelques trous a partir du niveau 2
    hp[r][c] = (level >= 3 && r == 0) ? 2 : 1;                       // rangee du haut : 2 coups
    bricksLeft++;
  }
}
static float baseSpeed() { float s = 2.3f + 0.25f * (level - 1) + hits * 0.012f; s *= dif(0.88f, 1.0f, 1.12f); return s > 4.0f * dif(0.88f, 1.0f, 1.12f) ? 4.0f * dif(0.88f, 1.0f, 1.12f) : s; }
static void stick() { stuck = true; bx = padX; by = PAD_Y - BALL_R - 1; vx = vy = 0; }
static void reset() {
  lives = difi(5, 3, 2); level = 1; score = 0; hits = 0; padX = SCR_W / 2; padV = 0; animT = 0; endT = 0;
  buildLevel(); stick();
}
void begin() {
  pr.begin(dns("breakout"), false); best = pr.getInt("best", 0);
  tilt::load(); px16::init();
  reset(); state = TITLE; last = 0; acc = 0;
}

static void launch() {
  stuck = false; float s = baseSpeed();
  float a = ((int)rnd(0, 40) - 20) * 0.01f + (padV > 0.5f ? 0.25f : (padV < -0.5f ? -0.25f : 0.f));
  vx = s * sinf(a); vy = -s * cosf(a);
  sfx(660, 30); sfx(990, 40, false);
}
static void gameOver() {
  state = OVER; endT = 0;
  trophy::record(trophy::T_BREAKOUT, score); if (score > best) { best = score; pr.putInt("best", best); }
  sfx(300, 120); sfx(120, 300, false);
}

// teste la balle contre les briques ; retourne true si touchee (et detruit/abime la brique)
static bool hitBrick() {
  int c0 = (int)((bx - BALL_R - 1) / PITCH_X), c1 = (int)((bx + BALL_R - 1) / PITCH_X);
  int r0 = (int)((by - BALL_R - TOP) / PITCH_Y), r1 = (int)((by + BALL_R - TOP) / PITCH_Y);
  if (by - BALL_R - TOP < 0) r0 = 0;
  for (int r = r0; r <= r1; r++) for (int c = c0; c <= c1; c++) {
    if (r < 0 || r >= rows || c < 0 || c >= COLS || !hp[r][c]) continue;
    float x0 = 1 + c * PITCH_X, y0 = TOP + r * PITCH_Y;
    float nx = clampf(bx, x0, x0 + BW), ny = clampf(by, y0, y0 + BH);
    float dx = bx - nx, dy = by - ny;
    if (dx * dx + dy * dy <= BALL_R * BALL_R) {
      if (--hp[r][c] == 0) { bricksLeft--; score += 10 * (rows - r); hits++; sfx(700 + (MAXROWS - r) * 110, 40); burst(x0 + BW / 2, y0 + BH / 2, ROWCOL[r] + 3, 9); }
      else { sfx(300, 40); burst(x0 + BW / 2, y0 + BH / 2, px16::IS + 4, 4); }
      return true;
    }
  }
  return false;
}

static void step() {
  animT++;
  for (auto& p : parts) if (p.life) { p.life--; p.x += p.vx; p.y += p.vy; p.vy += 0.09f; }
  if (flashT) flashT--;
  if (padFlash) padFlash--;
  if (shake) shake--;
  if (!stuck && state == PLAY) { for (int i = 6; i > 0; i--) { trx[i] = trx[i - 1]; try_[i] = try_[i - 1]; } trx[0] = bx; try_[0] = by; }
  else for (int i = 0; i < 7; i++) { trx[i] = bx; try_[i] = by; }
  if (state == TITLE || state == OVER || state == PAUSED) { if (state == OVER) endT++; return; }
  if (state == LEVELUP) { endT++; return; }
  tilt::update();
  float t = ctrl::x(); if (fabsf(t) < 0.07f) t = 0; else t = t > 0 ? t - 0.07f : t + 0.07f;
  float target = t * 7.5f;
  padV += (target - padV) * 0.3f;
  padX += padV; padX = clampf(padX, PAD_W / 2.f, SCR_W - PAD_W / 2.f);
  if (stuck) { bx = padX; by = PAD_Y - BALL_R - 1; return; }
  // balle : 2 sous-pas par image
  for (int s = 0; s < 2; s++) {
    bx += vx * 0.5f;
    if (bx < BALL_R) { bx = BALL_R; vx = fabsf(vx); sfx(500, 15); }
    if (bx > SCR_W - BALL_R) { bx = SCR_W - BALL_R; vx = -fabsf(vx); sfx(500, 15); }
    if (hitBrick()) { vx = -vx; bx += vx * 0.5f; }
    by += vy * 0.5f;
    if (by < HUD_H + BALL_R) { by = HUD_H + BALL_R; vy = fabsf(vy); sfx(500, 15); }
    if (hitBrick()) { vy = -vy; by += vy * 0.5f; }
    // raquette
    if (vy > 0 && by + BALL_R >= PAD_Y && by - BALL_R <= PAD_Y + PAD_H && bx > padX - PAD_W / 2.f - BALL_R && bx < padX + PAD_W / 2.f + BALL_R) {
      float rel = clampf((bx - padX) / (PAD_W / 2.f + BALL_R), -1.f, 1.f);
      float a = rel * 1.05f + padV * 0.03f; a = clampf(a, -1.1f, 1.1f);
      float sp = baseSpeed();
      vx = sp * sinf(a); vy = -sp * cosf(a); by = PAD_Y - BALL_R;
      sfx(440, 25); padFlash = 8; burst(bx, PAD_Y, px16::CGD, 3);
    }
  }
  if (bricksLeft <= 0) { state = LEVELUP; endT = 0; sfx(988, 80); sfx(1318, 80, false); sfx(1760, 160, false); return; }
  if (by > SCR_H + BALL_R) {
    if (--lives <= 0) { gameOver(); return; }
    sfx(200, 100); sfx(110, 160, false); shake = 12; stick();
  }
}

// ---------------------------------------------------------------------------- dessin (remaster 16 bits, planche : tools/art/arcade4.py)
using namespace px16;
static const Sheet ART = {brkart::SPR, brkart::BLOB};
static void backdrop() {                       // la forge : fond exporte, lave et etincelles animees
  bg(brkart::BG);
  for (int x = 0; x < 240; x++) {
    float w = 128 + 1.2f * sinf(x * 0.11f + animT * 0.06f) + 0.8f * sinf(x * 0.23f - animT * 0.045f);
    for (int y = 127; y < 135; y++) { float k = y - w; if (k >= 0) fb[y * 240 + x] = k < 1 ? CGD : k < 2.4f ? IT + 3 : k < 5 ? IT + 2 : IT + 1; }
  }
  for (int i = 0; i < 16; i++) { uint32_t h = hsh(i, 4, 4); int y = 126 - (int)((animT * (1 + h % 3) / 4 + (h >> 4)) % 100); int x = (int)((h >> 2) % 240) + (int)(3 * sinf(y * 0.12f + i)); pset(x, y, y > 90 ? CGD : y > 60 ? IT + 3 : IT + 1); }
}
static void render() {
  if (!fb) { canvas.fillScreen(P_K); return; }
  backdrop();
  int sx = shake ? (int)(esp_random() % 5) - 2 : 0;
  for (int r = 0; r < rows; r++) for (int c = 0; c < COLS; c++) if (hp[r][c]) {
    int x = 1 + c * PITCH_X + sx, y = TOP + r * PITCH_Y;
    for (int i = 1; i <= BW; i++) { pset(x + i, y + BH, CBK); pset(x + i, y + BH + 1, CBK); }                   // ombre
    if (level >= 3 && r == 0) blit(ART, hp[r][c] == 2 ? brkart::S_STEEL : brkart::S_CRACK, x, y);             // acier : 2 coups, fissure apres le premier
    else blit(ART, brkart::S_GEM, x, y, IT, ROWCOL[r]);
  }
  for (auto& p : parts) if (p.life) { uint8_t c = p.life < 8 && p.col < 45 && p.col % 5 ? p.col - 1 : p.col; pset((int)p.x, (int)p.y, c); if (p.life > 12) { pset((int)p.x + 1, (int)p.y, c); pset((int)p.x, (int)p.y + 1, c); pset((int)p.x + 1, (int)p.y + 1, c); } }
  if (state != TITLE && !stuck) {                                                                              // trainee de braise
    static const uint8_t TC[4] = {CGD, IT + 3, IT + 2, IT + 1};
    for (int i = 3; i >= 0; i--) { int r = i < 1 ? 2 : i < 3 ? 1 : 0, cx = (int)trx[1 + i], cy = (int)try_[1 + i]; for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) if (x * x + y * y <= r * r + 1) pset(cx + x, cy + y, TC[i]); }
  }
  char b[24];
  snprintf(b, sizeof b, "%lu", (unsigned long)score); text(b, 6, 4, CWH);
  snprintf(b, sizeof b, L("BOLUM %d","NIVEAU %d"), level); text(b, SCR_W / 2 - (int)strlen(b) * 2, 4, CGD);
  for (int i = 0; i < lives; i++) blit(ART, brkart::S_HEART, SCR_W - 12 - i * 10, 3);
  convert();
  int px = (int)padX - PAD_W / 2;
  blitSkin(ART, brkart::S_PADDLE, px, PAD_Y - 2);
  if (padFlash) canvas.drawFastHLine(px + 9, PAD_Y - 1, PAD_W - 18, PAL[CWH]);
  if (state != TITLE) ballSkin((int)bx, (int)by, 3, IE);
  if (state == TITLE) {
    txtO(L("BREAKOUT","CASSE-BRIQUES"), SCR_W / 2, 62, &fonts::Font4, PAL[CGD], PAL[CBK], textdatum_t::top_center, 1.1f);
    if (best > 0) { snprintf(b, sizeof b, L("REKOR %lu","REKOR %lu"), (unsigned long)best); txtO(b, SCR_W / 2, 92, &fonts::Font2, PAL[CWH], PAL[CBK], textdatum_t::top_center); }
    else if ((animT / 25) & 1) txtO(L("SPACE: BASLA", "APPUIE SUR A"), SCR_W / 2, 95, &fonts::Font0, PAL[CWH], PAL[CBK], textdatum_t::top_center);
  }
  if (state == PAUSED) ui::pause();
  if (state == LEVELUP) { char b2[24]; snprintf(b2, sizeof b2, "SKOR %lu", (unsigned long)score); ui::notice(L("BOLUM TAMAM!", "NIVEAU REUSSI !"), b2, L("SPACE: sonraki bolum", "A : niveau suivant"), P_S); }
  if (state == OVER) ui::gameOver("OYUN BITTI", score, best, score > 0 && score >= best);
}

void loop() {
  uint32_t now = micros();
  if (last == 0) last = now;
  acc += now - last; last = now; if (acc > 100000) acc = 100000;
  bool a = M5.BtnA.wasPressed(), p = BTN_PWR.wasPressed();
  switch (state) {
    case TITLE: if (a) { reset(); state = PLAY; sfx(660, 40); } break;
        case PLAY: if (p) { state = PAUSED; sfx(440, 50); } else if (a && stuck) launch(); break;
    case PAUSED: if (p || a) { state = PLAY; sfx(660, 50); } break;
    case LEVELUP: if (a && endT > 40) { level++; buildLevel(); stick(); state = PLAY; sfx(660, 40); } break;
    case OVER: if (a && endT > 40) { reset(); state = PLAY; sfx(660, 40); } break;
    default: break;
  }
  while (acc >= STEP_US) { step(); acc -= STEP_US; }
  render();
  bgm::run(10, state == PLAY);
  present(0, 0);
}

void icon(int x, int y) {                       // secours : le menu affiche l'icone de icons_art.h
  canvas.fillRoundRect(x, y, 64, 64, 6, PAL[IS]);
  for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) blitSkin(ART, brkart::S_GEM, x + 4 + c * 19, y + 6 + r * 9);
  ballSkin(x + 34, y + 42, 3, IE); blitSkin(ART, brkart::S_PADDLE, x + 6, y + 52);
}

}  // namespace breakout
