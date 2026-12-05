#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "oguz_shell.h"

/*
 * Built-in, original "Cay Molasi" (Snake) mini-game. No ROM/BIOS required.
 * Pure C deterministic model: 30 x 14 cell board rendered on 240 x 98 px.
 */
#define OGUZ_SNAKE_COLS 30
#define OGUZ_SNAKE_ROWS 14
#define OGUZ_SNAKE_MAX_LEN 128

typedef enum {
    OGUZ_SNAKE_READY = 0,
    OGUZ_SNAKE_RUNNING,
    OGUZ_SNAKE_PAUSED,
    OGUZ_SNAKE_OVER,
} oguz_snake_status_t;

typedef struct {
    uint8_t x[OGUZ_SNAKE_MAX_LEN];
    uint8_t y[OGUZ_SNAKE_MAX_LEN];
    uint16_t length;
    oguz_shell_key_t dir;
    oguz_shell_key_t queued_dir;
    uint8_t food_x;
    uint8_t food_y;
    uint16_t score;
    uint16_t high_score;
    uint32_t rng;
    oguz_snake_status_t status;
} oguz_snake_t;

void oguz_snake_init(oguz_snake_t *game, uint32_t seed, uint16_t high_score);
void oguz_snake_key(oguz_snake_t *game, oguz_shell_key_t key);
/* Advance one step when running. Returns 1=ate food, 2=died, 0=moved/nothing. */
int oguz_snake_step(oguz_snake_t *game);
uint16_t oguz_snake_tick_ms(const oguz_snake_t *game);
