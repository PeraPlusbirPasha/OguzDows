// Moteur pixel art commun (remasters 16 bits) : palette 48 couleurs, tampon d'indices, sprites 4 bits / RLE, police 3x5.
// Une image = fond (bg) -> pset / blit dans le tampon -> convert() vers le canvas -> elements aux couleurs du skin (blitSkin).
#pragma once
#include <stdint.h>
namespace px16 {
enum { IG = 0, IF_ = 5, IE = 10, IW = 15, IP = 20, IT = 25, IB = 30, IS = 35, IK = 40, CWH = 45, CBK = 46, CGD = 47 };   // rampes de 5 tons (0 = le plus sombre) + blanc, noir, or
struct Spr { uint16_t w, h; uint8_t fmt, nlut; uint32_t off; };
struct Sheet { const Spr* spr; const uint8_t* blob; };
extern const uint16_t PAL[48];
extern uint8_t* fb;
bool init();                                    // a appeler dans begin() ; false = pas de memoire
static inline void pset(int x, int y, uint8_t c) { if ((unsigned)x < 240 && (unsigned)y < 135) fb[y * 240 + x] = c; }
static inline uint32_t hsh(int x, int y, int sd) { return (((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u) ^ ((uint32_t)sd * 83492791u)) & 0xffff; }
extern const uint8_t BAYER[4][4];
void bg(const uint8_t* full);                   // fond plein ecran 240x135
void blit(const Sheet& s, uint8_t id, int x, int y, int from = -1, int to = 0);   // from -> to : remplace une rampe par une autre
void blitHalf(const Sheet& s, uint8_t id, int x, int y);                           // un pixel sur deux : icone de vie
void blitSkin(const Sheet& s, uint8_t id, int x, int y, bool raw = false);         // sur le canvas, rampe terre-cuite = couleurs du skin (raw : couleurs d'origine)
void ball(int cx, int cy, int r, int ramp);     // bille eclairee, dans le tampon
void ballSkin(int cx, int cy, int r, int ramp); // la meme sur le canvas : couleurs du skin, sinon la rampe donnee
void shade(int x, int y);                       // assombrit un pixel d'un ton (ombre portee)
void glow(int cx, int cy, float r, int from, int to);   // halo trame : remplace la rampe from par la rampe to
void sky4(const uint8_t* cols, const uint8_t* stops);   // ciel en 4 couleurs, transitions tramees
void convert();
void text(const char* s, int x, int y, uint8_t col);                               // 3x5 avec ombre, 4 px par lettre
static inline int textW(int n) { return n * 4; }
void plate(int x, int y, int w, int h);                                            // petite plaque metal (compteurs)
}
