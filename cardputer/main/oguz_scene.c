#include "oguz_scene.h"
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
