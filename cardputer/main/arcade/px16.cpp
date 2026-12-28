#include "oguz_arcade_common.h"
#include "px16.h"
namespace px16 {
const uint16_t PAL[48] = {0x19C4,0x2B45,0x4CC7,0x7E09,0xB70D,0x1184,0x1AC7,0x2BE9,0x4D0B,0x8E4E,0x4943,0x8AC6,0xBC09,0xDD4D,0xF672,0x30C1,0x59A3,0x8A84,0xB3C7,0xDD0B,0x5A47,0xB4D0,0xDE14,0xEEF8,0xFFBB,0x48A4,0x8945,0xC226,0xE349,0xF4CD,0x114A,0x2A71,0x3BF8,0x6D9C,0xB71F,0x2967,0x5AEE,0x8454,0xAD98,0xD6DC,0x5944,0xCC4D,0xED71,0xF654,0xFF39,0xFFDD,0x1083,0xF5C7};
const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
uint8_t* fb = nullptr;
static bool swap16 = true;
bool init() { fb = idxBuffer(); canvas.drawPixel(0, 0, 0x1234); swap16 = ((uint16_t*)canvas.getBuffer())[0] != 0x1234; return fb != nullptr; }
void bg(const uint8_t* full) { memcpy(fb, full, 240 * 135); }

template <typename Fn> static void forPix(const Sheet& S, uint8_t id, Fn fn) {
  const Spr& s = S.spr[id]; const int w = s.w, h = s.h; const uint8_t* d = S.blob + s.off;
  if (s.fmt == 0) { const uint8_t* lut = d; const uint8_t* px = d + s.nlut; int n = 0;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++, n++) { uint8_t b = px[n >> 1], v = (n & 1) ? (b & 15) : (b >> 4); if (v) fn(i, j, lut[v - 1]); } }
  else { int n = 0, tot = w * h; const uint8_t* p = d;
    while (n < tot) { int run = p[0]; uint8_t c = p[1]; p += 2; if (c != 255) for (int k = 0; k < run; k++) { int m = n + k, j = m / w; fn(m - j * w, j, c); } n += run; } }
}
void blit(const Sheet& s, uint8_t id, int x, int y, int from, int to) {
  forPix(s, id, [&](int i, int j, uint8_t c) { if (from >= 0 && c >= from && c < from + 5) c = (uint8_t)(c - from + to); pset(x + i, y + j, c); });
}
void blitHalf(const Sheet& s, uint8_t id, int x, int y) { forPix(s, id, [&](int i, int j, uint8_t c) { if (!(i & 1) && !(j & 1)) pset(x + i / 2, y + j / 2, c); }); }
static void skinRamp(uint16_t* R, int ramp);
void blitSkin(const Sheet& s, uint8_t id, int x, int y, bool raw) {
  uint16_t R[5];
  if (raw) for (int i = 0; i < 5; i++) R[i] = PAL[IT + i]; else skinRamp(R, IT);
  forPix(s, id, [&](int i, int j, uint8_t c) { canvas.drawPixel(x + i, y + j, c >= IT && c < IT + 5 ? R[c - IT] : PAL[c]); });
}
static uint8_t ballTone(int x, int y, int r) {   // 0..4 ton, 5 contour, 255 vide
  int d2 = x * x + y * y; float o = r + 1.1f, i = r + 0.35f;
  if (d2 > o * o) return 255;
  if (d2 > i * i) return 5;
  float li = (-0.6f * x - 0.65f * y) / r + 0.45f;
  return li > 1.0f ? 4 : li > 0.6f ? 3 : li > 0.1f ? 2 : li > -0.35f ? 1 : 0;
}
void ball(int cx, int cy, int r, int ramp) {
  for (int y = -r - 1; y <= r + 1; y++) for (int x = -r - 1; x <= r + 1; x++) { uint8_t t = ballTone(x, y, r); if (t != 255) pset(cx + x, cy + y, t == 5 ? CBK : ramp + t); }
  if (r > 1) { pset(cx - r / 2, cy - r / 2, CWH); pset(cx - r / 2 - 1, cy - r / 2, CWH); }
}
static void skinRamp(uint16_t* R, int ramp) {
  if (skin::c(0, 1) == 1) { for (int i = 0; i < 5; i++) R[i] = PAL[ramp + i]; return; }
  uint16_t a = skin::c(0, 0), d = skin::c(1, 0), h = skin::c(2, 0); R[0] = mixc(d, 0, 150); R[1] = d; R[2] = a; R[3] = mixc(a, h, 128); R[4] = h;
}
void ballSkin(int cx, int cy, int r, int ramp) {
  uint16_t R[5]; skinRamp(R, ramp);
  for (int y = -r - 1; y <= r + 1; y++) for (int x = -r - 1; x <= r + 1; x++) { uint8_t t = ballTone(x, y, r); if (t != 255) canvas.drawPixel(cx + x, cy + y, t == 5 ? PAL[CBK] : R[t]); }
  if (r > 1) { canvas.drawPixel(cx - r / 2, cy - r / 2, PAL[CWH]); canvas.drawPixel(cx - r / 2 - 1, cy - r / 2, PAL[CWH]); }
}
void shade(int x, int y) { if ((unsigned)x < 240 && (unsigned)y < 135) { uint8_t& v = fb[y * 240 + x]; if (v < 45 && v % 5) v--; } }
void glow(int cx, int cy, float r, int from, int to) {
  int R = (int)r; float k = 14.4f / r;            // (1 - d/r) * 0,9 compare a la trame 0..16
  for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) {
    int px_ = cx + x, py_ = cy + y; if ((unsigned)px_ >= 240 || (unsigned)py_ >= 135) continue;
    uint8_t& v = fb[py_ * 240 + px_]; if (v < from || v >= from + 5) continue;
    int d2 = x * x + y * y; if (d2 >= r * r) continue;
    if (14.4f - sqrtf((float)d2) * k > BAYER[py_ & 3][px_ & 3] + 0.5f) v = (uint8_t)(v - from + to);
  }
}
void sky4(const uint8_t* cols, const uint8_t* st) {
  for (int y = 0; y < 135; y++) {
    int k = 3; while (k > 0 && y < st[k]) k--;
    int f = k == 3 ? 0 : (y - st[k]) * 32 / (st[k + 1] - st[k]);
    uint8_t q[4]; for (int i = 0; i < 4; i++) q[i] = f > BAYER[y & 3][i] * 2 + 1 ? cols[k < 3 ? k + 1 : 3] : cols[k];
    uint8_t* row = fb + y * 240; for (int x = 0; x < 240; x += 4) memcpy(row + x, q, 4);
  }
}
void convert() {
  uint16_t* out = (uint16_t*)canvas.getBuffer(); uint16_t lut[48];
  for (int i = 0; i < 48; i++) lut[i] = swap16 ? (uint16_t)((PAL[i] >> 8) | (PAL[i] << 8)) : PAL[i];
  for (int i = 0; i < 240 * 135; i++) out[i] = lut[fb[i]];
}
static const char FK[] = "0123456789XFUELATVHSCOR -BDGIJKMNPQWYZ.:+!/";
static const uint16_t FV[] = {0x7B6F,0x2C97,0x73E7,0x73CF,0x5BC9,0x79CF,0x79EF,0x7292,0x7BEF,0x7BCF,0x5AAD,0x79A4,0x5B6F,0x79A7,0x4927,0x2BED,0x7492,0x5B6A,0x5BED,0x79CF,0x7927,0x7B6F,0x6BB5,0x0000,0x01C0,0x6BAE,0x6B6E,0x396B,0x7497,0x126A,0x5BAD,0x5FED,0x6B6D,0x6BA4,0x2B7B,0x5BFD,0x5A92,0x72A7,0x0002,0x0410,0x05D0,0x2482,0x12A4};
void text(const char* s, int x, int y, uint8_t col) {
  for (; *s; s++, x += 4) {
    const char* k = strchr(FK, *s); if (!k) continue;
    uint16_t g = FV[k - FK];
    for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) if (g & (1 << (14 - (j * 3 + i)))) pset(x + i + 1, y + j + 1, CBK);
    for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) if (g & (1 << (14 - (j * 3 + i)))) pset(x + i, y + j, col);
  }
}
void plate(int x0, int y0, int w, int h) {
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
    pset(x0 + x, y0 + y, (x == 0 || x == w - 1 || y == 0 || y == h - 1) ? CBK : y == 1 ? IS + 1 : ((x + y) & 1) ? IB : IS);
}
}
