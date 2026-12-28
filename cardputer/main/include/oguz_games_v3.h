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
    OGUZ_V3_GAME_UNO,      /* rc78: klasik UNO (1P/2P) */
    OGUZ_V3_GAME_BLOK,     /* rc78: Blok Dunya voxel sandbox */
    OGUZ_V3_GAME_DINO,     /* rc83: AD-Arcade (ADdevx) - shim uzerinden */
    OGUZ_V3_GAME_FLAP,
    OGUZ_V3_GAME_BREAKOUT,
    OGUZ_V3_GAME_MAZE,
    OGUZ_V3_GAME_STACK,
    OGUZ_V3_GAME_SNAKE,
    OGUZ_V3_GAME_COUNT,
    OGUZ_V3_GAME_ARCADE_FIRST = OGUZ_V3_GAME_DINO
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
    /* rc78: 4 kisilik masa — 3 botun istakasi + sira; winner 0=yok 1=oyuncu 2..4=bot */
    uint8_t bot_rack[3][OGUZ_OKEY_RACK];
    uint8_t bot_count[3];
    uint8_t turn_player;
    uint8_t winner;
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
    bool charging;        /* rc78: ENTER basili tutulurken yay gerilir */
    float charge;         /* rc78: 0..1 firlatma gucu */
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

/* rc78: pinball yay birakma (ENTER basili-tut sari) */
void oguz_pinball_release(oguz_pinball_t *g);

/* rc78: okey 4-kisilik — bot hamlesi, SPACE yer degistir, sure-dolumu otomatik at */
bool oguz_okey_bot_turn(oguz_okey_t *g);
void oguz_okey_swap(oguz_okey_t *g);
void oguz_okey_auto_play(oguz_okey_t *g);
bool oguz_okey_rack_can_open(const uint8_t *rack, uint8_t okey_tile);

/* =========================== UNO (rc78) =========================== */
/* Kart kodu: renk*15 + deger; renk 0=Kirmizi 1=Sari 2=Yesi 3=Mavi 4=Wild.
 * Deger: 0..9 sayi, 10=+2, 11=Atla, 12= Yon, 13=Renk Sec (wild), 14=Wild+4. */
#define OGUZ_UNO_PLAYERS 4
#define OGUZ_UNO_HAND_MAX 40
typedef enum {
    OGUZ_UNO_ST_MENU = 0,
    OGUZ_UNO_ST_PLAY,
    OGUZ_UNO_ST_PICK_COLOR,
    OGUZ_UNO_ST_HIDDEN, /* 2P: sira diger oyuncuya gecince gizleme ekrani */
    OGUZ_UNO_ST_OVER
} oguz_uno_state_t;
typedef struct {
    uint8_t hands[OGUZ_UNO_PLAYERS][OGUZ_UNO_HAND_MAX];
    uint8_t hand_len[OGUZ_UNO_PLAYERS];
    uint8_t deck[108];
    uint8_t deck_pos;
    uint8_t discard_top;
    uint8_t cur_color;   /* 0..3 (wild oynaninca secilir) */
    uint8_t current;     /* siradaki oyuncu 0..3 */
    int8_t dir;          /* +1 / -1 */
    uint8_t cursor;      /* insan imleci (hand_len = cekme yuvasi) */
    uint8_t humans;      /* 1 veya 2 */
    uint8_t menu_sel;    /* 0=1 KISILIK 1=2 KISILIK */
    uint8_t state;       /* oguz_uno_state_t */
    uint8_t pick_color;  /* wild renk secimi imleci */
    uint8_t pending_kind;/* 0 yok, 10 (+2), 14 (+4) */
    uint8_t pending_draw;
    uint8_t winner;      /* 0..3, 255 yok */
    uint8_t uno_flags;   /* bitmask: eli 1 kart kalanlar */
    uint8_t sfx, sfx_aux;
    bool over;
    uint32_t rng;
} oguz_uno_t;

void oguz_uno_init(oguz_uno_t *g, uint32_t seed);
void oguz_uno_input(oguz_uno_t *g, oguz_shell_key_t key);
bool oguz_uno_bot_turn(oguz_uno_t *g);
void oguz_uno_auto_play(oguz_uno_t *g);
bool oguz_uno_is_human(const oguz_uno_t *g, uint8_t player);
uint8_t oguz_uno_card_color(uint8_t card);
uint8_t oguz_uno_card_value(uint8_t card);
bool oguz_uno_playable(const oguz_uno_t *g, uint8_t card);

/* =========================== BLOK DUNYA (rc78) =========================== */
#define OGUZ_BLOK_W 24
#define OGUZ_BLOK_H 11
#define OGUZ_BLOK_D 24
#define OGUZ_BLOK_WORLD_BYTES (OGUZ_BLOK_W * OGUZ_BLOK_H * OGUZ_BLOK_D)
#define OGUZ_BLOK_MOBS 3
typedef enum {
    OGUZ_BLOK_AIR = 0,
    OGUZ_BLOK_GRASS,
    OGUZ_BLOK_DIRT,
    OGUZ_BLOK_STONE,
    OGUZ_BLOK_WOOD,
    OGUZ_BLOK_PLANKS,
    OGUZ_BLOK_LEAVES,
    OGUZ_BLOK_TORCH,
    OGUZ_BLOK_GLASS,
    OGUZ_BLOK_TABLE,
    OGUZ_BLOK_COUNT
} oguz_blok_block_t;
/* hareket maskesi bitleri (LVGL katmani basili tuslardan doldurur) */
enum {
    OGUZ_BLOK_IN_FWD = 1u << 0,
    OGUZ_BLOK_IN_BACK = 1u << 1,
    OGUZ_BLOK_IN_LEFT = 1u << 2,
    OGUZ_BLOK_IN_RIGHT = 1u << 3,
    OGUZ_BLOK_IN_JUMP = 1u << 4,
    OGUZ_BLOK_IN_SNEAK = 1u << 5,
    OGUZ_BLOK_IN_RUN = 1u << 6,
    OGUZ_BLOK_IN_TURN_L = 1u << 7,
    OGUZ_BLOK_IN_TURN_R = 1u << 8,
    OGUZ_BLOK_IN_LOOK_UP = 1u << 9,
    OGUZ_BLOK_IN_LOOK_DN = 1u << 10
};
typedef enum {
    OGUZ_BLOK_MODE_MENU = 0,
    OGUZ_BLOK_MODE_PLAY,
    OGUZ_BLOK_MODE_INV
} oguz_blok_mode_t;
typedef enum {
    OGUZ_BLOK_MOB_ZOMBIE = 0,
    OGUZ_BLOK_MOB_SKELETON,
    OGUZ_BLOK_MOB_CREEPER
} oguz_blok_mob_t;
typedef struct {
    float x, y, z;
    uint8_t type;     /* oguz_blok_mob_t */
    int8_t hp;
    uint16_t fuse;    /* creeper fitil sayaci (tick) */
    uint16_t shoot_cd;
    uint16_t hurt_cd;
    bool alive;
} oguz_blok_mob_state_t;
typedef struct {
    uint8_t world[OGUZ_BLOK_WORLD_BYTES];
    float px, py, pz;      /* oyuncu ayak konumu */
    float sx, sy, sz;      /* dogus noktasi */
    float yaw, pitch;      /* radyan */
    float vy;
    bool grounded;
    bool sneak;
    int8_t hp;             /* 0..20 (kalp = 2) */
    uint16_t inv[OGUZ_BLOK_COUNT]; /* blok id ile indeksli sayaclar */
    uint8_t hotbar[9];     /* sira: toprak tas odun tahta yaprak mesale cam masa */
    uint8_t sel;           /* hotbar imleci 0..8 */
    uint8_t mode;          /* oguz_blok_mode_t */
    uint8_t menu_sel;      /* 0 DEVAM ET 1 YENI DUNYA 2 KAYDET 3 CIKIS */
    uint8_t inv_sel;       /* uretim listesi imleci 0..3 */
    uint16_t time;         /* 0..2399 gun zamani */
    bool sword;
    bool dead;
    bool want_exit;        /* menu CIKIS secildiginde LVGL cikisi yapar */
    oguz_blok_mob_state_t mobs[OGUZ_BLOK_MOBS];
    uint32_t rng;
    uint16_t blocks_broken;
    uint8_t sfx, sfx_aux;
} oguz_blok_t;

void oguz_blok_init(oguz_blok_t *g, uint32_t seed);
void oguz_blok_new_world(oguz_blok_t *g, uint32_t seed);
void oguz_blok_step(oguz_blok_t *g, float dt, uint32_t input_mask);
uint8_t oguz_blok_input(oguz_blok_t *g, oguz_shell_key_t key); /* menu/inv eylem kodu */
void oguz_blok_break_block(oguz_blok_t *g);
void oguz_blok_place_block(oguz_blok_t *g);
void oguz_blok_respawn(oguz_blok_t *g);
uint8_t oguz_blok_block_at(const oguz_blok_t *g, int x, int y, int z);
bool oguz_blok_raycast(const oguz_blok_t *g, float ox, float oy, float oz,
                       float dx, float dy, float dz, float max_dist,
                       int *bx, int *by, int *bz, int *nx, int *ny, int *nz, float *dist);
#define OGUZ_BLOK_SAVE_BYTES (16u + OGUZ_BLOK_WORLD_BYTES + 80u)
size_t oguz_blok_save_image(const oguz_blok_t *g, uint8_t *out, size_t cap);
bool oguz_blok_load_image(oguz_blok_t *g, const uint8_t *buf, size_t len);
const char *oguz_blok_block_name(uint8_t block);
bool oguz_blok_block_solid(uint8_t block);
/* rc79: akici gunduz aydinligi 24..255 (24 = derin gece, 255 = tam gunduz) */
uint8_t oguz_blok_dayness(const oguz_blok_t *g);
bool oguz_blok_is_night(const oguz_blok_t *g);

/* =========================== rc84: YERLI ARCADE =========================== */
/* rc83'teki AD-Arcade shim/canvas yolu KALDIRILDI (64,8K bitişik FB parçalı
 * heap'te bulunamıyor, oyunlar açılmıyordu). Altı oyun, mantıkları okunarak
 * mevcut yerli çerçeveye (init/input/step + LVGL katmanında px çizim)
 * BAŞTAN YAZILDI: sıfır heap, sıfır FB. step() basılı-tuş maskesini alır. */
enum {
    OGUZ_ARC_IN_LEFT = 1u << 0,
    OGUZ_ARC_IN_RIGHT = 1u << 1,
    OGUZ_ARC_IN_UP = 1u << 2,
    OGUZ_ARC_IN_DOWN = 1u << 3,
    OGUZ_ARC_IN_ACT = 1u << 4, /* ENTER veya SPACE */
    OGUZ_ARC_IN_ALT = 1u << 5  /* B tusu */
};

/* Chrome Dino: zipla (ACT/UP), egil (DOWN basili), hiz giderek artar */
#define OGUZ_DINO_MAX_OBS 8
typedef struct {
    float y;            /* dino taban Y (piksel, 0 = zemin) */
    float vy;
    bool jumping, ducking, started, over, paused;
    float speed, dist;
    uint32_t score;     /* dist tabanlı */
    uint16_t last_mile; /* 500'lük skor kilometre taşı sesi */
    uint8_t obs_kind[OGUZ_DINO_MAX_OBS]; /* 0 kucuk kaktus 1 buyuk 2 pterodaktil */
    float obs_x[OGUZ_DINO_MAX_OBS];
    uint8_t nobs;
    float spawn_in;     /* sonraki engel mesafesi */
    uint8_t anim;
    uint32_t rng;
    uint8_t sfx, sfx_aux;
} oguz_dino_t;

/* Flap Bird: ACT ile kanat, borulardan gec */
typedef struct {
    float by, vy, ang;
    float pipe_x[4];
    int16_t pipe_gap[4]; /* gap merkezi Y (0..96) */
    uint8_t pipe_scored[4];
    uint16_t score;
    bool started, over, paused;
    float next_pipe;
    uint8_t sfx, sfx_aux;
    uint32_t rng;
} oguz_flap_t;

/* Breakout: sopa (LEFT/RIGHT basili), top ACT ile firlatilir */
#define OGUZ_BRK_ROWS 5
#define OGUZ_BRK_COLS 10
typedef struct {
    float px, pv;
    float bx, by, vx, vy;
    bool stuck, started, over, paused, level_flash;
    uint8_t bricks[OGUZ_BRK_ROWS][OGUZ_BRK_COLS];
    uint8_t bricks_left;
    uint8_t lives, level;
    uint8_t flash_t;
    uint16_t score;
    uint8_t sfx, sfx_aux;
    uint32_t rng;
} oguz_breakout_t;

/* Labirent: topu oklarla yuvarla, parayi topla, portala ulas (tile 12px) */
#define OGUZ_MAZE_W 20
#define OGUZ_MAZE_H 8
typedef struct {
    uint8_t wall[OGUZ_MAZE_H][OGUZ_MAZE_W];
    uint8_t item[OGUZ_MAZE_H][OGUZ_MAZE_W]; /* 1 para, 2 portal */
    float px, py, vx, vy;
    uint8_t level;
    uint16_t score;
    bool started, paused, level_flash;
    uint8_t flash_t;
    uint32_t rng;
    uint8_t sfx, sfx_aux;
} oguz_maze_t;

/* Stack: blok saga/sola kayar, ACT/B ile birak, tasani kirp */
#define OGUZ_STACK_MAX 48
typedef struct {
    float lx[OGUZ_STACK_MAX]; /* sol kenar (px) */
    float lw[OGUZ_STACK_MAX]; /* genislik */
    uint8_t n;                /* yerlesmis katman sayisi */
    float cur_x, cur_v;
    uint16_t score;
    bool started, over, paused, perfect_flash;
    uint8_t sfx, sfx_aux;
    uint32_t rng;
} oguz_stack_t;

/* Snake: yon oklarla, yemek ye buyu; duvar/beden = olum (hucre 8px) */
#define OGUZ_SNAKE_W 30
#define OGUZ_SNAKE_H 12
#define OGUZ_SNAKE_MAX (OGUZ_SNAKE_W * OGUZ_SNAKE_H)
typedef struct {
    uint8_t sx[OGUZ_SNAKE_MAX], sy[OGUZ_SNAKE_MAX];
    uint8_t px_[OGUZ_SNAKE_MAX], py_[OGUZ_SNAKE_MAX]; /* onceki hucre (yumusak cizim) */
    uint16_t len;
    int8_t dx, dy, ndx, ndy;
    float step_acc, step_time;
    uint8_t food_x, food_y;
    uint16_t score;
    bool started, over, paused;
    uint8_t sfx, sfx_aux;
    uint32_t rng;
} oguz_snake_t;

void oguz_dino_init(oguz_dino_t *g, uint32_t seed);
void oguz_dino_input(oguz_dino_t *g, oguz_shell_key_t key);
void oguz_dino_step(oguz_dino_t *g, float dt, uint8_t held);

void oguz_flap_init(oguz_flap_t *g, uint32_t seed);
void oguz_flap_input(oguz_flap_t *g, oguz_shell_key_t key);
void oguz_flap_step(oguz_flap_t *g, float dt, uint8_t held);

void oguz_breakout_init(oguz_breakout_t *g, uint32_t seed);
void oguz_breakout_input(oguz_breakout_t *g, oguz_shell_key_t key);
void oguz_breakout_step(oguz_breakout_t *g, float dt, uint8_t held);

void oguz_maze_init(oguz_maze_t *g, uint32_t seed);
void oguz_maze_input(oguz_maze_t *g, oguz_shell_key_t key);
void oguz_maze_step(oguz_maze_t *g, float dt, uint8_t held);

void oguz_stack_init(oguz_stack_t *g, uint32_t seed);
void oguz_stack_input(oguz_stack_t *g, oguz_shell_key_t key);
void oguz_stack_step(oguz_stack_t *g, float dt, uint8_t held);

void oguz_snake_init(oguz_snake_t *g, uint32_t seed);
void oguz_snake_input(oguz_snake_t *g, oguz_shell_key_t key);
void oguz_snake_step(oguz_snake_t *g, float dt, uint8_t held);
