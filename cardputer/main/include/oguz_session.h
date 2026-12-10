#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * rc41 · tek-görev oturum yöneticisi.
 *
 * Cardputer ADV'de PSRAM yok: aynı anda radyo TLS + AAC arena + Köprü TLS
 * sunucusu + RSS CA paketi + SD/FATFS açık kalırsa en büyük boş heap bloğu
 * küçülür ve işler "sessizce" başarısız olur. Bu modül her kullanıcı işlemini
 * tek bir oturum olarak ele alır: yeni bir oturum başlarken diğer bütün
 * oturumların kayıtlı stop fonksiyonları çağrılır, ardından o iş için gereken
 * en küçük bitişik bellek bloğu doğrulanır.
 */
typedef enum {
    OGUZ_SESSION_NONE = 0,
    OGUZ_SESSION_FILES,     /* SD dosya yöneticisi */
    OGUZ_SESSION_MEDIA,     /* SD MP3/WAV oynatma */
    OGUZ_SESSION_RADIO,     /* canlı akış */
    OGUZ_SESSION_NEWS,      /* RSS */
    OGUZ_SESSION_KOPRU,     /* OğuzKöprü TLS uç noktası */
    OGUZ_SESSION_RECORDER,  /* mikrofon -> WAV */
    OGUZ_SESSION_WIFI,      /* tarama / bağlanma / NTP */
    OGUZ_SESSION_GAME,
    OGUZ_SESSION_DIAG,
    OGUZ_SESSION_COUNT
} oguz_session_kind_t;

typedef void (*oguz_session_stop_fn)(void);

/* Her oturum için "kapat" fonksiyonunu UI kaydeder (yalnızca UI görevinden). */
void oguz_session_register_stop(oguz_session_kind_t kind, oguz_session_stop_fn fn);

/* Bütün diğer oturumları kapatır, bellek bütçesini doğrular, oturumu açar.
 * false: bellek yetersiz; hiçbir oturum açık kalmaz. */
bool oguz_session_begin(oguz_session_kind_t kind);
void oguz_session_end(oguz_session_kind_t kind);
oguz_session_kind_t oguz_session_current(void);
const char *oguz_session_name(oguz_session_kind_t kind);
size_t oguz_session_budget(oguz_session_kind_t kind);
size_t oguz_session_largest_free_block(void);
/* Son begin() çağrısında yerini alan, gerçekten açık oturum sayısı (0/1). */
uint32_t oguz_session_last_conflicts(void);

#ifdef OGUZ_SESSION_HOST_TEST
void oguz_session_test_set_free(size_t bytes);
#endif
