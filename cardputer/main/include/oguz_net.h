#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "oguz_rss.h"

#define OGUZ_NET_MAX_APS 20 /* rc87: 10 -> 20 (ortamdaki tum aglar gorunsun) */
#define OGUZ_SSID_BYTES 33
#define OGUZ_PASS_BYTES 65
/* Only TRT Haber feeds are used. These four endpoints were checked live;
 * the old AA/CNN/BBC/Habertürk mix is intentionally removed. */
#define OGUZ_TRT_NEWS_URL "https://www.trthaber.com/gundem_articles.rss"
#define OGUZ_TRT_ECONOMY_URL "https://www.trthaber.com/ekonomi_articles.rss"
#define OGUZ_TRT_SPORT_URL "https://www.trthaber.com/spor_articles.rss"
#define OGUZ_TRT_TECH_URL "https://www.trthaber.com/bilim_teknoloji_articles.rss"
/* rc41: seçili kategori boş/erişilemez olursa tek seferlik yedek kaynak. */
#define OGUZ_TRT_FALLBACK_URL "https://www.trthaber.com/sondakika_articles.rss"

typedef enum {
    OGUZ_WIFI_OFF = 0,
    OGUZ_WIFI_IDLE,
    OGUZ_WIFI_SCANNING,
    OGUZ_WIFI_CONNECTING,
    OGUZ_WIFI_CONNECTED,
    OGUZ_WIFI_FAILED,
} oguz_wifi_state_t;

typedef enum {
    OGUZ_NET_JOB_NONE = 0,
    OGUZ_NET_JOB_NEWS,
    OGUZ_NET_JOB_RADIO,
    OGUZ_NET_JOB_NTP,
    OGUZ_NET_JOB_AI,
    OGUZ_NET_JOB_TRANSLATE, /* rc54 */
    OGUZ_NET_JOB_WEATHER, /* rc57 */
} oguz_net_job_t;

typedef struct {
    char ssid[OGUZ_SSID_BYTES];
    int8_t rssi;
    bool secure;
    uint8_t channel, authmode, bssid[6];
} oguz_ap_info_t;

typedef struct {
    oguz_wifi_state_t wifi;
    oguz_net_job_t job;
    int8_t rssi;
    uint8_t ap_count;
    char ip[16];
    char connected_ssid[OGUZ_SSID_BYTES];
    bool clock_synced;
    uint16_t disconnect_reason;
    uint8_t connect_attempt;
    char icytitle[64];   /* rc80: ICY StreamTitle (bos = yok) */
    char message[64];
} oguz_net_status_t;

typedef void (*oguz_net_news_cb_t)(const oguz_rss_parser_t *feed, esp_err_t result, void *ctx);
typedef void (*oguz_net_event_cb_t)(const char *message, void *ctx);
typedef void (*oguz_net_ai_cb_t)(const char *title, const char *answer, esp_err_t result, void *ctx);
/* rc54: ceviri + hava durumu geri cagrilari (sonuc metni, basari kodu) */
typedef void (*oguz_net_text_cb_t)(const char *text, esp_err_t result, void *ctx);

esp_err_t oguz_net_init(oguz_net_news_cb_t news_cb, oguz_net_event_cb_t event_cb, void *ctx);
void oguz_net_set_ai_cb(oguz_net_ai_cb_t ai_cb);
void oguz_net_get_status(oguz_net_status_t *out);
size_t oguz_net_get_aps(oguz_ap_info_t *out, size_t max_aps);

/* Radio is off at boot; scanning and connecting require explicit user keys. */
esp_err_t oguz_net_wifi_scan(void);
/* rc82: parola kendi cihazinda NVS'e yazilir (kayitli ag); boylece radyo/haber
 * acilista otomatik baglanir. Wi-Fi'yi kapatmak kaydi da siler. */
esp_err_t oguz_net_wifi_connect(const char *ssid, const char *password);
void oguz_net_wifi_disconnect(void);
bool oguz_net_wifi_configured(void); /* rc82: kayitli Wi-Fi hedefi var mi (UI kapilari) */
esp_err_t oguz_net_fetch_news(void);
esp_err_t oguz_net_play_radio(const char *url, const char *title);
/* rc56: preset_codec = OGUZ_RADIO_CODEC_* (AAC ise tuketici AAC yolu acar) */
esp_err_t oguz_net_play_radio_ex(const char *url, const char *title, uint8_t preset_codec);
void oguz_net_stop_radio(void);
void oguz_net_abort_news(void); /* rc86: bekleyen haber cekmesini iptal et (oturum stop'u) */
esp_err_t oguz_net_sync_time(void);

#define OGUZ_NEWS_SOURCES 4
const char *oguz_net_news_source_name(uint8_t source);
esp_err_t oguz_net_fetch_news_source(uint8_t source);

esp_err_t oguz_net_wifi_connect_ap(const oguz_ap_info_t *ap,const char *password);
esp_err_t oguz_net_ai_query(const char *question);
void oguz_net_set_translate_cb(oguz_net_text_cb_t cb);
void oguz_net_set_weather_cb(oguz_net_text_cb_t cb);
esp_err_t oguz_net_translate(const char *text, const char *src, const char *dst);
esp_err_t oguz_net_weather(const char *city);
void oguz_net_set_article_cb(oguz_net_text_cb_t cb);
esp_err_t oguz_net_fetch_article(const char *url);
/* rc80: radio-browser.info en cok dinlenenler (Archy Radio chartlari).
 * Bir kez indirilip havuza eklenir; yeni istasyonlar "Listem"de gorunur ve
 * /sdcard/station_list.txt'e de yazilir. */
/* rc51: son bulut AI hatasi (bos ise hata yok). */
const char *oguz_net_ai_cloud_error(void);

/* rc50: SoftAP (oguz_fileserver captive portal icin). APSTA modu kullanilir;
 * mevcut STA baglantisi korunur. Parola <8 karakter ise acik ag. */
esp_err_t oguz_net_ap_start(const char *ssid, const char *password);
void oguz_net_ap_stop(void);
bool oguz_net_ap_active(void);

/* rc50: M.LAUNCHER .bin indirme (HTTPS GET -> dosya, yonlendirme izlenir).
 * UI gorevinden cagrilir; yalnizca dosyayi diske yazar, kendi basina baslatmaz. */
esp_err_t oguz_net_download_file(const char *url, const char *dest_path, uint32_t *out_bytes);
