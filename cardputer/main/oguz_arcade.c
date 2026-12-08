#include "oguz_arcade.h"
#include <string.h>
static const uint16_t shapes[7] = {0x00f0,0x0066,0x0072,0x0036,0x0063,0x0071,0x0074};
static uint32_t random_next(oguz_arcade_t *g) {
    uint32_t x = g->rng ? g->rng : 1; x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return g->rng = x;
}
static bool block(const oguz_arcade_t *g, int x, int y) {
    for (int i = 0; i < g->rotation; ++i) { int t = x; x = y; y = 3 - t; }
    return (shapes[g->piece] & (1u << (unsigned)(y * 4 + x))) != 0;
}
static bool fits(const oguz_arcade_t *g) {
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) if (block(g,x,y)) {
        int bx = g->x + x, by = g->y + y;
        if (bx < 0 || bx >= 10 || by < 0 || by >= OGUZ_ARCADE_H || g->cells[by][bx]) return false;
    }
    return true;
}
static void add_score(oguz_arcade_t *g, unsigned n) {
    unsigned score = g->score + n; g->score = (uint16_t)(score > UINT16_MAX ? UINT16_MAX : score);
    if (g->score > g->high_score) g->high_score = g->score;
}
static void spawn(oguz_arcade_t *g) {
    g->piece = (int)(random_next(g) % 7u); g->rotation = 0; g->x = 3; g->y = 0;
    if (!fits(g)) { g->over = true; g->running = false; }
}
void oguz_arcade_init(oguz_arcade_t *g, oguz_game_kind_t kind, uint32_t seed, uint16_t high) {
    memset(g,0,sizeof(*g)); g->kind = kind; g->rng = seed; g->high_score = high;
    g->x = kind == OGUZ_GAME_RACE ? 9 : 2; g->y = 11;
    if (kind == OGUZ_GAME_TETRIS) spawn(g);
    if (kind == OGUZ_GAME_PLATFORM) for (int x = 0; x < OGUZ_ARCADE_W; ++x) g->cells[13][x] = 1;
}
static void tetris_down(oguz_arcade_t *g) {
    ++g->y;
    if (fits(g)) return;
    --g->y;
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x)
        if (block(g,x,y)) g->cells[g->y+y][g->x+x] = (uint8_t)(g->piece+1);
    add_score(g, 1);
    for (int y = OGUZ_ARCADE_H-1; y >= 0; --y) {
        bool full = true;
        for (int x = 0; x < 10; ++x) if (!g->cells[y][x]) full = false;
        if (!full) continue;
        for (int row = y; row > 0; --row) memcpy(g->cells[row],g->cells[row-1],OGUZ_ARCADE_W);
        memset(g->cells[0],0,OGUZ_ARCADE_W); add_score(g,100); ++y;
    }
    spawn(g);
}
void oguz_arcade_key(oguz_arcade_t *g, oguz_shell_key_t key) {
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (g->over) oguz_arcade_init(g,g->kind,g->rng,g->high_score);
        g->running = !g->running; return;
    }
    if (!g->running || g->over) return;
    int old = g->x, rot = g->rotation;
    if (key == OGUZ_SHELL_KEY_LEFT) --g->x;
    if (key == OGUZ_SHELL_KEY_RIGHT) ++g->x;
    if (g->kind == OGUZ_GAME_TETRIS) {
        if (key == OGUZ_SHELL_KEY_UP) g->rotation = (g->rotation + 1) % 4;
        if (!fits(g)) { g->x = old; g->rotation = rot; }
        if (key == OGUZ_SHELL_KEY_DOWN) tetris_down(g);
    } else {
        if (g->x < 0) g->x = 0;
        if (g->x >= OGUZ_ARCADE_W) g->x = OGUZ_ARCADE_W-1;
        if (g->kind == OGUZ_GAME_PLATFORM && key == OGUZ_SHELL_KEY_UP
            && g->y < 13 && g->cells[g->y+1][g->x]) g->velocity = -3;
    }
}
void oguz_arcade_step(oguz_arcade_t *g) {
    if (!g->running || g->over) return;
    ++g->ticks;
    if (g->kind == OGUZ_GAME_TETRIS) { tetris_down(g); return; }
    if (g->kind == OGUZ_GAME_RACE) {
        for (int y = 13; y > 0; --y) memcpy(g->cells[y],g->cells[y-1],OGUZ_ARCADE_W);
        memset(g->cells[0],0,OGUZ_ARCADE_W);
        if (g->ticks % 3u == 0) {
            int x = (int)(random_next(g) % 18u); g->cells[0][x] = g->cells[0][x+1] = 1;
        }
        if (g->cells[12][g->x] || g->cells[11][g->x]) g->over = true;
        else add_score(g,1);
    } else {
        if (g->ticks % 3u == 0) {
            for (int y = 0; y < 14; ++y) {
                memmove(g->cells[y],g->cells[y]+1,19); g->cells[y][19] = 0;
            }
            g->cells[13][19] = random_next(g)%6u != 0 ? 1 : 0;
            if (g->ticks % 9u == 0) g->cells[10][19] = 1;
            add_score(g,1);
        }
        if (g->velocity < 2) ++g->velocity;
        int direction = g->velocity < 0 ? -1 : 1;
        int distance = g->velocity < 0 ? -g->velocity : g->velocity;
        for (int i = 0; i < distance; ++i) {
            int y = g->y + direction;
            if (y < 0) { g->velocity = 0; break; }
            if (y >= 14) { g->over = true; break; }
            if (g->cells[y][g->x]) { g->velocity = 0; break; }
            g->y = y;
        }
    }
    if (g->over) g->running = false;
}
bool oguz_arcade_pixel(const oguz_arcade_t *g, int x, int y) {
    if (x < 0 || x >= 20 || y < 0 || y >= 14) return false;
    if (g->cells[y][x]) return true;
    if (g->kind == OGUZ_GAME_TETRIS) {
        int px = x-g->x, py = y-g->y;
        return px >= 0 && px < 4 && py >= 0 && py < 4 && block(g,px,py);
    }
    return x == g->x && (y == g->y || (g->kind == OGUZ_GAME_RACE && y == 12));
}
unsigned oguz_arcade_tick_ms(const oguz_arcade_t *g) {
    unsigned base = g->kind == OGUZ_GAME_TETRIS ? 550u : 130u;
    unsigned speed = g->score / (g->kind == OGUZ_GAME_TETRIS ? 10u : 5u);
    return speed < base-60u ? base-speed : 60u;
}
