"""Exercise exact LVGL browser-TXT open/save/return functions with fake SD."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path
from support import ROOT


def function_body(source, name):
    match = re.search(r'static\b[^;{}]*\b' + re.escape(name) + r'\s*\([^;{}]*\)\s*\{', source)
    assert match, name
    end = match.end()
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[match.start():end]


class BrowserNoteTests(unittest.TestCase):
    def test_txt_opens_at_start_saves_same_file_and_returns_to_browser(self):
        source = (ROOT / 'cardputer/main/oguz_lvgl.c').read_text()
        save = function_body(source, 'save_current_note')
        open_text = function_body(source, 'open_browser_text')
        leave = function_body(source, 'leave_browser_note')
        nav = source[source.index('static void navigate('):source.index('static void process_key(')]
        self.assertIn('prev_view==OGUZ_VIEW_NOTE_EDIT && s_app.note_browser_return', nav)
        harness = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oguz_shell.h"
#include "oguz_path.h"
#include "oguz_textbuf.h"
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_STATE 259
#define OGUZ_STORAGE_PATH_BYTES 160
typedef int esp_err_t;
static char s_note_storage[2048];
static struct {oguz_shell_state_t shell;oguz_textbuf_t note_buf;char note_name[48];
  char note_path[160];bool note_browser_return,note_modified;uint8_t note_top_line;}s_app;
static int read_fail,save_fail,refreshes,rebuilds,save_note_calls;
static char saved[2048];
static void copy_str(char*d,size_t n,const char*s){snprintf(d,n,"%s",s);}
static void show_toast(const char*s){(void)s;}
static void refresh_browser(void){refreshes++;}
static void rebuild_screen(void){rebuilds++;}
static esp_err_t oguz_storage_read_text(const char*p,char*out,size_t cap,size_t*got){
 if(read_fail||strcmp(p,"/sdcard/oguz/notlar/not.txt"))return ESP_FAIL;
 const char text[]="Birinci satır\nİkinci satır";snprintf(out,cap,"%s",text);*got=strlen(out);return ESP_OK;
}
static esp_err_t oguz_storage_save_text(const char*p,const char*text,size_t len){
 if(save_fail||strcmp(p,"/sdcard/oguz/notlar/not.txt"))return ESP_FAIL;
 assert(len<sizeof(saved));memcpy(saved,text,len);saved[len]=0;return ESP_OK;
}
static esp_err_t oguz_storage_save_note(const char*n,const char*t,size_t len,char*p,size_t c){
 (void)n;(void)t;(void)len;(void)p;(void)c;save_note_calls++;return ESP_FAIL;
}
''' + save + '\n' + open_text + '\n' + leave + r'''
int main(void){
 const char *path="/sdcard/oguz/notlar/not.txt";
 s_app.shell.view=OGUZ_VIEW_FILES;s_app.shell.sd_mounted=true;
 assert(open_browser_text(path));assert(s_app.shell.view==OGUZ_VIEW_NOTE_EDIT);
 assert(!strcmp(s_app.note_path,path)&&s_app.note_browser_return&&!s_app.note_modified);
 assert(s_app.note_buf.cursor==0&&s_app.note_top_line==0&&s_app.note_buf.length==strlen("Birinci satır\nİkinci satır"));
 assert(!strcmp(s_app.note_name,"not.txt"));
 s_app.note_modified=true;save_fail=1;leave_browser_note();
 assert(s_app.shell.view==OGUZ_VIEW_NOTE_EDIT&&s_app.note_modified&&!refreshes&&!rebuilds);
 save_fail=0;leave_browser_note();
 assert(s_app.shell.view==OGUZ_VIEW_FILES&&!s_app.note_browser_return&&!s_app.note_path[0]);
 assert(!strcmp(saved,"Birinci satır\nİkinci satır")&&!save_note_calls&&refreshes==1&&rebuilds==1);
 read_fail=1;s_app.shell.view=OGUZ_VIEW_FILES;
 assert(!open_browser_text(path)&&s_app.shell.view==OGUZ_VIEW_FILES);
 puts("PASS: exact production TXT open at start + same-path save + failure retention + browser return");
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            (path / 'test.c').write_text(harness)
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-no-pie',
                            '-I' + str(ROOT / 'cardputer/main/include'), str(path / 'test.c'),
                            str(ROOT / 'cardputer/main/oguz_path.c'),
                            str(ROOT / 'cardputer/main/oguz_textbuf.c'),
                            '-o', str(path / 'test')], check=True)
            subprocess.run([str(path / 'test')], check=True, capture_output=True)


if __name__ == '__main__':
    unittest.main()
