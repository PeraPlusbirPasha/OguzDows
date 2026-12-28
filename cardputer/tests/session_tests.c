/* rc41 tek-görev oturum yöneticisi için ana bilgisayar sözleşme testi.
 * Bütçelerin azaltılmadığını ve iki bağımsız bellek koşulunu doğrular. */
#include "oguz_session.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static int s_calls[OGUZ_SESSION_COUNT];
#define DEFSTOP(name) static void stop_##name(void) { ++s_calls[OGUZ_SESSION_##name]; }
DEFSTOP(FILES)
DEFSTOP(MEDIA)
DEFSTOP(RADIO)
DEFSTOP(NEWS)
DEFSTOP(KOPRU)
DEFSTOP(RECORDER)
DEFSTOP(WIFI)
DEFSTOP(GAME)
DEFSTOP(DIAG)

int main(void) {
    oguz_session_register_stop(OGUZ_SESSION_FILES, stop_FILES);
    oguz_session_register_stop(OGUZ_SESSION_MEDIA, stop_MEDIA);
    oguz_session_register_stop(OGUZ_SESSION_RADIO, stop_RADIO);
    oguz_session_register_stop(OGUZ_SESSION_NEWS, stop_NEWS);
    oguz_session_register_stop(OGUZ_SESSION_KOPRU, stop_KOPRU);
    oguz_session_register_stop(OGUZ_SESSION_RECORDER, stop_RECORDER);
    oguz_session_register_stop(OGUZ_SESSION_WIFI, stop_WIFI);
    oguz_session_register_stop(OGUZ_SESSION_GAME, stop_GAME);
    oguz_session_register_stop(OGUZ_SESSION_DIAG, stop_DIAG);

    assert(oguz_session_current() == OGUZ_SESSION_NONE);
    assert(!oguz_session_begin(OGUZ_SESSION_NONE));
    assert(!oguz_session_begin(OGUZ_SESSION_COUNT));

    /* Orijinal bütçeler korundu; üstüne 8 KiB rezerv ve blok kontrolü geldi. */
    assert(oguz_session_budget(OGUZ_SESSION_FILES) == 4096u);
    assert(oguz_session_budget(OGUZ_SESSION_MEDIA) == 8192u);
    assert(oguz_session_budget(OGUZ_SESSION_RADIO) == 16384u);
    assert(oguz_session_budget(OGUZ_SESSION_NEWS) == 16384u);
    assert(oguz_session_budget(OGUZ_SESSION_KOPRU) == 12288u);
    assert(oguz_session_budget(OGUZ_SESSION_RECORDER) == 4096u);
    assert(oguz_session_budget(OGUZ_SESSION_WIFI) == 8192u);
    assert(oguz_session_reserve() == 4096u);
    assert(oguz_session_required(OGUZ_SESSION_RADIO) == 16384u + 4096u);
    assert(oguz_session_required(OGUZ_SESSION_GAME) == 0u);
    assert(oguz_session_min_block(OGUZ_SESSION_RADIO) == 8192u);
    assert(oguz_session_min_block(OGUZ_SESSION_FILES) == 4096u);
    assert(oguz_session_budget(OGUZ_SESSION_RADIO) > oguz_session_budget(OGUZ_SESSION_FILES));

    oguz_session_test_set_free(200000);
    assert(oguz_session_begin(OGUZ_SESSION_RADIO));
    assert(oguz_session_current() == OGUZ_SESSION_RADIO);
    assert(s_calls[OGUZ_SESSION_RADIO] == 0);  /* hedef oturum kapatılmaz */
    assert(s_calls[OGUZ_SESSION_KOPRU] == 1);
    assert(s_calls[OGUZ_SESSION_MEDIA] == 1);
    assert(s_calls[OGUZ_SESSION_NEWS] == 1);
    assert(oguz_session_last_conflicts() == 0);
    assert(oguz_session_last_available() == 200000u);
    assert(oguz_session_last_largest() == 200000u);
    assert(oguz_session_last_required() == 16384u + 4096u); /* rc66: RADIO bütçesi 16384 */

    /* Yeni oturum açılınca radyo dahil herkes kapanır. */
    assert(oguz_session_begin(OGUZ_SESSION_NEWS));
    assert(s_calls[OGUZ_SESSION_RADIO] == 1);
    assert(oguz_session_last_conflicts() == 1);
    assert(oguz_session_current() == OGUZ_SESSION_NEWS);
    oguz_session_end(OGUZ_SESSION_RADIO); /* yanlış oturum kapatmaz */
    assert(oguz_session_current() == OGUZ_SESSION_NEWS);
    oguz_session_end(OGUZ_SESSION_NEWS);
    assert(oguz_session_current() == OGUZ_SESSION_NONE);

    /* Parçalı heap: toplam bol olsa bile tek blok yetersizse reddedilir. */
    oguz_session_test_set_free(1000);
    oguz_session_test_set_total_free(200000);
    assert(!oguz_session_begin(OGUZ_SESSION_KOPRU));
    assert(oguz_session_current() == OGUZ_SESSION_NONE);
    assert(oguz_session_last_available() == 200000u);
    assert(oguz_session_last_largest() == 1000u);

    /* Toplam yetersizse büyük tek blok kurtarmaz; eski yanlış ölçü burada
     * yanlışlıkla izin verirdi. */
    oguz_session_test_set_free(200000);
    oguz_session_test_set_total_free(1000);
    assert(!oguz_session_begin(OGUZ_SESSION_KOPRU));
    assert(oguz_session_current() == OGUZ_SESSION_NONE);
    assert(oguz_session_last_available() == 1000u);
    assert(oguz_session_last_largest() == 200000u);

    oguz_session_test_set_free(200000);
    assert(oguz_session_begin(OGUZ_SESSION_GAME)); /* bütçe 0 */
    assert(oguz_session_name(OGUZ_SESSION_RADIO) && strcmp(oguz_session_name(OGUZ_SESSION_RADIO), "Radyo") == 0);
    assert(oguz_session_largest_free_block() == 200000);
    assert(oguz_session_free_heap() == 200000);
    puts("PASS: rc41 oturum yöneticisi · bütçeler maximum, toplam + bitişik blok çift kapısı, yanlış end güvenli");
    return 0;
}
