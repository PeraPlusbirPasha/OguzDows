"""Compile the exact production ring_emit against a deterministic fake ring.

rc89 contract (no memory-size change): whole chunks first, 512-byte slices
only under sustained pressure, and on the unchanged 5 s deadline the rest of
the chunk is dropped (counted) instead of tearing down the TLS stream.
Stop/abort paths stay fatal. Run: python3 cardputer/tests/radio_ring_host.py

rc90 refinement (same memory sizes): pressure slicing starts on the first
failed send (not after ~500 ms of whole-chunk retries), and a drop episode
closes only when a chunk is fully queued — partial progress inside one
episode no longer inflates the episode counter or repeats the log.
"""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / 'main/oguz_net.c').read_text()


def fn(name):
    m = re.search(r'^static (?:size_t|bool) ' + name + r'\([^;]*?\) \{', src, re.M)
    assert m, name
    start = m.start()
    p = src.index('{', start)
    depth, i = 1, p + 1
    while depth:
        if src[i] == '{':
            depth += 1
        elif src[i] == '}':
            depth -= 1
        i += 1
    return src[start:i]


head = r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define pdMS_TO_TICKS(x) (x)
#define pdTRUE 1
#define pdFAIL 0
typedef int BaseType_t;
typedef void *RingbufHandle_t;
typedef struct {
    RingbufHandle_t ring;
    bool abort;
    bool consumer_done;
} oguz_stream_session_t;
static const char *TAG = "ring_test";
static int log_count;
#define ESP_LOGW(...) do { log_count++; (void)TAG; } while (0)
static bool s_radio_abort;
static int64_t fake_now_us;
static int64_t esp_timer_get_time(void) { return fake_now_us; }
/* Fake BYTEBUF ring: a send is atomic (all-or-nothing), like FreeRTOS. */
static size_t fake_free, fake_cap = 12288, drain_per_fail;
static size_t fake_accepted, fake_calls, fake_max_slice;
static int64_t fake_first_accept_us = -1; /* rc90: ilk kabulun tick zamani */
static BaseType_t xRingbufferSend(RingbufHandle_t r, const void *d, size_t n, int ticks) {
    (void)r; (void)d; (void)ticks;
    fake_calls++;
    if (n > fake_max_slice) fake_max_slice = n;
    if (n <= fake_free) {
        if (fake_first_accept_us < 0) fake_first_accept_us = fake_now_us;
        fake_free -= n;
        fake_accepted += n;
        return pdTRUE;
    }
    fake_free += drain_per_fail;
    if (fake_free > fake_cap) fake_free = fake_cap;
    fake_now_us += 100000; /* the 100 ms send timeout expires */
    return pdFAIL;
}
'''

main = r'''
int main(void) {
    static uint8_t data[2048];
    memset(data, 0x5a, sizeof(data));
    oguz_stream_session_t session = { (RingbufHandle_t)1, false, false };

    /* 1) Boş halka: parça bölünmeden tek seferde gider (rc41 verimi). */
    fake_free = fake_cap; drain_per_fail = 0;
    fake_now_us = 0; fake_calls = 0; fake_accepted = 0; fake_max_slice = 0;
    assert(ring_emit(data, 1024, &session));
    assert(fake_calls == 1 && fake_max_slice == 1024 && fake_accepted == 1024);
    assert(s_radio_dropped_bytes == 0 && s_radio_drop_episodes == 0);

    /* 2) Baskı: ~500 ms sonra 512 baytlık dilimler; tüketici boşalttıkça
     *    hiçbir bayt düşmeden tamamı halkaya girer. */
    fake_free = 300; fake_cap = 12288; drain_per_fail = 200;
    fake_now_us = 0; fake_calls = 0; fake_accepted = 0; fake_max_slice = 0;
    assert(ring_emit(data, 1024, &session));
    assert(fake_accepted == 1024);
    assert(fake_max_slice == 1024); /* ilk denemeler bütün parçayla */
    assert(ring_emit_slice(1024, true) == 512);
    assert(ring_emit_slice(300, true) == 300);
    assert(ring_emit_slice(1024, false) == 1024);
    assert(s_radio_dropped_bytes == 0);

    /* 3) Halka hiç boşalmıyor: 5 sn üst sınırında kalan dilim DÜŞER ama
     *    dönüş "başarılı"dır; bağlantı kopmaz, sayaç işler, tek olay açılır. */
    fake_free = 0; drain_per_fail = 0;
    fake_now_us = 0; fake_accepted = 0;
    assert(ring_emit(data, 600, &session));
    assert(fake_accepted == 0);
    assert(s_radio_dropped_bytes == 600 && s_radio_drop_episodes == 1 && log_count == 1);
    assert(ring_emit(data, 600, &session));
    assert(s_radio_dropped_bytes == 1200 && s_radio_drop_episodes == 1 && log_count == 1);

    /* 4) Durdurma yolları katı: abort / tüketici bitti -> false (kopuş). */
    session.abort = true;
    assert(!ring_emit(data, 100, &session));
    session.abort = false; session.consumer_done = true;
    assert(!ring_emit(data, 100, &session));
    session.consumer_done = false;
    s_radio_abort = true;
    assert(!ring_emit(data, 100, &session));
    s_radio_abort = false;
    assert(s_radio_dropped_bytes == 1200); /* abort düşüş sayılmaz */

    /* 5) Başarılı gönderim olay bayrağını sıfırlar: sonraki düşüş yeni olay. */
    fake_free = fake_cap; drain_per_fail = 0; fake_now_us = 0;
    assert(ring_emit(data, 100, &session));
    fake_free = 0;
    assert(ring_emit(data, 100, &session));
    assert(s_radio_drop_episodes == 2 && s_radio_dropped_bytes == 1300);

    /* 6) rc90: onceki bolum ACIKken (scenario 5 sonu: ep=2, dropped=1300,
     * active=true, log=2) kismi ilerleme bolumu BOLMEZ; dusus ayni bolumden
     * sayilir. rc89 her basarili dilimde bayragi sifirladigindan ayni akis
     * ep=3 + ikinci log uretirdi. (Ayirt edici: reset yok.) */
    fake_free = 600; fake_cap = 12288; drain_per_fail = 0; fake_now_us = 0; fake_accepted = 0;
    assert(ring_emit(data, 1024, &session));
    assert(fake_accepted == 512);
    assert(s_radio_dropped_bytes == 1812 && s_radio_drop_episodes == 2 && log_count == 2);

    /* 7) rc90: baski ilk basarisizlikta dilimletir; ilk kabul 1 tick'te
     * (100 ms) olur. rc89 ~500 ms butun-parca beklerdi (500000 us). */
    s_radio_dropped_bytes = 0; s_radio_drop_episodes = 0; s_radio_drop_active = false; log_count = 0;
    fake_free = 512; drain_per_fail = 0; fake_now_us = 0; fake_accepted = 0; fake_first_accept_us = -1;
    assert(ring_emit(data, 1024, &session));
    assert(fake_first_accept_us == 100000);
    assert(fake_accepted == 512 && s_radio_dropped_bytes == 512 && s_radio_drop_episodes == 1);

    puts("PASS: ring_emit whole-then-sliced sends, 5s drop-not-disconnect, strict abort, rc90 single-episode + immediate slicing");
    return 0;
}
'''

body = fn('ring_emit_slice') + '\n' + fn('ring_emit') + '\n'
# Production globals live next to ring_emit in oguz_net.c; provide storage here.
body = body.replace('static unsigned s_radio_drop_episodes;', '')
prelude = ('#define RADIO_EMIT_SLICE_BYTES 512u\n'
           '#define RADIO_EMIT_SLICE_AFTER_US 500000\n'
           'static unsigned s_radio_drop_episodes;\n'
           'static size_t s_radio_dropped_bytes;\n'
           'static bool s_radio_drop_active;\n')
with tempfile.TemporaryDirectory() as tmp:
    src_path = Path(tmp) / 'ring_test.c'
    src_path.write_text(head + prelude + body + main)
    exe = Path(tmp) / 'ring_test'
    subprocess.run(['cc', '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                    str(src_path), '-o', str(exe)], check=True)
    out = subprocess.run([str(exe)], check=True, capture_output=True, text=True)
    print(out.stdout.strip())
