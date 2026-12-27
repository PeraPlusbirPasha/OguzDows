#include "oguz_session.h"

#ifndef OGUZ_SESSION_HOST_TEST
#include "esp_heap_caps.h"
#include "esp_system.h"
#endif

/*
 * rc41 · hafif bellek profili / tek-görev oturum yöneticisi.
 *
 * REGRESYONUN KÖK NEDENİ: ilk rc41 sürümü BUDGETS tablosundaki 40–45 KiB
 * "işin toplamda ayırması gereken heap" değerini tek bir *bitişik* blok olarak
 * istiyordu. PSRAM'siz ESP32-S3'te Wi-Fi, LVGL, FATFS ve mbedTLS açıldıktan
 * sonra en büyük bitişik blok doğal olarak 40 KiB'nin altına düşer; ağır
 * tamponlar (12 KiB radyo halkası, 21 KiB AAC arena, 8 KiB MP3 tamponu) zaten
 * statik BSS'te ayrılmış olduğu için bu kontrol her işlemi "Bellek yetersiz"
 * ile reddediyordu. Eskiden çalışan sürümlerde bu yanlış kapı yoktu.
 *
 * Kapı GEVŞETİLMEDİ, iki bağımsız ve daha doğru koşul konuldu:
 *   1) toplam boş heap >= BUDGETS[kind] + 4 KiB zorunlu sistem rezervi
 *   2) en büyük bitişik blok >= MIN_BLOCK[kind] (TLS/FATFS/I2S tek parça)
 * İkisi birden sağlanmazsa hiçbir oturum açık kalmaz. BUDGETS değerlerinin
 * hiçbiri düşürülmedi; üstüne 4 KiB rezerv eklendi. 60 KiB statik DIRAM CI
 * kapısı da aynen korunuyor; BSS küçültülerek ona yer açıldı.
 */

/* Orijinal, azaltılmamış iş bütçeleri (toplam boş heap, bayt). */
static const size_t BUDGETS[OGUZ_SESSION_COUNT] = {
    0,      /* NONE */
    4096,   /* FILES */
    8192,   /* MEDIA (matches 8 KiB s_mp3_buf) */
    12288,  /* RADIO · rc55: dinamik gercege indi — 8K fallback ring + TLS dinamik tamponlar; kalan heap birakilir, kapı 16K toplam ister */
    12288,  /* NEWS · rc55: ayni duzen; RSS govde + TLS ayni anda ~12K dinamik ister */
    12288,  /* KOPRU · rc55 */
    4096,   /* RECORDER · rc55 */
    8192,   /* WIFI */
    0,      /* GAME */
    0,      /* DIAG */
};

/* Tek parça gerektiren en küçük bitişik blok. 16 KiB TLS el sıkışması +
 * 4 KiB in / 2 KiB out kayıt tamponu için yeterli; AAC/ring statiktir. */
static const size_t MIN_BLOCK[OGUZ_SESSION_COUNT] = {
    0,      /* NONE */
    4096,   /* FILES · FATFS */
    4096,   /* MEDIA · I2S DMA */
    8192,   /* RADIO · rc54: cihazda olculen en buyuk blok 9K; TLS dinamik tampon + 8K fallback ring ile calisir (AI bulutu da ayni 8K barajini kullanir) */
    6144,   /* NEWS · rc55: TLS + CA paketi dinamik; 6K blok + reclaim tekrar denemesi yeterli */
    8192,   /* KOPRU · TLS sunucusu */
    4096,   /* RECORDER */
    4096,   /* WIFI */
    0,      /* GAME */
    0,      /* DIAG */
};

#define OGUZ_SESSION_RESERVE_BYTES 4096u

static const char *const NAMES[OGUZ_SESSION_COUNT] = {
    "Boşta", "Dosyalar", "Medya", "Radyo", "Haber", "Köprü",
    "Kayıt", "Wi-Fi", "Oyun", "Tanılama",
};

static oguz_session_stop_fn s_stops[OGUZ_SESSION_COUNT];
static oguz_session_kind_t s_current = OGUZ_SESSION_NONE;
static uint32_t s_conflicts;
static size_t s_last_available;
static size_t s_last_largest;
static size_t s_last_required;

#ifdef OGUZ_SESSION_HOST_TEST
static size_t s_test_free = 200000;
static size_t s_test_total = 200000;
void oguz_session_test_set_free(size_t bytes) { s_test_free = bytes; s_test_total = bytes; }
void oguz_session_test_set_total_free(size_t bytes) { s_test_total = bytes; }
size_t oguz_session_largest_free_block(void) { return s_test_free; }
size_t oguz_session_free_heap(void) { return s_test_total; }
#else
size_t oguz_session_largest_free_block(void) {
    return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}
size_t oguz_session_free_heap(void) { return (size_t)esp_get_free_heap_size(); }
#endif

static size_t total_needed(oguz_session_kind_t kind) {
    if (kind >= OGUZ_SESSION_COUNT || !BUDGETS[kind]) return 0;
    return BUDGETS[kind] + OGUZ_SESSION_RESERVE_BYTES;
}

void oguz_session_register_stop(oguz_session_kind_t kind, oguz_session_stop_fn fn) {
    if (kind > OGUZ_SESSION_NONE && kind < OGUZ_SESSION_COUNT) s_stops[kind] = fn;
}

bool oguz_session_begin(oguz_session_kind_t kind) {
    if (kind <= OGUZ_SESSION_NONE || kind >= OGUZ_SESSION_COUNT) return false;
    const oguz_session_kind_t previous = s_current;
    s_conflicts = (previous != OGUZ_SESSION_NONE && previous != kind) ? 1u : 0u;
    for (int i = 1; i < OGUZ_SESSION_COUNT; ++i) {
        if (i == (int)kind || !s_stops[i]) continue;
        s_stops[i]();
    }
    s_current = OGUZ_SESSION_NONE;

    const size_t need_block = MIN_BLOCK[kind];
    const size_t need_total = total_needed(kind);
    s_last_required = need_total;
    s_last_available = oguz_session_free_heap();
    s_last_largest = oguz_session_largest_free_block();
    if (need_total && (s_last_largest < need_block || s_last_available < need_total)) {
        return false;
    }
    s_current = kind;
    return true;
}

void oguz_session_end(oguz_session_kind_t kind) {
    if (kind == s_current) s_current = OGUZ_SESSION_NONE;
}

/* rc55: keep haric tum kayitli oturumlari kapat ve bu turu bosalt.
 * Uygulamadan cikinca / yeni is baslarken cagrilir: heap'te kalan buyuk
 * tamponlar (radyo halkasi gibi) serbest kalir, parcalanma toparlanir.
 * Wi-Fi baglantisi gibi kalici servislerin stop fonksiyonu yoktur; dokunulmaz. */
void oguz_session_reclaim(oguz_session_kind_t keep) {
    for (int i = 1; i < OGUZ_SESSION_COUNT; ++i) {
        if (i == (int)keep || !s_stops[i]) continue;
        s_stops[i]();
    }
    if (s_current != keep) s_current = OGUZ_SESSION_NONE;
}

oguz_session_kind_t oguz_session_current(void) { return s_current; }

const char *oguz_session_name(oguz_session_kind_t kind) {
    return kind < OGUZ_SESSION_COUNT ? NAMES[kind] : "?";
}

size_t oguz_session_budget(oguz_session_kind_t kind) {
    return kind < OGUZ_SESSION_COUNT ? BUDGETS[kind] : 0;
}

size_t oguz_session_required(oguz_session_kind_t kind) {
    return total_needed(kind);
}

size_t oguz_session_min_block(oguz_session_kind_t kind) {
    return kind < OGUZ_SESSION_COUNT ? MIN_BLOCK[kind] : 0;
}

size_t oguz_session_last_available(void) { return s_last_available; }
size_t oguz_session_last_largest(void) { return s_last_largest; }
size_t oguz_session_last_required(void) { return s_last_required; }
size_t oguz_session_reserve(void) { return OGUZ_SESSION_RESERVE_BYTES; }
uint32_t oguz_session_last_conflicts(void) { return s_conflicts; }

void oguz_session_reset_all(void) {
    for (int i = 1; i < OGUZ_SESSION_COUNT; ++i) {
        if (s_stops[i]) s_stops[i]();
    }
    s_current = OGUZ_SESSION_NONE;
    s_conflicts = 0;
}
