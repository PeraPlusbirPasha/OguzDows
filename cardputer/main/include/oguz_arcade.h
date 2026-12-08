#pragma once
#include "oguz_shell.h"
#define OGUZ_ARCADE_W 20
#define OGUZ_ARCADE_H 14
typedef enum { OGUZ_GAME_PLATFORM, OGUZ_GAME_TETRIS, OGUZ_GAME_RACE } oguz_game_kind_t;
typedef struct {
    oguz_game_kind_t kind;
    uint8_t cells[OGUZ_ARCADE_H][OGUZ_ARCADE_W];
    uint32_t rng, ticks;
    uint16_t score, high_score;
    int x, y, velocity, rotation, piece;
    bool running, over;
} oguz_arcade_t;
void oguz_arcade_init(oguz_arcade_t *, oguz_game_kind_t, uint32_t, uint16_t);
void oguz_arcade_key(oguz_arcade_t *, oguz_shell_key_t);
void oguz_arcade_step(oguz_arcade_t *);
bool oguz_arcade_pixel(const oguz_arcade_t *, int, int);
unsigned oguz_arcade_tick_ms(const oguz_arcade_t *);
