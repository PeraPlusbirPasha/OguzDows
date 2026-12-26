#include "oguz_portal.h"

#include <stdio.h>
#include <string.h>

/* --------------------------------------------------------------------------
 * Saf politika (host testli)
 * -------------------------------------------------------------------------- */
oguz_portal_route_t oguz_portal_route_request(const char *path) {
    if (!path || !path[0] || !strcmp(path, "/")) return OGUZ_PORTAL_ROUTE_PORTAL;
    if (!strncmp(path, "/files", 6) && (path[6] == '\0' || path[6] == '/' || path[6] == '?')) {
        return OGUZ_PORTAL_ROUTE_FILESRV;
    }
    return OGUZ_PORTAL_ROUTE_REDIRECT;
}

/* DNS adını atlar; başarıda soru bölümünün sonunu (qtype işaretçisi) döndürür. */
static const uint8_t *dns_skip_name(const uint8_t *p, const uint8_t *end) {
    unsigned guard = 0;
    while (p < end && guard++ < 128) {
        const uint8_t len = *p;
        if (len == 0) return p + 1;
        if (len & 0xC0u) return p + 2; /* sıkıştırılmış işaretçi */
        p += 1 + len;
    }
    return NULL;
}

bool oguz_portal_dns_build_response(const uint8_t *query, size_t len, const uint8_t ip[4],
                                    uint8_t *resp, size_t cap, size_t *out_len) {
    if (out_len) *out_len = 0;
    if (!query || !resp || !ip || len < 12u || cap < 12u) return false;
    if (query[2] & 0x80u) return false;                 /* QR=1: yanıt paketi */
    const unsigned qdcount = ((unsigned)query[4] << 8) | query[5];
    if (qdcount < 1u || (query[2] & 0x78u) != 0) return false; /* yalnız standart sorgu */
    const uint8_t *end = query + len;
    const uint8_t *q = dns_skip_name(query + 12, end);
    if (!q || q + 4 > end) return false;
    const unsigned qtype = ((unsigned)q[0] << 8) | q[1];
    const unsigned qclass = ((unsigned)q[2] << 8) | q[3];
    if (qtype != 1u || qclass != 1u) return false;      /* yalnız IN A */
    const size_t qlen = (size_t)(q + 4 - query);
    if (qlen + 16u > cap) return false;

    memset(resp, 0, 12);
    resp[0] = query[0];
    resp[1] = query[1];
    resp[2] = (uint8_t)(0x84u | (query[2] & 0x01u)); /* QR=1, AA=1, RD kopya */
    resp[3] = 0x80u;                                 /* RA=0, RCODE=0 */
    resp[5] = 1u;                                    /* QDCOUNT=1 */
    resp[7] = 1u;                                    /* ANCOUNT=1 */
    memcpy(resp + 12, query + 12, qlen - 12u);
    uint8_t *a = resp + qlen;
    a[0] = 0xC0u; a[1] = 0x0Cu;                      /* ad işaretçisi: soru adı */
    a[2] = 0x00u; a[3] = 0x01u;                      /* TYPE A */
    a[4] = 0x00u; a[5] = 0x01u;                      /* CLASS IN */
    a[6] = 0x00u; a[7] = 0x00u; a[8] = 0x00u; a[9] = 60u; /* TTL 60 sn */
    a[10] = 0x00u; a[11] = 0x04u;                    /* RDLENGTH 4 */
    memcpy(a + 12, ip, 4);
    if (out_len) *out_len = qlen + 16u;
    return true;
}

/* --------------------------------------------------------------------------
 * ESP-IDF: SoftAP + DNS yakalayıcı + port 80 portal
 * -------------------------------------------------------------------------- */
#if defined(ESP_PLATFORM)

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include <errno.h>
#include <unistd.h>

static const char *TAG = "oguz_portal";

static const char kPortalHtml[] =
    "<!doctype html><html lang='tr'><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>OğuzDows Cep · Cihaz Portalı</title><style>"
    "body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:#0b1220;color:#e5eefc}"
    "header{padding:16px;background:#12203a;border-bottom:1px solid #27406b;font-weight:700}"
    "main{max-width:560px;margin:0 auto;padding:18px}"
    ".card{background:#121e33;border:1px solid #263b5e;border-radius:12px;padding:14px;margin-bottom:12px}"
    "a.btn{display:block;text-align:center;background:#1f6feb;color:#fff;text-decoration:none;"
    "border-radius:8px;padding:12px;font-weight:600;margin-top:8px}"
    "small{color:#9fb3d1}</style></head><body>"
    "<header>OğuzDows Cep · Cardputer ADV</header><main>"
    "<div class='card'><strong>Bu ağa bağlısınız.</strong><br>"
    "<small>Cihaz kendi Wi-Fi ağını (OğuzDows-Cep) açtı ve sizi bu sayfaya yönlendirdi.</small></div>"
    "<div class='card'><strong>Dosya Sunucusu</strong><br>"
    "<small>SD karttaki dosyalara göz at, yükle veya indir (port 8080).</small>"
    "<a class='btn' href='http://192.168.4.1:8080/'>Dosya Sunucusunu Aç</a></div>"
    "<div class='card'><small>Adres: http://192.168.4.1 · Portal ve dosya sunucusu yalnız bu yerel ağda çalışır; "
    "internet paylaşımı yapılmaz.</small></div></main></body></html>";

const char *oguz_portal_html(void) { return kPortalHtml; }

static bool s_running = false;
static bool s_prev_sta = false;
static bool s_wifi_started_by_us = false;
static TaskHandle_t s_dns_task = NULL;
static int s_dns_sock = -1;
static httpd_handle_t s_httpd = NULL;
static esp_netif_t *s_ap_netif = NULL;

static void dns_task(void *arg) {
    (void)arg;
    uint8_t q[300];
    uint8_t r[320];
    const uint8_t ip[4] = {192, 168, 4, 1};
    while (s_running) {
        struct sockaddr_in from;
        socklen_t flen = sizeof(from);
        const int n = recvfrom(s_dns_sock, q, sizeof(q), 0, (struct sockaddr *)&from, &flen);
        if (n <= 0) {
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        size_t out_len = 0;
        if (oguz_portal_dns_build_response(q, (size_t)n, ip, r, sizeof(r), &out_len)) {
            (void)sendto(s_dns_sock, r, out_len, 0, (struct sockaddr *)&from, flen);
        }
    }
    s_dns_task = NULL;
    vTaskDelete(NULL);
}

static esp_err_t handle_portal(httpd_req_t *req) {
    char path[96] = "/";
    const char *qmark = strchr(req->uri, '?');
    const size_t plen = qmark ? (size_t)(qmark - req->uri) : strlen(req->uri);
    if (plen > 0 && plen < sizeof(path)) {
        memcpy(path, req->uri, plen);
        path[plen] = '\0';
    }
    switch (oguz_portal_route_request(path)) {
        case OGUZ_PORTAL_ROUTE_PORTAL:
            httpd_resp_set_type(req, "text/html; charset=utf-8");
            httpd_resp_set_hdr(req, "Cache-Control", "no-store");
            return httpd_resp_send(req, kPortalHtml, HTTPD_RESP_USE_STRLEN);
        case OGUZ_PORTAL_ROUTE_FILESRV:
            httpd_resp_set_status(req, "302 Found");
            httpd_resp_set_hdr(req, "Location", "http://" OGUZ_PORTAL_IP ":8080/");
            return httpd_resp_send(req, NULL, 0);
        case OGUZ_PORTAL_ROUTE_REDIRECT:
        default:
            httpd_resp_set_status(req, "302 Found");
            httpd_resp_set_hdr(req, "Location", "http://" OGUZ_PORTAL_IP "/");
            httpd_resp_set_hdr(req, "Cache-Control", "no-store");
            return httpd_resp_send(req, NULL, 0);
    }
}

static esp_err_t handle_portal_404(httpd_req_t *req, httpd_err_code_t err) {
    (void)err;
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://" OGUZ_PORTAL_IP "/");
    return httpd_resp_send(req, NULL, 0);
}

static bool start_httpd(void) {
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = OGUZ_PORTAL_HTTP_PORT;
    cfg.ctrl_port = 32770;            /* dosya sunucusu 32769 kullanır */
    cfg.lru_purge_enable = true;
    cfg.max_uri_handlers = 4;
    cfg.max_open_sockets = 3;
    cfg.stack_size = 4096;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    if (httpd_start(&s_httpd, &cfg) != ESP_OK) return false;
    static const httpd_uri_t get_all = { .uri = "/*", .method = HTTP_GET, .handler = handle_portal };
    static const httpd_uri_t post_all = { .uri = "/*", .method = HTTP_POST, .handler = handle_portal };
    httpd_register_uri_handler(s_httpd, &get_all);
    httpd_register_uri_handler(s_httpd, &post_all);
    httpd_register_err_handler(s_httpd, HTTPD_404_NOT_FOUND, handle_portal_404);
    return true;
}

static bool start_dns(void) {
    s_dns_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s_dns_sock < 0) return false;
    struct timeval tv = { .tv_sec = 0, .tv_usec = 200000 };
    setsockopt(s_dns_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(53);
    if (bind(s_dns_sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(s_dns_sock);
        s_dns_sock = -1;
        return false;
    }
    if (xTaskCreate(dns_task, "oguz_portal_dns", 3072, NULL, 3, &s_dns_task) != pdPASS) {
        close(s_dns_sock);
        s_dns_sock = -1;
        return false;
    }
    return true;
}

esp_err_t oguz_portal_start(const char *ssid, const char *pass) {
    if (s_running) return ESP_OK;
    if (!ssid || !ssid[0]) ssid = OGUZ_PORTAL_SSID;
    if (!pass) pass = OGUZ_PORTAL_PASS;
    if (pass[0] && strlen(pass) < 8u) pass = OGUZ_PORTAL_PASS; /* WPA2 en az 8 karakter */

    (void)esp_netif_init();
    (void)esp_event_loop_create_default();
    if (!s_ap_netif) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
        if (!s_ap_netif) {
            ESP_LOGE(TAG, "AP netif olusturulamadi");
            return ESP_FAIL;
        }
    }
    wifi_mode_t mode = WIFI_MODE_NULL;
    if (esp_wifi_get_mode(&mode) != ESP_OK) {
        wifi_init_config_t icfg = WIFI_INIT_CONFIG_DEFAULT();
        esp_err_t err = esp_wifi_init(&icfg);
        if (err != ESP_OK) return err;
        s_wifi_started_by_us = true;
        mode = WIFI_MODE_NULL;
    }
    s_prev_sta = (mode == WIFI_MODE_STA || mode == WIFI_MODE_APSTA);

    wifi_config_t wc;
    memset(&wc, 0, sizeof(wc));
    snprintf((char *)wc.ap.ssid, sizeof(wc.ap.ssid), "%s", ssid);
    wc.ap.ssid_len = (uint8_t)strlen((const char *)wc.ap.ssid);
    snprintf((char *)wc.ap.password, sizeof(wc.ap.password), "%s", pass);
    wc.ap.channel = 6;
    wc.ap.max_connection = 2;
    wc.ap.authmode = pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    wc.ap.pmf_cfg.required = false;

    esp_err_t err = esp_wifi_set_mode(s_prev_sta ? WIFI_MODE_APSTA : WIFI_MODE_AP);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &wc);
    if (err == ESP_OK) {
        wifi_mode_t cur = WIFI_MODE_NULL;
        if (esp_wifi_get_mode(&cur) != ESP_OK || (cur != WIFI_MODE_AP && cur != WIFI_MODE_APSTA)) {
            err = esp_wifi_start();
        }
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SoftAP baslatilamadi: %s", esp_err_to_name(err));
        return err;
    }
    s_running = true;
    bool ok = start_httpd();
    if (ok) ok = start_dns();
    if (!ok) {
        ESP_LOGE(TAG, "Portal HTTP/DNS baslatilamadi");
        oguz_portal_stop();
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Captive portal hazir: SSID=%s IP=%s", ssid, OGUZ_PORTAL_IP);
    return ESP_OK;
}

void oguz_portal_stop(void) {
    if (!s_running && !s_httpd && s_dns_sock < 0) return;
    s_running = false;
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
    if (s_dns_sock >= 0) {
        /* Soketi kapatmak recvfrom'u uyandırır; görev kendini siler. */
        shutdown(s_dns_sock, SHUT_RDWR);
        close(s_dns_sock);
        s_dns_sock = -1;
    }
    for (unsigned i = 0; i < 20 && s_dns_task; ++i) vTaskDelay(pdMS_TO_TICKS(10));
    if (s_prev_sta) {
        (void)esp_wifi_set_mode(WIFI_MODE_STA);
    } else if (s_wifi_started_by_us) {
        (void)esp_wifi_stop();
        (void)esp_wifi_deinit();
        s_wifi_started_by_us = false;
    } else {
        (void)esp_wifi_set_mode(WIFI_MODE_NULL);
    }
    ESP_LOGI(TAG, "Captive portal durduruldu");
}

#else /* host */

const char *oguz_portal_html(void) { return ""; }

#endif

bool oguz_portal_is_running(void) {
#if defined(ESP_PLATFORM)
    return s_running;
#else
    return false;
#endif
}
