#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * rc50 · Captive portal (TLauncher benzeri "bağlanınca site açılır" akışı).
 *
 * Cihaz kendi Wi-Fi ağını (SoftAP) açar; bağlanan telefon/bilgisayar hangi
 * adresi isterse istesin DNS yanıtı 192.168.4.1'e gider, port 80'deki tüm
 * istekler portal sayfasına (veya /files ise :8080 dosya sunucusuna) yönlenir.
 * Android /generate_204, Apple /hotspot-detect.html, Windows /connecttest.txt
 * gibi yakalama adresleri de 302 ile portala çekilir.
 *
 * Saf politika fonksiyonları host testlerinde donanımsız çalışır; soket/httpd
 * kısmı yalnız ESP_PLATFORM altında derlenir.
 */
#define OGUZ_PORTAL_SSID      "OguzDows-Cep"
#define OGUZ_PORTAL_PASS      "oguzdows"
#define OGUZ_PORTAL_IP        "192.168.4.1"
#define OGUZ_PORTAL_HTTP_PORT 80u
#define OGUZ_PORTAL_FILES_PORT 8080u

typedef enum {
    OGUZ_PORTAL_ROUTE_PORTAL = 0,  /* "/" → portal sayfası */
    OGUZ_PORTAL_ROUTE_REDIRECT,    /* diğer tüm yollar → 302 http://192.168.4.1/ */
    OGUZ_PORTAL_ROUTE_FILESRV,     /* "/files" → 302 http://192.168.4.1:8080/ */
} oguz_portal_route_t;

/* İstek yolu (sorgu dizesi olmadan, ör. "/generate_204") için yönlendirme kararı. */
oguz_portal_route_t oguz_portal_route_request(const char *path);

/* DNS sorgusunu yanıt paketine çevirir. Yalnızca standart bir A (IPv4)
 * sorgusuna tek kayıtlı yanıt üretir; diğer sorgularda false döner (istemci
 * AAAA/NNSP'yi yanıtsız bırakınca A'ya düşer). ip genelde 192.168.4.1'dir. */
bool oguz_portal_dns_build_response(const uint8_t *query, size_t len, const uint8_t ip[4],
                                    uint8_t *resp, size_t cap, size_t *out_len);

/* Portal sayfasının bağımsız HTML'i (Flash .rodata). */
const char *oguz_portal_html(void);

/* ESP-IDF: SoftAP + DNS yakalayıcı + port 80 httpd başlat/durdur. */
#if defined(ESP_PLATFORM)
#include "esp_err.h"
esp_err_t oguz_portal_start(const char *ssid, const char *pass);
void oguz_portal_stop(void);
#endif
bool oguz_portal_is_running(void);
