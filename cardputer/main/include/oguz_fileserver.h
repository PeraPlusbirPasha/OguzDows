#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* OğuzDows 3.0 "Devrim" · Wi-Fi Acil Durum Dosya Sunucusu (OğuzKöprü Fallback)
 * OğuzKöprü erişilemediğinde Cardputer üzerinde hafif HTTP dosya yöneticisi başlatır.
 * Tarayıcıdan (OğuzDows, Android, macOS, Windows, Linux) SD kart / dahili depolama
 * üzerinde listeleme, yükleme, indirme, silme ve klasör oluşturma imkanı verir. */

#define OGUZ_FILESRV_DEFAULT_PORT 8080
#define OGUZ_FILESRV_DEFAULT_SSID "OguzDows-FileServer"
#define OGUZ_FILESRV_ROOT_DIR     "/sdcard"

typedef struct {
    bool running;
    bool ap_mode;
    uint16_t port;
    char token[24];
    char ssid[32];
} oguz_filesrv_cfg_t;

/* Güvenli yol doğrulama: path traversal ("..") ve kök dışı erişimi engeller. */
bool oguz_filesrv_safe_path(const char *rel_path, char *out_abs, size_t cap);

/* İsteğe bağlı token doğrulaması (token boşsa herkese açık LAN erişimi). */
bool oguz_filesrv_check_token(const char *expected, const char *provided);

/* Mobil uyumlu (responsive) HTML dosya yöneticisi arayüzünü Flash .rodata'dan döndürür. */
const char *oguz_filesrv_index_html(void);

/* Sunucu başlatma / durdurma (ESP-IDF esp_http_server veya host stub). */
bool oguz_filesrv_start(const oguz_filesrv_cfg_t *cfg);
void oguz_filesrv_stop(void);
bool oguz_filesrv_is_running(void);
