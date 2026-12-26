#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* OğuzDows 3.0 "Devrim" · Wi-Fi Acil Durum Dosya Sunucusu (OğuzKöprü Fallback)
 * OğuzKöprü erişilemediğinde Cardputer üzerinde hafif HTTP dosya yöneticisi başlatır.
 * Tarayıcıdan (OğuzDows, Android, macOS, Windows, Linux) SD kart / dahili depolama
 * üzerinde listeleme, yükleme, indirme, silme ve klasör oluşturma imkanı verir. */

#define OGUZ_FILESRV_DEFAULT_PORT 80 /* rc51: telefon problari 80'e gider; 8080 portal hic acilmiyordu */
#define OGUZ_FILESRV_DEFAULT_SSID "OguzDows-Cep"
#define OGUZ_FILESRV_ROOT_DIR     "/sdcard"
#define OGUZ_FILESRV_AP_IP        "192.168.4.1"

typedef struct {
    bool running;
    bool ap_mode;
    uint16_t port;
    char token[24];
    char ssid[32];
    char ap_password[24]; /* SoftAP parolasi; <8 karakter ise acik ag */
    char last_error[48];  /* son esp_err_to_name ozeti (ekran gostersin) */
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

/* Captive Portal: UDP/53 DNS yakalayici tum sorgulari 192.168.4.1'e yonlendirir.
 * Saf paket kurucu (host testli): gecerli standart sorguda QR=1 yaniti + tek
 * A kaydi (192.168.4.1) uretir; gecersize 0 doner. */
size_t oguz_filesrv_dns_handle_packet(const unsigned char *req, size_t req_len,
                                      unsigned char *resp, size_t resp_cap);

/* generate_204 / hotspot-detect.html / ncsi.txt gibi captive probe yollari. */
bool oguz_filesrv_is_captive_probe(const char *uri);

/* SoftAP gercekten acildi mi? (ekran durumu) */
bool oguz_filesrv_ap_active(void);
