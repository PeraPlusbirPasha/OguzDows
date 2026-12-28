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
    { "Pinball", "Arcade Flipper", "Sol/Sag: Palet ENTER basili: Yay", 0xF81F, 0x1004,
      { 0x3C, 0x42, 0x99, 0xBD, 0xA5, 0x42, 0x24, 0x3C } },
    { "Angry Birds", "Domuzlar ve Sapan", "Yuk/Aş Açı Sol/Sağ Güç Enter Fırlat/Yetenek", 0xF980, 0x1C9F,
      { 0x18, 0x3C, 0x7E, 0xDB, 0xFF, 0x7E, 0x66, 0x24 } },
    { "Yarış", "Pseudo-3D · NFS Cep", "Yukarı Gaz Aşağı Fren Sol/Sağ Direksiyon", 0x07E0, 0x2222,
      { 0x3C, 0x7E, 0xFF, 0xDB, 0xFF, 0x7E, 0x3C, 0x18 } },
    { "UNO", "Klasik Kart · 1P/2P", "Sol/Sag: Kart ENTER: Oyna/KartCek", 0xF800, 0x0520,
      { 0xFF, 0x81, 0xBD, 0xDB, 0xE7, 0xC3, 0x81, 0xFF } },
    { "BLOK DUNYA", "Voxel Sandbox · Kaydet", "WASD Hareket SPACE Zip ENTER Kir DEL Koy E Envanter", 0xFFE0, 0x3208,
      { 0xFF, 0xFF, 0xE7, 0xDB, 0xFF, 0x99, 0xFF, 0xFF } },
    /* rc84: yerli arcade (rc83 direkt port kaldirildi, mantik baştan yazildi) */
    { "Chrome Dino", "Yerli Arcade · Zıpla/Eğil", "SPACE Zıpla · B Eğil · P Duraklat · ` Çıkış", 0xFFE0, 0x4208,
      { 0x38, 0x3C, 0x7E, 0x7E, 0x36, 0x36, 0x66, 0x00 } },
    { "Flap Bird", "Yerli Arcade · Kanat Çırp", "SPACE: Kanat Çırp · P Duraklat · ` Çıkış", 0x07FF, 0x001F,
      { 0x10, 0x38, 0x7C, 0xFE, 0x7C, 0x38, 0x10, 0x00 } },
    { "Breakout", "Yerli Arcade · Tuğla Kır", "Sol/Sag: Sopa SPACE: Top · P Duraklat · ` Çıkış", 0xF81F, 0x0800,
      { 0x18, 0x18, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF } },
    { "Labirent", "Yerli Arcade · Topu Yuvarla", "Ok/WASD: Topu Yuvarla SPACE: Sonraki · P Duraklat · ` Çıkış", 0x07E0, 0x0020,
      { 0x7E, 0x42, 0x5A, 0x42, 0x5A, 0x42, 0x7E, 0x00 } },
    { "Stack", "Yerli Arcade · Kule Kur", "SPACE: Bloğu Bırak · P Duraklat · ` Çıkış", 0xFFE0, 0x1800,
      { 0x18, 0x00, 0x3C, 0x00, 0x7E, 0x00, 0xFF, 0x00 } },
    { "Snake", "Yerli Arcade · Yilan", "Ok/WASD: Yön SPACE/B: Dön · P Duraklat · ` Çıkış", 0x07E0, 0x0A20,
      { 0x00, 0x7E, 0x40, 0x3E, 0x02, 0x7C, 0x00, 0x00 } },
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

/* 15 tas meldeler (per/seri) + en fazla bir cift ile tam kapaniyor mu? */
static bool okey_rack_wins(const uint8_t *rack, uint8_t okey_tile) {
    uint8_t tiles[OGUZ_OKEY_RACK];
    int n = 0;
    for (int i = 0; i < OGUZ_OKEY_RACK; ++i)
        if (rack[i]) tiles[n++] = rack[i];
    if (n != 15) return false;
    static uint32_t melds[512];
    static uint32_t pairs[128];
    int nm = 0, np = 0;
    int wild_idx[15]; int nw = 0;
    for (int i = 0; i < n; ++i)
        if (tiles[i] == okey_tile) wild_idx[nw++] = i;
    /* Per: ayni sayi, farkli renkler (okey tasi yaban tas yerine gecer). */
    for (int r = 1; r <= 13; ++r) {
        int pos_by_color[4]; bool present[4] = {false, false, false, false};
        for (int c = 0; c < 4; ++c) {
            pos_by_color[c] = -1;
            for (int i = 0; i < n; ++i) {
                if (tiles[i] != okey_tile && ok_rank(tiles[i]) == r && ok_suit(tiles[i]) == c) {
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
    /* Seri: ayni renk, ardisik sayilar; eksik basamagi okey doldurur. */
    for (int c = 0; c < 4; ++c) {
        for (int r = 1; r <= 13; ++r) {
            uint32_t mask = 0;
            int used_w = 0;
            for (int len = 1; r + len - 1 <= 13; ++len) {
                const int rr = r + len - 1;
                int found = -1;
                for (int i = 0; i < n; ++i) {
                    if (tiles[i] != okey_tile && ok_suit(tiles[i]) == c && ok_rank(tiles[i]) == rr) {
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
            if (tiles[i] == tiles[j] || tiles[i] == okey_tile || tiles[j] == okey_tile) {
                if (np < 128) pairs[np++] = (1u << i) | (1u << j);
            }
        }
    }
    return okey_cover_rec(melds, nm, pairs, np, 0, (1u << n) - 1u, false);
}

static bool okey_hand_wins(const oguz_okey_t *g) {
    return okey_rack_wins(g->rack, g->okey_tile);
}

bool oguz_okey_rack_can_open(const uint8_t *rack, uint8_t okey_tile) {
    return okey_rack_wins(rack, okey_tile);
}

/* rc78: tas sinerjisi — cift + seri komsulugu skoru (bot atma/celme secimi) */
static int okey_synergy(const uint8_t *rack, uint8_t tile) {
    int s = 0;
    const uint8_t suit = ok_suit(tile), rank = ok_rank(tile);
    for (int i = 0; i < OGUZ_OKEY_RACK; ++i) {
        const uint8_t t = rack[i];
        if (!t || t == tile) continue;
        if (t == tile) s += 2;
        if (ok_rank(t) == rank && ok_suit(t) != suit) s += 2;
        if (ok_suit(t) == suit) {
            const int d = (int)ok_rank(t) - (int)rank;
            if (d == 1 || d == -1) s += 2;
            else if (d == 2 || d == -2) s += 1;
        }
    }
    return s;
}

static void okey_advance_turn(oguz_okey_t *g) {
    g->turn_player = (uint8_t)((g->turn_player + 1u) % 4u);
}

static bool okey_do_draw(oguz_okey_t *g) {
    int slot = -1;
    for (int i = 0; i < OGUZ_OKEY_RACK; ++i)
        if (g->rack[i] == 0) { slot = i; break; }
    if (slot < 0) return false;
    if (g->bag_len > 0) {
        g->rack[slot] = g->bag[--g->bag_len];
        g->draw_pile_left = g->bag_len;
        g->cursor = (uint8_t)slot;
        g->score += 5;
        g->sfx = OGUZ_SFX_CLICK;
        if (okey_hand_wins(g)) { g->won = true; g->winner = 1; g->score += 500; g->sfx = OGUZ_SFX_WIN; }
    }
    g->drawn_this_turn = true;
    return true;
}

static bool okey_do_discard(oguz_okey_t *g, uint8_t idx) {
    const uint8_t tile = g->rack[idx];
    if (tile == 0) return false;
    g->rack[idx] = 0;
    g->discard_top = tile;
    g->drawn_this_turn = false;
    ++g->turns;
    g->score += 2;
    g->sfx = OGUZ_SFX_CLICK;
    okey_advance_turn(g);
    return true;
}

void oguz_okey_swap(oguz_okey_t *g) {
    if (g->won || g->winner != 0) return;
    int j = -1;
    for (int k = 1; k < OGUZ_OKEY_RACK; ++k) {
        const int cand = (g->cursor + k) % OGUZ_OKEY_RACK;
        if (g->rack[cand] != 0) { j = cand; break; }
    }
    if (j < 0) return;
    const uint8_t t = g->rack[g->cursor];
    g->rack[g->cursor] = g->rack[j];
    g->rack[j] = t;
    g->sfx = OGUZ_SFX_CLICK;
}

void oguz_okey_auto_play(oguz_okey_t *g) {
    if (g->won || g->winner != 0 || g->turn_player != 0) return;
    if (!g->drawn_this_turn) okey_do_draw(g);
    if (g->won) return;
    /* en sagdaki okey-olmayan tasi at */
    int idx = -1;
    for (int i = OGUZ_OKEY_RACK - 1; i >= 0; --i) {
        if (g->rack[i] != 0 && g->rack[i] != g->okey_tile) { idx = i; break; }
    }
    if (idx < 0) {
        for (int i = OGUZ_OKEY_RACK - 1; i >= 0; --i)
            if (g->rack[i] != 0) { idx = i; break; }
    }
    if (idx >= 0) okey_do_discard(g, (uint8_t)idx);
}

bool oguz_okey_bot_turn(oguz_okey_t *g) {
    if (g->won || g->winner != 0 || g->turn_player == 0) return false;
    const int b = g->turn_player - 1;
    uint8_t *rack = g->bot_rack[b];
    uint8_t count = g->bot_count[b];
    /* cek: iskarta sinerjili ise al, yoksa torbadan */
    bool drew = false;
    if (count < OGUZ_OKEY_RACK && g->discard_top != 0 && okey_synergy(rack, g->discard_top) >= 2) {
        for (int i = 0; i < OGUZ_OKEY_RACK; ++i)
            if (rack[i] == 0) { rack[i] = g->discard_top; break; }
        g->discard_top = 0;
        drew = true;
    } else if (count < OGUZ_OKEY_RACK && g->bag_len > 0) {
        for (int i = 0; i < OGUZ_OKEY_RACK; ++i)
            if (rack[i] == 0) { rack[i] = g->bag[--g->bag_len]; break; }
        g->draw_pile_left = g->bag_len;
        drew = true;
    } else if (count < OGUZ_OKEY_RACK && g->discard_top != 0) {
        for (int i = 0; i < OGUZ_OKEY_RACK; ++i)
            if (rack[i] == 0) { rack[i] = g->discard_top; break; }
        g->discard_top = 0;
        drew = true;
    }
    if (drew) ++count;
    if (count == OGUZ_OKEY_RACK && okey_rack_wins(rack, g->okey_tile)) {
        g->winner = (uint8_t)(g->turn_player + 1u);
        g->sfx = OGUZ_SFX_WIN;
        g->bot_count[b] = count;
        return true;
    }
    if (count > 0) {
        /* en dusuk sinerjili tasi at; okey tasini koru */
        int worst = -1, worst_s = 1000;
        for (int i = 0; i < OGUZ_OKEY_RACK; ++i) {
            if (rack[i] == 0) continue;
            if (rack[i] == g->okey_tile) continue;
            const int s = okey_synergy(rack, rack[i]);
            if (s < worst_s) { worst_s = s; worst = i; }
        }
        if (worst < 0) {
            for (int i = 0; i < OGUZ_OKEY_RACK; ++i)
                if (rack[i] != 0) { worst = i; break; }
        }
        if (worst >= 0) {
            g->discard_top = rack[worst];
            rack[worst] = 0;
            --count;
        }
    }
    g->bot_count[b] = count;
    g->sfx = OGUZ_SFX_CLICK;
    okey_advance_turn(g);
    return true;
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
    /* rc78: 3 botun istakalari ayni desteden dagitilir; torba 104-57=47 */
    for (int b = 0; b < 3; ++b) {
        for (int i = 0; i < 14; ++i) g->bot_rack[b][i] = deck[15 + b * 14 + i];
        g->bot_rack[b][14] = 0;
        g->bot_count[b] = 14;
    }
    g->bag_len = (uint8_t)(104 - 57);
    for (int i = 0; i < g->bag_len; ++i) g->bag[i] = deck[57 + i];
    g->draw_pile_left = g->bag_len;
    g->cursor = 0;
    g->turn_player = 0;
    g->winner = 0;
    oguz_okey_sort_rack(g);
}

void oguz_okey_input(oguz_okey_t *g, oguz_shell_key_t key) {
    /* rc78: YUKARI da tas atar (ENTER ile ayni); sirala artik SPACE sonrasi otomatik degil.
     * Host sozlesmesi: ENTER cek -> drawn; ENTER at -> discard + sira bota gecer. */
    if (g->won || g->winner != 0 || g->turn_player != 0) return;
    if (key == OGUZ_SHELL_KEY_LEFT)  g->cursor = (uint8_t)((g->cursor + OGUZ_OKEY_RACK - 1) % OGUZ_OKEY_RACK);
    if (key == OGUZ_SHELL_KEY_RIGHT) g->cursor = (uint8_t)((g->cursor + 1) % OGUZ_OKEY_RACK);
    if (key == OGUZ_SHELL_KEY_UP) {
        if (g->drawn_this_turn) okey_do_discard(g, g->cursor);
        return;
    }
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (!g->drawn_this_turn) {
            okey_do_draw(g);
        } else {
            okey_do_discard(g, g->cursor);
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
    /* rc78: ENTER basili tutuldukca yay gerilir; oguz_pinball_release firlatir.
     *LVGL katmani tus tekrarinin durdugunu gorup release cagirir. */
    if (key == OGUZ_SHELL_KEY_ENTER && !g->launched && !g->charging) {
        g->charging = true;
        g->charge = 0.0f;
    }
    if (key == OGUZ_SHELL_KEY_LEFT)  { g->left_flip = 1.0f; g->sfx = OGUZ_SFX_FLIP; }
    if (key == OGUZ_SHELL_KEY_RIGHT) { g->right_flip = 1.0f; g->sfx = OGUZ_SFX_FLIP; }
}

void oguz_pinball_release(oguz_pinball_t *g) {
    if (g->over || g->launched || !g->charging) return;
    g->charging = false;
    g->launched = true;
    g->vx = -55.0f - 45.0f * g->charge;
    g->vy = -(150.0f + 95.0f * g->charge);
    g->sfx = OGUZ_SFX_LAUNCH;
}

void oguz_pinball_step(oguz_pinball_t *g, float dt) {
    if (g->over) return;
    if (g->charging && !g->launched) {
        g->charge += dt * 1.35f;
        if (g->charge > 1.0f) g->charge = 1.0f;
    }
    if (!g->launched) return;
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

/* =========================== UNO (rc78) =========================== */
uint8_t oguz_uno_card_color(uint8_t card) { return (uint8_t)(card / 15u); }
uint8_t oguz_uno_card_value(uint8_t card) { return (uint8_t)(card % 15u); }

bool oguz_uno_is_human(const oguz_uno_t *g, uint8_t player) {
    if (g->humans >= 2u) return player < 2u;
    return player == 0u;
}

static void uno_build_deck(oguz_uno_t *g) {
    uint8_t n = 0;
    for (uint8_t c = 0; c < 4u; ++c) {
        g->deck[n++] = (uint8_t)(c * 15u + 0u);
        for (uint8_t v = 1; v < 10u; ++v) {
            g->deck[n++] = (uint8_t)(c * 15u + v);
            g->deck[n++] = (uint8_t)(c * 15u + v);
        }
        for (uint8_t v = 10; v < 13u; ++v) {
            g->deck[n++] = (uint8_t)(c * 15u + v);
            g->deck[n++] = (uint8_t)(c * 15u + v);
        }
    }
    for (int i = 0; i < 4; ++i) g->deck[n++] = 73; /* wild */
    for (int i = 0; i < 4; ++i) g->deck[n++] = 74; /* wild +4 */
    g->deck_pos = 0;
    for (int i = (int)n - 1; i > 0; --i) {
        const int j = (int)(lcg(&g->rng) % (uint32_t)(i + 1));
        const uint8_t t = g->deck[i]; g->deck[i] = g->deck[j]; g->deck[j] = t;
    }
}

static void uno_refresh_flags(oguz_uno_t *g) {
    uint8_t f = 0;
    for (int p = 0; p < OGUZ_UNO_PLAYERS; ++p)
        if (g->hand_len[p] == 1u) f |= (uint8_t)(1u << p);
    if (f != g->uno_flags) {
        if ((f & ~g->uno_flags) != 0u) g->sfx = OGUZ_SFX_PICKUP; /* UNO! */
        g->uno_flags = f;
    }
}

static void uno_draw_cards(oguz_uno_t *g, uint8_t player, uint8_t count) {
    for (uint8_t k = 0; k < count; ++k) {
        if (g->deck_pos >= 107u) {
            /* deste tukendi: karistirilmis desteyi yeniden kur (ust kart haric) */
            const uint8_t top = g->discard_top;
            uno_build_deck(g);
            for (int i = 0; i < 108; ++i) {
                if (g->deck[i] == top) { g->deck[i] = g->deck[107]; g->deck[107] = top; break; }
            }
        }
        if (g->hand_len[player] < OGUZ_UNO_HAND_MAX)
            g->hands[player][g->hand_len[player]++] = g->deck[g->deck_pos++];
    }
}

static void uno_advance(oguz_uno_t *g, int steps) {
    int cur = (int)g->current + (int)g->dir * steps;
    cur %= OGUZ_UNO_PLAYERS;
    if (cur < 0) cur += OGUZ_UNO_PLAYERS;
    g->current = (uint8_t)cur;
    g->cursor = 0;
}

static void uno_post_turn(oguz_uno_t *g, uint8_t prev_player) {
    uno_refresh_flags(g);
    if (g->over) return;
    if (g->humans >= 2u && g->current != prev_player &&
        oguz_uno_is_human(g, prev_player) && oguz_uno_is_human(g, g->current)) {
        g->state = OGUZ_UNO_ST_HIDDEN;
    }
}

static uint8_t uno_choose_color(const oguz_uno_t *g, uint8_t player) {
    uint8_t best = 0, best_n = 0;
    for (uint8_t c = 0; c < 4u; ++c) {
        uint8_t n = 0;
        for (uint8_t i = 0; i < g->hand_len[player]; ++i)
            if (oguz_uno_card_color(g->hands[player][i]) == c) ++n;
        if (n > best_n) { best_n = n; best = c; }
    }
    return best;
}

static void uno_apply_play(oguz_uno_t *g, uint8_t player, uint8_t idx, bool bot_color) {
    const uint8_t card = g->hands[player][idx];
    const uint8_t value = oguz_uno_card_value(card);
    for (uint8_t i = idx; i + 1u < g->hand_len[player]; ++i)
        g->hands[player][i] = g->hands[player][i + 1u];
    --g->hand_len[player];
    g->discard_top = card;
    g->sfx = OGUZ_SFX_CLICK;
    uno_refresh_flags(g);
    if (g->hand_len[player] == 0u) {
        g->winner = player;
        g->over = true;
        g->state = OGUZ_UNO_ST_OVER;
        g->sfx = OGUZ_SFX_WIN;
        return;
    }
    if (value == 13u || value == 14u) {
        if (value == 14u) { g->pending_kind = 14; g->pending_draw = (uint8_t)(g->pending_draw + 4u); }
        if (oguz_uno_is_human(g, player) && !bot_color) {
            g->pick_color = uno_choose_color(g, player);
            g->state = OGUZ_UNO_ST_PICK_COLOR;
            return;
        }
        g->cur_color = uno_choose_color(g, player);
        uno_advance(g, 1);
        uno_post_turn(g, player);
        return;
    }
    g->cur_color = oguz_uno_card_color(card);
    if (value == 10u) {
        g->pending_kind = 10; g->pending_draw = (uint8_t)(g->pending_draw + 2u);
        uno_advance(g, 1);
    } else if (value == 11u) {
        uno_advance(g, 2); /* atla */
    } else if (value == 12u) {
        g->dir = (int8_t)-g->dir;
        uno_advance(g, 1);
    } else {
        uno_advance(g, 1);
    }
    uno_post_turn(g, player);
}

bool oguz_uno_playable(const oguz_uno_t *g, uint8_t card) {
    const uint8_t value = oguz_uno_card_value(card);
    const uint8_t color = oguz_uno_card_color(card);
    if (g->pending_draw > 0u) return value == g->pending_kind;
    if (color >= 4u) return true;
    if (color == g->cur_color) return true;
    const uint8_t top_value = oguz_uno_card_value(g->discard_top);
    return top_value < 13u && value == top_value;
}

static void uno_do_draw_action(oguz_uno_t *g, uint8_t player) {
    if (g->pending_draw > 0u) {
        uno_draw_cards(g, player, g->pending_draw);
        g->pending_draw = 0;
        g->pending_kind = 0;
    } else {
        uno_draw_cards(g, player, 1);
    }
    g->sfx = OGUZ_SFX_CLICK;
    uno_advance(g, 1);
    uno_post_turn(g, player);
}

static void uno_start_deal(oguz_uno_t *g) {
    uno_build_deck(g);
    memset(g->hand_len, 0, sizeof(g->hand_len));
    g->pending_draw = 0;
    g->pending_kind = 0;
    g->uno_flags = 0;
    g->winner = 255;
    g->over = false;
    g->dir = 1;
    g->current = 0;
    g->cursor = 0;
    for (int p = 0; p < OGUZ_UNO_PLAYERS; ++p)
        for (int k = 0; k < 7; ++k)
            g->hands[p][g->hand_len[p]++] = g->deck[g->deck_pos++];
    /* ilk kart: wild gelirse desteye geri koyup sonrakini al */
    for (;;) {
        uint8_t top = g->deck[g->deck_pos++];
        const uint8_t v = oguz_uno_card_value(top);
        if (v == 13u || v == 14u) {
            g->deck[g->deck_pos - 1u] = g->deck[107];
            g->deck[107] = top;
            continue;
        }
        g->discard_top = top;
        g->cur_color = oguz_uno_card_color(top);
        break;
    }
    g->state = OGUZ_UNO_ST_PLAY;
}

void oguz_uno_init(oguz_uno_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed ? seed : 0x9E3779B9u;
    g->state = OGUZ_UNO_ST_MENU;
    g->menu_sel = 0;
    g->humans = 1;
    g->dir = 1;
    g->winner = 255;
    uno_build_deck(g);
}

void oguz_uno_input(oguz_uno_t *g, oguz_shell_key_t key) {
    if (g->state == OGUZ_UNO_ST_MENU) {
        if (key == OGUZ_SHELL_KEY_UP || key == OGUZ_SHELL_KEY_DOWN)
            g->menu_sel = (uint8_t)(g->menu_sel == 0u ? 1u : 0u);
        else if (key == OGUZ_SHELL_KEY_ENTER) {
            g->humans = (g->menu_sel == 0u) ? 1u : 2u;
            uno_start_deal(g);
            g->sfx = OGUZ_SFX_CLICK;
        }
        return;
    }
    if (g->state == OGUZ_UNO_ST_HIDDEN) {
        if (key == OGUZ_SHELL_KEY_ENTER) g->state = OGUZ_UNO_ST_PLAY;
        return;
    }
    if (g->state == OGUZ_UNO_ST_PICK_COLOR) {
        if (key == OGUZ_SHELL_KEY_LEFT)       g->pick_color = (uint8_t)((g->pick_color + 3u) % 4u);
        else if (key == OGUZ_SHELL_KEY_RIGHT) g->pick_color = (uint8_t)((g->pick_color + 1u) % 4u);
        else if (key == OGUZ_SHELL_KEY_ENTER) {
            const uint8_t prev = g->current;
            g->cur_color = g->pick_color;
            g->state = OGUZ_UNO_ST_PLAY;
            uno_advance(g, 1);
            uno_post_turn(g, prev);
        }
        return;
    }
    if (g->state != OGUZ_UNO_ST_PLAY || g->over) return;
    if (!oguz_uno_is_human(g, g->current)) return;
    const uint8_t p = g->current;
    const uint8_t len = g->hand_len[p];
    if (key == OGUZ_SHELL_KEY_LEFT)
        g->cursor = (uint8_t)((g->cursor + len) % (uint8_t)(len + 1u));
    else if (key == OGUZ_SHELL_KEY_RIGHT)
        g->cursor = (uint8_t)((g->cursor + 1u) % (uint8_t)(len + 1u));
    else if (key == OGUZ_SHELL_KEY_ENTER) {
        if (g->cursor >= len) {
            uno_do_draw_action(g, p);
        } else if (oguz_uno_playable(g, g->hands[p][g->cursor])) {
            uno_apply_play(g, p, g->cursor, false);
        } else {
            g->sfx = OGUZ_SFX_EMPTY;
        }
    }
}

bool oguz_uno_bot_turn(oguz_uno_t *g) {
    if (g->state != OGUZ_UNO_ST_PLAY || g->over) return false;
    const uint8_t p = g->current;
    if (oguz_uno_is_human(g, p)) return false;
    int best_idx = -1, best_score = -1;
    for (uint8_t i = 0; i < g->hand_len[p]; ++i) {
        const uint8_t card = g->hands[p][i];
        if (!oguz_uno_playable(g, card)) continue;
        const uint8_t v = oguz_uno_card_value(card);
        int score;
        if (v == 14u) score = 100;
        else if (v == 10u) score = 80;
        else if (v == 11u || v == 12u) score = 60;
        else if (v == 13u) score = 40;
        else score = (int)v;
        if (score > best_score) { best_score = score; best_idx = (int)i; }
    }
    if (best_idx < 0) {
        uno_do_draw_action(g, p);
        return true;
    }
    uno_apply_play(g, p, (uint8_t)best_idx, true);
    return true;
}

void oguz_uno_auto_play(oguz_uno_t *g) {
    if (g->state != OGUZ_UNO_ST_PLAY || g->over) return;
    const uint8_t p = g->current;
    if (!oguz_uno_is_human(g, p)) return;
    for (uint8_t i = 0; i < g->hand_len[p]; ++i) {
        if (oguz_uno_playable(g, g->hands[p][i])) {
            uno_apply_play(g, p, i, true);
            return;
        }
    }
    uno_do_draw_action(g, p);
}

/* =========================== BLOK DUNYA (rc78) =========================== */
static size_t blok_index(int x, int y, int z) {
    return (size_t)((y * OGUZ_BLOK_D + z) * OGUZ_BLOK_W + x);
}

const char *oguz_blok_block_name(uint8_t block) {
    static const char *const kNames[OGUZ_BLOK_COUNT] = {
        "Hava", "Cimen", "Toprak", "Tas", "Odun", "Tahta", "Yaprak", "Mesale", "Cam", "Calisma Masasi"
    };
    return block < OGUZ_BLOK_COUNT ? kNames[block] : kNames[0];
}

bool oguz_blok_block_solid(uint8_t block) {
    return block != OGUZ_BLOK_AIR && block != OGUZ_BLOK_TORCH;
}

uint8_t oguz_blok_block_at(const oguz_blok_t *g, int x, int y, int z) {
    if (y < 0) return OGUZ_BLOK_STONE;
    if (y >= OGUZ_BLOK_H || x < 0 || x >= OGUZ_BLOK_W || z < 0 || z >= OGUZ_BLOK_D) return OGUZ_BLOK_AIR;
    return g->world[blok_index(x, y, z)];
}

static bool blok_solid_at(const oguz_blok_t *g, int x, int y, int z) {
    if (y < 0) return true;
    if (y >= OGUZ_BLOK_H) return false;
    if (x < 0 || x >= OGUZ_BLOK_W || z < 0 || z >= OGUZ_BLOK_D) return true;
    return oguz_blok_block_solid(g->world[blok_index(x, y, z)]);
}

static int blok_ground_below(const oguz_blok_t *g, int x, int z) {
    for (int y = OGUZ_BLOK_H - 1; y >= 0; --y)
        if (blok_solid_at(g, x, y, z)) return y;
    return 0;
}

static bool blok_hits(const oguz_blok_t *g, float x, float y, float z, float half, float height) {
    const int x0 = (int)floorf(x - half);
    const int x1 = (int)(x + half);
    const int y0 = (int)floorf(y);
    const int y1 = (int)(y + height - 0.001f);
    const int z0 = (int)floorf(z - half);
    const int z1 = (int)(z + half);
    for (int yy = y0; yy <= y1; ++yy)
        for (int zz = z0; zz <= z1; ++zz)
            for (int xx = x0; xx <= x1; ++xx)
                if (blok_solid_at(g, xx, yy, zz)) return true;
    return false;
}

static void blok_move_entity(const oguz_blok_t *g, float *px, float *py, float *pz,
                             float dx, float dz, float half, float height, bool step_up) {
    float nx = *px + dx;
    if (dx != 0.0f) {
        if (!blok_hits(g, nx, *py, *pz, half, height)) {
            *px = nx;
        } else if (step_up && !blok_hits(g, nx, *py + 1.02f, *pz, half, height) &&
                   !blok_hits(g, *px, *py + 1.02f, *pz, half, height)) {
            *py += 1.02f;
            *px = nx;
        }
    }
    float nz = *pz + dz;
    if (dz != 0.0f) {
        if (!blok_hits(g, *px, *py, nz, half, height)) {
            *pz = nz;
        } else if (step_up && !blok_hits(g, *px, *py + 1.02f, nz, half, height) &&
                   !blok_hits(g, *px, *py + 1.02f, *pz, half, height)) {
            *py += 1.02f;
            *pz = nz;
        }
    }
}

static uint32_t blok_hash(uint32_t x, uint32_t z, uint32_t seed) {
    uint32_t h = seed ^ (x * 0x9E3779B1u) ^ (z * 0x85EBCA77u);
    h ^= h >> 13;
    h *= 0x5BD1E995u;
    h ^= h >> 15;
    return h;
}

static void blok_set(oguz_blok_t *g, int x, int y, int z, uint8_t block) {
    if (x < 0 || x >= OGUZ_BLOK_W || z < 0 || z >= OGUZ_BLOK_D || y < 0 || y >= OGUZ_BLOK_H) return;
    g->world[blok_index(x, y, z)] = block;
}

static void blok_spawn_mob(oguz_blok_t *g, int i, float x, float z) {
    oguz_blok_mob_state_t *m = &g->mobs[i];
    const int gx = (int)x, gz = (int)z;
    m->x = x; m->z = z;
    m->y = (float)(blok_ground_below(g, gx, gz) + 1);
    m->hp = (i == OGUZ_BLOK_MOB_SKELETON) ? 10 : 12;
    m->fuse = 0;
    m->shoot_cd = 40;
    m->hurt_cd = 0;
    m->alive = true;
}

void oguz_blok_init(oguz_blok_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed ? seed : 0x9E3779B9u;
    g->mode = OGUZ_BLOK_MODE_MENU;
    g->menu_sel = 0;
    g->hp = 20;
    g->time = 600;
    g->sel = 3; /* plan tahta ile basla */
    static const uint8_t kHotbar[9] = {
        OGUZ_BLOK_DIRT, OGUZ_BLOK_STONE, OGUZ_BLOK_WOOD, OGUZ_BLOK_PLANKS,
        OGUZ_BLOK_LEAVES, OGUZ_BLOK_TORCH, OGUZ_BLOK_GLASS, OGUZ_BLOK_TABLE, OGUZ_BLOK_GRASS
    };
    memcpy(g->hotbar, kHotbar, sizeof(kHotbar));
    g->inv[OGUZ_BLOK_TORCH] = 2;
}

void oguz_blok_new_world(oguz_blok_t *g, uint32_t seed) {
    g->rng = seed ? seed : 0x9E3779B9u;
    memset(g->world, 0, sizeof(g->world));
    memset(g->inv, 0, sizeof(g->inv));
    g->inv[OGUZ_BLOK_TORCH] = 2;
    g->sword = false;
    g->dead = false;
    g->hp = 20;
    g->time = 600;
    g->vy = 0.0f;
    g->blocks_broken = 0;
    uint8_t top[OGUZ_BLOK_D][OGUZ_BLOK_W];
    for (int z = 0; z < OGUZ_BLOK_D; ++z) {
        for (int x = 0; x < OGUZ_BLOK_W; ++x) {
            const uint32_t coarse = blok_hash((uint32_t)(x / 6), (uint32_t)(z / 6), g->rng) % 4u;
            const uint32_t fine = blok_hash((uint32_t)x, (uint32_t)z, g->rng ^ 0x51F7u) % 2u;
            int h = 4 + (int)coarse + (int)fine;
            if (h > 7) h = 7;
            top[z][x] = (uint8_t)h;
            for (int y = 0; y <= h; ++y) {
                uint8_t b = OGUZ_BLOK_STONE;
                if (y == h) b = OGUZ_BLOK_GRASS;
                else if (y >= h - 2) b = OGUZ_BLOK_DIRT;
                blok_set(g, x, y, z, b);
            }
        }
    }
    /* ev: (3..9, 3..8) duz zemin + tahta kulube */
    const int hx = 3, hz = 3, hw = 7, hd = 6;
    const int base = top[hz + hd / 2][hx + hw / 2];
    for (int z = hz; z < hz + hd; ++z) {
        for (int x = hx; x < hx + hw; ++x) {
            for (int y = base + 1; y < OGUZ_BLOK_H; ++y) blok_set(g, x, y, z, OGUZ_BLOK_AIR);
            blok_set(g, x, base, z, OGUZ_BLOK_GRASS);
            blok_set(g, x, base > 0 ? base - 1 : base, z, OGUZ_BLOK_DIRT);
            top[z][x] = (uint8_t)base;
        }
    }
    for (int z = hz; z < hz + hd; ++z) {
        for (int x = hx; x < hx + hw; ++x) {
            const bool wall = (x == hx || x == hx + hw - 1 || z == hz || z == hz + hd - 1);
            if (!wall) continue;
            for (int y = base + 1; y <= base + 3; ++y) blok_set(g, x, y, z, OGUZ_BLOK_PLANKS);
        }
    }
    /* kapi: on duvar (z=hz+hd-1) ortasi 2 yukseklik bosluk */
    blok_set(g, hx + 3, base + 1, hz + hd - 1, OGUZ_BLOK_AIR);
    blok_set(g, hx + 3, base + 2, hz + hd - 1, OGUZ_BLOK_AIR);
    /* pencereler cam */
    blok_set(g, hx, base + 2, hz + 2, OGUZ_BLOK_GLASS);
    blok_set(g, hx + hw - 1, base + 2, hz + 3, OGUZ_BLOK_GLASS);
    /* cati: kutuk kusak + ustu tahta */
    for (int x = hx - 1; x <= hx + hw; ++x) {
        for (int z = hz - 1; z <= hz + hd; ++z) {
            blok_set(g, x, base + 4, z, (z == hz - 1 || z == hz + hd) ? OGUZ_BLOK_WOOD : OGUZ_BLOK_PLANKS);
            if (x >= hx && x < hx + hw && z > hz && z < hz + hd - 1)
                blok_set(g, x, base + 5, z, OGUZ_BLOK_PLANKS);
        }
    }
    /* ic: masa + mesale */
    blok_set(g, hx + 1, base + 1, hz + 1, OGUZ_BLOK_TABLE);
    blok_set(g, hx + hw - 2, base + 2, hz + 1, OGUZ_BLOK_TORCH);
    /* agaclar (rc79): degisken govde + katmanli pixel-art kanopi */
    {
        int planted = 0;
        for (int t = 0; t < 64 && planted < 12; ++t) {
            const int x = (int)(lcg(&g->rng) % (uint32_t)OGUZ_BLOK_W);
            const int z = (int)(lcg(&g->rng) % (uint32_t)OGUZ_BLOK_D);
            const int dxs = x > 12 ? x - 12 : 12 - x;
            const int dzs = z > 12 ? z - 12 : 12 - z;
            if ((dxs < 4 && dzs < 4) || (x >= hx - 1 && x < hx + hw + 1 && z >= hz - 1 && z < hz + hd + 1)) continue;
            const int ty = top[z][x];
            int trunk = 3 + (int)(lcg(&g->rng) % 3u); /* 3..5 */
            const int max_trunk = OGUZ_BLOK_H - 3 - ty;
            if (max_trunk < 3) continue;
            if (trunk > max_trunk) trunk = max_trunk;
            ++planted;
            for (int y = ty + 1; y <= ty + trunk; ++y) blok_set(g, x, y, z, OGUZ_BLOK_WOOD);
            const int top_y = ty + trunk;
            /* alt kanopi: iki kat 3x3, koseler seyrek */
            for (int ly = top_y - 1; ly <= top_y; ++ly) {
                for (int lx = x - 1; lx <= x + 1; ++lx) {
                    for (int lz = z - 1; lz <= z + 1; ++lz) {
                        if (lx == x && lz == z) continue;
                        if (lx != x && lz != z && (lcg(&g->rng) & 1u)) continue;
                        blok_set(g, lx, ly, lz, OGUZ_BLOK_LEAVES);
                    }
                }
            }
            /* ust katman: arti (+) kollar + tepe */
            blok_set(g, x - 1, top_y + 1, z, OGUZ_BLOK_LEAVES);
            blok_set(g, x + 1, top_y + 1, z, OGUZ_BLOK_LEAVES);
            blok_set(g, x, top_y + 1, z - 1, OGUZ_BLOK_LEAVES);
            blok_set(g, x, top_y + 1, z + 1, OGUZ_BLOK_LEAVES);
            blok_set(g, x, top_y + 1, z, OGUZ_BLOK_LEAVES);
            blok_set(g, x, top_y + 2, z, OGUZ_BLOK_LEAVES);
        }
    }
    /* dogus cevresi mesaleler */
    blok_set(g, 11, top[11][11] + 1, 11, OGUZ_BLOK_TORCH);
    blok_set(g, 13, top[13][13] + 1, 13, OGUZ_BLOK_TORCH);
    g->sx = 12.5f; g->sz = 12.5f;
    g->sy = (float)(top[12][12] + 1);
    g->px = g->sx; g->py = g->sy; g->pz = g->sz;
    g->yaw = 0.0f;
    g->pitch = 0.0f;
    g->mode = OGUZ_BLOK_MODE_PLAY;
    blok_spawn_mob(g, 0, 5.5f, 19.5f);
    blok_spawn_mob(g, 1, 20.5f, 6.5f);
    blok_spawn_mob(g, 2, 19.5f, 19.5f);
    g->mobs[0].type = OGUZ_BLOK_MOB_ZOMBIE;
    g->mobs[1].type = OGUZ_BLOK_MOB_SKELETON;
    g->mobs[2].type = OGUZ_BLOK_MOB_CREEPER;
}

static void blok_look_dir(const oguz_blok_t *g, float *dx, float *dy, float *dz) {
    const float cp = cosf(g->pitch);
    *dx = sinf(g->yaw) * cp;
    *dy = sinf(g->pitch);
    *dz = cosf(g->yaw) * cp;
}

bool oguz_blok_raycast(const oguz_blok_t *g, float ox, float oy, float oz,
                       float dx, float dy, float dz, float max_dist,
                       int *bx, int *by, int *bz, int *nx, int *ny, int *nz, float *dist) {
    const float len = sqrtf(dx * dx + dy * dy + dz * dz);
    if (len < 1e-6f) return false;
    dx /= len; dy /= len; dz /= len;
    int x = (int)(ox < 0.0f ? ox - 1.0f : ox);
    int y = (int)(oy < 0.0f ? oy - 1.0f : oy);
    int z = (int)(oz < 0.0f ? oz - 1.0f : oz);
    const int sx = dx > 0.0f ? 1 : -1;
    const int sy = dy > 0.0f ? 1 : -1;
    const int sz = dz > 0.0f ? 1 : -1;
    const float tdx = dx != 0.0f ? fabsf_(1.0f / dx) : 1e30f;
    const float tdy = dy != 0.0f ? fabsf_(1.0f / dy) : 1e30f;
    const float tdz = dz != 0.0f ? fabsf_(1.0f / dz) : 1e30f;
    float tmx = dx != 0.0f ? (dx > 0.0f ? ((float)(x + 1) - ox) : (ox - (float)x)) * tdx : 1e30f;
    float tmy = dy != 0.0f ? (dy > 0.0f ? ((float)(y + 1) - oy) : (oy - (float)y)) * tdy : 1e30f;
    float tmz = dz != 0.0f ? (dz > 0.0f ? ((float)(z + 1) - oz) : (oz - (float)z)) * tdz : 1e30f;
    int fnx = 0, fny = 0, fnz = 0;
    float t = 0.0f;
    for (int iter = 0; iter < 96; ++iter) {
        if (tmx < tmy && tmx < tmz) {
            x += sx; t = tmx; tmx += tdx; fnx = -sx; fny = 0; fnz = 0;
        } else if (tmy < tmz) {
            y += sy; t = tmy; tmy += tdy; fnx = 0; fny = -sy; fnz = 0;
        } else {
            z += sz; t = tmz; tmz += tdz; fnx = 0; fny = 0; fnz = -sz;
        }
        if (t > max_dist) return false;
        if (oguz_blok_block_at(g, x, y, z) != OGUZ_BLOK_AIR) {
            if (bx) *bx = x;
            if (by) *by = y;
            if (bz) *bz = z;
            if (nx) *nx = fnx;
            if (ny) *ny = fny;
            if (nz) *nz = fnz;
            if (dist) *dist = t;
            return true;
        }
    }
    return false;
}

static float blok_eye_y(const oguz_blok_t *g) {
    return g->py + (g->sneak ? 1.25f : 1.62f);
}

static void blok_damage_player(oguz_blok_t *g, int dmg) {
    if (g->dead || dmg <= 0) return;
    const int hp = (int)g->hp - dmg;
    g->hp = (int8_t)(hp < 0 ? 0 : hp);
    g->sfx = OGUZ_SFX_HURT;
    if (g->hp <= 0) {
        g->dead = true;
        g->sfx = OGUZ_SFX_DEATH;
    }
}

uint8_t oguz_blok_dayness(const oguz_blok_t *g) {
    const uint16_t t = g->time;
    if (t < 400u) return 24;
    if (t < 700u) return (uint8_t)(24u + (t - 400u) * 231u / 300u); /* safak rampasi */
    if (t < 1700u) return 255;
    if (t < 2000u) return (uint8_t)(255u - (t - 1700u) * 231u / 300u); /* gun batimi rampasi */
    return 24;
}

bool oguz_blok_is_night(const oguz_blok_t *g) {
    return oguz_blok_dayness(g) < 90u;
}

static void blok_mob_respawn(oguz_blok_t *g, int i) {
    const float ang = (float)(lcg(&g->rng) % 628u) / 100.0f;
    const float rr = oguz_blok_is_night(g) ? 8.5f : 11.0f; /* rc79: gece daha yakin dogar */
    float x = g->px + sinf(ang) * rr;
    float z = g->pz + cosf(ang) * rr;
    if (x < 1.5f) x = 1.5f;
    if (x > (float)(OGUZ_BLOK_W - 2)) x = (float)(OGUZ_BLOK_W - 2);
    if (z < 1.5f) z = 1.5f;
    if (z > (float)(OGUZ_BLOK_D - 2)) z = (float)(OGUZ_BLOK_D - 2);
    blok_spawn_mob(g, i, x, z);
    g->mobs[i].type = (uint8_t)i;
}

static uint16_t blok_cd_decay(uint16_t cd, float dt) {
    const uint16_t dec = (uint16_t)(dt * 20.0f + 0.5f);
    return cd > dec ? (uint16_t)(cd - dec) : 0;
}

static void blok_step_mobs(oguz_blok_t *g, float dt) {
    const bool night = oguz_blok_is_night(g); /* rc79: akici gece tanimi */
    for (int i = 0; i < OGUZ_BLOK_MOBS; ++i) {
        oguz_blok_mob_state_t *m = &g->mobs[i];
        if (!m->alive) {
            m->hurt_cd = blok_cd_decay(m->hurt_cd, night ? dt * 2.0f : dt); /* rc79: gece daha sik dogar */
            if (m->hurt_cd == 0) blok_mob_respawn(g, i);
            continue;
        }
        const float dx = g->px - m->x;
        const float dz = g->pz - m->z;
        const float dist = sqrtf(dx * dx + dz * dz);
        m->hurt_cd = blok_cd_decay(m->hurt_cd, dt);
        float mx = 0.0f, mz = 0.0f;
        if (m->type == OGUZ_BLOK_MOB_ZOMBIE) {
            if (dist > 0.4f && dist < 22.0f) {
                const float sp = (night ? 2.1f : 1.7f) / (dist > 0.001f ? dist : 1.0f);
                mx = dx * sp * dt; mz = dz * sp * dt;
            }
            if (dist < 1.5f && m->hurt_cd == 0) {
                blok_damage_player(g, 2);
                m->hurt_cd = 20;
            }
        } else if (m->type == OGUZ_BLOK_MOB_SKELETON) {
            if (dist > 10.0f && dist < 24.0f) {
                const float sp = 2.2f / dist;
                mx = dx * sp * dt; mz = dz * sp * dt;
            } else if (dist < 6.0f && dist > 0.4f) {
                const float sp = 1.8f / dist;
                mx = -dx * sp * dt; mz = -dz * sp * dt;
            }
            m->shoot_cd = blok_cd_decay(m->shoot_cd, dt);
            if (m->shoot_cd == 0 && dist < 17.0f && dist > 2.0f && !g->dead) {
                int bx = 0, by = 0, bz = 0, nx = 0, ny = 0, nz = 0;
                float hd = 0.0f;
                const float ey = m->y + 1.5f;
                const float txp = g->px, typ = g->py + 1.0f, tzp = g->pz;
                const bool clear = !oguz_blok_raycast(g, m->x, ey, m->z,
                                                      txp - m->x, typ - ey, tzp - m->z, dist - 1.0f,
                                                      &bx, &by, &bz, &nx, &ny, &nz, &hd);
                if (clear) {
                    m->shoot_cd = 50;
                    g->sfx = OGUZ_SFX_SHOOT;
                    if ((lcg(&g->rng) & 3u) != 0u) blok_damage_player(g, 2);
                } else {
                    m->shoot_cd = 8;
                }
            }
        } else { /* creeper */
            if (dist > 1.6f && dist < 20.0f) {
                const float sp = 2.0f / dist;
                mx = dx * sp * dt; mz = dz * sp * dt;
            }
            if (dist < 2.6f) {
                m->fuse = (uint16_t)(m->fuse + (uint16_t)(dt * 20.0f + 0.5f));
            } else if (dist > 4.0f) {
                m->fuse = 0;
            }
            if (m->fuse >= 26u) {
                m->alive = false;
                m->hurt_cd = 400;
                m->fuse = 0;
                g->sfx = OGUZ_SFX_EXPLOSION;
                if (dist < 3.5f) blok_damage_player(g, 6);
                else if (dist < 5.5f) blok_damage_player(g, 3);
                const int cx = (int)m->x, cy = (int)(m->y + 0.5f), cz = (int)m->z;
                for (int yy = cy - 1; yy <= cy + 1; ++yy)
                    for (int zz = cz - 1; zz <= cz + 1; ++zz)
                        for (int xx = cx - 1; xx <= cx + 1; ++xx)
                            if (yy > 0 && blok_solid_at(g, xx, yy, zz))
                                blok_set(g, xx, yy, zz, OGUZ_BLOK_AIR);
                continue;
            }
        }
        if (mx != 0.0f || mz != 0.0f) {
            blok_move_entity(g, &m->x, &m->y, &m->z, mx, mz, 0.3f, 1.9f, true);
            const int gy = blok_ground_below(g, (int)m->x, (int)m->z);
            if (m->y > (float)(gy + 1) + 0.5f) m->y -= 8.0f * dt;
            if (m->y < (float)(gy + 1)) m->y = (float)(gy + 1);
        }
    }
}

void oguz_blok_step(oguz_blok_t *g, float dt, uint32_t input_mask) {
    if (g->mode != OGUZ_BLOK_MODE_PLAY || g->dead) return;
    if (dt <= 0.0f) dt = 0.033f;
    if (dt > 0.1f) dt = 0.1f;
    g->sneak = (input_mask & OGUZ_BLOK_IN_SNEAK) != 0u;
    if (input_mask & OGUZ_BLOK_IN_TURN_L) g->yaw += 2.4f * dt;
    if (input_mask & OGUZ_BLOK_IN_TURN_R) g->yaw -= 2.4f * dt;
    if (input_mask & OGUZ_BLOK_IN_LOOK_UP) g->pitch += 1.8f * dt;
    if (input_mask & OGUZ_BLOK_IN_LOOK_DN) g->pitch -= 1.8f * dt;
    if (g->pitch > 1.2f) g->pitch = 1.2f;
    if (g->pitch < -1.2f) g->pitch = -1.2f;
    const float fx = sinf(g->yaw), fz = cosf(g->yaw);
    const float rx = cosf(g->yaw), rz = -sinf(g->yaw);
    float wx = 0.0f, wz = 0.0f;
    if (input_mask & OGUZ_BLOK_IN_FWD) { wx += fx; wz += fz; }
    if (input_mask & OGUZ_BLOK_IN_BACK) { wx -= fx; wz -= fz; }
    if (input_mask & OGUZ_BLOK_IN_RIGHT) { wx += rx; wz += rz; }
    if (input_mask & OGUZ_BLOK_IN_LEFT) { wx -= rx; wz -= rz; }
    float sp = 4.3f;
    if (g->sneak) sp = 1.6f;
    else if (input_mask & OGUZ_BLOK_IN_RUN) sp = 6.4f;
    const float wl = sqrtf(wx * wx + wz * wz);
    if (wl > 0.001f) {
        wx = wx / wl * sp * dt;
        wz = wz / wl * sp * dt;
    } else {
        wx = 0.0f; wz = 0.0f;
    }
    g->vy -= 22.0f * dt;
    if (g->vy < -28.0f) g->vy = -28.0f;
    if ((input_mask & OGUZ_BLOK_IN_JUMP) && g->grounded) {
        g->vy = 8.2f;
        g->grounded = false;
    }
    blok_move_entity(g, &g->px, &g->py, &g->pz, wx, wz, 0.3f, 1.8f, g->grounded);
    const float ny = g->py + g->vy * dt;
    if (!blok_hits(g, g->px, ny, g->pz, 0.3f, 1.8f)) {
        g->py = ny;
        g->grounded = false;
    } else {
        if (g->vy <= 0.0f) g->grounded = true;
        g->vy = 0.0f;
    }
    if (g->grounded && g->vy <= 0.0f && !(input_mask & OGUZ_BLOK_IN_JUMP)) {
        float cand = g->py;
        while (cand > g->py - 0.6f && !blok_hits(g, g->px, cand - 0.05f, g->pz, 0.3f, 1.8f))
            cand -= 0.05f;
        if (blok_hits(g, g->px, cand - 0.05f, g->pz, 0.3f, 1.8f)) {
            g->py = cand;
            g->vy = 0.0f;
        } else {
            g->grounded = false;
        }
    }
    if (g->py > (float)(OGUZ_BLOK_H - 1)) g->py = (float)(OGUZ_BLOK_H - 1);
    g->time = (uint16_t)((g->time + (uint16_t)(dt * 6.0f + 0.5f)) % 2400u);
    blok_step_mobs(g, dt);
}

static void blok_craft(oguz_blok_t *g, uint8_t recipe) {
    switch (recipe) {
        case 0:
            if (g->inv[OGUZ_BLOK_WOOD] >= 1u) {
                g->inv[OGUZ_BLOK_WOOD]--;
                g->inv[OGUZ_BLOK_PLANKS] = (uint16_t)(g->inv[OGUZ_BLOK_PLANKS] + 4u);
                g->sfx = OGUZ_SFX_PICKUP;
            } else g->sfx = OGUZ_SFX_EMPTY;
            break;
        case 1:
            if (g->inv[OGUZ_BLOK_PLANKS] >= 4u) {
                g->inv[OGUZ_BLOK_PLANKS] = (uint16_t)(g->inv[OGUZ_BLOK_PLANKS] - 4u);
                g->inv[OGUZ_BLOK_TABLE]++;
                g->sfx = OGUZ_SFX_PICKUP;
            } else g->sfx = OGUZ_SFX_EMPTY;
            break;
        case 2:
            if (g->inv[OGUZ_BLOK_WOOD] >= 1u && g->inv[OGUZ_BLOK_STONE] >= 1u) {
                g->inv[OGUZ_BLOK_WOOD]--;
                g->inv[OGUZ_BLOK_STONE]--;
                g->inv[OGUZ_BLOK_TORCH] = (uint16_t)(g->inv[OGUZ_BLOK_TORCH] + 2u);
                g->sfx = OGUZ_SFX_PICKUP;
            } else g->sfx = OGUZ_SFX_EMPTY;
            break;
        default:
            if (!g->sword && g->inv[OGUZ_BLOK_WOOD] >= 2u && g->inv[OGUZ_BLOK_STONE] >= 1u) {
                g->inv[OGUZ_BLOK_WOOD] = (uint16_t)(g->inv[OGUZ_BLOK_WOOD] - 2u);
                g->inv[OGUZ_BLOK_STONE]--;
                g->sword = true;
                g->sfx = OGUZ_SFX_POWER;
            } else g->sfx = OGUZ_SFX_EMPTY;
            break;
    }
}

uint8_t oguz_blok_input(oguz_blok_t *g, oguz_shell_key_t key) {
    if (g->mode == OGUZ_BLOK_MODE_MENU) {
        if (key == OGUZ_SHELL_KEY_UP) {
            g->menu_sel = (uint8_t)(g->menu_sel == 0u ? 3u : g->menu_sel - 1u);
        } else if (key == OGUZ_SHELL_KEY_DOWN) {
            g->menu_sel = (uint8_t)((g->menu_sel + 1u) % 4u);
        } else if (key == OGUZ_SHELL_KEY_ENTER) {
            if (g->menu_sel == 3u) {
                g->want_exit = true;
                return 4;
            }
            return (uint8_t)(g->menu_sel + 1u); /* 1=devam 2=yeni 3=kaydet */
        }
        return 0;
    }
    if (g->mode == OGUZ_BLOK_MODE_INV) {
        if (key == OGUZ_SHELL_KEY_LEFT || key == OGUZ_SHELL_KEY_UP)
            g->inv_sel = (uint8_t)((g->inv_sel + 3u) % 4u);
        else if (key == OGUZ_SHELL_KEY_RIGHT || key == OGUZ_SHELL_KEY_DOWN)
            g->inv_sel = (uint8_t)((g->inv_sel + 1u) % 4u);
        else if (key == OGUZ_SHELL_KEY_ENTER)
            blok_craft(g, g->inv_sel);
        return 0;
    }
    if (key == OGUZ_SHELL_KEY_PAGE_DOWN) {
        g->sel = (uint8_t)((g->sel + 1u) % 9u);
    } else if (key == OGUZ_SHELL_KEY_PAGE_UP) {
        g->sel = (uint8_t)((g->sel + 8u) % 9u);
    }
    return 0;
}

static bool blok_mob_in_crosshair(const oguz_blok_t *g, int *mob_idx, float *dist) {
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
    blok_look_dir(g, &dx, &dy, &dz);
    const float ex = g->px, ey = blok_eye_y(g), ez = g->pz;
    int best = -1;
    float best_d = 4.2f;
    for (int i = 0; i < OGUZ_BLOK_MOBS; ++i) {
        const oguz_blok_mob_state_t *m = &g->mobs[i];
        if (!m->alive) continue;
        const float tx = m->x - ex, ty = (m->y + 0.9f) - ey, tz = m->z - ez;
        const float d = sqrtf(tx * tx + ty * ty + tz * tz);
        if (d > 4.2f || d < 0.001f) continue;
        const float dot = (tx * dx + ty * dy + tz * dz) / d;
        if (dot > 0.94f && d < best_d) { best = i; best_d = d; }
    }
    if (best < 0) return false;
    if (mob_idx) *mob_idx = best;
    if (dist) *dist = best_d;
    return true;
}

void oguz_blok_break_block(oguz_blok_t *g) {
    if (g->mode != OGUZ_BLOK_MODE_PLAY || g->dead) return;
    int mi = -1;
    float md = 0.0f;
    if (blok_mob_in_crosshair(g, &mi, &md)) {
        oguz_blok_mob_state_t *m = &g->mobs[mi];
        m->hp = (int8_t)(m->hp - (g->sword ? 8 : 4));
        m->fuse = 0;
        g->sfx = OGUZ_SFX_EVIL_HIT;
        if (m->hp <= 0) {
            m->alive = false;
            m->hurt_cd = 400;
            g->sfx = OGUZ_SFX_EVIL_DIE;
        }
        return;
    }
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
    blok_look_dir(g, &dx, &dy, &dz);
    int bx = 0, by = 0, bz = 0, nx = 0, ny = 0, nz = 0;
    float dist = 0.0f;
    if (!oguz_blok_raycast(g, g->px, blok_eye_y(g), g->pz, dx, dy, dz, 4.5f,
                           &bx, &by, &bz, &nx, &ny, &nz, &dist)) return;
    if (by <= 0) return; /* zemin katmani kirilmaz */
    const uint8_t block = oguz_blok_block_at(g, bx, by, bz);
    if (block == OGUZ_BLOK_AIR) return;
    blok_set(g, bx, by, bz, OGUZ_BLOK_AIR);
    ++g->blocks_broken;
    uint8_t drop = block;
    if (block == OGUZ_BLOK_GRASS) drop = OGUZ_BLOK_DIRT;
    else if (block == OGUZ_BLOK_GLASS) drop = OGUZ_BLOK_AIR;
    else if (block == OGUZ_BLOK_LEAVES) drop = ((lcg(&g->rng) & 3u) == 0u) ? OGUZ_BLOK_LEAVES : OGUZ_BLOK_AIR;
    if (drop != OGUZ_BLOK_AIR) g->inv[drop]++;
    g->sfx = OGUZ_SFX_CLICK;
}

void oguz_blok_place_block(oguz_blok_t *g) {
    if (g->mode != OGUZ_BLOK_MODE_PLAY || g->dead) return;
    const uint8_t block = g->hotbar[g->sel];
    if (block == OGUZ_BLOK_AIR || g->inv[block] == 0u) {
        g->sfx = OGUZ_SFX_EMPTY;
        return;
    }
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
    blok_look_dir(g, &dx, &dy, &dz);
    int bx = 0, by = 0, bz = 0, nx = 0, ny = 0, nz = 0;
    float dist = 0.0f;
    if (!oguz_blok_raycast(g, g->px, blok_eye_y(g), g->pz, dx, dy, dz, 4.5f,
                           &bx, &by, &bz, &nx, &ny, &nz, &dist)) return;
    const int tx = bx + nx, ty = by + ny, tz = bz + nz;
    if (tx < 0 || tx >= OGUZ_BLOK_W || tz < 0 || tz >= OGUZ_BLOK_D || ty < 0 || ty >= OGUZ_BLOK_H) return;
    /* oyuncu govdesiyle cakisan hucreye koyulmaz (mesale haric) */
    if (block != OGUZ_BLOK_TORCH) {
        const float x0 = g->px - 0.3f, x1 = g->px + 0.3f;
        const float z0 = g->pz - 0.3f, z1 = g->pz + 0.3f;
        if ((float)tx + 1.0f > x0 && (float)tx < x1 && (float)tz + 1.0f > z0 && (float)tz < z1 &&
            (float)ty + 1.0f > g->py && (float)ty < g->py + 1.8f) return;
    }
    blok_set(g, tx, ty, tz, block);
    g->inv[block]--;
    g->sfx = OGUZ_SFX_CLICK;
}

void oguz_blok_respawn(oguz_blok_t *g) {
    g->px = g->sx; g->py = g->sy; g->pz = g->sz;
    g->vy = 0.0f;
    g->hp = 20;
    g->dead = false;
    g->yaw = 0.0f;
    g->pitch = 0.0f;
}

/* ---------- kayit gorseli: OGZW baslik + CRC32 + blok dizisi ---------- */
static uint32_t blok_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k)
            crc = (crc & 1u) ? (0xEDB88320u ^ (crc >> 1)) : (crc >> 1);
    }
    return crc ^ 0xFFFFFFFFu;
}

static void put_u16le(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put_u32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint16_t get_u16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t get_u32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

#define BLOK_PAYLOAD_LEN ((size_t)(OGUZ_BLOK_WORLD_BYTES + 69u))

size_t oguz_blok_save_image(const oguz_blok_t *g, uint8_t *out, size_t cap) {
    const size_t total = 16u + BLOK_PAYLOAD_LEN;
    if (!out || cap < total) return 0;
    uint8_t *pl = out + 16;
    memcpy(pl, g->world, OGUZ_BLOK_WORLD_BYTES);
    size_t off = (size_t)OGUZ_BLOK_WORLD_BYTES;
    const float floats[8] = {g->px, g->py, g->pz, g->yaw, g->pitch, g->sx, g->sy, g->sz};
    for (int i = 0; i < 8; ++i) {
        memcpy(pl + off, &floats[i], 4);
        off += 4;
    }
    pl[off++] = (uint8_t)g->hp;
    pl[off++] = (uint8_t)(g->sword ? 1u : 0u);
    pl[off++] = g->sel;
    pl[off++] = g->inv_sel;
    put_u16le(pl + off, g->time); off += 2;
    for (int i = 0; i < OGUZ_BLOK_COUNT; ++i) {
        put_u16le(pl + off, g->inv[i]);
        off += 2;
    }
    memcpy(pl + off, g->hotbar, 9);
    off += 9;
    put_u16le(pl + off, g->blocks_broken);
    out[0] = 'O'; out[1] = 'G'; out[2] = 'Z'; out[3] = 'W';
    out[4] = 1; out[5] = 0; out[6] = 0; out[7] = 0;
    put_u32le(out + 8, blok_crc32(pl, BLOK_PAYLOAD_LEN));
    put_u32le(out + 12, (uint32_t)BLOK_PAYLOAD_LEN);
    return total;
}

bool oguz_blok_load_image(oguz_blok_t *g, const uint8_t *buf, size_t len) {
    const size_t total = 16u + BLOK_PAYLOAD_LEN;
    if (!buf || len < total) return false;
    if (buf[0] != 'O' || buf[1] != 'G' || buf[2] != 'Z' || buf[3] != 'W' || buf[4] != 1u) return false;
    if (get_u32le(buf + 12) != (uint32_t)BLOK_PAYLOAD_LEN) return false;
    const uint8_t *pl = buf + 16;
    if (get_u32le(buf + 8) != blok_crc32(pl, BLOK_PAYLOAD_LEN)) return false;
    memcpy(g->world, pl, OGUZ_BLOK_WORLD_BYTES);
    size_t off = (size_t)OGUZ_BLOK_WORLD_BYTES;
    float floats[8];
    for (int i = 0; i < 8; ++i) {
        memcpy(&floats[i], pl + off, 4);
        off += 4;
    }
    g->px = floats[0]; g->py = floats[1]; g->pz = floats[2];
    g->yaw = floats[3]; g->pitch = floats[4];
    g->sx = floats[5]; g->sy = floats[6]; g->sz = floats[7];
    g->hp = (int8_t)pl[off++];
    g->sword = pl[off++] != 0u;
    g->sel = pl[off++];
    if (g->sel > 8u) g->sel = 0;
    g->inv_sel = pl[off++];
    if (g->inv_sel > 3u) g->inv_sel = 0;
    g->time = get_u16le(pl + off); off += 2;
    if (g->time >= 2400u) g->time = 600;
    for (int i = 0; i < OGUZ_BLOK_COUNT; ++i) {
        g->inv[i] = get_u16le(pl + off);
        off += 2;
    }
    memcpy(g->hotbar, pl + off, 9);
    off += 9;
    g->blocks_broken = get_u16le(pl + off);
    g->vy = 0.0f;
    g->grounded = false;
    g->sneak = false;
    g->want_exit = false;
    if (g->hp <= 0 || g->hp > 20) g->hp = 20;
    g->dead = false;
    g->mode = OGUZ_BLOK_MODE_PLAY;
    blok_spawn_mob(g, 0, 5.5f, 19.5f);
    blok_spawn_mob(g, 1, 20.5f, 6.5f);
    blok_spawn_mob(g, 2, 19.5f, 19.5f);
    g->mobs[0].type = OGUZ_BLOK_MOB_ZOMBIE;
    g->mobs[1].type = OGUZ_BLOK_MOB_SKELETON;
    g->mobs[2].type = OGUZ_BLOK_MOB_CREEPER;
    return true;
}

/* =========================== rc84: YERLI ARCADE =========================== */
/* AD-Arcade oyunlarinin mantigi okunarak sifir-heap yerli yeniden yazim.
 * Adim birimi saniyedir (dt); hizlar AD-Arcade 50 Hz sabitlerinin px/sn
 * karsiliklaridir (dino 6px/adim ~ 300px/sn baslangic hizi vb.). */

static uint32_t arc_lcg(uint32_t *s) { return lcg(s); }
static float arc_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* ---------------- Chrome Dino ---------------- */
void oguz_dino_init(oguz_dino_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed | 1u;
    g->speed = 175.0f;
    g->spawn_in = 210.0f;
}
static void dino_jump(oguz_dino_t *g) {
    if (g->over || g->paused) return;
    if (!g->started) { g->started = true; return; }
    if (!g->jumping) {
        g->jumping = true;
        g->vy = 565.0f + g->speed * 0.35f;
        g->sfx = OGUZ_SFX_LAUNCH;
    }
}
void oguz_dino_input(oguz_dino_t *g, oguz_shell_key_t key) {
    if (key == OGUZ_SHELL_KEY_ENTER || key == OGUZ_SHELL_KEY_UP) dino_jump(g);
    if (g->over && key == OGUZ_SHELL_KEY_ENTER) oguz_dino_init(g, g->rng ^ 0x9E3779B9u);
}
static bool dino_hit_box(float ax, float ay, float aw, float ah,
                         float bx, float by, float bw, float bh) {
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}
void oguz_dino_step(oguz_dino_t *g, float dt, uint8_t held) {
    if (g->paused || g->over || dt <= 0.0f) return;
    g->ducking = (held & OGUZ_ARC_IN_DOWN) != 0u && !g->jumping;
    if (!g->started) return;
    if (g->speed < 400.0f) g->speed += 2.1f * dt;
    const float dx = g->speed * dt;
    g->dist += dx;
    g->score = (uint32_t)(g->dist / 18.0f);
    if (g->score >= (uint32_t)g->last_mile + 500u) {
        g->last_mile = (uint16_t)(g->last_mile + 500u);
        g->sfx = OGUZ_SFX_PICKUP;
    }
    if (g->jumping) {
        g->vy -= 1680.0f * dt;
        if (held & OGUZ_ARC_IN_DOWN) g->vy -= 1900.0f * dt; /* hizli dus */
        g->y += g->vy * dt;
        if (g->y <= 0.0f) { g->y = 0.0f; g->vy = 0.0f; g->jumping = false; }
    } else if ((held & OGUZ_ARC_IN_UP) || (held & OGUZ_ARC_IN_ACT)) {
        /* basili tutma ile zemin temasinda yeniden ziplama oyuncuda akici his verir;
         * tek ziplama input() olayiyla da tetiklenir */
        dino_jump(g);
    }
    if (!g->jumping) g->anim = (uint8_t)(g->anim + dt * 14.0f);
    /* engeller kayar */
    for (uint8_t i = 0; i < g->nobs; ++i) g->obs_x[i] -= dx;
    while (g->nobs > 0u && g->obs_x[0] < -24.0f) {
        for (uint8_t i = 1u; i < g->nobs; ++i) { g->obs_x[i - 1u] = g->obs_x[i]; g->obs_kind[i - 1u] = g->obs_kind[i]; }
        --g->nobs;
    }
    g->spawn_in -= dx;
    if (g->spawn_in <= 0.0f && g->nobs < OGUZ_DINO_MAX_OBS) {
        const uint32_t r = arc_lcg(&g->rng);
        g->obs_kind[g->nobs] = (uint8_t)(r % 5u < 2u ? 2u : (r % 5u < 3u ? 1u : 0u));
        g->obs_x[g->nobs] = 252.0f;
        ++g->nobs;
        g->spawn_in = 215.0f + (float)(r % 190u) + g->speed * 0.55f;
    }
    /* carpisma: dino kutusu (x=26 sabit) */
    const float dw = g->ducking ? 19.0f : 13.0f;
    const float dh = g->ducking ? 10.0f : 18.0f;
    for (uint8_t i = 0; i < g->nobs; ++i) {
        float ow, oh, oy;
        if (g->obs_kind[i] == 0u) { ow = 10.0f; oh = 15.0f; oy = 0.0f; }
        else if (g->obs_kind[i] == 1u) { ow = 14.0f; oh = 22.0f; oy = 0.0f; }
        else { ow = 17.0f; oh = 9.0f; oy = 12.0f; }
        if (dino_hit_box(27.0f, g->y + 1.0f, dw - 2.0f, dh - 1.0f,
                         g->obs_x[i] + 1.0f, oy, ow - 2.0f, oh)) {
            g->over = true;
            g->sfx = OGUZ_SFX_DEATH;
            return;
        }
    }
}

/* ---------------- Flap Bird ---------------- */
void oguz_flap_init(oguz_flap_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed | 1u;
    g->by = 46.0f;
    for (int i = 0; i < 3; ++i) {
        g->pipe_x[i] = 185.0f + (float)i * 95.0f;
        g->pipe_gap[i] = (int16_t)(28 + (int)(arc_lcg(&g->rng) % 40u));
    }
}
static void flap_do(oguz_flap_t *g) {
    if (g->over || g->paused) return;
    if (!g->started) { g->started = true; g->vy = -175.0f; return; }
    g->vy = -175.0f;
    g->sfx = OGUZ_SFX_LAUNCH;
}
void oguz_flap_input(oguz_flap_t *g, oguz_shell_key_t key) {
    if (key == OGUZ_SHELL_KEY_ENTER || key == OGUZ_SHELL_KEY_UP) {
        if (g->over) { oguz_flap_init(g, g->rng ^ 0x51ED270Bu); return; }
        flap_do(g);
    }
}
void oguz_flap_step(oguz_flap_t *g, float dt, uint8_t held) {
    (void)held;
    if (g->paused || g->over || dt <= 0.0f) return;
    if (!g->started) { g->ang += dt * 3.0f; g->by = 46.0f + (float)((int)(g->ang * 2.0f) & 1) * 2.0f - 1.0f; return; }
    g->vy += 520.0f * dt;
    if (g->vy > 235.0f) g->vy = 235.0f;
    g->by += g->vy * dt;
    g->ang = arc_clampf(g->vy * 0.004f, -0.45f, 1.25f);
    const float spd = 108.0f * dt;
    for (int i = 0; i < 3; ++i) {
        g->pipe_x[i] -= spd;
        if (g->pipe_x[i] < -30.0f) {
            g->pipe_x[i] += 285.0f;
            g->pipe_gap[i] = (int16_t)(28 + (int)(arc_lcg(&g->rng) % 40u));
            g->pipe_scored[i] = 0;
        }
        if (!g->pipe_scored[i] && g->pipe_x[i] + 26.0f < 52.0f) {
            g->pipe_scored[i] = 1;
            ++g->score;
            g->sfx = OGUZ_SFX_PICKUP;
        }
    }
    if (g->by < 7.0f) { g->by = 7.0f; g->vy = 0.0f; }
    if (g->by > 85.0f) { g->by = 85.0f; g->over = true; g->sfx = OGUZ_SFX_DEATH; return; }
    for (int i = 0; i < 3; ++i) {
        const float px = g->pipe_x[i];
        if (52.0f + 6.0f < px || 52.0f - 6.0f > px + 26.0f) continue;
        const float gt = (float)g->pipe_gap[i] - 19.0f, gb = (float)g->pipe_gap[i] + 19.0f;
        if (g->by - 6.0f < gt || g->by + 6.0f > gb) {
            g->over = true;
            g->sfx = OGUZ_SFX_DEATH;
            return;
        }
    }
}

/* ---------------- Breakout ---------------- */
static void brk_build(oguz_breakout_t *g) {
    for (int r = 0; r < OGUZ_BRK_ROWS; ++r)
        for (int c = 0; c < OGUZ_BRK_COLS; ++c) g->bricks[r][c] = 1u;
    g->bricks_left = (uint8_t)(OGUZ_BRK_ROWS * OGUZ_BRK_COLS);
    g->stuck = true;
    g->px = 97.0f; g->pv = 0.0f;
    g->bx = 120.0f; g->by = 80.0f;
    const float sp = 175.0f + (float)g->level * 13.0f;
    const float a = 0.6f + (float)(arc_lcg(&g->rng) % 40u) * 0.01f;
    g->vx = sp * (arc_lcg(&g->rng) & 1u ? sinf(a) : -sinf(a));
    g->vy = -sp * cosf(a);
}
void oguz_breakout_init(oguz_breakout_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed | 1u;
    g->lives = 3;
    brk_build(g);
}
static void brk_launch(oguz_breakout_t *g) {
    if (!g->started) { g->started = true; return; }
    if (g->stuck && !g->over && !g->paused) {
        g->stuck = false;
        g->sfx = OGUZ_SFX_LAUNCH;
    }
}
void oguz_breakout_input(oguz_breakout_t *g, oguz_shell_key_t key) {
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (g->over) { oguz_breakout_init(g, g->rng ^ 0xB5297A4Du); return; }
        brk_launch(g);
    }
}
void oguz_breakout_step(oguz_breakout_t *g, float dt, uint8_t held) {
    if (g->paused || g->over || dt <= 0.0f) return;
    float tgt = 0.0f;
    if (held & OGUZ_ARC_IN_LEFT) tgt -= 270.0f;
    if (held & OGUZ_ARC_IN_RIGHT) tgt += 270.0f;
    g->pv += (tgt - g->pv) * (dt * 14.0f > 1.0f ? 1.0f : dt * 14.0f);
    if (dt * 14.0f >= 1.0f) g->pv = tgt;
    g->px += g->pv * dt;
    if (g->px < 4.0f) g->px = 4.0f;
    if (g->px > 190.0f) g->px = 190.0f;
    if (!g->started) return;
    if (g->stuck) {
        g->bx = g->px + 23.0f;
        g->by = 80.0f;
        if (held & OGUZ_ARC_IN_ACT) brk_launch(g);
        return;
    }
    g->bx += g->vx * dt;
    g->by += g->vy * dt;
    if (g->bx < 5.0f) { g->bx = 5.0f; g->vx = -g->vx; }
    if (g->bx > 235.0f) { g->bx = 235.0f; g->vx = -g->vx; }
    if (g->by < 4.0f) { g->by = 4.0f; g->vy = -g->vy; }
    /* sopa */
    if (g->vy > 0.0f && g->by + 3.0f >= 84.0f && g->by < 92.0f
        && g->bx >= g->px - 3.0f && g->bx <= g->px + 49.0f) {
        const float rel = arc_clampf(((g->bx) - (g->px + 23.0f)) / 23.0f, -1.0f, 1.0f);
        const float sp = sqrtf(g->vx * g->vx + g->vy * g->vy);
        const float ang = rel * 1.05f;
        g->vx = sp * sinf(ang);
        g->vy = -sp * cosf(ang);
        if (g->vy > -60.0f) g->vy = -60.0f;
        g->by = 81.0f;
        g->sfx = OGUZ_SFX_FLIP;
    }
    /* tuglalar */
    const int bc = (int)((g->bx - 8.0f) / 22.4f);
    const int br = (int)((g->by - 12.0f) / 8.0f);
    if (bc >= 0 && bc < OGUZ_BRK_COLS && br >= 0 && br < OGUZ_BRK_ROWS && g->bricks[br][bc]) {
        const float bx0 = 8.0f + (float)bc * 22.4f, by0 = 12.0f + (float)br * 8.0f;
        const float ox = (g->bx + 3.0f > bx0 && g->bx - 3.0f < bx0 + 21.4f) ? 1.0f : 0.0f;
        const float oy = (g->by + 3.0f > by0 && g->by - 3.0f < by0 + 7.0f) ? 1.0f : 0.0f;
        if (ox && oy) {
            g->bricks[br][bc] = 0u;
            --g->bricks_left;
            g->score = (uint16_t)(g->score + 10u);
            g->sfx = OGUZ_SFX_BUMP; g->sfx_aux = (uint8_t)br;
            const float pen_x = (g->bx < bx0 + 10.7f) ? (bx0 + 10.7f - g->bx) : (g->bx - (bx0 + 10.7f));
            const float pen_y = (g->by < by0 + 4.0f) ? (by0 + 4.0f - g->by) : (g->by - (by0 + 4.0f));
            if (pen_x < pen_y) g->vx = -g->vx; else g->vy = -g->vy;
            if (!g->bricks_left) {
                ++g->level;
                g->flash_t = 1u; g->level_flash = true;
                g->sfx = OGUZ_SFX_WIN;
                brk_build(g);
                return;
            }
        }
    }
    if (g->by > 98.0f) {
        if (--g->lives == 0u) { g->over = true; g->sfx = OGUZ_SFX_DEATH; }
        else { g->stuck = true; g->sfx = OGUZ_SFX_HURT; g->pv = 0.0f; }
    }
}

/* ---------------- Labirent ---------------- */
static void maze_gen(oguz_maze_t *g) {
    for (int y = 0; y < OGUZ_MAZE_H; ++y)
        for (int x = 0; x < OGUZ_MAZE_W; ++x) { g->wall[y][x] = 1u; g->item[y][x] = 0u; }
    /* hucreler tek koordinatlarda: 10 x 4 — DFS + acik yigin ile tam labirent */
    static uint8_t seen[4][10];
    static const int8_t dx[4] = {1, -1, 0, 0};
    static const int8_t dy[4] = {0, 0, 1, -1};
    memset(seen, 0, sizeof(seen));
    uint8_t stack[40];
    int sp = 0;
    int cx = 0, cy = 0;
    seen[0][0] = 1u;
    stack[sp++] = 0u;
    g->wall[1][1] = 0u;
    while (sp > 0) {
        int opts[4], no = 0;
        for (int d = 0; d < 4; ++d) {
            const int nx = cx + dx[d], ny = cy + dy[d];
            if (nx >= 0 && nx < 10 && ny >= 0 && ny < 4 && !seen[ny][nx]) opts[no++] = d;
        }
        if (!no) { --sp; if (sp <= 0) break; const uint8_t cur = stack[sp - 1]; cx = cur % 10; cy = cur / 10; continue; }
        const int d = opts[arc_lcg(&g->rng) % (uint32_t)no];
        g->wall[cy * 2 + 1 + dy[d]][cx * 2 + 1 + dx[d]] = 0u; /* aradaki duvar */
        cx += dx[d]; cy += dy[d];
        g->wall[cy * 2 + 1][cx * 2 + 1] = 0u;
        seen[cy][cx] = 1u;
        stack[sp++] = (uint8_t)(cy * 10 + cx);
    }
    /* portal: sag-alt hucre bolgesine zorla ac (hucre (17,5) yukaridan bagli) */
    g->wall[7][19] = 0u; g->wall[7][17] = 0u; g->wall[6][19] = 0u; g->wall[6][17] = 0u;
    g->item[6][17] = 2u; /* portal */
    /* paralar: rastgele acik hucrelere */
    int placed = 0;
    for (int t = 0; t < 80 && placed < 7; ++t) {
        const int x = (int)(arc_lcg(&g->rng) % (uint32_t)OGUZ_MAZE_W);
        const int y = (int)(arc_lcg(&g->rng) % (uint32_t)OGUZ_MAZE_H);
        if (!g->wall[y][x] && !g->item[y][x] && !(x == 1 && y == 1)) { g->item[y][x] = 1u; ++placed; }
    }
}
void oguz_maze_init(oguz_maze_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed | 1u;
    g->level = 1;
    maze_gen(g);
    g->px = 18.0f; g->py = 18.0f;
    g->started = true;
}
void oguz_maze_input(oguz_maze_t *g, oguz_shell_key_t key) { (void)g; (void)key; }
static bool maze_solid(const oguz_maze_t *g, float x, float y, float r) {
    const int x0 = (int)((x - r) / 12.0f), x1 = (int)((x + r) / 12.0f);
    const int y0 = (int)((y - r) / 12.0f), y1 = (int)((y + r) / 12.0f);
    for (int ty = y0; ty <= y1; ++ty)
        for (int tx = x0; tx <= x1; ++tx) {
            if (tx < 0 || ty < 0 || tx >= OGUZ_MAZE_W || ty >= OGUZ_MAZE_H) return true;
            if (!g->wall[ty][tx]) continue;
            const float cx = (float)tx * 12.0f + 6.0f, cy = (float)ty * 12.0f + 6.0f;
            if (x > cx - 6.0f - r && x < cx + 6.0f + r && y > cy - 6.0f - r && y < cy + 6.0f + r) return true;
        }
    return false;
}
void oguz_maze_step(oguz_maze_t *g, float dt, uint8_t held) {
    if (g->paused || dt <= 0.0f) return;
    if (g->level_flash && --g->flash_t == 0u) g->level_flash = false;
    float ax = 0.0f, ay = 0.0f;
    if (held & OGUZ_ARC_IN_LEFT) ax -= 1.0f;
    if (held & OGUZ_ARC_IN_RIGHT) ax += 1.0f;
    if (held & OGUZ_ARC_IN_UP) ay -= 1.0f;
    if (held & OGUZ_ARC_IN_DOWN) ay += 1.0f;
    g->vx += ax * 980.0f * dt;
    g->vy += ay * 980.0f * dt;
    const float fr = 1.0f / (1.0f + 9.0f * dt);
    g->vx *= fr; g->vy *= fr;
    const float sp2 = g->vx * g->vx + g->vy * g->vy;
    if (sp2 > 112.0f * 112.0f) {
        const float k = 112.0f / sqrtf(sp2);
        g->vx *= k; g->vy *= k;
    }
    const float nx = g->px + g->vx * dt;
    if (!maze_solid(g, nx, g->py, 4.0f)) g->px = nx; else g->vx = 0.0f;
    const float ny = g->py + g->vy * dt;
    if (!maze_solid(g, g->px, ny, 4.0f)) g->py = ny; else g->vy = 0.0f;
    const int tx = (int)(g->px / 12.0f), ty = (int)(g->py / 12.0f);
    if (tx >= 0 && tx < OGUZ_MAZE_W && ty >= 0 && ty < OGUZ_MAZE_H) {
        if (g->item[ty][tx] == 1u) {
            g->item[ty][tx] = 0u;
            g->score = (uint16_t)(g->score + 10u);
            g->sfx = OGUZ_SFX_PICKUP;
        } else if (g->item[ty][tx] == 2u) {
            g->score = (uint16_t)(g->score + 50u + (uint16_t)g->level * 25u);
            ++g->level;
            g->sfx = OGUZ_SFX_WIN;
            maze_gen(g);
            g->px = 18.0f; g->py = 18.0f; g->vx = 0.0f; g->vy = 0.0f;
            g->flash_t = 24u; g->level_flash = true;
        }
    }
}

/* ---------------- Stack ---------------- */
void oguz_stack_init(oguz_stack_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed | 1u;
    g->lx[0] = 88.0f; g->lw[0] = 64.0f;
    g->n = 1;
    g->cur_x = 8.0f; g->cur_v = 62.0f;
}
static void stack_drop(oguz_stack_t *g) {
    if (g->over || g->paused || g->n >= OGUZ_STACK_MAX) return;
    if (!g->started) { g->started = true; return; }
    const float pl = g->lx[g->n - 1u], pw = g->lw[g->n - 1u];
    const float nl = g->cur_x < pl ? pl : g->cur_x;
    const float nr = g->cur_x + pw < pl + pw ? g->cur_x + pw : pl + pw;
    const float nw = nr - nl;
    if (nw < 3.0f) {
        g->over = true;
        g->sfx = OGUZ_SFX_DEATH;
        return;
    }
    const bool perfect = fabsf_(g->cur_x - pl) <= 2.0f;
    g->lx[g->n] = perfect ? pl : nl;
    g->lw[g->n] = perfect ? pw : nw;
    ++g->n;
    g->score = (uint16_t)(g->score + (perfect ? 2u : 1u));
    g->sfx = perfect ? OGUZ_SFX_PICKUP : OGUZ_SFX_CLICK;
    g->perfect_flash = perfect;
    g->cur_x = 8.0f;
    g->cur_v = 62.0f + (float)g->n * 3.6f;
    if (g->cur_v > 235.0f) g->cur_v = 235.0f;
}
void oguz_stack_input(oguz_stack_t *g, oguz_shell_key_t key) {
    if (key == OGUZ_SHELL_KEY_ENTER) {
        if (g->over) { oguz_stack_init(g, g->rng ^ 0x27D4EB2Fu); return; }
        stack_drop(g);
    }
}
void oguz_stack_step(oguz_stack_t *g, float dt, uint8_t held) {
    (void)held;
    if (g->paused || g->over || dt <= 0.0f) return;
    g->perfect_flash = false;
    if (!g->started) return;
    const float pw = g->lw[g->n - 1u];
    g->cur_x += g->cur_v * dt;
    if (g->cur_x < 2.0f) { g->cur_x = 2.0f; g->cur_v = -g->cur_v; }
    if (g->cur_x > 238.0f - pw) { g->cur_x = 238.0f - pw; g->cur_v = -g->cur_v; }
}

/* ---------------- Snake ---------------- */
void oguz_snake_init(oguz_snake_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed | 1u;
    g->len = 4;
    for (int i = 0; i < 4; ++i) {
        g->sx[i] = (uint8_t)(6 - i); g->sy[i] = 6;
        g->px_[i] = g->sx[i]; g->py_[i] = g->sy[i];
    }
    g->dx = 1; g->ndx = 1;
    g->step_time = 0.160f;
    g->food_x = 18; g->food_y = 6;
}
static void snake_food(oguz_snake_t *g) {
    for (int t = 0; t < 200; ++t) {
        const uint8_t fx = (uint8_t)(arc_lcg(&g->rng) % (uint32_t)OGUZ_SNAKE_W);
        const uint8_t fy = (uint8_t)(arc_lcg(&g->rng) % (uint32_t)OGUZ_SNAKE_H);
        bool bad = false;
        for (uint16_t i = 0; i < g->len; ++i)
            if (g->sx[i] == fx && g->sy[i] == fy) { bad = true; break; }
        if (!bad) { g->food_x = fx; g->food_y = fy; return; }
    }
}
void oguz_snake_input(oguz_snake_t *g, oguz_shell_key_t key) {
    int8_t nx = g->ndx, ny = g->ndy;
    if (key == OGUZ_SHELL_KEY_LEFT) { nx = -1; ny = 0; }
    else if (key == OGUZ_SHELL_KEY_RIGHT) { nx = 1; ny = 0; }
    else if (key == OGUZ_SHELL_KEY_UP) { nx = 0; ny = -1; }
    else if (key == OGUZ_SHELL_KEY_DOWN) { nx = 0; ny = 1; }
    else if (key == OGUZ_SHELL_KEY_ENTER) {
        if (g->over) { oguz_snake_init(g, g->rng ^ 0x165667B1u); return; }
        if (!g->started) g->started = true;
        return;
    } else return;
    if (nx == -g->dx && ny == -g->dy && g->len > 1u) return; /* geri donus yok */
    if (nx == -g->ndx && ny == -g->ndy && g->len > 1u && (g->ndx || g->ndy)) return;
    g->ndx = nx; g->ndy = ny;
    g->started = true;
}
void oguz_snake_step(oguz_snake_t *g, float dt, uint8_t held) {
    (void)held;
    if (g->paused || g->over || dt <= 0.0f || !g->started) return;
    g->step_acc += dt;
    while (g->step_acc >= g->step_time && !g->over) {
        g->step_acc -= g->step_time;
        g->dx = g->ndx; g->dy = g->ndy;
        for (uint16_t i = 0; i < g->len; ++i) { g->px_[i] = g->sx[i]; g->py_[i] = g->sy[i]; }
        const int hx = (int)g->sx[0] + g->dx;
        const int hy = (int)g->sy[0] + g->dy;
        const bool eats = hx == g->food_x && hy == g->food_y;
        if (hx < 0 || hy < 0 || hx >= OGUZ_SNAKE_W || hy >= OGUZ_SNAKE_H) {
            g->over = true; g->sfx = OGUZ_SFX_DEATH; break;
        }
        bool self = false;
        const uint16_t lim = eats ? g->len : (uint16_t)(g->len - 1u);
        for (uint16_t i = 0; i < lim; ++i)
            if (g->sx[i] == (uint8_t)hx && g->sy[i] == (uint8_t)hy) { self = true; break; }
        if (self) { g->over = true; g->sfx = OGUZ_SFX_DEATH; break; }
        if (eats && g->len < OGUZ_SNAKE_MAX) {
            for (uint16_t i = g->len; i > 0; --i) { g->sx[i] = g->sx[i - 1u]; g->sy[i] = g->sy[i - 1u]; g->px_[i] = g->sx[i]; g->py_[i] = g->sy[i]; }
            ++g->len;
            g->score = (uint16_t)(g->score + 10u);
            g->sfx = OGUZ_SFX_PICKUP;
            g->step_time *= 0.985f;
            if (g->step_time < 0.070f) g->step_time = 0.070f;
            snake_food(g);
        } else {
            for (int i = (int)g->len - 1; i > 0; --i) { g->sx[i] = g->sx[i - 1]; g->sy[i] = g->sy[i - 1]; }
        }
        g->sx[0] = (uint8_t)hx; g->sy[0] = (uint8_t)hy;
    }
}
