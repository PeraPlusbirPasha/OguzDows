#include "oguz_session.h"

#include <string.h>

#ifndef OGUZ_SESSION_HOST_TEST
#include "esp_heap_caps.h"
#endif

/* En büyük bitişik blok için asgari istekler. Bunlar toplam heap değil,
 * mbedTLS/AAC/FATFS'ın tek parça istediği bloklardır. */
static const size_t BUDGETS[OGUZ_SESSION_COUNT] = {
    0,       /* NONE   */
    4096,    /* FILES  */
    8192,    /* MEDIA  */
    45000,   /* RADIO  */
    40000,   /* NEWS   */
    40000,   /* KOPRU  */
    8192,    /* RECORDER */
    12000,   /* WIFI   */
    0,       /* GAME   */
    0,       /* DIAG   */
};

static const char *const NAMES[OGUZ_SESSION_COUNT] = {
    "Boşta", "Dosyalar", "Medya", "Radyo", "Haber", "Köprü",
    "Kayıt", "Wi-Fi", "Oyun", "Tanılama",
};

static oguz_session_stop_fn s_stops[OGUZ_SESSION_COUNT];
static oguz_session_kind_t s_current = OGUZ_SESSION_NONE;
static uint32_t s_conflicts;
#ifdef OGUZ_SESSION_HOST_TEST
static size_t s_test_free = 200000;
void oguz_session_test_set_free(size_t bytes) { s_test_free = bytes; }
size_t oguz_session_largest_free_block(void) { return s_test_free; }
#else
size_t oguz_session_largest_free_block(void) {
    return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}
#endif

void oguz_session_register_stop(oguz_session_kind_t kind, oguz_session_stop_fn fn) {
    if (kind > OGUZ_SESSION_NONE && kind < OGUZ_SESSION_COUNT) s_stops[kind] = fn;
}

bool oguz_session_begin(oguz_session_kind_t kind) {
    if (kind <= OGUZ_SESSION_NONE || kind >= OGUZ_SESSION_COUNT) return false;
    const oguz_session_kind_t previous = s_current;
    s_conflicts = (previous != OGUZ_SESSION_NONE && previous != kind) ? 1u : 0u;
    /* Aynı oturum yeniden başlatılsa bile diğerleri kapalı kalmaya devam eder. */
    for (int i = 1; i < OGUZ_SESSION_COUNT; ++i) {
        if (i == (int)kind || !s_stops[i]) continue;
        s_stops[i]();
    }
    s_current = OGUZ_SESSION_NONE;
    if (BUDGETS[kind] && oguz_session_largest_free_block() < BUDGETS[kind]) return false;
    s_current = kind;
    return true;
}

void oguz_session_end(oguz_session_kind_t kind) {
    if (kind == s_current) s_current = OGUZ_SESSION_NONE;
}

oguz_session_kind_t oguz_session_current(void) { return s_current; }

const char *oguz_session_name(oguz_session_kind_t kind) {
    return kind < OGUZ_SESSION_COUNT ? NAMES[kind] : "?";
}

size_t oguz_session_budget(oguz_session_kind_t kind) {
    return kind < OGUZ_SESSION_COUNT ? BUDGETS[kind] : 0;
}

uint32_t oguz_session_last_conflicts(void) { return s_conflicts; }
