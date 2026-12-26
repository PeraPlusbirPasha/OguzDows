#include "oguz_games_v3.h"

#include <math.h>
#include <string.h>

static int iabs_i(int v) { return v < 0 ? -v : v; }

static float fabsf_(float v) { return v < 0.0f ? -v : v; }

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
    { "Doom 3D", "Raycasting Arena", "Sol/Sağ Dön Yuk/Aş Yürü PgUp/PgDn Silah Enter Ateş", 0xF800, 0x1002,
      { 0x7E, 0xFF, 0xDB, 0xFF, 0xBD, 0xC3, 0x7E, 0x3C } },
    { "Solitaire", "Klondike Kart", "Sol/Sağ: Sütun Yuk: Deste Aş: Deste oyna Enter: Taşı", 0x07E0, 0x0240,
      { 0x7E, 0x42, 0x5A, 0x7E, 0x5A, 0x42, 0x42, 0x7E } },
    { "Okey", "15 Taş Istaka", "Sol/Sağ: Taş Enter: Çek/At Yuk: Sırala", 0xFD20, 0x2100,
      { 0xFF, 0x81, 0xBD, 0xBD, 0x81, 0x99, 0x81, 0xFF } },
    { "Mayın Tarlası", "12x7 Strateji", "Ok: Seç Enter: Aç End: Bayrak", 0x07FF, 0x0842,
      { 0x18, 0x3C, 0x7E, 0xDB, 0xFF, 0x7E, 0x3C, 0x18 } },
    { "Pinball", "Arcade Flipper", "Sol/Sağ: Palet Enter: At", 0xF81F, 0x1004,
      { 0x3C, 0x42, 0x99, 0xBD, 0xA5, 0x42, 0x24, 0x3C } },
    { "Angry Birds", "Domuzlar ve Sapan", "Yuk/Aş Açı Sol/Sağ Güç Enter Fırlat/Yetenek", 0xF980, 0x1C9F,
      { 0x18, 0x3C, 0x7E, 0xDB, 0xFF, 0x7E, 0x66, 0x24 } },
    { "Yarış", "Pseudo-3D · NFS Cep", "Yukarı Gaz Aşağı Fren Sol/Sağ Direksiyon", 0x07E0, 0x2222,
      { 0x3C, 0x7E, 0xFF, 0xDB, 0xFF, 0x7E, 0x3C, 0x18 } },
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
    g->pellets_total = g->pellets_left;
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
        if (g->map[g->py][g->px] == 2) {
            g->map[g->py][g->px] = 0; g->score += 10; --g->pellets_left;
            g->sfx = OGUZ_SFX_WAKA; g->sfx_aux = (uint8_t)(g->anim & 1u);
            /* rc52: yem azaldıkça orta koridorda kiraz belirir (+100) */
            if (g->pellets_left == (uint16_t)(g->pellets_total * 2u / 3u) ||
                g->pellets_left == (uint16_t)(g->pellets_total / 3u)) {
                g->fruit_on = true; g->fruit_x = 9; g->fruit_y = 3;
            }
        } else if (g->map[g->py][g->px] == 3) {
            g->map[g->py][g->px] = 0; g->score += 50; g->power_ticks = 30; --g->pellets_left;
            g->sfx = OGUZ_SFX_POWER;
        }
        if (g->fruit_on && g->px == g->fruit_x && g->py == g->fruit_y) {
            g->fruit_on = false; g->score += 100; g->sfx = OGUZ_SFX_PICKUP;
        }
        if (g->pellets_left == 0) { g->won = true; g->sfx = OGUZ_SFX_WIN; return; }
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
                g->sfx = OGUZ_SFX_GHOST_EAT;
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
                g->sfx = OGUZ_SFX_DEATH;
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

/* =========================== DOOM (RAYCAST) — rc52: canavarlar + silahlar =========================== */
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

static const struct { uint8_t hp; float speed; uint8_t dmg; uint16_t score; } kEvil[OGUZ_EVIL_COUNT] = {
    { 3, 0.028f, 6, 250 },  /* OGUZ_EVIL_VIRUS: dengeli */
    { 2, 0.046f, 4, 300 },  /* OGUZ_EVIL_RUNNER: hızlı, kırılgan */
    { 8, 0.017f, 11, 600 }, /* OGUZ_EVIL_BRUTE: iri ve yavaş */
};

static const struct { uint8_t dmg; uint8_t cd; uint8_t cost; float angle; float range; const char *name; } kWeapons[OGUZ_WEP_COUNT] = {
    { 1, 5,  1, 0.22f, 16.0f, "TABANCA"  },
    { 1, 2,  1, 0.13f, 16.0f, "TARAMALI" },
    { 2, 9,  2, 0.55f, 2.4f,  "ALEV"     },
    { 4, 16, 5, 0.20f, 7.0f,  "FUZE"     },
};

const char *oguz_doom_weapon_name(uint8_t weapon) {
    return weapon < OGUZ_WEP_COUNT ? kWeapons[weapon].name : kWeapons[0].name;
}

static void doom_damage_enemy(oguz_doom_t *g, int i, uint8_t dmg) {
    if (!g->ealive[i]) return;
    g->eflash[i] = 6;
    if (g->ehp[i] > dmg) { g->ehp[i] = (uint8_t)(g->ehp[i] - dmg); return; }
    g->ehp[i] = 0;
    g->ealive[i] = false;
    if (g->enemies_alive > 0) --g->enemies_alive;
    g->score = (uint16_t)(g->score + kEvil[g->etype[i]].score);
    g->sfx = OGUZ_SFX_EVIL_DIE;
    /* rc52: olucrease cephane (genelde) ya da can (her 3. oluste) dusurur */
    for (int s = 0; s < OGUZ_DOOM_LOOT; ++s) {
        if (g->loot_kind[s] == 0) {
            g->loot_x[s] = g->ex[i]; g->loot_y[s] = g->ey[i];
            g->loot_kind[s] = (g->kills % 3u == 2u) ? 2 : 1;
            break;
        }
    }
    ++g->kills;
    if (g->enemies_alive == 0) { g->won = true; g->sfx = OGUZ_SFX_WIN; }
}

/* DDA ızgara yürüyüşü; side: 0=x kenarı, 1=y kenarı (duvar golgesi icin). */
static float doom_cast_ex(const oguz_doom_t *g, float rel_angle, uint8_t *hit_type, int *side) {
    float a = g->angle + rel_angle;
    float dx = cosf(a), dy = sinf(a);
    int mx = (int)g->px, my = (int)g->py;
    const float ddx = dx != 0.0f ? fabsf_(1.0f / dx) : 1e9f;
    const float ddy = dy != 0.0f ? fabsf_(1.0f / dy) : 1e9f;
    const int stepx = dx < 0.0f ? -1 : 1;
    const int stepy = dy < 0.0f ? -1 : 1;
    float sdx = dx < 0.0f ? (g->px - (float)mx) * ddx : ((float)mx + 1.0f - g->px) * ddx;
    float sdy = dy < 0.0f ? (g->py - (float)my) * ddy : ((float)my + 1.0f - g->py) * ddy;
    float dist = 0.0f;
    int sd = 0;
    for (int i = 0; i < 64; ++i) {
        if (sdx < sdy) { dist = sdx; sdx += ddx; mx += stepx; sd = 0; }
        else           { dist = sdy; sdy += ddy; my += stepy; sd = 1; }
        const uint8_t w = oguz_doom_wall_at(mx, my);
        if (w != 0) {
            if (hit_type) *hit_type = w;
            if (side) *side = sd;
            return dist;
        }
        if (dist > 16.0f) break;
    }
    if (hit_type) *hit_type = 0;
    if (side) *side = sd;
    return 16.0f;
}

float oguz_doom_cast_ray(const oguz_doom_t *g, float rel_angle, uint8_t *hit_type) {
    return doom_cast_ex(g, rel_angle, hit_type, NULL);
}

void oguz_doom_init(oguz_doom_t *g) {
    memset(g, 0, sizeof(*g));
    g->px = 1.5f; g->py = 1.5f; g->angle = 0.25f;
    g->hp = 100; g->ammo = 40;
    g->weapon = OGUZ_WEP_PISTOL;
    static const struct { float x, y; uint8_t type; } kSpawn[OGUZ_DOOM_ENEMIES] = {
        { 6.5f, 2.5f, OGUZ_EVIL_VIRUS  },
        { 8.5f, 6.5f, OGUZ_EVIL_RUNNER },
        { 4.5f, 9.5f, OGUZ_EVIL_VIRUS  },
        { 10.5f, 4.5f, OGUZ_EVIL_RUNNER },
        { 3.5f, 8.5f, OGUZ_EVIL_BRUTE  },
        { 9.5f, 1.5f, OGUZ_EVIL_VIRUS  },  /* rc54 */
        { 5.5f, 9.5f, OGUZ_EVIL_RUNNER }, /* rc54 */
        { 2.5f, 5.5f, OGUZ_EVIL_BRUTE  },  /* rc54 */
    };
    for (int i = 0; i < OGUZ_DOOM_ENEMIES; ++i) {
        g->ex[i] = kSpawn[i].x; g->ey[i] = kSpawn[i].y;
        g->etype[i] = kSpawn[i].type;
        g->ehp[i] = kEvil[kSpawn[i].type].hp;
        g->ealive[i] = true;
    }
    g->enemies_alive = OGUZ_DOOM_ENEMIES;
}

static float doom_rel_angle(const oguz_doom_t *g, int i) {
    float rel = atan2f(g->ey[i] - g->py, g->ex[i] - g->px) - g->angle;
    while (rel > 3.14159f) rel -= 6.28318f;
    while (rel < -3.14159f) rel += 6.28318f;
    return rel;
}

static void doom_fire(oguz_doom_t *g) {
    const uint8_t w = g->weapon < OGUZ_WEP_COUNT ? g->weapon : OGUZ_WEP_PISTOL;
    if (g->fire_cd > 0) return;
    if (g->ammo < kWeapons[w].cost) { g->sfx = OGUZ_SFX_EMPTY; return; }
    g->ammo = (uint8_t)(g->ammo - kWeapons[w].cost);
    g->fire_cd = kWeapons[w].cd;
    g->muzzle = 3;
    static const uint8_t kShootSfx[OGUZ_WEP_COUNT] = {
        OGUZ_SFX_SHOOT, OGUZ_SFX_MG, OGUZ_SFX_FLAME, OGUZ_SFX_MISSILE
    };
    g->sfx = kShootSfx[w];

    if (w == OGUZ_WEP_FLAME) {
        /* koni: menzildeki ve gorus hattindaki tum dusmanlar yanar */
        for (int i = 0; i < OGUZ_DOOM_ENEMIES; ++i) {
            if (!g->ealive[i]) continue;
            const float dx = g->ex[i] - g->px, dy = g->ey[i] - g->py;
            const float dist = sqrtf(dx * dx + dy * dy);
            const float rel = doom_rel_angle(g, i);
            if (dist < kWeapons[w].range && fabsf_(rel) < kWeapons[w].angle &&
                oguz_doom_cast_ray(g, rel, NULL) > dist - 0.3f)
                doom_damage_enemy(g, i, kWeapons[w].dmg);
        }
        if (g->sfx != OGUZ_SFX_EVIL_DIE) g->sfx = kShootSfx[w];
        return;
    }
    if (w == OGUZ_WEP_MISSILE) {
        /* roket: ilk temas noktasinda (dusman ya da duvar) patlar */
        const float wall_d = oguz_doom_cast_ray(g, 0.0f, NULL);
        float hit_d = wall_d < kWeapons[w].range ? wall_d : kWeapons[w].range;
        float hx = g->px + cosf(g->angle) * hit_d;
        float hy = g->py + sinf(g->angle) * hit_d;
        int best = -1;
        float best_d = 1e9f;
        for (int i = 0; i < OGUZ_DOOM_ENEMIES; ++i) {
            if (!g->ealive[i]) continue;
            const float dd = sqrtf((g->ex[i]-g->px)*(g->ex[i]-g->px) + (g->ey[i]-g->py)*(g->ey[i]-g->py));
            const float rel = doom_rel_angle(g, i);
            if (fabsf_(rel) < 0.2f && dd < best_d && dd < hit_d + 0.3f) { best = i; best_d = dd; }
        }
        if (best >= 0) { hx = g->ex[best]; hy = g->ey[best]; }
        for (int i = 0; i < OGUZ_DOOM_ENEMIES; ++i) {
            if (!g->ealive[i]) continue;
            const float dd = sqrtf((g->ex[i]-hx)*(g->ex[i]-hx) + (g->ey[i]-hy)*(g->ey[i]-hy));
            if (dd < 1.3f) doom_damage_enemy(g, i, 3);
        }
        if (g->sfx != OGUZ_SFX_EVIL_DIE) g->sfx = OGUZ_SFX_MISSILE;
        return;
    }
    /* tabanca / taramali: en yakin tek hedef */
    int best = -1;
    float best_d = 1e9f;
    for (int i = 0; i < OGUZ_DOOM_ENEMIES; ++i) {
        if (!g->ealive[i]) continue;
        const float dx = g->ex[i] - g->px, dy = g->ey[i] - g->py;
        const float dist = sqrtf(dx * dx + dy * dy);
        const float rel = doom_rel_angle(g, i);
        if (dist < kWeapons[w].range && fabsf_(rel) < kWeapons[w].angle &&
            dist < oguz_doom_cast_ray(g, rel, NULL) + 0.25f && dist < best_d) {
            best = i; best_d = dist;
        }
    }
    if (best >= 0) doom_damage_enemy(g, best, kWeapons[w].dmg);
    if (g->sfx != OGUZ_SFX_EVIL_DIE) g->sfx = kShootSfx[w];
}

void oguz_doom_input(oguz_doom_t *g, oguz_shell_key_t key) {
    if (key == OGUZ_SHELL_KEY_PAGE_UP) {
        g->weapon = (uint8_t)((g->weapon + OGUZ_WEP_COUNT - 1u) % OGUZ_WEP_COUNT);
        g->sfx = OGUZ_SFX_CLICK; return;
    }
    if (key == OGUZ_SHELL_KEY_PAGE_DOWN) {
        g->weapon = (uint8_t)((g->weapon + 1u) % OGUZ_WEP_COUNT);
        g->sfx = OGUZ_SFX_CLICK; return;
    }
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
    if (key == OGUZ_SHELL_KEY_ENTER) doom_fire(g);
}

void oguz_doom_step(oguz_doom_t *g) {
    if (g->over || g->won) return;
    ++g->tick;
    if (g->atk_cd > 0) --g->atk_cd;
    if (g->fire_cd > 0) --g->fire_cd;
    if (g->muzzle > 0) --g->muzzle;
    for (int i = 0; i < OGUZ_DOOM_ENEMIES; ++i) {
        if (g->eflash[i] > 0) --g->eflash[i];
        if (!g->ealive[i]) continue;
        const float dx = g->ex[i] - g->px, dy = g->ey[i] - g->py;
        const float dist = sqrtf(dx * dx + dy * dy);
        const float rel = doom_rel_angle(g, i);
        const bool los = dist < 0.9f ||
            (fabsf_(rel) < 1.2f && oguz_doom_cast_ray(g, rel, NULL) > dist - 0.3f);
        if (!los) continue;
        if (dist > 0.85f) {
            const float step = kEvil[g->etype[i]].speed;
            const float mx = g->ex[i] - dx / dist * step;
            const float my = g->ey[i] - dy / dist * step;
            if (!oguz_doom_wall_at((int)mx, (int)g->ey[i])) g->ex[i] = mx;
            if (!oguz_doom_wall_at((int)g->ex[i], (int)my)) g->ey[i] = my;
        } else if (g->atk_cd == 0 && g->hp > 0) {
            const uint8_t dmg = kEvil[g->etype[i]].dmg;
            g->hp = (uint8_t)(g->hp > dmg ? g->hp - dmg : 0);
            g->atk_cd = 22;
            g->sfx = OGUZ_SFX_HURT;
            if (g->hp == 0) { g->over = true; g->sfx = OGUZ_SFX_DEATH; return; }
        }
    }
    /* rc52: dusmanlar ust uste gecmesin (basit itisme) */
    for (int i = 0; i < OGUZ_DOOM_ENEMIES; ++i) {
        if (!g->ealive[i]) continue;
        for (int j = i + 1; j < OGUZ_DOOM_ENEMIES; ++j) {
            if (!g->ealive[j]) continue;
            float dx = g->ex[j] - g->ex[i], dy = g->ey[j] - g->ey[i];
            float d2 = dx * dx + dy * dy;
            if (d2 > 0.0001f && d2 < 0.2025f) {
                const float d = sqrtf(d2);
                const float push = (0.45f - d) * 0.25f / d;
                const float mx = dx * push, my = dy * push;
                if (!oguz_doom_wall_at((int)(g->ex[i] - mx), (int)g->ey[i])) g->ex[i] -= mx;
                if (!oguz_doom_wall_at((int)g->ex[i], (int)(g->ey[i] - my))) g->ey[i] -= my;
                if (!oguz_doom_wall_at((int)(g->ex[j] + mx), (int)g->ey[j])) g->ex[j] += mx;
                if (!oguz_doom_wall_at((int)g->ex[j], (int)(g->ey[j] + my))) g->ey[j] += my;
            }
        }
    }
    /* rc52: dusen oduller */
    for (int s = 0; s < OGUZ_DOOM_LOOT; ++s) {
        if (g->loot_kind[s] == 0) continue;
        const float dx = g->loot_x[s] - g->px, dy = g->loot_y[s] - g->py;
        if (dx * dx + dy * dy < 0.3f) {
            if (g->loot_kind[s] == 1) {
                const unsigned na = (unsigned)g->ammo + 8u;
                g->ammo = (uint8_t)(na > 99u ? 99u : na);
            } else {
                const unsigned nh = (unsigned)g->hp + 25u;
                g->hp = (uint8_t)(nh > 100u ? 100u : nh);
            }
            g->loot_kind[s] = 0;
            g->sfx = OGUZ_SFX_PICKUP;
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
    if (g->found[0] == 13 && g->found[1] == 13 && g->found[2] == 13 && g->found[3] == 13) {
        g->won = true; g->sfx = OGUZ_SFX_WIN;
    }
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
        g->sfx = OGUZ_SFX_CLICK;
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
            g->sfx = OGUZ_SFX_CLICK;
            sol_found_check(g);
        } else if (g->tab_len[c] < 12 &&
                   sol_can_stack(card, g->tab_len[c] ? g->tableau[c][g->tab_len[c] - 1] : 0)) {
            g->tableau[c][g->tab_len[c]++] = card;
            sol_remove_stock_at(g, g->stock_pos);
            g->score += 5;
            ++g->moves;
            g->sfx = OGUZ_SFX_CLICK;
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
                    g->sfx = OGUZ_SFX_CLICK;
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
                        g->sfx = OGUZ_SFX_CLICK;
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
    if (key == OGUZ_SHELL_KEY_UP) { oguz_okey_sort_rack(g); g->sfx = OGUZ_SFX_CLICK; }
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
                g->sfx = OGUZ_SFX_CLICK;
                if (okey_hand_wins(g)) { g->won = true; g->score += 500; g->sfx = OGUZ_SFX_WIN; return; }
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
            g->sfx = OGUZ_SFX_CLICK;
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
    g->boom_x = -1; g->boom_y = -1;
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
        g->sfx = OGUZ_SFX_CLICK;
        return;
    }
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (g->state[g->cy][g->cx] == 2) return;
        if (!g->started) mines_place(g, g->cx, g->cy);
        if (g->mines[g->cy][g->cx]) {
            /* rc52: patlama merkezi + ses (LVGL katmani efekt cizer) */
            g->boom_x = g->cx; g->boom_y = g->cy;
            g->state[g->cy][g->cx] = 1;
            g->over = true;
            g->sfx = OGUZ_SFX_EXPLOSION;
            return;
        }
        mines_reveal(g, g->cx, g->cy);
        g->sfx = OGUZ_SFX_CLICK;
        if (g->revealed >= (OGUZ_MINE_W * OGUZ_MINE_H - OGUZ_MINE_COUNT)) {
            g->won = true; g->sfx = OGUZ_SFX_WIN;
        }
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
        g->sfx = OGUZ_SFX_LAUNCH;
    }
    if (key == OGUZ_SHELL_KEY_LEFT)  { g->left_flip = 1.0f; g->sfx = OGUZ_SFX_FLIP; }
    if (key == OGUZ_SHELL_KEY_RIGHT) { g->right_flip = 1.0f; g->sfx = OGUZ_SFX_FLIP; }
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
        if (g->bx < 8.0f) { g->bx = 8.0f; g->vx = fabsf_(g->vx) * 0.9f; }
        if (g->bx > 232.0f) { g->bx = 232.0f; g->vx = -fabsf_(g->vx) * 0.9f; }
        if (g->by < 8.0f) { g->by = 8.0f; g->vy = fabsf_(g->vy) * 0.9f; }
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
                g->sfx = OGUZ_SFX_BUMP;
                g->sfx_aux = (uint8_t)(g->combo > 8 ? 8 : g->combo);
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
        g->sfx = OGUZ_SFX_DEATH;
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

/* =========================== ANGRY BIRDS — rc52: domuzlar, yetenekler, 10 bölüm =========================== */
static const char *const kBirdNames[OGUZ_BIRD_COUNT] = { "KIRMIZI", "SARI", "SİYAH", "MAVİ" };

const char *oguz_angry_bird_name(uint8_t type) {
    return type < OGUZ_BIRD_COUNT ? kBirdNames[type] : kBirdNames[0];
}

/* Bölüm tanımları: kuş kuyruğu (oguz_bird_t) + domuzlar (x, y, can) */
typedef struct {
    uint8_t birds[OGUZ_AB_BIRD_QUEUE];
    uint8_t n_birds;
    uint8_t n_pigs;
    float px[OGUZ_AB_MAX_TARGETS], py[OGUZ_AB_MAX_TARGETS];
    uint8_t php[OGUZ_AB_MAX_TARGETS];
} oguz_ab_level_t;

static const oguz_ab_level_t kAbLevels[OGUZ_AB_LEVELS] = {
    /* 1 */ { {0,0,0}, 3, 2, {190,214}, {114,114}, {1,1} },
    /* 2 */ { {0,0,1}, 3, 3, {172,198,222}, {114,114,104}, {1,1,1} },
    /* 3 */ { {1,0,0}, 3, 4, {166,186,206,226}, {114,98,114,114}, {1,1,1,1} },
    /* 4 */ { {2,0,1}, 3, 4, {162,186,204,224}, {114,114,98,114}, {2,1,1,1} },
    /* 5 */ { {3,0,2}, 3, 5, {150,174,196,216,232}, {114,98,114,98,114}, {1,1,1,1,1} },
    /* 6 */ { {3,3,1}, 3, 4, {154,176,200,222}, {98,114,114,98}, {1,1,2,1} },
    /* 7 */ { {2,3,0,1}, 4, 5, {144,164,184,204,224}, {114,98,114,98,114}, {1,1,2,1,1} },
    /* 8 */ { {1,2,3,0}, 4, 5, {138,158,178,198,220}, {114,98,114,98,114}, {1,1,1,2,1} },
    /* 9 */ { {3,2,1,0,3}, 5, 5, {132,152,172,194,214}, {98,114,98,114,98}, {1,2,1,1,2} },
    /* 10 */ { {2,3,1,0,2}, 5, 6, {128,148,168,188,208,226}, {114,98,114,98,114,98}, {1,1,2,1,1,1} },
    /* 11 */ { {0,1,2,3}, 4, 6, {124,144,164,184,204,224}, {114,98,114,98,114,98}, {1,2,1,1,2,1} },
    /* 12 */ { {2,2,3,0}, 4, 7, {118,136,154,172,190,208,226}, {114,98,114,98,114,98,114}, {2,1,1,2,1,1,1} },
    /* 13 */ { {3,3,1,0,2}, 5, 6, {122,142,162,182,202,222}, {98,114,98,114,98,114}, {1,1,2,2,1,1} },
    /* 14 */ { {1,1,2,2,3}, 5, 7, {116,134,152,170,188,206,224}, {114,98,114,98,114,98,114}, {1,2,1,1,2,1,2} },
    /* 15 */ { {2,3,0,1,2}, 5, 7, {112,130,148,166,184,202,220}, {98,114,98,114,98,114,98}, {2,1,2,1,2,1,2} },
};

void oguz_angry_load_level(oguz_angry_t *g, uint8_t level) {
    const uint16_t score = g->score;
    memset(g, 0, sizeof(*g));
    g->score = score;
    if (level >= OGUZ_AB_LEVELS) level = OGUZ_AB_LEVELS - 1;
    g->level = level;
    const oguz_ab_level_t *L = &kAbLevels[level];
    g->birds_total = L->n_birds;
    for (int i = 0; i < OGUZ_AB_BIRD_QUEUE; ++i)
        g->bird_queue[i] = (uint8_t)(i < L->n_birds ? L->birds[i] : OGUZ_BIRD_RED);
    g->bird_type = g->bird_queue[0];
    g->targets_total = L->n_pigs;
    g->targets_alive = L->n_pigs;
    for (int i = 0; i < OGUZ_AB_MAX_TARGETS; ++i) {
        if (i < L->n_pigs) {
            g->tx[i] = L->px[i]; g->ty[i] = L->py[i]; g->thp[i] = L->php[i];
            g->talive[i] = true;
        }
    }
    g->angle_deg = 42.0f;
    g->power = 72.0f;
    g->bx[0] = 28.0f; g->by[0] = 104.0f;
}

void oguz_angry_init(oguz_angry_t *g) {
    memset(g, 0, sizeof(*g));
    oguz_angry_load_level(g, 0);
}

static void angry_finish_flight(oguz_angry_t *g) {
    g->flying = false;
    g->nfly = 0;
    for (int i = 0; i < OGUZ_AB_MAX_FLY; ++i) { g->vx[i] = 0; g->vy[i] = 0; }
    if (g->targets_alive == 0) {
        g->won = true;
        g->score = (uint16_t)(g->score + 250u * (unsigned)(g->birds_total - g->bird_idx));
        g->sfx = OGUZ_SFX_WIN;
        return;
    }
    if (g->bird_idx >= g->birds_total) {
        g->over = true;
        g->sfx = OGUZ_SFX_DEATH;
        return;
    }
    g->bird_type = g->bird_queue[g->bird_idx];
    g->bx[0] = 28.0f; g->by[0] = 104.0f;
    g->ability_used = false;
}

static void angry_damage_pig(oguz_angry_t *g, int i, uint8_t dmg) {
    if (!g->talive[i]) return;
    if (g->thp[i] > dmg) { g->thp[i] = (uint8_t)(g->thp[i] - dmg); g->sfx = OGUZ_SFX_EVIL_HIT; return; }
    g->thp[i] = 0;
    g->talive[i] = false;
    if (g->targets_alive > 0) --g->targets_alive;
    g->score = (uint16_t)(g->score + 500);
    g->sfx = OGUZ_SFX_EVIL_DIE;
}

static void angry_ability(oguz_angry_t *g) {
    if (!g->flying || g->ability_used || g->nfly == 0) return;
    g->ability_used = true;
    if (g->bird_type == OGUZ_BIRD_YELLOW) {
        g->vx[0] *= 1.7f;
        if (g->vx[0] > 330.0f) g->vx[0] = 330.0f;
        g->vy[0] = -35.0f;
        g->sfx = OGUZ_SFX_DASH;
    } else if (g->bird_type == OGUZ_BIRD_BLACK) {
        /* bomba: cevresindeki domuzlara 2 hasar, ucus biter */
        for (int i = 0; i < OGUZ_AB_MAX_TARGETS; ++i) {
            if (!g->talive[i]) continue;
            const float dx = g->tx[i] - g->bx[0], dy = g->ty[i] - g->by[0];
            if (dx * dx + dy * dy < 48.0f * 48.0f) angry_damage_pig(g, i, 2);
        }
        g->sfx = OGUZ_SFX_EXPLOSION;
        g->fx_x = g->bx[0]; g->fx_y = g->by[0]; g->fx_r = 46.0f; /* rc54: patlama efekti */
        angry_finish_flight(g);
    } else if (g->bird_type == OGUZ_BIRD_BLUE && g->nfly == 1) {
        for (int k = 1; k < OGUZ_AB_MAX_FLY; ++k) {
            g->bx[k] = g->bx[0]; g->by[k] = g->by[0];
            g->vx[k] = g->vx[0] * 0.95f;
            g->vy[k] = g->vy[0] + (k == 1 ? -38.0f : 38.0f);
        }
        g->nfly = OGUZ_AB_MAX_FLY;
        g->sfx = OGUZ_SFX_SPLIT;
    }
}

void oguz_angry_input(oguz_angry_t *g, oguz_shell_key_t key) {
    if (g->over || g->won) return;
    if (key == OGUZ_SHELL_KEY_UP && g->angle_deg < 75.0f) g->angle_deg += 3.0f;
    if (key == OGUZ_SHELL_KEY_DOWN && g->angle_deg > 15.0f) g->angle_deg -= 3.0f;
    if (key == OGUZ_SHELL_KEY_LEFT && g->power > 25.0f) g->power -= 5.0f;
    if (key == OGUZ_SHELL_KEY_RIGHT && g->power < 100.0f) g->power += 5.0f;
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (!g->flying) {
            if (g->bird_idx >= g->birds_total) return;
            float rad = g->angle_deg * 0.0174533f;
            float spd = g->power * 2.2f;
            g->bx[0] = 28.0f; g->by[0] = 104.0f;
            g->vx[0] = cosf(rad) * spd;
            g->vy[0] = -sinf(rad) * spd;
            g->nfly = 1;
            g->flying = true;
            g->ability_used = false;
            ++g->bird_idx;
            g->sfx = OGUZ_SFX_LAUNCH;
        } else {
            angry_ability(g);
        }
    }
}

void oguz_angry_step(oguz_angry_t *g, float dt) {
    if (g->fx_r > 0.0f) { g->fx_r -= 240.0f * dt; if (g->fx_r < 0.0f) g->fx_r = 0.0f; }
    if (!g->flying) return;
    /* hızlı kuş hedefleri tünelleyemez (alt adım entegrasyonu). */
    int steps = (int)(dt / 0.008f) + 1;
    if (steps > 10) steps = 10;
    const float h = dt / (float)steps;
    for (int s = 0; s < steps; ++s) {
        for (int b = 0; b < g->nfly; ++b) {
            g->vy[b] += 120.0f * h;
            g->bx[b] += g->vx[b] * h;
            g->by[b] += g->vy[b] * h;
            for (int i = 0; i < OGUZ_AB_MAX_TARGETS; ++i) {
                if (!g->talive[i]) continue;
                float dx = g->bx[b] - g->tx[i], dy = g->by[b] - g->ty[i];
                if (dx * dx + dy * dy < 169.0f) {
                    angry_damage_pig(g, i, 1);
                    g->vy[b] *= 0.35f; /* carptigi domuz kusu yavaslatir */
                    g->vx[b] *= 0.55f;
                }
            }
        }
        if (g->targets_alive == 0) { angry_finish_flight(g); return; }
        /* sahadan cikan kuslari dusur */
        int w = 0;
        for (int b = 0; b < g->nfly; ++b) {
            if (g->bx[b] > 242.0f || g->by[b] > 124.0f || g->bx[b] < -6.0f) continue;
            if (w != b) {
                g->bx[w] = g->bx[b]; g->by[w] = g->by[b];
                g->vx[w] = g->vx[b]; g->vy[w] = g->vy[b];
            }
            ++w;
        }
        g->nfly = (uint8_t)w;
        if (g->nfly == 0) { angry_finish_flight(g); return; }
    }
}

/* =========================== YARIS (pseudo-3D) — rc52 =========================== */
void oguz_race_init(oguz_race_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed ? seed : 0x2545F491u;
    g->lives = 3;
    for (int i = 0; i < OGUZ_RACE_CARS; ++i) {
        g->car_on[i] = true;
        g->car_x[i] = -0.8f + 1.6f * (float)(lcg(&g->rng) % 100u) / 100.0f;
        g->car_z[i] = 120.0f + (float)i * 55.0f + (float)(lcg(&g->rng) % 40u);
        g->car_v[i] = 0.24f + 0.26f * (float)(lcg(&g->rng) % 100u) / 100.0f;
    }
}

static void race_respawn_car(oguz_race_t *g, int i) {
    g->car_x[i] = -0.8f + 1.6f * (float)(lcg(&g->rng) % 100u) / 100.0f;
    g->car_z[i] = 320.0f + (float)(lcg(&g->rng) % 120u);
    g->car_v[i] = 0.24f + 0.26f * (float)(lcg(&g->rng) % 100u) / 100.0f;
    g->car_on[i] = true;
}

void oguz_race_input(oguz_race_t *g, oguz_shell_key_t key) {
    if (g->over) return;
    if (key == OGUZ_SHELL_KEY_UP) g->throttle = true;
    if (key == OGUZ_SHELL_KEY_DOWN) g->throttle = false;
    if (key == OGUZ_SHELL_KEY_LEFT) {
        g->player_x -= 0.14f;
        if (g->player_x < -1.2f) g->player_x = -1.2f;
    }
    if (key == OGUZ_SHELL_KEY_RIGHT) {
        g->player_x += 0.14f;
        if (g->player_x > 1.2f) g->player_x = 1.2f;
    }
}

void oguz_race_step(oguz_race_t *g, float dt) {
    if (g->over) return;
    /* rc54: motor sesi — hiz arttikca siklasir/yukselir; onemli olay seslerini ezmez */
    g->motor_acc -= dt;
    if (g->motor_acc <= 0.0f) {
        g->motor_acc = 0.17f - g->speed * 0.11f;
        if (g->speed > 0.03f && g->sfx == OGUZ_SFX_NONE) {
            g->sfx = OGUZ_SFX_ENGINE;
            g->sfx_aux = (uint8_t)(g->speed * 100.0f);
        }
    }
    if (g->crash_cd > 0) --g->crash_cd;
    /* hiz: gaz/fren/kayma */
    const float target = g->throttle ? 1.0f : 0.0f;
    const float rate = g->throttle ? 0.5f : 1.6f;
    if (g->speed < target) {
        g->speed += rate * dt;
        if (g->speed > target) g->speed = target;
    } else if (g->speed > target) {
        g->speed -= rate * dt;
        if (g->speed < target) g->speed = target;
    }
    /* yol disi (cimen) freni */
    if (fabsf_(g->player_x) > 1.0f && g->speed > 0.45f) g->speed = 0.45f;
    const float ds = g->speed * 55.0f * dt; /* metre */
    g->dist += ds;
    g->seg_off += g->speed * dt * 2.4f;
    if (g->seg_off >= 1.0f) g->seg_off -= 1.0f;
    /* viraj: her ~450 m'de yeni hedef, yavasca egilir */
    const uint32_t seg = (uint32_t)(g->dist / 450.0f);
    float curve_target = g->curve;
    {
        uint32_t s = g->rng ^ (seg * 2654435761u);
        const float r = (float)(lcg(&s) % 1000u) / 1000.0f;
        curve_target = (r - 0.5f) * 3.2f;
    }
    g->curve += (curve_target - g->curve) * dt * 0.45f;
    g->curve_acc += g->curve * g->speed * dt * 0.5f;
    if (g->curve_acc > 60.0f) g->curve_acc -= 60.0f;
    if (g->curve_acc < -60.0f) g->curve_acc += 60.0f;
    /* viraj merkezkaç baskısı */
    g->player_x -= g->curve * g->speed * dt * 0.16f;
    if (g->player_x < -1.2f) g->player_x = -1.2f;
    if (g->player_x > 1.2f) g->player_x = 1.2f;
    g->score = (uint16_t)(g->score + (unsigned)(ds * 0.6f));
    /* rakip arabalar */
    for (int i = 0; i < OGUZ_RACE_CARS; ++i) {
        if (!g->car_on[i]) continue;
        const float rel = (g->speed - g->car_v[i]) * 95.0f * dt;
        g->car_z[i] -= rel;
        if (g->car_z[i] < -8.0f) {
            if (g->car_z[i] > -30.0f) {
                /* carpmadan gecildi: gecme puani */
                ++g->overtakes;
                g->score = (uint16_t)(g->score + 100u + (unsigned)(g->speed * 120.0f));
                g->sfx = OGUZ_SFX_OVERTAKE;
            }
            race_respawn_car(g, i);
        }
        if (g->car_z[i] > 500.0f) race_respawn_car(g, i);
    }
    /* carpma: oyuncu duzleminde (z ~ 0..6) ayni seritte rakip */
    if (g->crash_cd == 0) {
        for (int i = 0; i < OGUZ_RACE_CARS; ++i) {
            if (!g->car_on[i]) continue;
            if (g->car_z[i] > -2.0f && g->car_z[i] < 7.0f &&
                fabsf_(g->car_x[i] - g->player_x) < 0.42f) {
                g->sfx = OGUZ_SFX_CRASH;
                g->speed *= 0.25f;
                g->crash_cd = 110;
                if (g->lives > 0) --g->lives;
                race_respawn_car(g, i);
                if (g->lives == 0) { g->over = true; g->sfx = OGUZ_SFX_DEATH; }
                break;
            }
        }
    }
}
