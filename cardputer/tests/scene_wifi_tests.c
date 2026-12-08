#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "oguz_scene.h"
#include "oguz_wifi_flow.h"
static unsigned char pixels[240*134*3];
static void paint(void *ctx,int x,int y,int w,int h,uint32_t c){(void)ctx;assert(x>=0&&y>=0&&x+w<=240&&y+h<=134&&w>0&&h>0);for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++){int n=(j*240+i)*3;pixels[n]=(unsigned char)(c>>16);pixels[n+1]=(unsigned char)(c>>8);pixels[n+2]=(unsigned char)c;}}
static void save(const char *name,int h){char path[256];snprintf(path,sizeof(path),"/home/user/rc24-delivery/%s.ppm",name);FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n240 %d\n255\n",h);assert(fwrite(pixels,720u*(unsigned)h,1,f)==1);fclose(f);}
int main(void){oguz_wifi_flow_t f={0};
for(unsigned i=1;i<=2;i++){oguz_wifi_flow_reset(&f,i);assert(!oguz_wifi_flow_disconnected(&f,8));assert(f.phase==OGUZ_JOIN_RESET);f.phase=OGUZ_JOIN_START;assert(!oguz_wifi_flow_disconnected(&f,8));assert(!oguz_wifi_flow_ip(&f));f.phase=OGUZ_JOIN_WAIT;assert(oguz_wifi_flow_disconnected(&f,202));assert(f.reason==202);assert(!oguz_wifi_flow_ip(&f));}
f.phase=OGUZ_JOIN_WAIT;assert(oguz_wifi_flow_ip(&f));assert(oguz_wifi_flow_disconnected(&f,200));assert(f.phase==OGUZ_JOIN_FAILED);
oguz_wifi_flow_reset(&f,1);assert(!oguz_wifi_flow_associated(&f));
f.phase=OGUZ_JOIN_WAIT;assert(oguz_wifi_flow_associated(&f));assert(f.phase==OGUZ_JOIN_DHCP);assert(oguz_wifi_flow_ip(&f));
f.phase=OGUZ_JOIN_DHCP;assert(oguz_wifi_flow_disconnected(&f,200));assert(!oguz_wifi_flow_ip(&f));
oguz_scene_boot(paint,NULL);save("boot",134);
for(int kind=0;kind<3;kind++){oguz_arcade_t g;oguz_arcade_init(&g,(oguz_game_kind_t)kind,42,0);for(int x=0;x<10;x++)g.cells[12][x]=(uint8_t)(x%7+1);oguz_scene_arcade(&g,true,paint,NULL);char n[24];snprintf(n,sizeof(n),"game-%d",kind);save(n,98);for(int t=0;t<600;t++){oguz_arcade_key(&g,OGUZ_SHELL_KEY_ENTER);oguz_arcade_key(&g,OGUZ_SHELL_KEY_LEFT);oguz_arcade_step(&g);oguz_scene_arcade(&g,true,paint,NULL);}}
oguz_snake_t g;oguz_snake_init(&g,42,0);oguz_scene_snake(&g,true,paint,NULL);save("snake",98);puts("PASS: delayed disconnect/reset/start/IP/retry + clipped production boot/game renderer, 1800 frames");}
