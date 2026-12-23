#include "oguz_scene.h"
#include <math.h>
#include "oguz_boot_art.h"
typedef struct {oguz_scene_rect_fn fn;void *ctx;} painter;
static void rect(painter p,int x,int y,int w,int h,uint32_t c){
    if(x<0){w+=x;x=0;}if(y<0){h+=y;y=0;}if(x+w>240)w=240-x;if(y+h>98)h=98-y;
    if(w>0 && h>0)p.fn(p.ctx,x,y,w,h,c);
}
static void tile(painter p,int x,int y,int w,int h,uint32_t c){rect(p,x,y,w,h,0x101a2b);rect(p,x+1,y+1,w-2,h-2,c);rect(p,x+1,y+1,w-2,1,0xe1ebec);}
static void car(painter p,int x,int y,uint32_t c){rect(p,x,y+1,10,12,0x0b1421);rect(p,x+2,y,6,14,c);rect(p,x+3,y+3,4,3,0xa8e7ef);rect(p,x+3,y+10,4,2,0xffd77b);}
void oguz_scene_arcade(const oguz_arcade_t *g,bool overlays,oguz_scene_rect_fn fn,void *ctx){
    (void)overlays;painter p={fn,ctx};rect(p,0,0,240,98,0x101a2b);
    if(g->kind==OGUZ_GAME_TETRIS){
        static const uint32_t colors[]={0x131f31,0x43d8e4,0xf6d15c,0xb98afa,0x6bdd9a,0xf16c85,0x698dfa,0xf1a358};
        for(int y=0;y<14;y++)for(int x=0;x<10;x++){
            unsigned n=g->cells[y][x];if(!n && oguz_arcade_pixel(g,x,y))n=(unsigned)g->piece+1;
            tile(p,85+x*7,y*7,7,7,colors[n%8]);
        }
        for(int i=0;i<5;i++){tile(p,16+i*8,20+i*8,7,7,colors[i+1]);tile(p,171+i*8,60-i*8,7,7,colors[7-i]);}
        return;
    }
    if(g->kind==OGUZ_GAME_RACE){
        rect(p,0,0,240,98,0x24594e);rect(p,12,0,216,98,0x30394d);
        for(int y=0;y<98;y+=14){rect(p,8,y,4,8,0xefefcc);rect(p,228,y,4,8,0xefefcc);}
        for(int x=66;x<220;x+=54)for(int y=0;y<98;y+=24)rect(p,x,y+(int)(g->ticks%12),2,10,0x9aa6b5);
        for(int y=0;y<14;y++)for(int x=0;x<20;x++)if(g->cells[y][x])car(p,x*12+1,y*7,0xf08078);
        car(p,g->x*12+1,77,0x50dfbf);return;
    }
    rect(p,0,0,240,98,0x152a48);
    for(int x=0;x<240;x+=24){int h=14+(x*7%30);rect(p,x,70-h,20,h,0x23435c);rect(p,x+4,75-h,3,3,0xe8bd70);}
    rect(p,20,12,18,2,0x8eaeb8);rect(p,25,9,9,3,0x8eaeb8);
    for(int y=0;y<14;y++)for(int x=0;x<20;x++)if(g->cells[y][x]){rect(p,x*12,y*7,12,7,0x925c48);rect(p,x*12,y*7,12,2,0x6cd697);rect(p,x*12+6,y*7+3,1,3,0x573c3d);}
    int x=g->x*12,y=g->y*7;rect(p,x+3,y-5,6,5,0xf2c491);rect(p,x+2,y-7,8,3,0xef6875);rect(p,x+2,y,8,5,0x59c7cd);rect(p,x+2,y+5,3,2,0xf2e6c8);rect(p,x+7,y+5,3,2,0xf2e6c8);rect(p,x+7,y-4,1,1,0x182235);
}
void oguz_scene_snake(const oguz_snake_t *g,bool overlays,oguz_scene_rect_fn fn,void *ctx){
    (void)overlays;painter p={fn,ctx};rect(p,0,0,240,98,0x142c32);
    for(int y=0;y<14;y++)for(int x=0;x<30;x++)if((x+y)%2)rect(p,x*8,y*7,8,7,0x19343a);
    for(int i=(int)g->length-1;i>=0;i--){int x=g->x[i]*8,y=g->y[i]*7;rect(p,x,y,8,7,i?0x58bc93:0xa4e3a4);rect(p,x+1,y+1,5,1,0xc0ebac);if(!i){rect(p,x+5,y+2,1,1,0x142c32);rect(p,x+5,y+4,1,1,0x142c32);}}
    int x=g->food_x*8,y=g->food_y*7;rect(p,x+1,y+2,5,4,0xea9b55);rect(p,x+1,y+1,5,1,0xffedbf);rect(p,x+6,y+2,2,3,0xffedbf);rect(p,x+2,y,1,1,0xb7e0d4);
}
uint32_t oguz_boot_pixel(int x,int y){if(x<0||x>=240||y<0||y>=134)return 0x0b101b;return boot_palette[boot_pixels[(y/2)*120+x/2]];}
void oguz_scene_boot(oguz_scene_rect_fn fn,void *ctx){for(int y=0;y<134;y+=2)for(int x=0;x<240;x+=2)fn(ctx,x,y,2,2,oguz_boot_pixel(x,y));}

/* OğuzDows 3.0 Devrim: 7 yeni oyun için pixel-art sahneler (240x98, heap yok). */
void oguz_scene_v3_games(const oguz_games_v3_t *g, oguz_v3_game_id_t id, oguz_scene_rect_fn fn, void *ctx) {
    painter p = {fn, ctx};
    switch ((unsigned)id) {
    case OGUZ_V3_GAME_PACMAN: {
        const oguz_pacman_t *x = &g->pacman;
        rect(p, 0, 0, 240, 98, 0x0b1026);
        for (int y = 0; y < OGUZ_PAC_H; y++) {
            for (int xx = 0; xx < OGUZ_PAC_W; xx++) {
                uint8_t c = x->map[y][xx];
                int px = 28 + xx * 10;
                int py = 6 + y * 8;
                if (c == 1) { rect(p, px, py, 10, 8, 0x2438c8); }
                else if (c) { rect(p, px + 3, py + 3, 3, 3, c == 3 ? 0xffd23f : 0xf2e6c8); }
            }
        }
        rect(p, 29 + x->px * 10, 7 + x->py * 8, 8, 6, 0xffe135);
        for (int i = 0; i < 2; i++) { rect(p, 29 + x->gx[i] * 10, 7 + x->gy[i] * 8, 8, 6, i ? 0x37b6ff : 0xff5a76); }
        break;
    }
    case OGUZ_V3_GAME_DOOM: {
        const oguz_doom_t *x = &g->doom;
        rect(p, 0, 0, 240, 98, 0x2b1410);
        rect(p, 0, 58, 240, 40, 0x4a2b18);
        for (int i = 0; i < 60; i++) {
            float d = oguz_doom_cast_ray(x, ((float)i - 30.0f) * 0.018f, NULL);
            int h = (int)(72.0f / d);
            if (h > 96) { h = 96; }
            if (h < 2) { h = 2; }
            rect(p, i * 4, 49 - h / 2, 4, h, d < 3.0f ? 0x8a3324 : (d < 6.0f ? 0x6e4a2f : 0x54402c));
        }
        for (int i = 0; i < 3; i++) {
            if (!x->ealive[i]) { continue; }
            float dist = sqrtf((x->ex[i] - x->px) * (x->ex[i] - x->px) + (x->ey[i] - x->py) * (x->ey[i] - x->py));
            if (dist < 0.4f) { dist = 0.4f; }
            float ang = atan2f(x->ey[i] - x->py, x->ex[i] - x->px) - x->angle;
            while (ang > 3.14159f) { ang -= 6.28318f; }
            while (ang < -3.14159f) { ang += 6.28318f; }
            int sx = 120 + (int)(ang * 160.0f / dist * 4.0f);
            int sz = (int)(60.0f / dist) * 3;
            if (sz < 4) { sz = 4; }
            if (sz > 40) { sz = 40; }
            if (sx > -20 && sx < 240) { rect(p, sx - sz / 2, 58 - sz / 2, sz, sz, 0xc33b2e); }
        }
        rect(p, 116, 72, 8, 20, 0x1a1a22);
        rect(p, 118, 74, 4, 16, 0x888a94);
        break;
    }
    case OGUZ_V3_GAME_SOLITAIRE: {
        const oguz_solitaire_t *x = &g->solitaire;
        static const uint32_t sc[4] = {0xd64545, 0x2b6cb0, 0xd64545, 0x2b6cb0};
        rect(p, 0, 0, 240, 98, 0x14532d);
        for (int c = 0; c < 7; c++) {
            int xx = 4 + c * 33;
            rect(p, xx, 6, 29, 40, 0x0f3d21);
            int len = x->tab_len[c];
            int from = (c == x->cursor_col) ? (len > 3 ? len - 3 : 0) : (len > 0 ? len - 1 : 0);
            for (int r2 = from; r2 < len; r2++) {
                uint8_t card = x->tableau[c][r2];
                if (!card) { continue; }
                int yy = 8 + (r2 - from) * 11;
                if (r2 < (int)x->tab_hidden[c]) { rect(p, xx + 1, yy, 27, 9, 0x1d4ed8); }
                else { rect(p, xx + 1, yy, 27, 9, 0xf2e6c8); rect(p, xx + 3, yy + 2, 6, 6, sc[(card - 1) / 13]); }
            }
            if ((int)c == x->selected_col) { rect(p, xx - 1, 47, 31, 2, 0x37ff8b); }
        }
        rect(p, 4, 54, 66, 24, 0x0f3d21);
        break;
    }
    case OGUZ_V3_GAME_OKEY: {
        const oguz_okey_t *x = &g->okey;
        static const uint32_t tc[4] = {0xd64545, 0x2b6cb0, 0x2f9e44, 0xe0a23a};
        rect(p, 0, 0, 240, 98, 0x3a2410);
        rect(p, 8, 8, 224, 56, 0x14532d);
        rect(p, 104, 24, 32, 24, 0xf2e6c8);
        for (int i = 0; i < OGUZ_OKEY_RACK; i++) {
            int xx = 8 + i * 16;
            rect(p, xx, 70, 14, 22, x->rack[i] ? 0xf2e6c8 : 0x5a4326);
            if (x->rack[i]) { rect(p, xx + 3, 74, 8, 7, tc[(x->rack[i] - 1) / 13]); }
            if (i == (int)x->cursor) { rect(p, xx - 1, 68, 16, 2, 0xffd23f); }
        }
        break;
    }
    case OGUZ_V3_GAME_MINESWEEPER: {
        const oguz_mines_t *x = &g->mines;
        static const uint32_t nc[9] = {0, 0x6ea8ff, 0x6bdd9a, 0xff6b81, 0xb98afa, 0xffd23f, 0x37b6ff, 0xf16c85, 0xffffff};
        rect(p, 0, 0, 240, 98, 0x28323f);
        for (int y = 0; y < OGUZ_MINE_H; y++) {
            for (int xx = 0; xx < OGUZ_MINE_W; xx++) {
                int px = 36 + xx * 14;
                int py = 10 + y * 11;
                uint8_t st = x->state[y][xx];
                rect(p, px, py, 13, 10, st == 1 ? 0x3b4a5a : (st == 2 ? 0xd64545 : 0x5a6b7d));
                if (st == 1 && x->mines[y][xx]) { rect(p, px + 4, py + 3, 5, 5, 0x0b0b10); rect(p, px + 6, py + 1, 1, 8, 0x0b0b10); }
                else if (st == 1) { uint8_t n = oguz_mines_adjacent(x, xx, y); if (n) { rect(p, px + 5, py + 4, 3, 3, nc[n]); } }
                if (st == 2) { rect(p, px + 5, py + 3, 3, 4, 0xffffff); }
                if (xx == x->cx && y == x->cy) { rect(p, px, py, 13, 1, 0xffd23f); rect(p, px, py + 9, 13, 1, 0xffd23f); rect(p, px, py, 1, 10, 0xffd23f); rect(p, px + 12, py, 1, 10, 0xffd23f); }
            }
        }
        break;
    }
    case OGUZ_V3_GAME_PINBALL: {
        const oguz_pinball_t *x = &g->pinball;
        static const int bp[3][2] = {{70, 34}, {120, 26}, {170, 34}};
        rect(p, 0, 0, 240, 98, 0x241448);
        rect(p, 0, 0, 240, 3, 0x000000);
        rect(p, 0, 95, 240, 3, 0x000000);
        rect(p, 0, 0, 3, 98, 0x000000);
        rect(p, 237, 0, 3, 98, 0x000000);
        for (int i = 0; i < 3; i++) { rect(p, bp[i][0] - 9, bp[i][1] - 9, 18, 18, 0xffd23f); rect(p, bp[i][0] - 5, bp[i][1] - 5, 10, 10, 0xff6b81); }
        rect(p, 66, 88, 52, 6, x->left_flip > 0 ? 0xffd23f : 0xe8e3ff);
        rect(p, 140, 88, 52, 6, x->right_flip > 0 ? 0xffd23f : 0xe8e3ff);
        if (x->launched) { rect(p, (int)x->bx - 4, (int)x->by - 4, 8, 8, 0xffffff); }
        else { rect(p, 222, 76, 8, 8, 0xffffff); rect(p, 232, 10, 5, 66, 0x3a2b6e); }
        break;
    }
    case OGUZ_V3_GAME_ANGRY_BIRDS: {
        const oguz_angry_t *x = &g->angry;
        float rad = x->angle_deg * 0.0174533f;
        rect(p, 0, 0, 240, 98, 0x87b5d9);
        rect(p, 0, 84, 240, 14, 0x6e9b4f);
        for (int i = 0; i < 12; i++) { rect(p, 28 + (int)(cosf(rad) * (float)i * 4.0f), 70 - (int)(sinf(rad) * (float)i * 4.0f), 2, 2, 0xffffff); }
        rect(p, 25, 70, 6, 14, 0x6e4a2f);
        rect(p, 19, 68, 18, 3, 0x6e4a2f);
        for (int i = 0; i < OGUZ_AB_TARGETS; i++) {
            if (!x->talive[i]) { continue; }
            int tx = (int)x->tx[i];
            int ty = (int)x->ty[i];
            rect(p, tx - 8, ty, 16, 6, 0x8a6b48);
            rect(p, tx - 6, ty - 9, 12, 9, 0xc33b2e);
        }
        rect(p, (int)x->bx - 6, (int)x->by - 6, 12, 12, 0xd64545);
        rect(p, (int)x->bx - 2, (int)x->by - 8, 5, 3, 0xffd23f);
        break;
    }
    default:
        rect(p, 0, 0, 240, 98, 0x101a2b);
        break;
    }
}
