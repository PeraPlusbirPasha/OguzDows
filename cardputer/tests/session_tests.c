/* rc41 tek-görev oturum yöneticisi için ana bilgisayar sözleşme testi. */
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

    oguz_session_test_set_free(200000);
    assert(oguz_session_begin(OGUZ_SESSION_RADIO));
    assert(oguz_session_current() == OGUZ_SESSION_RADIO);
    assert(s_calls[OGUZ_SESSION_RADIO] == 0);  /* hedef oturum kapatılmaz */
    assert(s_calls[OGUZ_SESSION_KOPRU] == 1);
    assert(s_calls[OGUZ_SESSION_MEDIA] == 1);
    assert(s_calls[OGUZ_SESSION_NEWS] == 1);
    assert(oguz_session_last_conflicts() == 0);

    /* Yeni oturum açılınca radyo dahil herkes kapanır. */
    assert(oguz_session_begin(OGUZ_SESSION_NEWS));
    assert(s_calls[OGUZ_SESSION_RADIO] == 1);
    assert(oguz_session_last_conflicts() == 1);
    assert(oguz_session_current() == OGUZ_SESSION_NEWS);
    oguz_session_end(OGUZ_SESSION_RADIO); /* yanlış oturum kapatmaz */
    assert(oguz_session_current() == OGUZ_SESSION_NEWS);
    oguz_session_end(OGUZ_SESSION_NEWS);
    assert(oguz_session_current() == OGUZ_SESSION_NONE);

    /* Bellek bütçesi yetersizse hiçbir oturum açık kalmaz. */
    oguz_session_test_set_free(1000);
    assert(!oguz_session_begin(OGUZ_SESSION_KOPRU));
    assert(oguz_session_current() == OGUZ_SESSION_NONE);
    oguz_session_test_set_free(200000);
    assert(oguz_session_begin(OGUZ_SESSION_GAME)); /* bütçe 0 */
    assert(oguz_session_budget(OGUZ_SESSION_RADIO) > oguz_session_budget(OGUZ_SESSION_FILES));
    assert(oguz_session_name(OGUZ_SESSION_RADIO) && strcmp(oguz_session_name(OGUZ_SESSION_RADIO), "Radyo") == 0);
    assert(oguz_session_largest_free_block() == 200000);
    puts("PASS: rc41 oturum yöneticisi · tek görev, diğerlerini kapat, bellek kapısı, yanlış end güvenli");
    return 0;
}
