"""Exercise the production pause/status functions; not a physical speaker test."""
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


class AudioPauseTests(unittest.TestCase):
    def test_decoded_progress_cannot_clear_pause_and_resume_preserves_stream(self):
        source = (ROOT / 'cardputer/main/oguz_audio.c').read_text()
        current = function_body(source, 'current_mode')
        wait = function_body(source, 'wait_if_paused')
        publish = function_body(source, 'publish_playback_progress')
        start = source.index('void oguz_audio_pause_toggle(void)')
        brace = source.index('{', start)
        end = brace + 1
        depth = 1
        while depth:
            depth += (source[end] == '{') - (source[end] == '}')
            end += 1
        toggle = source[start:end]
        self.assertIn('wait_if_paused();', function_body(source, 'write_stereo_frames'))
        harness = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef enum {OGUZ_AUDIO_IDLE=0,OGUZ_AUDIO_TONE=1,OGUZ_AUDIO_PLAYING=2,
              OGUZ_AUDIO_PAUSED=3,OGUZ_AUDIO_STREAMING=4,OGUZ_AUDIO_RECORDING=5} oguz_audio_mode_t;
typedef struct {oguz_audio_mode_t mode;uint32_t sample_rate,elapsed_ms,duration_ms,recorded_bytes;
                uint16_t channels;uint8_t volume;bool codec_present;} oguz_audio_status_t;
static oguz_audio_status_t s_status;
static int s_lock,delays;
static bool s_abort;
#define taskENTER_CRITICAL(x) ((void)(x))
#define taskEXIT_CRITICAL(x) ((void)(x))
#define pdMS_TO_TICKS(x) (x)
static void vTaskDelay(int n){assert(n==40);if(++delays==2)s_status.mode=OGUZ_AUDIO_PLAYING;}
''' + current + '\n' + wait + '\n' + publish + '\n' + toggle + r'''
int main(void){
 s_status.mode=OGUZ_AUDIO_PLAYING;
 publish_playback_progress(OGUZ_AUDIO_PLAYING,44100,2,100);
 oguz_audio_pause_toggle();assert(s_status.mode==OGUZ_AUDIO_PAUSED);
 for(unsigned i=0;i<250;i++){
  publish_playback_progress(OGUZ_AUDIO_PLAYING,44100,2,100+i);
  assert(s_status.mode==OGUZ_AUDIO_PAUSED&&s_status.elapsed_ms==100+i);
 }
 delays=0;wait_if_paused();assert(delays==2&&s_status.mode==OGUZ_AUDIO_PLAYING);
 oguz_audio_pause_toggle();assert(s_status.mode==OGUZ_AUDIO_PAUSED);
 publish_playback_progress(OGUZ_AUDIO_STREAMING,48000,2,500);
 assert(s_status.mode==OGUZ_AUDIO_PAUSED&&s_status.sample_rate==48000);
 oguz_audio_pause_toggle();assert(s_status.mode==OGUZ_AUDIO_PLAYING);
 publish_playback_progress(OGUZ_AUDIO_STREAMING,48000,2,501);
 assert(s_status.mode==OGUZ_AUDIO_STREAMING&&s_status.elapsed_ms==501);
 s_abort=true;s_status.mode=OGUZ_AUDIO_PAUSED;delays=0;wait_if_paused();assert(delays==0);
 puts("PASS: exact production decoder progress preserves pause; resume and stop are not overwritten");
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            (path / 'test.c').write_text(harness)
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-no-pie', str(path / 'test.c'),
                            '-o', str(path / 'test')], check=True)
            subprocess.run([str(path / 'test')], check=True, capture_output=True)


if __name__ == '__main__':
    unittest.main()
