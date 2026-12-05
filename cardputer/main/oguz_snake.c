#include "oguz_snake.h"

#include <string.h>

static uint32_t next_rng(oguz_snake_t *g) {
    uint32_t x = g->rng ? g->rng : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return x;
}

static bool occupies(const oguz_snake_t *g, uint8_t x, uint8_t y, uint16_t limit) {
    for (uint16_t i = 0; i < limit; ++i) {
        if (g->x[i] == x && g->y[i] == y) return true;
    }
    return false;
}

static void place_food(oguz_snake_t *g) {
    if (g->length >= OGUZ_SNAKE_COLS * OGUZ_SNAKE_ROWS || g->length >= OGUZ_SNAKE_MAX_LEN) {
        g->status = OGUZ_SNAKE_OVER;
        return;
    }
    for (unsigned attempt = 0; attempt < 512; ++attempt) {
        const uint32_t r = next_rng(g);
        const uint8_t fx = (uint8_t)(r % OGUZ_SNAKE_COLS);
        const uint8_t fy = (uint8_t)((r >> 8) % OGUZ_SNAKE_ROWS);
        if (!occupies(g, fx, fy, g->length)) {
            g->food_x = fx;
            g->food_y = fy;
            return;
        }
    }
    for (uint8_t y = 0; y < OGUZ_SNAKE_ROWS; ++y) {
        for (uint8_t x = 0; x < OGUZ_SNAKE_COLS; ++x) {
            if (!occupies(g, x, y, g->length)) { g->food_x = x; g->food_y = y; return; }
        }
    }
}

static void reset_board(oguz_snake_t *g) {
    const uint16_t high = g->high_score;
    const uint32_t seed = g->rng;
    memset(g, 0, sizeof(*g));
    g->rng = seed;
    g->high_score = high;
    g->length = 4;
    for (uint16_t i = 0; i < g->length; ++i) {
        g->x[i] = (uint8_t)(10 - i);
        g->y[i] = (uint8_t)(OGUZ_SNAKE_ROWS / 2);
    }
    g->dir = OGUZ_SHELL_KEY_RIGHT;
    g->queued_dir = OGUZ_SHELL_KEY_RIGHT;
    g->status = OGUZ_SNAKE_READY;
    place_food(g);
}

void oguz_snake_init(oguz_snake_t *game, uint32_t seed, uint16_t high_score) {
    if (!game) return;
    memset(game, 0, sizeof(*game));
    game->rng = seed ? seed : 0x6f67757au; /* "oguz" */
    game->high_score = high_score;
    reset_board(game);
}

static bool opposite(oguz_shell_key_t a, oguz_shell_key_t b) {
    return (a == OGUZ_SHELL_KEY_LEFT && b == OGUZ_SHELL_KEY_RIGHT)
           || (a == OGUZ_SHELL_KEY_RIGHT && b == OGUZ_SHELL_KEY_LEFT)
           || (a == OGUZ_SHELL_KEY_UP && b == OGUZ_SHELL_KEY_DOWN)
           || (a == OGUZ_SHELL_KEY_DOWN && b == OGUZ_SHELL_KEY_UP);
}

void oguz_snake_key(oguz_snake_t *g, oguz_shell_key_t key) {
    if (!g) return;
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (g->status == OGUZ_SNAKE_OVER) {
            reset_board(g);
            g->status = OGUZ_SNAKE_RUNNING;
        } else if (g->status == OGUZ_SNAKE_READY) {
            g->status = OGUZ_SNAKE_RUNNING;
        } else if (g->status == OGUZ_SNAKE_RUNNING) {
            g->status = OGUZ_SNAKE_PAUSED;
        } else if (g->status == OGUZ_SNAKE_PAUSED) {
            g->status = OGUZ_SNAKE_RUNNING;
        }
        return;
    }
    if (key == OGUZ_SHELL_KEY_LEFT || key == OGUZ_SHELL_KEY_RIGHT
        || key == OGUZ_SHELL_KEY_UP || key == OGUZ_SHELL_KEY_DOWN) {
        if (g->status == OGUZ_SNAKE_READY) g->status = OGUZ_SNAKE_RUNNING;
        if (g->status == OGUZ_SNAKE_RUNNING && !opposite(g->dir, key)) {
            g->queued_dir = key;
        }
    }
}

int oguz_snake_step(oguz_snake_t *g) {
    if (!g || g->status != OGUZ_SNAKE_RUNNING) return 0;
    g->dir = g->queued_dir;
    int nx = g->x[0], ny = g->y[0];
    switch (g->dir) {
        case OGUZ_SHELL_KEY_LEFT:  --nx; break;
        case OGUZ_SHELL_KEY_RIGHT: ++nx; break;
        case OGUZ_SHELL_KEY_UP:    --ny; break;
        case OGUZ_SHELL_KEY_DOWN:  ++ny; break;
        default: return 0;
    }
    if (nx < 0 || nx >= OGUZ_SNAKE_COLS || ny < 0 || ny >= OGUZ_SNAKE_ROWS) {
        g->status = OGUZ_SNAKE_OVER;
        return 2;
    }
    const bool ate = (uint8_t)nx == g->food_x && (uint8_t)ny == g->food_y;
    const uint16_t body_limit = ate ? g->length : (uint16_t)(g->length - 1);
    if (occupies(g, (uint8_t)nx, (uint8_t)ny, body_limit)) {
        g->status = OGUZ_SNAKE_OVER;
        return 2;
    }
    if (ate && g->length < OGUZ_SNAKE_MAX_LEN) ++g->length;
    memmove(g->x + 1, g->x, (size_t)(g->length - 1) * sizeof(g->x[0]));
    memmove(g->y + 1, g->y, (size_t)(g->length - 1) * sizeof(g->y[0]));
    g->x[0] = (uint8_t)nx;
    g->y[0] = (uint8_t)ny;
    if (ate) {
        g->score = (uint16_t)(g->score + 10u);
        if (g->score > g->high_score) g->high_score = g->score;
        place_food(g);
        return 1;
    }
    return 0;
}

uint16_t oguz_snake_tick_ms(const oguz_snake_t *g) {
    if (!g) return 160;
    const uint16_t speed_up = (uint16_t)(g->score / 40u) * 12u;
    return speed_up >= 90u ? 70u : (uint16_t)(160u - speed_up);
}
