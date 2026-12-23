#include "oguz_games_v3.h"

#include <math.h>
#include <string.h>

static uint32_t lcg(uint32_t *s) {
    uint32_t x = (*s ? *s : 0x9E3779B9u);
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

static const oguz_v3_game_meta_t kGameMeta[OGUZ_V3_GAME_COUNT] = {
    { "Pac-Man", "Labirent · Pixel Art", "WASD/Ok: Yön", 0xFFE0, 0x0010,
      { 0x3C, 0x7E, 0xF8, 0xE0, 0xE0, 0xF8, 0x7E, 0x3C } },
    { "Doom 3D", "Raycasting Arena", "WASD: Hareket Enter: Ateş", 0xF800, 0x1002,
      { 0x7E, 0xFF, 0xDB, 0xFF, 0xBD, 0xC3, 0x7E, 0x3C } },
    { "Solitaire", "Klondike Kart", "Sol/Sağ: Sütun Enter: Taşı", 0x07E0, 0x0240,
      { 0x7E, 0x42, 0x5A, 0x7E, 0x5A, 0x42, 0x42, 0x7E } },
    { "Okey", "14 Taş Istaka", "Sol/Sağ: Taş Enter: At/Çek", 0xFD20, 0x2100,
      { 0xFF, 0x81, 0xBD, 0xBD, 0x81, 0x99, 0x81, 0xFF } },
    { "Mayın Tarlası", "12x7 Strateji", "Ok: Seç Enter: Aç F: Bayrak", 0x07FF, 0x0842,
      { 0x18, 0x3C, 0x7E, 0xDB, 0xFF, 0x7E, 0x3C, 0x18 } },
    { "Pinball", "Arcade Flipper", "Sol/Sağ: Palet Enter: At", 0xF81F, 0x1004,
      { 0x3C, 0x42, 0x99, 0xBD, 0xA5, 0x42, 0x24, 0x3C } },
    { "Angry Birds", "Fizik Sapan", "Yukarı/Aşağı: Açı Enter: Fırlat", 0xF980, 0x1C9F,
      { 0x18, 0x3C, 0x7E, 0xDB, 0xFF, 0x7E, 0x66, 0x24 } },
};

const oguz_v3_game_meta_t *oguz_v3_game_meta(oguz_v3_game_id_t id) {
    if ((unsigned)id >= (unsigned)OGUZ_V3_GAME_COUNT) return &kGameMeta[0];
    return &kGameMeta[(unsigned)id];
}

/* =========================== PAC-MAN =========================== */
static const char *const kPacLayout[OGUZ_PAC_H] = {
    "###################",
    "#o.......#.......o#",
    "#.###.##.#.##.###.#",
    "#.................#",
    "#.###.#.###.#.###.#",
    "#.....#.. ..#.....#",
    "#.###.#.###.#.###.#",
    "#.................#",
    "#.###.##.#.##.###.#",
    "#o...............o#",
    "###################",
};

void oguz_pacman_init(oguz_pacman_t *g, uint32_t seed) {
    (void)seed;
    memset(g, 0, sizeof(*g));
    for (int y = 0; y < OGUZ_PAC_H; ++y) {
        for (int x = 0; x < OGUZ_PAC_W; ++x) {
            char ch = kPacLayout[y][x];
            if (ch == '#') g->map[y][x] = 1;
            else if (ch == '.') { g->map[y][x] = 2; ++g->pellets_left; }
            else if (ch == 'o') { g->map[y][x] = 3; ++g->pellets_left; }
            else g->map[y][x] = 0;
        }
    }
    g->px = 9; g->py = 7; g->pdx = 1; g->pdy = 0;
    g->gx[0] = 8; g->gy[0] = 5;
    g->gx[1] = 10; g->gy[1] = 5;
    g->lives = 3;
}

void oguz_pacman_input(oguz_pacman_t *g, oguz_shell_key_t key) {
    if (key == OGUZ_SHELL_KEY_LEFT)  { g->pdx = -1; g->pdy = 0; }
    if (key == OGUZ_SHELL_KEY_RIGHT) { g->pdx = 1;  g->pdy = 0; }
    if (key == OGUZ_SHELL_KEY_UP)    { g->pdx = 0;  g->pdy = -1; }
    if (key == OGUZ_SHELL_KEY_DOWN)  { g->pdx = 0;  g->pdy = 1; }
}

void oguz_pacman_step(oguz_pacman_t *g) {
    if (g->over || g->won) return;
    int nx = g->px + g->pdx, ny = g->py + g->pdy;
    if (nx >= 0 && nx < OGUZ_PAC_W && ny >= 0 && ny < OGUZ_PAC_H && g->map[ny][nx] != 1) {
        g->px = nx; g->py = ny;
        if (g->map[ny][nx] == 2) { g->map[ny][nx] = 0; g->score += 10; --g->pellets_left; }
        else if (g->map[ny][nx] == 3) { g->map[ny][nx] = 0; g->score += 50; g->power_ticks = 20; --g->pellets_left; }
        if (g->pellets_left == 0) { g->won = true; return; }
    }
    if (g->power_ticks > 0) --g->power_ticks;
    for (int i = 0; i < 2; ++i) {
        int dx = (g->px > g->gx[i]) ? 1 : (g->px < g->gx[i] ? -1 : 0);
        int dy = (g->py > g->gy[i]) ? 1 : (g->py < g->gy[i] ? -1 : 0);
        if (g->power_ticks > 0) { dx = -dx; dy = -dy; }
        int tx = g->gx[i] + dx, ty = g->gy[i];
        if (tx >= 0 && tx < OGUZ_PAC_W && g->map[ty][tx] != 1) g->gx[i] = tx;
        else if (g->gy[i] + dy >= 0 && g->gy[i] + dy < OGUZ_PAC_H && g->map[g->gy[i] + dy][g->gx[i]] != 1) g->gy[i] += dy;

        if (g->gx[i] == g->px && g->gy[i] == g->py) {
            if (g->power_ticks > 0) {
                g->score += 200;
                g->gx[i] = 9; g->gy[i] = 5;
            } else {
                if (g->lives > 0) --g->lives;
                if (g->lives == 0) { g->over = true; return; }
                g->px = 9; g->py = 7;
            }
        }
    }
}

/* =========================== DOOM (RAYCAST) =========================== */
static const uint8_t kDoomMap[OGUZ_DOOM_MAP_H][OGUZ_DOOM_MAP_W] = {
    {1,1,1,1,1,1,1,1,1,1,1,1},
    {1,0,0,0,0,0,0,0,0,0,0,1},
    {1,0,2,2,0,0,0,3,3,0,0,1},
    {1,0,2,0,0,0,0,0,3,0,0,1},
    {1,0,0,0,0,1,0,0,0,0,0,1},
    {1,0,0,0,1,1,0,0,0,2,0,1},
    {1,0,0,0,0,0,0,0,0,2,0,1},
    {1,0,3,0,0,0,2,0,0,0,0,1},
    {1,0,3,0,0,0,2,0,0,3,0,1},
    {1,0,0,0,0,0,0,0,0,0,0,1},
    {1,0,0,0,0,0,0,0,0,0,0,1},
    {1,1,1,1,1,1,1,1,1,1,1,1},
};

uint8_t oguz_doom_wall_at(int x, int y) {
    if (x < 0 || y < 0 || x >= OGUZ_DOOM_MAP_W || y >= OGUZ_DOOM_MAP_H) return 1;
    return kDoomMap[y][x];
}

void oguz_doom_init(oguz_doom_t *g) {
    memset(g, 0, sizeof(*g));
    g->px = 1.5f; g->py = 1.5f; g->angle = 0.25f;
    g->hp = 100; g->ammo = 24;
    g->ex[0] = 6.5f; g->ey[0] = 2.5f; g->ealive[0] = true;
    g->ex[1] = 8.5f; g->ey[1] = 6.5f; g->ealive[1] = true;
    g->ex[2] = 4.5f; g->ey[2] = 9.5f; g->ealive[2] = true;
    g->enemies_alive = 3;
}

void oguz_doom_input(oguz_doom_t *g, oguz_shell_key_t key) {
    if (g->over || g->won) return;
    if (key == OGUZ_SHELL_KEY_LEFT) g->angle -= 0.14f;
    if (key == OGUZ_SHELL_KEY_RIGHT) g->angle += 0.14f;
    float step = 0.0f;
    if (key == OGUZ_SHELL_KEY_UP) step = 0.22f;
    if (key == OGUZ_SHELL_KEY_DOWN) step = -0.18f;
    if (step != 0.0f) {
        float nx = g->px + cosf(g->angle) * step;
        float ny = g->py + sinf(g->angle) * step;
        if (!oguz_doom_wall_at((int)nx, (int)g->py)) g->px = nx;
        if (!oguz_doom_wall_at((int)g->px, (int)ny)) g->py = ny;
    }
    if (key == OGUZ_SHELL_KEY_ENTER && g->ammo > 0) {
        --g->ammo;
        for (int i = 0; i < 3; ++i) {
            if (!g->ealive[i]) continue;
            float dx = g->ex[i] - g->px, dy = g->ey[i] - g->py;
            float dist = sqrtf(dx * dx + dy * dy);
            float eang = atan2f(dy, dx);
            float diff = fabsf(eang - g->angle);
            while (diff > 3.14159f) diff = fabsf(diff - 6.28318f);
            if (dist < 6.0f && diff < 0.22f) {
                g->ealive[i] = false;
                --g->enemies_alive;
                g->score += 250;
                if (g->enemies_alive == 0) g->won = true;
                break;
            }
        }
    }
}

float oguz_doom_cast_ray(const oguz_doom_t *g, float rel_angle, uint8_t *hit_type) {
    float a = g->angle + rel_angle;
    float dx = cosf(a), dy = sinf(a);
    float dist = 0.1f;
    while (dist < 16.0f) {
        int mx = (int)(g->px + dx * dist);
        int my = (int)(g->py + dy * dist);
        uint8_t w = oguz_doom_wall_at(mx, my);
        if (w != 0) {
            if (hit_type) *hit_type = w;
            return dist;
        }
        dist += 0.08f;
    }
    if (hit_type) *hit_type = 0;
    return 16.0f;
}

/* =========================== SOLITAIRE =========================== */
void oguz_solitaire_init(oguz_solitaire_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    uint8_t deck[52];
    for (int i = 0; i < 52; ++i) deck[i] = (uint8_t)(i + 1);
    for (int i = 51; i > 0; --i) {
        int j = (int)(lcg(&seed) % (uint32_t)(i + 1));
        uint8_t t = deck[i]; deck[i] = deck[j]; deck[j] = t;
    }
    int k = 0;
    for (int c = 0; c < 7; ++c) {
        for (int r = 0; r <= c; ++r) g->tableau[c][r] = deck[k++];
        g->tab_len[c] = (uint8_t)(c + 1);
        g->tab_hidden[c] = (uint8_t)c;
    }
    g->stock_len = (uint8_t)(52 - k);
    for (int i = 0; i < g->stock_len; ++i) g->stock[i] = deck[k++];
    g->selected_col = -1;
}

void oguz_solitaire_input(oguz_solitaire_t *g, oguz_shell_key_t key) {
    if (g->won) return;
    if (key == OGUZ_SHELL_KEY_LEFT)  g->cursor_col = (uint8_t)((g->cursor_col + 6) % 7);
    if (key == OGUZ_SHELL_KEY_RIGHT) g->cursor_col = (uint8_t)((g->cursor_col + 1) % 7);
    if (key == OGUZ_SHELL_KEY_UP && g->stock_len > 0) {
        g->stock_pos = (uint8_t)((g->stock_pos + 1) % g->stock_len);
        ++g->moves;
    }
    if (key == OGUZ_SHELL_KEY_ENTER) {
        uint8_t c = g->cursor_col;
        if (g->selected_col < 0) {
            if (g->tab_len[c] > 0) g->selected_col = (int8_t)c;
        } else {
            uint8_t sc = (uint8_t)g->selected_col;
            if (sc != c && g->tab_len[sc] > 0 && g->tab_len[c] < 12) {
                uint8_t card = g->tableau[sc][g->tab_len[sc] - 1];
                uint8_t suit = (uint8_t)((card - 1) / 13);
                uint8_t rank = (uint8_t)(((card - 1) % 13) + 1);
                if (rank == g->found[suit] + 1) {
                    g->found[suit] = rank;
                    --g->tab_len[sc];
                    g->score += 10;
                    if (g->found[0] == 13 && g->found[1] == 13 && g->found[2] == 13 && g->found[3] == 13)
                        g->won = true;
                } else {
                    g->tableau[c][g->tab_len[c]++] = card;
                    --g->tab_len[sc];
                    g->score += 5;
                }
                if (g->tab_hidden[sc] >= g->tab_len[sc] && g->tab_hidden[sc] > 0) --g->tab_hidden[sc];
                ++g->moves;
            }
            g->selected_col = -1;
        }
    }
}

/* =========================== OKEY =========================== */
void oguz_okey_sort_rack(oguz_okey_t *g) {
    for (int i = 0; i < OGUZ_OKEY_RACK - 1; ++i) {
        for (int j = i + 1; j < OGUZ_OKEY_RACK; ++j) {
            if (g->rack[j] != 0 && (g->rack[i] == 0 || g->rack[j] < g->rack[i])) {
                uint8_t t = g->rack[i]; g->rack[i] = g->rack[j]; g->rack[j] = t;
            }
        }
    }
}

void oguz_okey_init(oguz_okey_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->indicator = (uint8_t)((lcg(&seed) % 52u) + 1u);
    uint8_t suit = (uint8_t)((g->indicator - 1) / 13);
    uint8_t rank = (uint8_t)(((g->indicator - 1) % 13) + 1);
    g->okey_tile = (uint8_t)(suit * 13 + ((rank % 13) + 1));
    for (int i = 0; i < OGUZ_OKEY_RACK; ++i) g->rack[i] = (uint8_t)((lcg(&seed) % 52u) + 1u);
    g->draw_pile_left = 40;
    oguz_okey_sort_rack(g);
}

void oguz_okey_input(oguz_okey_t *g, oguz_shell_key_t key) {
    if (g->won) return;
    if (key == OGUZ_SHELL_KEY_LEFT)  g->cursor = (uint8_t)((g->cursor + OGUZ_OKEY_RACK - 1) % OGUZ_OKEY_RACK);
    if (key == OGUZ_SHELL_KEY_RIGHT) g->cursor = (uint8_t)((g->cursor + 1) % OGUZ_OKEY_RACK);
    if (key == OGUZ_SHELL_KEY_UP) oguz_okey_sort_rack(g);
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (!g->drawn_this_turn && g->draw_pile_left > 0) {
            --g->draw_pile_left;
            uint32_t seed = (uint32_t)(g->turns * 1103515245u + g->cursor + 17u);
            g->discard_top = g->rack[g->cursor];
            g->rack[g->cursor] = (uint8_t)((lcg(&seed) % 52u) + 1u);
            g->drawn_this_turn = true;
            g->score += 10;
        } else {
            g->drawn_this_turn = false;
            ++g->turns;
            if (g->draw_pile_left == 0) g->won = true;
        }
    }
}

/* =========================== MINESWEEPER =========================== */
void oguz_mines_init(oguz_mines_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    int placed = 0;
    while (placed < OGUZ_MINE_COUNT) {
        int x = (int)(lcg(&seed) % OGUZ_MINE_W);
        int y = (int)(lcg(&seed) % OGUZ_MINE_H);
        if (!g->mines[y][x]) { g->mines[y][x] = 1; ++placed; }
    }
    g->cx = OGUZ_MINE_W / 2;
    g->cy = OGUZ_MINE_H / 2;
}

uint8_t oguz_mines_adjacent(const oguz_mines_t *g, int x, int y) {
    uint8_t c = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dy) continue;
            int nx = x + dx, ny = y + dy;
            if (nx >= 0 && ny >= 0 && nx < OGUZ_MINE_W && ny < OGUZ_MINE_H && g->mines[ny][nx]) ++c;
        }
    }
    return c;
}

static void mines_reveal(oguz_mines_t *g, int x, int y) {
    if (x < 0 || y < 0 || x >= OGUZ_MINE_W || y >= OGUZ_MINE_H) return;
    if (g->state[y][x] != 0) return;
    g->state[y][x] = 1;
    ++g->revealed;
    if (oguz_mines_adjacent(g, x, y) == 0) {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (dx || dy) mines_reveal(g, x + dx, y + dy);
    }
}

void oguz_mines_set_flag(oguz_mines_t *g, bool flag) {
    if (!g || g->over || g->won) { return; }
    uint8_t *st = &g->state[g->cy][g->cx];
    if (*st == 1) { return; }
    if (flag && *st == 0) { *st = 2; ++g->flags; }
    else if (!flag && *st == 2) { *st = 0; if (g->flags) { --g->flags; } }
}

void oguz_mines_input(oguz_mines_t *g, oguz_shell_key_t key, bool flag_action) {
    if (g->over || g->won) return;
    if (key == OGUZ_SHELL_KEY_LEFT && g->cx > 0) --g->cx;
    if (key == OGUZ_SHELL_KEY_RIGHT && g->cx < OGUZ_MINE_W - 1) ++g->cx;
    if (key == OGUZ_SHELL_KEY_UP && g->cy > 0) --g->cy;
    if (key == OGUZ_SHELL_KEY_DOWN && g->cy < OGUZ_MINE_H - 1) ++g->cy;
    if (flag_action && g->state[g->cy][g->cx] != 1) {
        if (g->state[g->cy][g->cx] == 0) { g->state[g->cy][g->cx] = 2; ++g->flags; }
        else { g->state[g->cy][g->cx] = 0; --g->flags; }
        return;
    }
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (g->state[g->cy][g->cx] == 2) return;
        if (g->mines[g->cy][g->cx]) { g->over = true; return; }
        mines_reveal(g, g->cx, g->cy);
        if (g->revealed >= (OGUZ_MINE_W * OGUZ_MINE_H - OGUZ_MINE_COUNT)) g->won = true;
    }
}

/* =========================== PINBALL =========================== */
void oguz_pinball_init(oguz_pinball_t *g) {
    memset(g, 0, sizeof(*g));
    g->bx = 224.0f; g->by = 110.0f;
    g->balls_left = 3;
}

void oguz_pinball_input(oguz_pinball_t *g, oguz_shell_key_t key) {
    if (g->over) return;
    if (key == OGUZ_SHELL_KEY_ENTER && !g->launched) {
        g->launched = true;
        g->vx = -55.0f; g->vy = -125.0f;
    }
    if (key == OGUZ_SHELL_KEY_LEFT)  g->left_flip = 1.0f;
    if (key == OGUZ_SHELL_KEY_RIGHT) g->right_flip = 1.0f;
}

void oguz_pinball_step(oguz_pinball_t *g, float dt) {
    if (g->over || !g->launched) return;
    if (g->left_flip > 0.0f) g->left_flip -= dt * 4.0f;
    if (g->right_flip > 0.0f) g->right_flip -= dt * 4.0f;
    g->vy += 120.0f * dt;
    g->bx += g->vx * dt;
    g->by += g->vy * dt;
    if (g->bx < 8.0f) { g->bx = 8.0f; g->vx = fabsf(g->vx) * 0.9f; }
    if (g->bx > 232.0f) { g->bx = 232.0f; g->vx = -fabsf(g->vx) * 0.9f; }
    if (g->by < 8.0f) { g->by = 8.0f; g->vy = fabsf(g->vy) * 0.9f; }
    /* Üst 3 bumper */
    static const float bpos[3][2] = { {80.0f, 40.0f}, {120.0f, 32.0f}, {160.0f, 40.0f} };
    for (int i = 0; i < 3; ++i) {
        float dx = g->bx - bpos[i][0], dy = g->by - bpos[i][1];
        float d2 = dx * dx + dy * dy;
        if (d2 < 196.0f && d2 > 0.1f) {
            float d = sqrtf(d2);
            g->vx = (dx / d) * 110.0f;
            g->vy = (dy / d) * 110.0f;
            ++g->combo;
            g->score = (uint16_t)(g->score + 50 * (g->combo > 5 ? 5 : g->combo));
        }
    }
    /* Flipper temas */
    if (g->by > 118.0f && g->by < 128.0f) {
        if (g->left_flip > 0.0f && g->bx >= 68.0f && g->bx <= 118.0f) { g->vy = -135.0f; g->vx -= 18.0f; }
        if (g->right_flip > 0.0f && g->bx >= 122.0f && g->bx <= 172.0f) { g->vy = -135.0f; g->vx += 18.0f; }
    }
    if (g->by > 135.0f) {
        g->combo = 0;
        if (g->balls_left > 1) {
            --g->balls_left;
            g->launched = false;
            g->bx = 224.0f; g->by = 110.0f; g->vx = 0; g->vy = 0;
        } else {
            g->balls_left = 0;
            g->over = true;
        }
    }
}

/* =========================== ANGRY BIRDS =========================== */
void oguz_angry_init(oguz_angry_t *g) {
    memset(g, 0, sizeof(*g));
    g->angle_deg = 42.0f;
    g->power = 72.0f;
    g->bx = 28.0f; g->by = 104.0f;
    g->birds_left = 4;
    static const float pos[OGUZ_AB_TARGETS][2] = {
        {170.0f, 114.0f}, {188.0f, 114.0f}, {179.0f, 98.0f}, {206.0f, 114.0f}
    };
    for (int i = 0; i < OGUZ_AB_TARGETS; ++i) {
        g->tx[i] = pos[i][0];
        g->ty[i] = pos[i][1];
        g->talive[i] = true;
    }
}

void oguz_angry_input(oguz_angry_t *g, oguz_shell_key_t key) {
    if (g->over || g->won || g->flying) return;
    if (key == OGUZ_SHELL_KEY_UP && g->angle_deg < 75.0f) g->angle_deg += 3.0f;
    if (key == OGUZ_SHELL_KEY_DOWN && g->angle_deg > 15.0f) g->angle_deg -= 3.0f;
    if (key == OGUZ_SHELL_KEY_LEFT && g->power > 25.0f) g->power -= 5.0f;
    if (key == OGUZ_SHELL_KEY_RIGHT && g->power < 100.0f) g->power += 5.0f;
    if (key == OGUZ_SHELL_KEY_ENTER && g->birds_left > 0) {
        float rad = g->angle_deg * 0.0174533f;
        float spd = g->power * 2.2f;
        g->vx = cosf(rad) * spd;
        g->vy = -sinf(rad) * spd;
        g->flying = true;
        --g->birds_left;
    }
}

void oguz_angry_step(oguz_angry_t *g, float dt) {
    if (!g->flying) return;
    g->vy += 120.0f * dt;
    g->bx += g->vx * dt;
    g->by += g->vy * dt;
    int alive = 0;
    for (int i = 0; i < OGUZ_AB_TARGETS; ++i) {
        if (!g->talive[i]) continue;
        float dx = g->bx - g->tx[i], dy = g->by - g->ty[i];
        if (dx * dx + dy * dy < 169.0f) {
            g->talive[i] = false;
            g->score += 200;
        } else {
            ++alive;
        }
    }
    if (alive == 0) { g->won = true; g->flying = false; return; }
    if (g->bx > 240.0f || g->by > 122.0f) {
        g->flying = false;
        g->bx = 28.0f; g->by = 104.0f; g->vx = 0; g->vy = 0;
        if (g->birds_left == 0) g->over = true;
    }
}
