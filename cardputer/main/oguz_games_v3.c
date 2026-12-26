#include "oguz_games_v3.h"

#include <math.h>
#include <string.h>

static int iabs_i(int v) { return v < 0 ? -v : v; }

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
    { "Doom 3D", "Raycasting Arena", "Sol/Sağ: Dön Yuk/Aş: Yürü Enter: Ateş", 0xF800, 0x1002,
      { 0x7E, 0xFF, 0xDB, 0xFF, 0xBD, 0xC3, 0x7E, 0x3C } },
    { "Solitaire", "Klondike Kart", "Sol/Sağ: Sütun Yuk: Deste Aş: Deste oyna Enter: Taşı", 0x07E0, 0x0240,
      { 0x7E, 0x42, 0x5A, 0x7E, 0x5A, 0x42, 0x42, 0x7E } },
    { "Okey", "15 Taş Istaka", "Sol/Sağ: Taş Enter: Çek/At Yuk: Sırala", 0xFD20, 0x2100,
      { 0xFF, 0x81, 0xBD, 0xBD, 0x81, 0x99, 0x81, 0xFF } },
    { "Mayın Tarlası", "12x7 Strateji", "Ok: Seç Enter: Aç End: Bayrak", 0x07FF, 0x0842,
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
    g->px = 9; g->py = 7; g->pdx = 1; g->pdy = 0; g->qdx = 1; g->qdy = 0;
    g->gx[0] = 8; g->gy[0] = 5; g->gdx[0] = 1; g->gdy[0] = 0;
    g->gx[1] = 10; g->gy[1] = 5; g->gdx[1] = -1; g->gdy[1] = 0;
    g->lives = 3;
}

void oguz_pacman_input(oguz_pacman_t *g, oguz_shell_key_t key) {
    /* rc51: yön tampona yazılır; uygun hücre varsa adımda uygulanır. */
    if (key == OGUZ_SHELL_KEY_LEFT)  { g->qdx = -1; g->qdy = 0; }
    if (key == OGUZ_SHELL_KEY_RIGHT) { g->qdx = 1;  g->qdy = 0; }
    if (key == OGUZ_SHELL_KEY_UP)    { g->qdx = 0;  g->qdy = -1; }
    if (key == OGUZ_SHELL_KEY_DOWN)  { g->qdx = 0;  g->qdy = 1; }
}

static bool pac_cell_free(const oguz_pacman_t *g, int x, int y) {
    return x >= 0 && y >= 0 && x < OGUZ_PAC_W && y < OGUZ_PAC_H && g->map[y][x] != 1;
}

void oguz_pacman_step(oguz_pacman_t *g) {
    if (g->over || g->won) return;
    ++g->anim;
    if ((g->qdx || g->qdy) && pac_cell_free(g, g->px + g->qdx, g->py + g->qdy)) {
        g->pdx = g->qdx; g->pdy = g->qdy;
    }
    if (pac_cell_free(g, g->px + g->pdx, g->py + g->pdy)) {
        g->px += g->pdx; g->py += g->pdy;
        if (g->map[g->py][g->px] == 2) { g->map[g->py][g->px] = 0; g->score += 10; --g->pellets_left; }
        else if (g->map[g->py][g->px] == 3) { g->map[g->py][g->px] = 0; g->score += 50; g->power_ticks = 30; --g->pellets_left; }
        if (g->pellets_left == 0) { g->won = true; return; }
    }
    if (g->power_ticks > 0) --g->power_ticks;
    ++g->ghost_tick;
    const bool ghost_turn = (g->ghost_tick & 1u) == 0u;
    for (int i = 0; i < 2; ++i) {
        if (ghost_turn) {
            static const int kDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            int best = -1; int best_score = 0;
            for (int d = 0; d < 4; ++d) {
                const int tx = g->gx[i] + kDirs[d][0], ty = g->gy[i] + kDirs[d][1];
                if (!pac_cell_free(g, tx, ty)) continue;
                const bool reverse = (kDirs[d][0] == -g->gdx[i] && kDirs[d][1] == -g->gdy[i] &&
                                      (g->gdx[i] || g->gdy[i]));
                const int dist = iabs_i(tx - g->px) + iabs_i(ty - g->py);
                int score = (g->power_ticks > 0) ? dist : -dist;
                if (kDirs[d][0] == g->gdx[i] && kDirs[d][1] == g->gdy[i])
                    score += (g->power_ticks > 0) ? 1 : -1;
                if (reverse) score += (g->power_ticks > 0) ? -8 : 8;
                if (best < 0 || score > best_score) { best = d; best_score = score; }
            }
            if (best >= 0) {
                g->gx[i] += kDirs[best][0]; g->gy[i] += kDirs[best][1];
                g->gdx[i] = kDirs[best][0]; g->gdy[i] = kDirs[best][1];
            }
        }
        if (g->gx[i] == g->px && g->gy[i] == g->py) {
            if (g->power_ticks > 0) {
                g->score += 200;
                /* rc52: dogus hucresi pac'in ustundeyse yan hucreye koy;
                 * ayni karede tekrar yeme dongusu (puan farming) olusmasin. */
                static const int kHome[3][2] = {{9, 5}, {8, 5}, {10, 5}};
                int hx = 9, hy = 5;
                for (int k = 0; k < 3; ++k) {
                    if (!(kHome[k][0] == g->px && kHome[k][1] == g->py)) { hx = kHome[k][0]; hy = kHome[k][1]; break; }
                }
                g->gx[i] = hx; g->gy[i] = hy; g->gdx[i] = 0; g->gdy[i] = 0;
            } else {
                if (g->lives > 0) --g->lives;
                if (g->lives == 0) { g->over = true; return; }
                g->px = 9; g->py = 7; g->pdx = 1; g->pdy = 0; g->qdx = 1; g->qdy = 0;
                /* rc52: olumde guç suresi ve hayalet bolucu de sifirlanir;
                 * yoksa yeniden dolusta hayaletler kacmaya devam ediyordu. */
                g->power_ticks = 0; g->ghost_tick = 0;
                g->gx[0] = 8; g->gy[0] = 5; g->gdx[0] = 1; g->gdy[0] = 0;
                g->gx[1] = 10; g->gy[1] = 5; g->gdx[1] = -1; g->gdy[1] = 0;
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
            float rel = atan2f(dy, dx) - g->angle;
            while (rel > 3.14159f) rel -= 6.28318f;
            while (rel < -3.14159f) rel += 6.28318f;
            /* rc51: duvar arkasındaki düşman vurulamaz (ışın duvar mesafesi). */
            const float wall_d = oguz_doom_cast_ray(g, rel, NULL);
            if (dist < 6.0f && fabsf(rel) < 0.22f && dist < wall_d + 0.25f) {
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
    /* rc52: DDA ızgara yürüyüşü — eski 0.08'lik adımlama ışın başına ~200
     * yineleme + duvar kalınlığında olabilir hata veriyordu; DDA tam
     * sınır mesafesini ~12 adımda verir (çizimde sütun başına çağrılır). */
    float a = g->angle + rel_angle;
    float dx = cosf(a), dy = sinf(a);
    int mx = (int)g->px, my = (int)g->py;
    const float ddx = dx != 0.0f ? fabsf(1.0f / dx) : 1e9f;
    const float ddy = dy != 0.0f ? fabsf(1.0f / dy) : 1e9f;
    const int stepx = dx < 0.0f ? -1 : 1;
    const int stepy = dy < 0.0f ? -1 : 1;
    float sdx = dx < 0.0f ? (g->px - (float)mx) * ddx : ((float)mx + 1.0f - g->px) * ddx;
    float sdy = dy < 0.0f ? (g->py - (float)my) * ddy : ((float)my + 1.0f - g->py) * ddy;
    float dist = 0.0f;
    for (int i = 0; i < 64; ++i) {
        if (sdx < sdy) { dist = sdx; sdx += ddx; mx += stepx; }
        else           { dist = sdy; sdy += ddy; my += stepy; }
        const uint8_t w = oguz_doom_wall_at(mx, my);
        if (w != 0) {
            if (hit_type) *hit_type = w;
            return dist;
        }
        if (dist > 16.0f) break;
    }
    if (hit_type) *hit_type = 0;
    return 16.0f;
}

void oguz_doom_step(oguz_doom_t *g) {
    if (g->over || g->won) return;
    ++g->tick;
    if (g->atk_cd > 0) --g->atk_cd;
    for (int i = 0; i < 3; ++i) {
        if (!g->ealive[i]) continue;
        const float dx = g->ex[i] - g->px, dy = g->ey[i] - g->py;
        const float dist = sqrtf(dx * dx + dy * dy);
        float rel = atan2f(dy, dx) - g->angle;
        while (rel > 3.14159f) rel -= 6.28318f;
        while (rel < -3.14159f) rel += 6.28318f;
        const bool los = dist < 0.9f ||
            (fabsf(rel) < 1.2f && oguz_doom_cast_ray(g, rel, NULL) > dist - 0.3f);
        if (!los) continue;
        if (dist > 0.85f) {
            const float step = 0.028f;
            const float mx = g->ex[i] - dx / dist * step;
            const float my = g->ey[i] - dy / dist * step;
            if (!oguz_doom_wall_at((int)mx, (int)g->ey[i])) g->ex[i] = mx;
            if (!oguz_doom_wall_at((int)g->ex[i], (int)my)) g->ey[i] = my;
        } else if (g->atk_cd == 0 && g->hp > 0) {
            g->hp = (uint8_t)(g->hp > 6 ? g->hp - 6 : 0);
            g->atk_cd = 22;
            if (g->hp == 0) { g->over = true; return; }
        }
    }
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

static bool sol_is_red(uint8_t card) {
    const uint8_t suit = (uint8_t)((card - 1) / 13);
    return suit == 1 || suit == 2;
}

static bool sol_can_stack(uint8_t moving, uint8_t target) {
    if (moving == 0) return false;
    const uint8_t mr = (uint8_t)(((moving - 1) % 13) + 1);
    if (target == 0) return mr == 13;
    const uint8_t tr = (uint8_t)(((target - 1) % 13) + 1);
    return mr + 1 == tr && (sol_is_red(moving) != sol_is_red(target));
}

static void sol_found_check(oguz_solitaire_t *g) {
    if (g->found[0] == 13 && g->found[1] == 13 && g->found[2] == 13 && g->found[3] == 13)
        g->won = true;
}

static void sol_remove_stock_at(oguz_solitaire_t *g, uint8_t pos) {
    for (uint8_t i = pos; i + 1 < g->stock_len; ++i) g->stock[i] = g->stock[i + 1];
    if (g->stock_len > 0) --g->stock_len;
    if (g->stock_len == 0 || g->stock_pos >= g->stock_len) g->stock_pos = 0;
}

void oguz_solitaire_input(oguz_solitaire_t *g, oguz_shell_key_t key) {
    if (g->won) return;
    if (key == OGUZ_SHELL_KEY_LEFT)  g->cursor_col = (uint8_t)((g->cursor_col + 6) % 7);
    if (key == OGUZ_SHELL_KEY_RIGHT) g->cursor_col = (uint8_t)((g->cursor_col + 1) % 7);
    if (key == OGUZ_SHELL_KEY_UP && g->stock_len > 0) {
        g->stock_pos = (uint8_t)((g->stock_pos + 1) % g->stock_len);
        ++g->moves;
    }
    if (key == OGUZ_SHELL_KEY_DOWN && g->stock_len > 0) {
        /* rc51: deste tepesi fondasyona ya da imleç sütununa oynanır. */
        const uint8_t c = g->cursor_col;
        const uint8_t card = g->stock[g->stock_pos];
        const uint8_t suit = (uint8_t)((card - 1) / 13);
        const uint8_t rank = (uint8_t)(((card - 1) % 13) + 1);
        if (rank == g->found[suit] + 1) {
            g->found[suit] = rank;
            sol_remove_stock_at(g, g->stock_pos);
            g->score += 15;
            ++g->moves;
            sol_found_check(g);
        } else if (g->tab_len[c] < 12 &&
                   sol_can_stack(card, g->tab_len[c] ? g->tableau[c][g->tab_len[c] - 1] : 0)) {
            g->tableau[c][g->tab_len[c]++] = card;
            sol_remove_stock_at(g, g->stock_pos);
            g->score += 5;
            ++g->moves;
        }
        return;
    }
    if (key == OGUZ_SHELL_KEY_ENTER) {
        uint8_t c = g->cursor_col;
        if (g->selected_col < 0) {
            if (g->tab_len[c] > 0) g->selected_col = (int8_t)c;
        } else {
            uint8_t sc = (uint8_t)g->selected_col;
            /* rc51: yalnız kurala uygun taşıma kabul edilir. */
            if (sc != c && g->tab_len[sc] > 0) {
                uint8_t card = g->tableau[sc][g->tab_len[sc] - 1];
                uint8_t suit = (uint8_t)((card - 1) / 13);
                uint8_t rank = (uint8_t)(((card - 1) % 13) + 1);
                if (rank == g->found[suit] + 1) {
                    g->found[suit] = rank;
                    --g->tab_len[sc];
                    g->score += 10;
                    sol_found_check(g);
                } else {
                    /* rc52: yalniz ust kart degil, gecerli dizilmis yuzuy
                     * alt-dizi (descending/alternating) tum olarak tasinir.
                     * Gizli kartlar diziye giremez. */
                    int run_start = (int)g->tab_len[sc] - 1;
                    const int face_up_from = g->tab_hidden[sc];
                    while (run_start > face_up_from) {
                        const uint8_t upper = g->tableau[sc][run_start];
                        const uint8_t lower = g->tableau[sc][run_start - 1];
                        if (!sol_can_stack(upper, lower)) break;
                        --run_start;
                    }
                    const int run_len = (int)g->tab_len[sc] - run_start;
                    const uint8_t bottom = g->tableau[sc][run_start];
                    if (g->tab_len[c] + run_len <= 12 &&
                        sol_can_stack(bottom, g->tab_len[c] ? g->tableau[c][g->tab_len[c] - 1] : 0)) {
                        for (int k = 0; k < run_len; ++k)
                            g->tableau[c][g->tab_len[c]++] = g->tableau[sc][run_start + k];
                        g->tab_len[sc] = (uint8_t)run_start;
                        g->score += 5;
                    } else {
                        g->selected_col = -1;
                        return;
                    }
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

static uint8_t ok_suit(uint8_t t) { return (uint8_t)((t - 1u) / 13u); }
static uint8_t ok_rank(uint8_t t) { return (uint8_t)(((t - 1u) % 13u) + 1u); }
static int ok_popcount32(uint32_t v) { int n = 0; while (v) { v &= v - 1u; ++n; } return n; }

static bool okey_cover_rec(const uint32_t *melds, int nm, const uint32_t *pairs, int np,
                           uint32_t used, uint32_t full, bool pair_used) {
    if (used == full) return true;
    uint32_t rem = full & ~used;
    int first = 0;
    while (((rem >> first) & 1u) == 0u) ++first;
    const uint32_t bit = 1u << first;
    for (int i = 0; i < nm; ++i) {
        const uint32_t m = melds[i];
        if ((m & bit) && (m & used) == 0u &&
            okey_cover_rec(melds, nm, pairs, np, used | m, full, pair_used)) return true;
    }
    if (!pair_used) {
        for (int i = 0; i < np; ++i) {
            const uint32_t m = pairs[i];
            if ((m & bit) && (m & used) == 0u &&
                okey_cover_rec(melds, nm, pairs, np, used | m, full, true)) return true;
        }
    }
    return false;
}

/* 15 taş meldeler (per/seri) + en fazla bir çift ile tam kapanıyor mu? */
static bool okey_hand_wins(const oguz_okey_t *g) {
    uint8_t tiles[OGUZ_OKEY_RACK];
    int n = 0;
    for (int i = 0; i < OGUZ_OKEY_RACK; ++i)
        if (g->rack[i]) tiles[n++] = g->rack[i];
    if (n != 15) return false;
    static uint32_t melds[512];
    static uint32_t pairs[128];
    int nm = 0, np = 0;
    int wild_idx[15]; int nw = 0;
    for (int i = 0; i < n; ++i)
        if (tiles[i] == g->okey_tile) wild_idx[nw++] = i;
    /* Per: aynı sayı, farklı renkler (okey taşı yaban taş yerine geçer). */
    for (int r = 1; r <= 13; ++r) {
        int pos_by_color[4]; bool present[4] = {false, false, false, false};
        for (int c = 0; c < 4; ++c) {
            pos_by_color[c] = -1;
            for (int i = 0; i < n; ++i) {
                if (tiles[i] != g->okey_tile && ok_rank(tiles[i]) == r && ok_suit(tiles[i]) == c) {
                    pos_by_color[c] = i; present[c] = true; break;
                }
            }
        }
        for (int sub = 0; sub < 16; ++sub) {
            const int k = ok_popcount32((uint32_t)sub);
            if (k < 2 || k > 4) continue;
            bool ok = true; uint32_t mask = 0;
            for (int c = 0; c < 4; ++c) {
                if (sub & (1 << c)) {
                    if (!present[c]) { ok = false; break; }
                    mask |= 1u << pos_by_color[c];
                }
            }
            if (!ok) continue;
            if (k >= 3 && nm < 512) melds[nm++] = mask;
            if (nw >= 1 && k + 1 <= 4 && nm < 512) melds[nm++] = mask | (1u << wild_idx[0]);
            if (nw >= 2 && k == 2 && nm < 512)
                melds[nm++] = mask | (1u << wild_idx[0]) | (1u << wild_idx[1]);
        }
    }
    /* Seri: aynı renk, ardışık sayılar; eksik basamağı okey doldurur. */
    for (int c = 0; c < 4; ++c) {
        for (int r = 1; r <= 13; ++r) {
            uint32_t mask = 0;
            int used_w = 0;
            for (int len = 1; r + len - 1 <= 13; ++len) {
                const int rr = r + len - 1;
                int found = -1;
                for (int i = 0; i < n; ++i) {
                    if (tiles[i] != g->okey_tile && ok_suit(tiles[i]) == c && ok_rank(tiles[i]) == rr) {
                        found = i; break;
                    }
                }
                if (found >= 0) mask |= 1u << found;
                else if (used_w < nw) mask |= 1u << wild_idx[used_w++];
                else break;
                if (len >= 3 && nm < 512) melds[nm++] = mask;
            }
        }
    }
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            if (tiles[i] == tiles[j] || tiles[i] == g->okey_tile || tiles[j] == g->okey_tile) {
                if (np < 128) pairs[np++] = (1u << i) | (1u << j);
            }
        }
    }
    return okey_cover_rec(melds, nm, pairs, np, 0, (1u << n) - 1u, false);
}

void oguz_okey_init(oguz_okey_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    uint8_t deck[104];
    for (int i = 0; i < 52; ++i) { deck[i] = (uint8_t)(i + 1); deck[52 + i] = (uint8_t)(i + 1); }
    for (int i = 103; i > 0; --i) {
        const int j = (int)(lcg(&seed) % (uint32_t)(i + 1));
        const uint8_t t = deck[i]; deck[i] = deck[j]; deck[j] = t;
    }
    g->indicator = deck[0];
    g->okey_tile = (uint8_t)(ok_suit(g->indicator) * 13u + (ok_rank(g->indicator) % 13u) + 1u);
    for (int i = 0; i < 14; ++i) g->rack[i] = deck[1 + i];
    g->rack[14] = 0;
    g->bag_len = (uint8_t)(104 - 15);
    for (int i = 0; i < g->bag_len; ++i) g->bag[i] = deck[15 + i];
    g->draw_pile_left = g->bag_len;
    g->cursor = 0;
    oguz_okey_sort_rack(g);
}

void oguz_okey_input(oguz_okey_t *g, oguz_shell_key_t key) {
    if (g->won) return;
    if (key == OGUZ_SHELL_KEY_LEFT)  g->cursor = (uint8_t)((g->cursor + OGUZ_OKEY_RACK - 1) % OGUZ_OKEY_RACK);
    if (key == OGUZ_SHELL_KEY_RIGHT) g->cursor = (uint8_t)((g->cursor + 1) % OGUZ_OKEY_RACK);
    if (key == OGUZ_SHELL_KEY_UP) oguz_okey_sort_rack(g);
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (!g->drawn_this_turn) {
            int slot = -1;
            for (int i = 0; i < OGUZ_OKEY_RACK; ++i)
                if (g->rack[i] == 0) { slot = i; break; }
            if (slot < 0) return;
            if (g->bag_len > 0) {
                g->rack[slot] = g->bag[--g->bag_len];
                g->draw_pile_left = g->bag_len;
                g->cursor = (uint8_t)slot;
                g->score += 5;
                if (okey_hand_wins(g)) { g->won = true; g->score += 500; return; }
            }
            g->drawn_this_turn = true;
        } else {
            const uint8_t tile = g->rack[g->cursor];
            if (tile == 0) return;
            g->rack[g->cursor] = 0;
            g->discard_top = tile;
            g->drawn_this_turn = false;
            ++g->turns;
            g->score += 2;
        }
    }
}

/* =========================== MINESWEEPER =========================== */
static void mines_place(oguz_mines_t *g, int sx, int sy) {
    uint32_t s = g->seed;
    int placed = 0;
    while (placed < OGUZ_MINE_COUNT) {
        const int x = (int)(lcg(&s) % OGUZ_MINE_W);
        const int y = (int)(lcg(&s) % OGUZ_MINE_H);
        const int dx = x > sx ? x - sx : sx - x;
        const int dy = y > sy ? y - sy : sy - y;
        if (dx <= 1 && dy <= 1) continue; /* ilk tıklama çevresi her zaman güvenli */
        if (!g->mines[y][x]) { g->mines[y][x] = 1; ++placed; }
    }
    g->seed = s;
    g->started = true;
}

void oguz_mines_init(oguz_mines_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->seed = seed ? seed : 0x9E3779B9u;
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
        if (!g->started) mines_place(g, g->cx, g->cy);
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
        g->vx = -55.0f; g->vy = -150.0f; /* rc52: daha canlı fırlatma */
    }
    if (key == OGUZ_SHELL_KEY_LEFT)  g->left_flip = 1.0f;
    if (key == OGUZ_SHELL_KEY_RIGHT) g->right_flip = 1.0f;
}

void oguz_pinball_step(oguz_pinball_t *g, float dt) {
    if (g->over || !g->launched) return;
    /* rc51: alt adımlar topun çarpıştırıcıları tünellemesini önler. */
    int steps = (int)(dt / 0.004f) + 1;
    if (steps > 16) steps = 16;
    const float h = dt / (float)steps;
    for (int s = 0; s < steps; ++s) {
        if (g->left_flip > 0.0f) g->left_flip -= h * 4.0f;
        if (g->right_flip > 0.0f) g->right_flip -= h * 4.0f;
        g->vy += 190.0f * h; /* rc52: yerçekimi 150->190, top daha az süzülür */
        g->bx += g->vx * h;
        g->by += g->vy * h;
        if (g->bx < 8.0f) { g->bx = 8.0f; g->vx = fabsf(g->vx) * 0.9f; }
        if (g->bx > 232.0f) { g->bx = 232.0f; g->vx = -fabsf(g->vx) * 0.9f; }
        if (g->by < 8.0f) { g->by = 8.0f; g->vy = fabsf(g->vy) * 0.9f; }
        static const float bpos[3][2] = { {80.0f, 40.0f}, {120.0f, 32.0f}, {160.0f, 40.0f} };
        for (int i = 0; i < 3; ++i) {
            float dx = g->bx - bpos[i][0], dy = g->by - bpos[i][1];
            float d2 = dx * dx + dy * dy;
            if (d2 < 196.0f && d2 > 0.1f) {
                float d = sqrtf(d2);
                g->vx = (dx / d) * 130.0f;
                g->vy = (dy / d) * 130.0f;
                ++g->combo;
                g->score = (uint16_t)(g->score + 50 * (g->combo > 5 ? 5 : g->combo));
            }
        }
        if (g->by > 114.0f && g->by < 131.0f) {
            if (g->left_flip > 0.0f && g->bx >= 68.0f && g->bx <= 118.0f) {
                g->vy = -175.0f;
                g->vx += (g->bx - 93.0f) * 1.8f;
                if (g->vx < -175.0f) g->vx = -175.0f;
                if (g->vx > 175.0f) g->vx = 175.0f;
            }
            if (g->right_flip > 0.0f && g->bx >= 122.0f && g->bx <= 172.0f) {
                g->vy = -175.0f;
                g->vx += (g->bx - 147.0f) * 1.8f;
                if (g->vx < -175.0f) g->vx = -175.0f;
                if (g->vx > 175.0f) g->vx = 175.0f;
            }
        }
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
    /* rc51: hızlı kuş hedefleri tünelleyemez (alt adım entegrasyonu). */
    int steps = (int)(dt / 0.008f) + 1;
    if (steps > 10) steps = 10;
    const float h = dt / (float)steps;
    for (int s = 0; s < steps; ++s) {
        g->vy += 120.0f * h;
        g->bx += g->vx * h;
        g->by += g->vy * h;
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
            return;
        }
    }
}
