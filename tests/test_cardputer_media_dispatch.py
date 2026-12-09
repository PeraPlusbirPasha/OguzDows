"""Exercise exact LVGL media dispatch/request/poll bodies with fake audio/network.
No speaker, SD decoder or physical playback acceptance is claimed.
"""
import subprocess
import tempfile
import unittest
from pathlib import Path
from support import ROOT

def body_function(source,name):
    a=source.rfind('static ',0,source.index(name+'('))
    brace=source.index('{',a);depth=1;b=brace+1
    while depth:
        depth+=(source[b]=='{')-(source[b]=='}');b+=1
    return source[a:b]

class MediaDispatchTests(unittest.TestCase):
    def test_real_selection_dispatch_defers_and_retains_exact_file(self):
        source=(ROOT/'cardputer/main/oguz_lvgl.c').read_text()
        request=body_function(source,'request_local_audio')
        a=source.index('            case OGUZ_ACTION_MEDIA_OPEN:');b=source.index('            case OGUZ_ACTION_FILES_LIST:',a)
        cases=source[a:b]
        a=source.index('        if(s_pending_file) {');b=source.index('        if(s_pending_station>=0)',a)
        poll=source[a:b]
        c=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oguz_shell.h"
#define ESP_OK 0
#define OGUZ_AUDIO_IDLE 0
#define OGUZ_AUDIO_PLAYING 2
#define OGUZ_AUDIO_STREAMING 4
#define OGUZ_AUDIO_PAUSED 3
#define OGUZ_NET_JOB_NONE 0
typedef int esp_err_t;
typedef struct{int mode;}oguz_audio_status_t;
typedef struct{int job;}oguz_net_status_t;
static struct{oguz_shell_state_t shell;struct{char path[160];}audio[4];unsigned audio_count;char media_path[160];bool file_player;}s_app;
static bool s_pending_file;static int s_pending_station,play_calls,pause_calls,stop_calls,net_job,audio_mode;
static int64_t s_file_deadline;static char played[160];
static int64_t now_ms(void){return 1000;}
static void copy_str(char*d,size_t n,const char*s){snprintf(d,n,"%s",s);}
static void show_toast(const char*s){(void)s;}
static void oguz_net_stop_radio(void){stop_calls++;}
static void oguz_net_get_status(oguz_net_status_t*s){s->job=net_job;}
static void oguz_audio_get_status(oguz_audio_status_t*s){s->mode=audio_mode;}
static void oguz_audio_pause_toggle(void){pause_calls++;}
static esp_err_t oguz_audio_play_file(const char*p){play_calls++;strcpy(played,p);return ESP_OK;}
'''+request+'\nstatic void dispatch(oguz_shell_action_t action){switch(action){\n'+cases+'default:break;}}\nstatic void poll(int64_t ms){\n'+poll+'}\n'+r'''
int main(void){
 oguz_shell_init(&s_app.shell,OGUZ_THEME_NIGHT);oguz_shell_enter_page(&s_app.shell,OGUZ_SHELL_MEDIA);
 s_app.audio_count=2;s_app.shell.list_count=4;s_app.shell.cursor=3;
 strcpy(s_app.audio[0].path,"/sdcard/ilk.mp3");strcpy(s_app.audio[1].path,"/sdcard/music/Türkçe ikinci.wav");
 oguz_shell_handle_key(&s_app.shell,OGUZ_SHELL_KEY_ENTER);
 assert(s_app.shell.view==OGUZ_VIEW_PLAYER);
 dispatch(oguz_shell_take_action(&s_app.shell));
 assert(s_pending_file&&stop_calls==1&&play_calls==0&&pause_calls==0);
 assert(!strcmp(s_app.media_path,s_app.audio[1].path));
 net_job=1;audio_mode=OGUZ_AUDIO_IDLE;poll(1001);assert(play_calls==0);
 net_job=0;audio_mode=OGUZ_AUDIO_PLAYING;poll(1002);assert(play_calls==0);
 audio_mode=OGUZ_AUDIO_IDLE;poll(1003);assert(play_calls==1&&!s_pending_file);
 assert(!strcmp(played,s_app.audio[1].path));
 audio_mode=OGUZ_AUDIO_PLAYING;dispatch(OGUZ_ACTION_MEDIA_PLAY);assert(pause_calls==1);
 audio_mode=OGUZ_AUDIO_IDLE;dispatch(OGUZ_ACTION_MEDIA_PLAY);assert(s_app.media_path[0]);poll(1004);
 assert(play_calls==2&&!strcmp(played,s_app.audio[1].path));
 s_app.shell.cursor=2;dispatch(OGUZ_ACTION_MEDIA_OPEN);poll(1005);
 assert(play_calls==3&&!strcmp(played,s_app.audio[0].path));
 dispatch(OGUZ_ACTION_MEDIA_OPEN);s_app.shell.view=OGUZ_VIEW_ROOT;poll(1006);assert(!s_pending_file&&play_calls==3);
 puts("PASS: actual shell + exact media dispatch + radio/audio idle fence + replay + cancellation");
}
'''
        with tempfile.TemporaryDirectory() as temp:
            p=Path(temp);(p/'test.c').write_text(c)
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(ROOT/'cardputer/main/include'),str(p/'test.c'),str(ROOT/'cardputer/main/oguz_shell.c'),'-o',str(p/'test')],check=True)
            subprocess.run([str(p/'test')],check=True,capture_output=True)
