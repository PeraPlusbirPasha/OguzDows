#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "oguz_shell.h"

/* OğuzDows 3.0 "Devrim" · Genişletilmiş Pixel-Art Oyun Kütüphanesi
 * Sıfır heap, sabit bellek, ESP32-S3FN8 (240x135) için optimize edilmiş 8 oyun.
 * rc52: oyunlar ciddi derinleştirildi — Doom'da canavarlar/silahlar, Angry'de
 * domuzlar/kuş yetenekleri/10 bölüm, yeni pseudo-3D yarış; tüm oyunlarda
 * olay-tabanlı ses ipuçları (logik sfx kodu yazar, LVGL katmanı çalar). */

typedef enum {
    OGUZ_V3_GAME_PACMAN = 0,
    OGUZ_V3_GAME_DOOM,
    OGUZ_V3_GAME_SOLITAIRE,
    OGUZ_V3_GAME_OKEY,
    OGUZ_V3_GAME_MINESWEEPER,
    OGUZ_V3_GAME_PINBALL,
    OGUZ_V3_GAME_ANGRY_BIRDS,
    OGUZ_V3_GAME_RACE,
    OGUZ_V3_GAME_COUNT
} oguz_v3_game_id_t;

/* rc52: paylaşılan ses-olay kodları. Mantık katmanı bunları sfx
 * alanına yazar; oguz_lvgl.c tüketip oguz_audio_beep ile çalar. */
typedef enum {
    OGUZ_SFX_NONE = 0,
    OGUZ_SFX_SHOOT,       /* tabanca */
    OGUZ_SFX_MG,          /* taramalı */
    OGUZ_SFX_FLAME,       /* alev silahı */
    OGUZ_SFX_MISSILE,     /* füze */
    OGUZ_SFX_EMPTY,       /* şarjör boş */
    OGUZ_SFX_EVIL_HIT,    /* düşman vuruldu */
    OGUZ_SFX_EVIL_DIE,    /* düşman öldü */
    OGUZ_SFX_HURT,        /* oyuncu yaralandı */
    OGUZ_SFX_PICKUP,      /* cephane/can toplandı */
    OGUZ_SFX_EXPLOSION,   /* mayın/füze/bomba patlaması */
    OGUZ_SFX_WAKA,        /* pac yem */
    OGUZ_SFX_POWER,       /* pac güç yemi */
    OGUZ_SFX_GHOST_EAT,   /* hayalet yenildi */
    OGUZ_SFX_DEATH,       /* ölüm / top kaybı */
    OGUZ_SFX_WIN,         /* oyun/bölüm kazanıldı */
    OGUZ_SFX_CLICK,       /* kart/taş/tuş tıkı */
    OGUZ_SFX_LAUNCH,      /* sapan fırlatma */
    OGUZ_SFX_DASH,        /* sarı kuş hücum */
    OGUZ_SFX_SPLIT,       /* mavi kuş bölünme */
    OGUZ_SFX_BUMP,        /* pinball tampon (sfx_aux=combo) */
    OGUZ_SFX_FLIP,        /* pinball palet */
    OGUZ_SFX_CRASH,       /* yarışta çarpma */
    OGUZ_SFX_OVERTAKE,    /* yarışta geçme */
    OGUZ_SFX_ENGINE,      /* yarış motor sesi (aux=hiz*100) */
} oguz_sfx_t;

typedef struct {
    const char *title;
    const char *subtitle;
    const char *controls;
    uint16_t accent_rgb565;
    uint16_t bg_rgb565;
    uint8_t icon_8x8[8]; /* 1-bit pixel-art menü ikonu */
} oguz_v3_game_meta_t;

/* Pac-Man (19x11 mini labirent) */
#define OGUZ_PAC_W 19
#define OGUZ_PAC_H 11
typedef struct {
    uint8_t map[OGUZ_PAC_H][OGUZ_PAC_W]; /* 1=duvar, 2=yem, 3=güç, 0=boş */
    int px, py, pdx, pdy;
    int gx[2], gy[2];
    uint16_t pellets_left;
    uint16_t pellets_total;   /* rc52: meyve eşikleri için */
    uint16_t score;
    uint8_t lives;
    uint8_t power_ticks;
    int qdx, qdy;          /*rc51: tamponlanan yon (köşe dönüşü) */
    int gdx[2], gdy[2];    /*rc51: hayalet son yönü (geri dönüş freni) */
    uint8_t anim;          /*rc51: ağız animasyonu sayacı */
    uint8_t ghost_tick;    /*rc51: hayalet hız bölücü */
    uint8_t fruit_stage;   /* rc52: 0 yok, 1/2 meyve belirme sırası */
    int fruit_x, fruit_y;
    bool fruit_on;
    uint8_t sfx, sfx_aux;
    bool over, won;
} oguz_pacman_t;

/* Doom-benzeri hafif raycasting (12x12 harita) — rc52: canavarlar + 4 silah */
#define OGUZ_DOOM_MAP_W 12
#define OGUZ_DOOM_MAP_H 12
#define OGUZ_DOOM_ENEMIES 8 /* rc54: 5 -> 8 canavar */
#define OGUZ_DOOM_LOOT 2
typedef enum {
    OGUZ_WEP_PISTOL = 0,
    OGUZ_WEP_MG,
    OGUZ_WEP_FLAME,
    OGUZ_WEP_MISSILE,
    OGUZ_WEP_COUNT
} oguz_doom_weapon_t;
typedef enum {
    OGUZ_EVIL_VIRUS = 0,   /* klasik virüs canavarı */
    OGUZ_EVIL_RUNNER,      /* hızlı küçük */
    OGUZ_EVIL_BRUTE,       /* iri ağır hasarlı */
    OGUZ_EVIL_COUNT
} oguz_doom_evil_t;
typedef struct {
    float px, py;     /* oyuncu konumu */
    float angle;      /* radyan */
    uint8_t hp;       /* 0..100 */
    uint8_t ammo;     /* ortak cephane havuzu */
    uint8_t weapon;   /* oguz_doom_weapon_t */
    uint8_t fire_cd;  /* ateş bekleme (tick) */
    uint8_t muzzle;   /* namlu alevi animasyonu (tick) */
    uint16_t score;
    uint8_t enemies_alive;
    uint8_t tick;         /*rc51: düşman adım sayacı */
    uint8_t atk_cd;       /*rc51: saldırı bekleme süresi */
    float ex[OGUZ_DOOM_ENEMIES], ey[OGUZ_DOOM_ENEMIES];
    uint8_t etype[OGUZ_DOOM_ENEMIES];  /* oguz_doom_evil_t */
    uint8_t ehp[OGUZ_DOOM_ENEMIES];
    uint8_t eflash[OGUZ_DOOM_ENEMIES]; /* vurulma flaşı sayacı */
    bool ealive[OGUZ_DOOM_ENEMIES];
    float loot_x[OGUZ_DOOM_LOOT], loot_y[OGUZ_DOOM_LOOT];
    uint8_t loot_kind[OGUZ_DOOM_LOOT]; /* 0=yok, 1=cephane, 2=can */
    uint8_t kills;                      /* düşen ödül sırası için */
    uint8_t sfx, sfx_aux;
    bool over, won;
} oguz_doom_t;

/* Solitaire (sadeleştirilmiş Klondike) */
typedef struct {
    uint8_t tableau[7][12]; /* 0=boş, 1..52 kart */
    uint8_t tab_len[7];
    uint8_t tab_hidden[7];
    uint8_t found[4];       /* her suit için üst değer 0..13 */
    uint8_t stock[24];
    uint8_t stock_len, stock_pos;
    uint8_t cursor_col;
    int8_t selected_col;
    uint16_t moves, score;
    uint8_t sfx, sfx_aux;
    bool won;
} oguz_solitaire_t;

/* Okey (Cardputer uyarlama: 14 taşlık ıstaka) */
#define OGUZ_OKEY_RACK 15 /*rc51: çekince 15 taş (14 + çekilen) */
typedef struct {
    uint8_t rack[OGUZ_OKEY_RACK]; /* 0=boş, kod=(renk*13 + sayi) -> 1..52, 53=sahte */
    uint8_t indicator;
    uint8_t okey_tile;
    uint8_t discard_top;
    uint8_t cursor;
    uint8_t draw_pile_left;
    uint8_t bag[90];      /*rc51: desteden kalan taşlar (kopyasız dağıtım) */
    uint8_t bag_len;
    uint16_t turns, score;
    bool drawn_this_turn;
    bool won;
    uint8_t sfx, sfx_aux;
} oguz_okey_t;

/* Mayın Tarlası (12x7) */
#define OGUZ_MINE_W 12
#define OGUZ_MINE_H 7
#define OGUZ_MINE_COUNT 12
typedef struct {
    uint8_t mines[OGUZ_MINE_H][OGUZ_MINE_W];
    uint8_t state[OGUZ_MINE_H][OGUZ_MINE_W]; /* 0=kapalı, 1=açık, 2=bayrak */
    int cx, cy;
    int boom_x, boom_y;       /* rc52: patlama merkezi (efekt için) */
    uint16_t revealed, flags;
    bool over, won, started;
    uint32_t seed;        /*rc51: mayınlar ilk açılışta (güvenli hücre) yerleşir */
    uint8_t sfx, sfx_aux;
} oguz_mines_t;

/* Pinball (240x135 ölçekli fizik) */
typedef struct {
    float bx, by, vx, vy;
    float left_flip, right_flip;
    uint16_t score, combo;
    uint8_t balls_left;
    bool launched, over;
    uint8_t sfx, sfx_aux;
} oguz_pinball_t;

/* Angry Birds — rc52: domuzlar, 4 kuş tipi ve yeteneği, 10 bölüm */
#define OGUZ_AB_MAX_TARGETS 7
#define OGUZ_AB_MAX_FLY 3
#define OGUZ_AB_BIRD_QUEUE 6
#define OGUZ_AB_LEVELS 15 /* rc54: 10 -> 15 bolum */
typedef enum {
    OGUZ_BIRD_RED = 0,    /* normal */
    OGUZ_BIRD_YELLOW,     /* yetenek: uçuşta ENTER = hız hücumu */
    OGUZ_BIRD_BLACK,      /* yetenek: uçuşta ENTER = bomba patlaması */
    OGUZ_BIRD_BLUE,       /* yetenek: uçuşta ENTER = üçe bölün */
    OGUZ_BIRD_COUNT
} oguz_bird_t;
typedef struct {
    float angle_deg;  /* 15..75 */
    float power;      /* 20..100 */
    float bx[OGUZ_AB_MAX_FLY], by[OGUZ_AB_MAX_FLY];
    float vx[OGUZ_AB_MAX_FLY], vy[OGUZ_AB_MAX_FLY];
    uint8_t nfly;                 /* aktif uçuş kuşu sayısı */
    uint8_t bird_type;            /* sıradaki kuş (oguz_bird_t) */
    uint8_t bird_queue[OGUZ_AB_BIRD_QUEUE];
    uint8_t birds_total;          /* bölümdeki toplam kuş */
    uint8_t bird_idx;             /* sıradaki kuşun kuyruktaki yeri */
    uint8_t level;                /* 0..9 */
    bool flying;
    bool ability_used;
    float tx[OGUZ_AB_MAX_TARGETS], ty[OGUZ_AB_MAX_TARGETS];
    uint8_t thp[OGUZ_AB_MAX_TARGETS];    /* 1=domuz, 2=miğferli domuz */
    bool talive[OGUZ_AB_MAX_TARGETS];
    uint8_t targets_total, targets_alive;
    uint16_t score;
    float fx_x, fx_y, fx_r; /* rc54: bomba patlama efekti (fx_r>0 aktif) */
    uint8_t sfx, sfx_aux;
    bool over, won;   /* won=bölüm geçti, over=bölüm kaldı (kuş bitti) */
} oguz_angry_t;

/* Araba Yarışı — rc52: eski cep telefonu NFS tarzı pseudo-3D yol */
#define OGUZ_RACE_CARS 6
typedef struct {
    float speed;       /* 0..1 normalize hız */
    float dist;        /* gidilen yol (m) */
    float player_x;    /* -1..1 yol üzeri konum */
    float curve;       /* aktif viraj eğimi -2..2 */
    float curve_acc;   /* çizim kayması için birikimli eğri */
    float seg_off;     /* yol çizgisi kayması 0..1 */
    bool throttle;     /* UP ile açılır, DOWN ile kapanır */
    float car_x[OGUZ_RACE_CARS], car_z[OGUZ_RACE_CARS], car_v[OGUZ_RACE_CARS];
    bool car_on[OGUZ_RACE_CARS];
    uint16_t score, overtakes;
    uint8_t lives;     /* 3 çarpma hakkı */
    uint8_t crash_cd;  /* çarpma dokunulmazlığı sayacı */
    float motor_acc;   /* rc54: motor sesi zamanlayici */
    uint32_t rng;
    uint8_t sfx, sfx_aux;
    bool over, won;    /* won kullanılmıyor (sonsuz pist); over=canlar bitti */
} oguz_race_t;

const oguz_v3_game_meta_t *oguz_v3_game_meta(oguz_v3_game_id_t id);

void oguz_pacman_init(oguz_pacman_t *g, uint32_t seed);
void oguz_pacman_input(oguz_pacman_t *g, oguz_shell_key_t key);
void oguz_pacman_step(oguz_pacman_t *g);

void oguz_doom_init(oguz_doom_t *g);
void oguz_doom_input(oguz_doom_t *g, oguz_shell_key_t key);
void oguz_doom_step(oguz_doom_t *g); /*rc51: düşmanlar yaklaşır ve saldırır */
uint8_t oguz_doom_wall_at(int x, int y);
float oguz_doom_cast_ray(const oguz_doom_t *g, float rel_angle, uint8_t *hit_type);
const char *oguz_doom_weapon_name(uint8_t weapon);

void oguz_solitaire_init(oguz_solitaire_t *g, uint32_t seed);
void oguz_solitaire_input(oguz_solitaire_t *g, oguz_shell_key_t key);

void oguz_okey_init(oguz_okey_t *g, uint32_t seed);
void oguz_okey_input(oguz_okey_t *g, oguz_shell_key_t key);
void oguz_okey_sort_rack(oguz_okey_t *g);

void oguz_mines_init(oguz_mines_t *g, uint32_t seed);
void oguz_mines_input(oguz_mines_t *g, oguz_shell_key_t key, bool flag_action);
uint8_t oguz_mines_adjacent(const oguz_mines_t *g, int x, int y);

void oguz_pinball_init(oguz_pinball_t *g);
void oguz_pinball_input(oguz_pinball_t *g, oguz_shell_key_t key);
void oguz_pinball_step(oguz_pinball_t *g, float dt);

void oguz_angry_init(oguz_angry_t *g);
void oguz_angry_load_level(oguz_angry_t *g, uint8_t level);
void oguz_angry_input(oguz_angry_t *g, oguz_shell_key_t key);
void oguz_angry_step(oguz_angry_t *g, float dt);
const char *oguz_angry_bird_name(uint8_t type);

void oguz_race_init(oguz_race_t *g, uint32_t seed);
void oguz_race_input(oguz_race_t *g, oguz_shell_key_t key);
void oguz_race_step(oguz_race_t *g, float dt);
