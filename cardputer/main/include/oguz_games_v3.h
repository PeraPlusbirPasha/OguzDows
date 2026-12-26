#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "oguz_shell.h"

/* OğuzDows 3.0 "Devrim" · Genişletilmiş Pixel-Art Oyun Kütüphanesi
 * Sıfır heap, sabit bellek, ESP32-S3FN8 (240x135) için optimize edilmiş 7 oyun. */

typedef enum {
    OGUZ_V3_GAME_PACMAN = 0,
    OGUZ_V3_GAME_DOOM,
    OGUZ_V3_GAME_SOLITAIRE,
    OGUZ_V3_GAME_OKEY,
    OGUZ_V3_GAME_MINESWEEPER,
    OGUZ_V3_GAME_PINBALL,
    OGUZ_V3_GAME_ANGRY_BIRDS,
    OGUZ_V3_GAME_COUNT
} oguz_v3_game_id_t;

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
    uint16_t score;
    uint8_t lives;
    uint8_t power_ticks;
    int qdx, qdy;          /*rc51: tamponlanan yon (köşe dönüşü) */
    int gdx[2], gdy[2];    /*rc51: hayalet son yönü (geri dönüş freni) */
    uint8_t anim;          /*rc51: ağız animasyonu sayacı */
    uint8_t ghost_tick;    /*rc51: hayalet hız bölücü */
    bool over, won;
} oguz_pacman_t;

/* Doom-benzeri hafif raycasting (12x12 harita) */
#define OGUZ_DOOM_MAP_W 12
#define OGUZ_DOOM_MAP_H 12
typedef struct {
    float px, py;     /* oyuncu konumu */
    float angle;      /* radyan */
    uint8_t hp;
    uint8_t ammo;
    uint16_t score;
    uint8_t enemies_alive;
    uint8_t tick;         /*rc51: düşman adım sayacı */
    uint8_t atk_cd;       /*rc51: saldırı bekleme süresi */
    float ex[3], ey[3];
    bool ealive[3];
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
} oguz_okey_t;

/* Mayın Tarlası (12x7) */
#define OGUZ_MINE_W 12
#define OGUZ_MINE_H 7
#define OGUZ_MINE_COUNT 12
typedef struct {
    uint8_t mines[OGUZ_MINE_H][OGUZ_MINE_W];
    uint8_t state[OGUZ_MINE_H][OGUZ_MINE_W]; /* 0=kapalı, 1=açık, 2=bayrak */
    int cx, cy;
    uint16_t revealed, flags;
    bool over, won, started;
    uint32_t seed;        /*rc51: mayınlar ilk açılışta (güvenli hücre) yerleşir */
} oguz_mines_t;

/* Pinball (240x135 ölçekli fizik) */
typedef struct {
    float bx, by, vx, vy;
    float left_flip, right_flip;
    uint16_t score, combo;
    uint8_t balls_left;
    bool launched, over;
} oguz_pinball_t;

/* Angry Birds (sapan + yerçekimi + pixel-art hedefler) */
#define OGUZ_AB_TARGETS 4
typedef struct {
    float angle_deg;  /* 15..75 */
    float power;      /* 20..100 */
    float bx, by, vx, vy;
    bool flying;
    uint8_t birds_left;
    float tx[OGUZ_AB_TARGETS], ty[OGUZ_AB_TARGETS];
    bool talive[OGUZ_AB_TARGETS];
    uint16_t score;
    bool over, won;
} oguz_angry_t;

const oguz_v3_game_meta_t *oguz_v3_game_meta(oguz_v3_game_id_t id);

void oguz_pacman_init(oguz_pacman_t *g, uint32_t seed);
void oguz_pacman_input(oguz_pacman_t *g, oguz_shell_key_t key);
void oguz_pacman_step(oguz_pacman_t *g);

void oguz_doom_init(oguz_doom_t *g);
void oguz_doom_input(oguz_doom_t *g, oguz_shell_key_t key);
void oguz_doom_step(oguz_doom_t *g); /*rc51: düşmanlar yaklaşır ve saldırır */
uint8_t oguz_doom_wall_at(int x, int y);
float oguz_doom_cast_ray(const oguz_doom_t *g, float rel_angle, uint8_t *hit_type);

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
void oguz_angry_input(oguz_angry_t *g, oguz_shell_key_t key);
void oguz_angry_step(oguz_angry_t *g, float dt);
