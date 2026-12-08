from pathlib import Path
r=Path(__file__).resolve().parents[2];s=(r/'main/oguz_lvgl.c').read_text()
def func(name):
 start=s.index('static ',s.index(name+'(')-40);end=s.index('{',start);depth=1;i=end+1
 while depth:
  if s[i]=='{':depth+=1
  elif s[i]=='}':depth-=1
  i+=1
 return s[start:i]+'\n'
# Exact builder and live-display function bodies; instrumented data providers only.
top='''#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>
#include "lvgl.h"
#include "oguz_shell.h"
#include "oguz_rss.h"
#include "oguz_font_tr.h"
#include "oguz_textbuf.h"
#include "oguz_keymap.h"
#include "oguz_calc.h"
#define EDITOR_COLS 29
#define VISIBLE_ROWS 4
#define ESP_OK 0
static struct {oguz_shell_state_t shell;struct{uint8_t last_news_feed;}prefs;oguz_rss_parser_t news;oguz_textbuf_t note_buf,pass_buf;struct {char ssid[33];}aps[10];uint8_t ap_count,diag_count,text_scroll;char note_name[48],calc_text[128],calc_result[96];uint8_t note_top_line;bool news_loading;char media_path[256],toast[128];int64_t toast_until_ms;}s_app;
static int s_pending_station=-1;
static int64_t now_ms(void){return 10000;}
typedef struct {int mode;unsigned sample_rate,channels,elapsed_ms,duration_ms;uint8_t stream_codec,queue_percent;bool queue_known;char detail[48];}oguz_audio_status_t;
#define OGUZ_AUDIO_STREAMING 5
#define OGUZ_AUDIO_PAUSED 4
#define OGUZ_AUDIO_PLAYING 3
static oguz_audio_status_t audio={.mode=5,.sample_rate=44100,.channels=2,.elapsed_ms=72000,.stream_codec=2,.queue_percent=63,.queue_known=true};
static void oguz_audio_get_status(oguz_audio_status_t *o){*o=audio;}
static bool oguz_audio_present(void){return true;}
typedef struct {char message[64];}oguz_net_status_t;
static void oguz_net_get_status(oguz_net_status_t *o){strcpy(o->message,"Bağlandı");}
static const char *oguz_net_news_source_name(uint8_t n){return "TRT Son Dakika";}
static void oguz_path_basename(const char*s,char*d,size_t n){snprintf(d,n,"%s",s);}
'''
a=s.index('typedef struct {\n    uint32_t bg');b=s.index('typedef enum {',a);top+=s[a:b]
a=s.index('static struct {\n    lv_obj_t *bar;');b=s.index('} w;',a)+len('} w;');top+=s[a:b]+'\n'
for f in ['copy_str','pal','box','label','pocket_page','small_label','pocket_footer','set_label','fill_rect','draw_home_icon_cb','build_home','refresh_home','build_calculator','build_wifi_pass','refresh_pass','build_note_edit','refresh_editor','build_player','build_news_list','refresh_news_list','build_news_item','fmt_mmss','refresh_player']:top+=func(f)
# Exercise the whole dispatcher and list refresh, not isolated screen snippets.
top+='''
static uint8_t current_list_total(void){return 4;}
static void list_row_text(uint8_t n,char *out,size_t cap){snprintf(out,cap,"Item %u",n);}
static void list_detail_text(uint8_t n,char *out,size_t cap){snprintf(out,cap,"Detail %u",n);}
static void sync_list_count(void){}
static void build_recorder(void){}static void build_stopwatch(void){}
static void build_imu(void){}static void run_diagnostics(void){}
static void fill_help_lines(void){}static void build_lines_view(int n,const char *s){}
static void build_game(void){}
static void handle_nav_key(oguz_shell_key_t k){if(k==OGUZ_SHELL_KEY_BACK)s_app.shell.view=OGUZ_VIEW_ROOT;}
'''
for f in ['build_list','refresh_list','build_pocket_list','rebuild_screen']:top+=func(f)
a=s.index('    if (s->view == OGUZ_VIEW_CALC) {',s.index('static void process_key'))
b=s.index('    const bool editing_note',a)
block=s[a:b];block=block.replace('if (s->view == OGUZ_VIEW_CALC)','if (s_app.shell.view == OGUZ_VIEW_CALC)')
top+='static void process_calc_test(const oguz_key_output_t *ev){\n'+block+'}\n'
top+='''
static unsigned char framebuffer[240*135*3],buf[240*135*3];
static void flush(lv_display_t*d,const lv_area_t*a,uint8_t*p){for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++){int dst=(y*240+x)*3;framebuffer[dst]=p[2];framebuffer[dst+1]=p[1];framebuffer[dst+2]=p[0];p+=3;}lv_display_flush_ready(d);}
static void reset(void){lv_obj_t*scr=lv_screen_active();lv_obj_clean(scr);memset(&w,0,sizeof(w));const palette_t*c=pal();lv_obj_set_style_bg_color(scr,lv_color_hex(c->bg),0);lv_obj_remove_flag(scr,LV_OBJ_FLAG_SCROLLABLE);small_label(scr,7,4,200,s_app.shell.page==OGUZ_SHELL_HOME?"OGUZDOWS / ANA MENÜ":s_app.shell.page==OGUZ_SHELL_TOOLS?"ARAÇLAR / NATIVE LVGL":s_app.shell.page==OGUZ_SHELL_RADIO?"RADYO / NATIVE LVGL":"HABER / NATIVE LVGL",c->accent);w.body=box(scr,0,18,240,101,c->bg,c->bg,0,0);w.footer=small_label(scr,7,122,228,"",c->muted);}
static void snapshot(lv_display_t*d,const char*file){lv_obj_update_layout(lv_screen_active());lv_refr_now(d);FILE*f=fopen(file,"wb");assert(f);fprintf(f,"P6\\n240 135\\n255\\n");fwrite(framebuffer,1,sizeof(framebuffer),f);fclose(f);}
int main(int argc,char**argv){assert(argc==3);lv_init();lv_display_t*d=lv_display_create(240,135);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB888);lv_display_set_buffers(d,buf,NULL,sizeof(buf),LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(d,flush);s_app.shell.volume=60;
s_app.shell.page=OGUZ_SHELL_HOME;reset();build_home();refresh_home();snapshot(d,"home-icons-native.ppm");assert(w.tiles[5]);unsigned objects=0;for(unsigned i=0;i<6;i++){unsigned n=lv_obj_get_child_count(w.tiles[i]);assert(n==1);objects+=n+1;}assert(objects==12);for(int cycle=0;cycle<100;cycle++){reset();build_home();refresh_home();lv_obj_update_layout(lv_screen_active());lv_refr_now(d);}lv_mem_monitor_t m;lv_mem_monitor(&m);printf("HOME objects=%u LVGL used=%zu peak=%zu; zero icon objects; 100 rebuild cycles\\n",objects,m.total_size-m.free_size,m.max_used);
s_app.shell.page=OGUZ_SHELL_TOOLS;s_app.shell.view=OGUZ_VIEW_CALC;reset();rebuild_screen();
oguz_key_output_t key={.action=OGUZ_KEY_ACTION_TEXT};const char *expression="(2+3)*4/2";
for(unsigned k=0;expression[k];k++){key.text[0]=expression[k];key.text[1]=0;process_calc_test(&key);}
key.action=OGUZ_KEY_ACTION_SUBMIT;process_calc_test(&key);assert(!strcmp(s_app.calc_result,"= 10"));
for(int tick=0;tick<100;tick++){refresh_list();lv_refr_now(d);}snapshot(d,"calculator-native.ppm");
s_app.shell.page=OGUZ_SHELL_SETTINGS;s_app.shell.view=OGUZ_VIEW_WIFI_PASS;s_app.ap_count=1;s_app.shell.cursor=1;strcpy(s_app.aps[0].ssid,"WiFi test");char pass[65];oguz_textbuf_init(&s_app.pass_buf,pass,sizeof(pass));reset();rebuild_screen();
for(int tick=0;tick<1000;tick++){refresh_list();refresh_pass();if(tick%10==0)lv_refr_now(d);}assert(w.big && !w.row_bg[0]);assert(oguz_textbuf_insert(&s_app.pass_buf,"a"));refresh_pass();snapshot(d,"wifi-password-native.ppm");
for(int cycle=0;cycle<50;cycle++){
s_app.shell.page=OGUZ_SHELL_SETTINGS;s_app.shell.view=OGUZ_VIEW_ROOT;rebuild_screen();refresh_list();
s_app.shell.view=OGUZ_VIEW_WIFI_PASS;s_app.shell.cursor=1;rebuild_screen();for(int tick=0;tick<20;tick++){refresh_list();refresh_pass();}
s_app.shell.page=OGUZ_SHELL_TOOLS;s_app.shell.view=OGUZ_VIEW_CALC;s_app.calc_text[0]=s_app.calc_result[0]=0;rebuild_screen();
key.action=OGUZ_KEY_ACTION_TEXT;key.text[0]='2';key.text[1]=0;process_calc_test(&key);key.text[0]='+';process_calc_test(&key);key.text[0]='3';process_calc_test(&key);key.action=OGUZ_KEY_ACTION_SUBMIT;process_calc_test(&key);assert(!strcmp(s_app.calc_result,"= 5"));refresh_list();lv_refr_now(d);}
printf("PASS: 50 list/password/calculator transitions; full calculator dispatcher+key handler =10; Wi-Fi password with1000 periodic refreshes; no list widgets accessed.\\n");
char note_data[1024];oguz_textbuf_init(&s_app.note_buf,note_data,sizeof(note_data));strcpy(note_data,"Merhaba OguzDows!");s_app.note_buf.length=strlen(note_data);s_app.note_buf.cursor=s_app.note_buf.length;strcpy(s_app.note_name,"taslak.txt");reset();build_note_edit();refresh_editor();snapshot(d,"notes-native.ppm");assert(strstr(lv_label_get_text(w.lines[0]),"Merhaba"));
s_app.shell.page=OGUZ_SHELL_RADIO;strcpy(s_app.media_path,"Radio Paradise");reset();build_player();refresh_player();snapshot(d,"radio-native.ppm");assert(lv_bar_get_value(w.bar_prog)==63);
FILE*f=fopen(argv[1],"rb");assert(f);char chunk[127];size_t n;oguz_rss_init(&s_app.news);while((n=fread(chunk,1,sizeof(chunk),f)))oguz_rss_feed(&s_app.news,chunk,n);fclose(f);oguz_rss_finish(&s_app.news);assert(s_app.news.count>0);
s_app.shell.page=OGUZ_SHELL_NEWS;s_app.shell.cursor=1;reset();build_news_list();refresh_news_list();snapshot(d,"news-native.ppm");assert(!strncmp(lv_label_get_text(w.row_lbl[0]),"01  ",4));
reset();build_news_item();snapshot(d,"article-native.ppm");assert(w.article);assert(lv_obj_get_scroll_bottom(w.article)>0);lv_obj_scroll_by(w.article,0,-60,LV_ANIM_OFF);snapshot(d,"article-scrolled-native.ppm");
s_app.shell.cursor=0;s_app.news.count=0;s_app.news_loading=true;reset();build_news_list();refresh_news_list();snapshot(d,"news-loading-native.ppm");assert(strstr(lv_label_get_text(w.row_lbl[0]),"yükleniyor"));
s_app.news_loading=false;strcpy(s_app.toast,"RSS alınamadı: bağlantı hatası");s_app.toast_until_ms=12000;refresh_news_list();snapshot(d,"news-error-native.ppm");assert(strstr(lv_label_get_text(w.detail),"RSS alınamadı"));
printf("PASS: exact firmware LVGL builders rendered; real RSS fixture, article scroll, measured audio queue, loading and error states. Not a physical device test.\\n");}
'''
Path(__file__).with_name('native.c').write_text(top)
