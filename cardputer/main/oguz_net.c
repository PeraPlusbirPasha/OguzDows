#include "oguz_net.h"
#include "oguz_audio.h"
#include "oguz_hls.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "portmacro.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAILED_BIT BIT1
#define WIFI_DONE_BITS (WIFI_CONNECTED_BIT | WIFI_FAILED_BIT)
#define RSS_MAX_WIRE_BYTES (128 * 1024)
#define RADIO_RING_BYTES (16 * 1024)
#define REDIRECT_MAX 3

static const char *TAG = "oguz_net";
static EventGroupHandle_t s_wifi_events;
static esp_netif_t *s_netif;
static TaskHandle_t s_net_task;
static QueueHandle_t s_req_queue;
static bool s_inited;
static bool s_wifi_initialized;
static bool s_wifi_started;
static bool s_scanning;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static oguz_net_status_t s_status;
static oguz_ap_info_t s_aps[OGUZ_NET_MAX_APS];
static char s_target_ssid[OGUZ_SSID_BYTES];
static char s_target_pass[OGUZ_PASS_BYTES];
static oguz_net_news_cb_t s_news_cb;
static oguz_net_event_cb_t s_event_cb;
static void *s_cb_ctx;
static bool s_sntp_started;
static bool s_sntp_pending;
static atomic_bool s_radio_abort;
static bool s_job_reserved; /* covers queued as well as running TLS/NTP jobs */
static oguz_stream_session_t *s_radio_session;

typedef enum {
    REQ_NONE = 0,
    REQ_SCAN,
    REQ_CONNECT,
    REQ_DISCONNECT,
    REQ_NEWS,
    REQ_RADIO,
    REQ_NTP,
} net_request_type_t;

typedef struct {
    net_request_type_t type;
    char url[OGUZ_HLS_URL];
    char title[64];
    uint8_t source;
} net_request_t;

static void set_job(oguz_net_job_t job, const char *message) {
    taskENTER_CRITICAL(&s_lock);
    s_status.job = job;
    if (message) snprintf(s_status.message, sizeof(s_status.message), "%s", message);
    taskEXIT_CRITICAL(&s_lock);
}

static void notify_user(const char *message) {
    if (s_event_cb) s_event_cb(message, s_cb_ctx);
}

static void publish_ap_count(uint16_t count, const wifi_ap_record_t *records) {
    const uint8_t keep = count > OGUZ_NET_MAX_APS ? OGUZ_NET_MAX_APS : (uint8_t)count;
    oguz_ap_info_t sorted[OGUZ_NET_MAX_APS];
    for (uint8_t i = 0; i < keep; ++i) {
        memset(&sorted[i], 0, sizeof(sorted[i]));
        snprintf(sorted[i].ssid, sizeof(sorted[i].ssid), "%s", (const char *)records[i].ssid);
        sorted[i].rssi = records[i].rssi;
        sorted[i].secure = records[i].authmode != WIFI_AUTH_OPEN;
        for (uint8_t j = i; j > 0 && sorted[j].rssi > sorted[j - 1].rssi; --j) {
            oguz_ap_info_t tmp = sorted[j];
            sorted[j] = sorted[j - 1];
            sorted[j - 1] = tmp;
        }
    }
    taskENTER_CRITICAL(&s_lock);
    memcpy(s_aps, sorted, sizeof(sorted));
    s_status.ap_count = keep;
    s_scanning = false;
    taskEXIT_CRITICAL(&s_lock);
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        taskENTER_CRITICAL(&s_lock);
        if (s_status.wifi == OGUZ_WIFI_OFF) s_status.wifi = OGUZ_WIFI_IDLE;
        taskEXIT_CRITICAL(&s_lock);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(s_wifi_events, WIFI_CONNECTED_BIT);
        taskENTER_CRITICAL(&s_lock);
        const bool wanted = s_status.wifi == OGUZ_WIFI_CONNECTING;
        s_status.rssi = 0;
        if (s_status.wifi != OGUZ_WIFI_OFF) s_status.wifi = wanted ? OGUZ_WIFI_FAILED : OGUZ_WIFI_IDLE;
        taskEXIT_CRITICAL(&s_lock);
        if (wanted) xEventGroupSetBits(s_wifi_events, WIFI_FAILED_BIT);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = data;
        taskENTER_CRITICAL(&s_lock);
        s_status.wifi = OGUZ_WIFI_CONNECTED;
        snprintf(s_status.ip, sizeof(s_status.ip), IPSTR, IP2STR(&ev->ip_info.ip));
        snprintf(s_status.message, sizeof(s_status.message), "WIFI BAGLANDI");
        taskEXIT_CRITICAL(&s_lock);
        xEventGroupClearBits(s_wifi_events, WIFI_FAILED_BIT);
        xEventGroupSetBits(s_wifi_events, WIFI_CONNECTED_BIT);
        notify_user("Wi-Fi bağlandı");
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        const wifi_event_sta_scan_done_t *ev = data;
        uint16_t count = ev ? ev->number : 0;
        if (count > OGUZ_NET_MAX_APS) count = OGUZ_NET_MAX_APS;
        wifi_ap_record_t records[OGUZ_NET_MAX_APS];
        memset(records, 0, sizeof(records));
        if (count && esp_wifi_scan_get_ap_records(&count, records) == ESP_OK) publish_ap_count(count, records);
        else publish_ap_count(0, records);
        set_job(OGUZ_NET_JOB_NONE, "TARAMA TAMAM");
        notify_user("Wi-Fi taraması tamamlandı");
    }
}

static bool ensure_wifi_started(void) {
    if (!s_wifi_initialized) {
        const wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();
        esp_err_t err=esp_wifi_init(&cfg);
        if (err!=ESP_OK) {
            ESP_LOGE(TAG,"Wi-Fi init deferred request failed: %s",esp_err_to_name(err));
            notify_user("Wi-Fi için yeterli bellek yok veya sürücü açılamadı");
            return false;
        }
        s_wifi_initialized=true;
    }
    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) == ESP_OK && (mode == WIFI_MODE_STA || mode == WIFI_MODE_APSTA) && s_wifi_started) return true;
    if (esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK) return false;
    esp_err_t err = esp_wifi_start();
    s_wifi_started=err==ESP_OK;
    return s_wifi_started;
}

static bool wait_for_wifi(uint32_t timeout_ms) {
    if (s_status.wifi == OGUZ_WIFI_CONNECTED) return true;
    if (!s_target_ssid[0]) return false;
    if (!ensure_wifi_started()) return false;
    /* Reconnect only to the SSID the user explicitly approved this session. */
    wifi_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    memcpy(cfg.sta.ssid, s_target_ssid, strnlen(s_target_ssid, sizeof(cfg.sta.ssid)));
    memcpy(cfg.sta.password, s_target_pass, strnlen(s_target_pass, sizeof(cfg.sta.password)));
    cfg.sta.threshold.authmode = s_target_pass[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    cfg.sta.pmf_cfg.capable = true;
    cfg.sta.pmf_cfg.required = false;
    (void)esp_wifi_disconnect();
    if (esp_wifi_set_config(WIFI_IF_STA, &cfg) != ESP_OK) return false;
    xEventGroupClearBits(s_wifi_events, WIFI_DONE_BITS);
    taskENTER_CRITICAL(&s_lock);
    s_status.wifi = OGUZ_WIFI_CONNECTING;
    taskEXIT_CRITICAL(&s_lock);
    if (esp_wifi_connect() != ESP_OK) return false;
    const EventBits_t bits = xEventGroupWaitBits(s_wifi_events, WIFI_DONE_BITS, pdFALSE, pdFALSE, pdMS_TO_TICKS(timeout_ms));
    return (bits & WIFI_CONNECTED_BIT) != 0;
}

/* Follow at most REDIRECT_MAX HTTPS->HTTPS redirects; HTTPS->HTTP downgrade is refused. */
static struct { char content_type[96]; int http_status, tls_code, tls_flags; } s_http_meta;
static esp_err_t on_http_event(esp_http_client_event_t *ev) {
    if (ev->event_id==HTTP_EVENT_ON_HEADER && ev->header_key && ev->header_value
        && !strcasecmp(ev->header_key,"Content-Type"))
        snprintf(s_http_meta.content_type,sizeof(s_http_meta.content_type),"%s",ev->header_value);
    if (ev->event_id==HTTP_EVENT_ERROR)
        (void)esp_http_client_get_and_clear_last_tls_error(ev->client,&s_http_meta.tls_code,&s_http_meta.tls_flags);
    return ESP_OK;
}
static esp_err_t open_https(const char *url, esp_http_client_handle_t *out_client,
                            char *final_url, size_t final_cap, size_t max_body, int *out_status) {
    if (!url || strncmp(url, "https://", 8) != 0) return ESP_ERR_INVALID_ARG;
    snprintf(final_url, final_cap, "%s", url);
    for (int hop = 0; hop <= REDIRECT_MAX; ++hop) {
        memset(&s_http_meta,0,sizeof(s_http_meta));
        const esp_http_client_config_t cfg = {
            .event_handler = on_http_event,
            .url = final_url,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .timeout_ms = 10000,
            .buffer_size = 2048,
            .buffer_size_tx = 1024,
            .disable_auto_redirect = true,
            .max_authorization_retries = 0,
            .keep_alive_enable = false,
            .user_agent = "OguzDows-Cep/0.2 (M5Cardputer-ADV)",
        };
        esp_http_client_handle_t client = esp_http_client_init(&cfg);
        if (!client) return ESP_ERR_NO_MEM;
        esp_http_client_set_header(client, "Accept-Encoding", "identity");
        esp_err_t err = esp_http_client_open(client, 0);
        if (err != ESP_OK) {
            int tls_error = 0, tls_flags = 0;
            (void)esp_http_client_get_and_clear_last_tls_error(client, &tls_error, &tls_flags);
            ESP_LOGE(TAG, "HTTPS failure: %s, TLS=0x%x, verify=0x%x", esp_err_to_name(err), tls_error, tls_flags);
            esp_http_client_cleanup(client);
            return err;
        }
        const int64_t content_len = esp_http_client_fetch_headers(client);
        const int status = esp_http_client_get_status_code(client);
        s_http_meta.http_status=status;
        if (status >= 301 && status <= 308 && status != 304) {
            esp_http_client_set_redirection(client);
            if (hop == REDIRECT_MAX) {
                esp_http_client_cleanup(client);
                return ESP_ERR_HTTP_MAX_REDIRECT;
            }
            char next[OGUZ_HLS_URL];
            if (esp_http_client_get_url(client, next, sizeof(next)) != ESP_OK
                || strncmp(next, "https://", 8) != 0 || strlen(next) >= final_cap) {
                esp_http_client_cleanup(client);
                return ESP_ERR_INVALID_ARG; /* HTTPS->HTTP downgrade refused */
            }
            snprintf(final_url, final_cap, "%s", next);
            esp_http_client_cleanup(client);
            continue;
        }
        if (status != 200) {
            esp_http_client_cleanup(client);
            *out_status = status;
            return ESP_FAIL;
        }
        if (max_body && content_len > 0 && (uint64_t)content_len > max_body) {
            esp_http_client_cleanup(client);
            return ESP_ERR_INVALID_SIZE;
        }
        *out_client = client;
        *out_status = status;
        return ESP_OK;
    }
    return ESP_ERR_HTTP_MAX_REDIRECT;
}

static const char *const NEWS_URLS[OGUZ_NEWS_SOURCES] = {
    OGUZ_TRT_NEWS_URL, "https://www.trthaber.com/gundem_articles.rss",
    "https://www.trthaber.com/ekonomi_articles.rss", "https://www.trthaber.com/spor_articles.rss"
};
const char *oguz_net_news_source_name(uint8_t source) {
    static const char *const names[]={"TRT Son Dakika","TRT Gündem","TRT Ekonomi","TRT Spor"};
    return names[source<OGUZ_NEWS_SOURCES?source:0];
}
/* Mutually exclusive network jobs share workspace on the no-PSRAM board. */
static union { oguz_rss_parser_t rss; char manifest[16384]; } s_net_workspace;
#define s_rss_parser s_net_workspace.rss
#define s_hls_manifest s_net_workspace.manifest
static void run_news_job(uint8_t source) {
    set_job(OGUZ_NET_JOB_NEWS, "RSS INDIRILIYOR");
    notify_user("TRT Haber RSS indiriliyor...");
    if (!wait_for_wifi(12000)) {
        set_job(OGUZ_NET_JOB_NONE, "WIFI YOK");
        if (s_news_cb) s_news_cb(NULL, ESP_ERR_INVALID_STATE, s_cb_ctx);
        return;
    }
    esp_http_client_handle_t client = NULL;
    char final_url[256];
    int status = 0;
    esp_err_t err = open_https(NEWS_URLS[source<OGUZ_NEWS_SOURCES?source:0], &client, final_url, sizeof(final_url), RSS_MAX_WIRE_BYTES, &status);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "RSS HTTPS open failed: %s (HTTP %d)", esp_err_to_name(err), status);
        set_job(OGUZ_NET_JOB_NONE, "RSS BAGLANTI HATASI");
        if (s_news_cb) s_news_cb(NULL, err, s_cb_ctx);
        return;
    }

    oguz_rss_parser_t *parser=&s_rss_parser;
    oguz_rss_init(parser);
    char chunk[2048];
    size_t total = 0;
    while (total < RSS_MAX_WIRE_BYTES && !(parser->count >= OGUZ_RSS_MAX_ITEMS && !parser->_in_item)) {
        const int got = esp_http_client_read(client, chunk, sizeof(chunk));
        if (got < 0) { err = ESP_FAIL; break; }
        if (got == 0) {
            if (!esp_http_client_is_complete_data_received(client)) err=ESP_ERR_TIMEOUT;
            break;
        }
        oguz_rss_feed(parser, chunk, (size_t)got);
        total += (size_t)got;
    }
    if (parser->_in_item && parser->count) { --parser->count; parser->_in_item=false; parser->truncated=true; }
    oguz_rss_finish(parser);
    esp_http_client_cleanup(client);
    set_job(OGUZ_NET_JOB_NONE, parser->count ? "HABERLER GUNCEL" : "HABER BULUNAMADI");
    if (err == ESP_OK && parser->count == 0) err = ESP_ERR_NOT_FOUND;
    if (s_news_cb) s_news_cb(parser, err, s_cb_ctx);
    notify_user(err == ESP_OK ? "Haberler güncellendi" : "Haber akışı okunamadı");
}

static void run_ntp_job(void) {
    set_job(OGUZ_NET_JOB_NTP, "SAAT ESITLENIYOR");
    notify_user("Saat NTP ile eşitleniyor...");
    if (!wait_for_wifi(12000)) {
        set_job(OGUZ_NET_JOB_NONE, "WIFI YOK");
        notify_user("NTP için Wi-Fi gerekli");
        return;
    }
    setenv("TZ", "<-03>3", 1); /* Türkiye: sabit UTC+3 */
    tzset();
    if (!s_sntp_started) {
        esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        cfg.start = false;
        cfg.sync_cb = NULL;
        cfg.wait_for_sync = false;
        cfg.server_from_dhcp = false;
        if (esp_netif_sntp_init(&cfg) == ESP_OK) s_sntp_started = true;
    }
    esp_err_t err = ESP_FAIL;
    if (s_sntp_started && esp_netif_sntp_start() == ESP_OK) {
        s_sntp_pending = true;
        err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(8000));
    }
    const bool ok = err == ESP_OK;
    taskENTER_CRITICAL(&s_lock);
    if (ok) s_status.clock_synced = true;
    taskEXIT_CRITICAL(&s_lock);
    set_job(OGUZ_NET_JOB_NONE, ok ? "SAAT ESITLENDI" : "NTP ZAMAN ASIMI");
    notify_user(ok ? "Saat Türkiye (UTC+3) eşitlendi" : "NTP eşitleme başarısız");
}

/* One network task owns these bounded workspaces; no per-segment heap copies. */
static oguz_hls_playlist_t s_hls_list;
static oguz_ts_t s_ts;
static bool ring_emit(const uint8_t *data, size_t size, void *ctx) {
    oguz_stream_session_t *session=ctx;
    const int64_t deadline=esp_timer_get_time()+5000000;
    while (!s_radio_abort && !session->abort && !session->consumer_done) {
        if (xRingbufferSend(session->ring,data,size,pdMS_TO_TICKS(100))==pdTRUE) return true;
        if (esp_timer_get_time()>deadline) return false;
    }
    return false;
}
static esp_err_t read_manifest(esp_http_client_handle_t client) {
    size_t used=0;
    while (used+1<sizeof(s_hls_manifest) && !s_radio_abort) {
        int n=esp_http_client_read(client,s_hls_manifest+used,(int)(sizeof(s_hls_manifest)-used-1));
        if (n<0) return ESP_FAIL;
        if (!n) {
            if (!esp_http_client_is_complete_data_received(client)) return ESP_ERR_TIMEOUT;
            s_hls_manifest[used]=0; return ESP_OK;
        }
        used+=(size_t)n;
    }
    return ESP_ERR_INVALID_SIZE;
}
static esp_err_t run_hls(esp_http_client_handle_t initial, const char *initial_url, oguz_stream_session_t *session) {
    char media_url[OGUZ_HLS_URL]; snprintf(media_url,sizeof(media_url),"%s",initial_url);
    esp_http_client_handle_t client=initial;
    uint64_t next_sequence=0; bool have_sequence=false;
    unsigned master_hops=0, empty_polls=0;
    oguz_ts_init(&s_ts); session->codec=2;
    esp_err_t err=ESP_OK;
    while (!s_radio_abort && !session->abort && !session->consumer_done) {
        int status=0; char final_url[OGUZ_HLS_URL];
        if (!client) {
            err=open_https(media_url,&client,final_url,sizeof(final_url),sizeof(s_hls_manifest)-1,&status);
            if (err!=ESP_OK) break;
            snprintf(media_url,sizeof(media_url),"%s",final_url);
        }
        err=read_manifest(client); esp_http_client_cleanup(client); client=NULL;
        if (err!=ESP_OK) break;
        if (!oguz_hls_parse(s_hls_manifest,media_url,&s_hls_list)) { err=ESP_ERR_NOT_SUPPORTED; break; }
        if (s_hls_list.master) {
            if (++master_hops>3) { err=ESP_ERR_HTTP_MAX_REDIRECT; break; }
            snprintf(media_url,sizeof(media_url),"%s",s_hls_list.urls[0]); continue;
        }
        bool downloaded=false;
        if (!have_sequence) { /* begin close to live edge, not minutes behind */
            next_sequence=s_hls_list.sequence+(s_hls_list.end?0:s_hls_list.count>2?s_hls_list.count-2:0);
            have_sequence=true;
        }
        for (unsigned i=0;i<s_hls_list.count && !s_radio_abort;++i) {
            uint64_t seq=s_hls_list.sequence+i;
            if (seq<next_sequence) continue;
            esp_http_client_handle_t segment=NULL;
            err=open_https(s_hls_list.urls[i],&segment,final_url,sizeof(final_url),4u*1024u*1024u,&status);
            if (err!=ESP_OK) break;
            s_ts.used=0; s_ts.last_cc=-1; s_ts.pes_ready=false; s_ts.pes_len=0;
            s_ts.pat_len=s_ts.pmt_len=0;
            uint8_t buf[1536]; size_t total=0; bool first=true, transport_stream=false;
            while (!s_radio_abort && !session->abort && !session->consumer_done) {
                int n=esp_http_client_read(segment,(char *)buf,sizeof(buf));
                if (n<0) { err=ESP_FAIL; break; }
                if (!n) { if (!esp_http_client_is_complete_data_received(segment)) err=ESP_ERR_TIMEOUT; break; }
                total+=(size_t)n;
                if (total>4u*1024u*1024u) { err=ESP_ERR_INVALID_SIZE; break; }
                if (first) { transport_stream=buf[0]==0x47; first=false; }
                bool ok=transport_stream?oguz_ts_feed(&s_ts,buf,(size_t)n,ring_emit,session):ring_emit(buf,(size_t)n,session);
                if (!ok) { err=ESP_ERR_TIMEOUT; break; }
            }
            esp_http_client_cleanup(segment);
            if (err!=ESP_OK) break;
            next_sequence=seq+1; downloaded=true;
        }
        if (err!=ESP_OK || s_hls_list.end) break;
        empty_polls=downloaded?0:empty_polls+1;
        if (empty_polls>12) { err=ESP_ERR_TIMEOUT; break; }
        unsigned wait_ms=s_hls_list.target_seconds*500u;
        for (unsigned elapsed=0; elapsed<wait_ms && !s_radio_abort && !session->consumer_done; elapsed+=100)
            vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (client) esp_http_client_cleanup(client);
    return err;
}

static void run_radio_job(const net_request_t *req) {
    set_job(OGUZ_NET_JOB_RADIO, "RADYO BAGLANIYOR");
    notify_user("Radyo akışına bağlanılıyor...");
    if (!wait_for_wifi(12000)) {
        set_job(OGUZ_NET_JOB_NONE, "WIFI YOK");
        notify_user("Radyo için Wi-Fi gerekli");
        return;
    }
    taskENTER_CRITICAL(&s_lock);
    oguz_stream_session_t *retired = s_radio_session;
    if (retired && retired->consumer_done) s_radio_session = NULL;
    taskEXIT_CRITICAL(&s_lock);
    if (retired) {
        if (!retired->consumer_done) {
            set_job(OGUZ_NET_JOB_NONE, "SES DURMASI BEKLENIYOR");
            notify_user("Ses görevi hâlâ kapanıyor; daha sonra deneyin"); return;
        }
        vRingbufferDeleteWithCaps(retired->ring); free(retired);
    }
    oguz_stream_session_t *session = calloc(1, sizeof(*session));
    if (!session) { set_job(OGUZ_NET_JOB_NONE, "BELLEK YOK"); notify_user("Radyo için yeterli bellek yok"); return; }
    atomic_init(&session->codec, 0);
    atomic_init(&session->producer_done, false);
    atomic_init(&session->consumer_done, false);
    atomic_init(&session->abort, false);
    const size_t sizes[] = {RADIO_RING_BYTES, 12u * 1024u, 8u * 1024u};
    for (size_t i = 0; i < sizeof(sizes)/sizeof(sizes[0]) && !session->ring; ++i) {
        session->ring = xRingbufferCreateWithCaps(sizes[i], RINGBUF_TYPE_BYTEBUF, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!session->ring) session->ring = xRingbufferCreateWithCaps(sizes[i], RINGBUF_TYPE_BYTEBUF, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (!session->ring) { free(session); set_job(OGUZ_NET_JOB_NONE, "BELLEK YOK"); notify_user("Radyo tamponu için bellek yok"); return; }
    taskENTER_CRITICAL(&s_lock);
    s_radio_session = session;
    taskEXIT_CRITICAL(&s_lock);
    s_radio_abort = false;

    if (oguz_audio_play_stream(session, req->title) != ESP_OK) {
        taskENTER_CRITICAL(&s_lock);
        s_radio_session = NULL;
        taskEXIT_CRITICAL(&s_lock);
        vRingbufferDeleteWithCaps(session->ring);
        free(session);
        set_job(OGUZ_NET_JOB_NONE, "SES CİHAZI YOK");
        notify_user("Ses cihazı kullanılamıyor");
        return;
    }

    esp_http_client_handle_t client = NULL;
    char final_url[OGUZ_HLS_URL];
    int status = 0;
    esp_err_t err = open_https(req->url, &client, final_url, sizeof(final_url), 0, &status);
    if (err == ESP_OK) {
        const char *ctype=s_http_meta.content_type;
        bool hls=strstr(final_url,".m3u8") || (ctype && (strstr(ctype,"mpegurl") || strstr(ctype,"vnd.apple")));
        if (hls) {
            set_job(OGUZ_NET_JOB_RADIO,"HLS AAC AKISI"); notify_user("HLS/AAC-LC yayınına bağlanıldı");
            err=run_hls(client,final_url,session);
        } else {
            if ((ctype && strstr(ctype,"aac")) || strstr(final_url,".aac")) session->codec=2;
            set_job(OGUZ_NET_JOB_RADIO,"CANLI SES AKISI"); notify_user("Canlı ses akışı başladı");
            uint8_t buf[1536];
            while (!s_radio_abort && !session->abort && !session->consumer_done) {
                (void)esp_http_client_set_timeout_ms(client,1000);
                int got=esp_http_client_read(client,(char *)buf,sizeof(buf));
                if (got<0) { err=ESP_FAIL; break; }
                if (!got) { if (esp_http_client_is_complete_data_received(client)) break; continue; }
                if (!ring_emit(buf,(size_t)got,session)) { err=ESP_ERR_TIMEOUT; break; }
            }
            esp_http_client_cleanup(client);
        }
    }
    /* Finite HLS/VOD: let queued PCM drain before stopping. */
    session->producer_done = true;
    if (err==ESP_OK && !s_radio_abort)
        for (unsigned i=0;i<100 && !session->consumer_done;++i) vTaskDelay(pdMS_TO_TICKS(50));

    session->producer_done = true;
    session->abort = true;
    /* Stop also acknowledges streams still queued behind another audio job. */
    oguz_audio_stop();
    for (unsigned i = 0; i < 60 && !session->consumer_done; ++i) vTaskDelay(pdMS_TO_TICKS(50));
    taskENTER_CRITICAL(&s_lock);
    if (session->consumer_done) s_radio_session = NULL;
    taskEXIT_CRITICAL(&s_lock);
    if (session->consumer_done) {
        vRingbufferDeleteWithCaps(session->ring);
        free(session);
    } else {
        /* Retain ownership rather than freeing memory still used by audio.
         * A later explicit radio start reaps it once acknowledgement arrives. */
        ESP_LOGE(TAG, "Audio stop acknowledgement timed out; retaining stream buffers");
    }
    set_job(OGUZ_NET_JOB_NONE, err == ESP_OK ? "RADYO DURDU" : "RADYO AKIS HATASI");
    if (err == ESP_ERR_NOT_SUPPORTED) notify_user("HLS biçimi desteklenmiyor: AES/fMP4/HE-AAC yerine AAC-LC TS/ADTS gerekli");
    else if (err != ESP_OK) {
        char detail[100];
        if (s_http_meta.http_status>=400) snprintf(detail,sizeof(detail),"Radyo sunucusu HTTP %d döndürdü",s_http_meta.http_status);
        else if (err==ESP_ERR_NO_MEM) snprintf(detail,sizeof(detail),"AAC/TLS için yeterli bellek yok");
        else snprintf(detail,sizeof(detail),"Akış durdu: %s",esp_err_to_name(err));
        notify_user(detail);
    }
    else notify_user("Radyo durduruldu");
}

static void net_task(void *arg) {
    (void)arg;
    net_request_t req;
    int8_t rssi = 0;
    TickType_t last_rssi = 0;
    for (;;) {
        if (xQueueReceive((QueueHandle_t)arg, &req, pdMS_TO_TICKS(500)) != pdTRUE) {
            if (s_status.wifi == OGUZ_WIFI_CONNECTED && xTaskGetTickCount() - last_rssi >= pdMS_TO_TICKS(3000)) {
                last_rssi = xTaskGetTickCount();
                wifi_ap_record_t ap;
                if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) rssi = ap.rssi;
                taskENTER_CRITICAL(&s_lock);
                s_status.rssi = rssi;
                taskEXIT_CRITICAL(&s_lock);
            }
            if (s_sntp_pending && esp_sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
                s_sntp_pending = false;
                taskENTER_CRITICAL(&s_lock);
                s_status.clock_synced = true;
                taskEXIT_CRITICAL(&s_lock);
            }
            continue;
        }
        switch (req.type) {
            case REQ_SCAN:
                if (ensure_wifi_started() && !s_scanning && s_status.wifi != OGUZ_WIFI_CONNECTING) {
                    set_job(OGUZ_NET_JOB_NONE, "WIFI TARANIYOR");
                    taskENTER_CRITICAL(&s_lock);
                    s_scanning = true;
                    taskEXIT_CRITICAL(&s_lock);
                    const wifi_scan_config_t scan_cfg = {.show_hidden = false, .scan_type = WIFI_SCAN_TYPE_ACTIVE};
                    if (esp_wifi_scan_start(&scan_cfg, false) != ESP_OK) {
                        s_scanning = false;
                        notify_user("Wi-Fi taraması başlatılamadı");
                    }
                }
                break;
            case REQ_CONNECT:
                if (!wait_for_wifi(15000)) {
                    notify_user("Wi-Fi bağlantısı kurulamadı");
                    s_target_pass[0] = '\0';
                }
                break;
            case REQ_DISCONNECT:
                s_radio_abort = true;
                s_target_ssid[0] = '\0';
                memset(s_target_pass, 0, sizeof(s_target_pass));
                xEventGroupClearBits(s_wifi_events, WIFI_DONE_BITS);
                taskENTER_CRITICAL(&s_lock);
                s_status.wifi = OGUZ_WIFI_OFF;
                s_status.rssi = 0;
                s_status.ip[0] = '\0';
                s_status.connected_ssid[0] = '\0';
                taskEXIT_CRITICAL(&s_lock);
                (void)esp_wifi_disconnect();
                (void)esp_wifi_stop();
                s_wifi_started=false;
                notify_user("Wi-Fi kapatıldı");
                break;
            case REQ_NEWS:
                run_news_job(req.source);
                taskENTER_CRITICAL(&s_lock);
                s_job_reserved = false;
                taskEXIT_CRITICAL(&s_lock);
                break;
            case REQ_NTP:
                run_ntp_job();
                taskENTER_CRITICAL(&s_lock);
                s_job_reserved = false;
                taskEXIT_CRITICAL(&s_lock);
                break;
            case REQ_RADIO:
                run_radio_job(&req);
                taskENTER_CRITICAL(&s_lock);
                s_job_reserved = false;
                taskEXIT_CRITICAL(&s_lock);
                break;
            default: break;
        }
    }
}

esp_err_t oguz_net_init(oguz_net_news_cb_t news_cb, oguz_net_event_cb_t event_cb, void *ctx) {
    if (s_inited) return ESP_OK;
    memset(&s_status, 0, sizeof(s_status));
    s_status.wifi = OGUZ_WIFI_OFF;
    s_news_cb = news_cb;
    s_event_cb = event_cb;
    s_cb_ctx = ctx;
    s_wifi_events = xEventGroupCreate();
    if (!s_wifi_events) return ESP_ERR_NO_MEM;
    esp_err_t init_err=esp_netif_init();
    if (init_err!=ESP_OK && init_err!=ESP_ERR_INVALID_STATE) return init_err;
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    s_netif = esp_netif_create_default_wifi_sta();
    if (!s_netif) return ESP_ERR_NO_MEM;
    /* Allocate/start Wi-Fi only after an explicit scan/connect request. */
    err=esp_event_handler_instance_register(WIFI_EVENT,ESP_EVENT_ANY_ID,on_wifi_event,NULL,NULL);
    if (err!=ESP_OK) return err;
    err=esp_event_handler_instance_register(IP_EVENT,IP_EVENT_STA_GOT_IP,on_wifi_event,NULL,NULL);
    if (err!=ESP_OK) return err;
    /* Deliberately do not esp_wifi_start(): zero RF and zero DHCP at boot. */
    s_req_queue = xQueueCreate(4, sizeof(net_request_t));
    if (!s_req_queue) return ESP_ERR_NO_MEM;
    if (xTaskCreatePinnedToCore(net_task, "oguz_net", 12288, s_req_queue, 4, &s_net_task, 0) != pdPASS) return ESP_ERR_NO_MEM;
    s_inited = true;
    return ESP_OK;
}

void oguz_net_get_status(oguz_net_status_t *out) {
    if (!out) return;
    taskENTER_CRITICAL(&s_lock);
    *out = s_status;
    taskEXIT_CRITICAL(&s_lock);
}

size_t oguz_net_get_aps(oguz_ap_info_t *out, size_t max_aps) {
    if (!out || max_aps == 0) return 0;
    taskENTER_CRITICAL(&s_lock);
    const size_t n = s_status.ap_count < max_aps ? s_status.ap_count : max_aps;
    if (n) memcpy(out, s_aps, n * sizeof(*out));
    taskEXIT_CRITICAL(&s_lock);
    return n;
}

static esp_err_t enqueue(const net_request_t *req) {
    if (!s_inited || !s_req_queue || !req) return ESP_ERR_INVALID_STATE;
    return xQueueSend(s_req_queue, req, pdMS_TO_TICKS(50)) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

/* Reserve before queueing: repeated keypresses must not schedule another TLS
 * session while the first request is still waiting in the network queue. */
static esp_err_t enqueue_exclusive(const net_request_t *req) {
    taskENTER_CRITICAL(&s_lock);
    const bool busy = s_job_reserved || s_status.job != OGUZ_NET_JOB_NONE;
    if (!busy) s_job_reserved = true;
    taskEXIT_CRITICAL(&s_lock);
    if (busy) return ESP_ERR_INVALID_STATE;
    esp_err_t err = enqueue(req);
    if (err != ESP_OK) {
        taskENTER_CRITICAL(&s_lock);
        s_job_reserved = false;
        taskEXIT_CRITICAL(&s_lock);
    }
    return err;
}

esp_err_t oguz_net_wifi_scan(void) {
    const net_request_t req = {.type = REQ_SCAN};
    return enqueue(&req);
}

esp_err_t oguz_net_wifi_connect(const char *ssid, const char *password) {
    if (!ssid || !ssid[0] || strlen(ssid) > 32u) return ESP_ERR_INVALID_ARG;
    if (password && strlen(password) > 64u) return ESP_ERR_INVALID_ARG;
    if (password && password[0] && strlen(password) < 8) return ESP_ERR_INVALID_SIZE;
    snprintf(s_target_ssid, sizeof(s_target_ssid), "%s", ssid);
    snprintf(s_target_pass, sizeof(s_target_pass), "%s", password ? password : "");
    taskENTER_CRITICAL(&s_lock);
    snprintf(s_status.connected_ssid, sizeof(s_status.connected_ssid), "%s", ssid);
    s_status.wifi = OGUZ_WIFI_CONNECTING;
    taskEXIT_CRITICAL(&s_lock);
    const net_request_t req = {.type = REQ_CONNECT};
    return enqueue(&req);
}

void oguz_net_wifi_disconnect(void) {
    oguz_net_stop_radio();
    const net_request_t req = {.type = REQ_DISCONNECT};
    (void)enqueue(&req);
}

esp_err_t oguz_net_fetch_news(void) { return oguz_net_fetch_news_source(0); }
esp_err_t oguz_net_fetch_news_source(uint8_t source) {
    if (source >= OGUZ_NEWS_SOURCES) return ESP_ERR_INVALID_ARG;
    const net_request_t req = {.type = REQ_NEWS, .source=source};
    return enqueue_exclusive(&req);
}

esp_err_t oguz_net_play_radio(const char *url, const char *title) {
    if (!url || strncmp(url, "https://", 8) != 0 || strlen(url) >= OGUZ_HLS_URL) return ESP_ERR_INVALID_ARG;
    net_request_t req;
    memset(&req, 0, sizeof(req));
    req.type = REQ_RADIO;
    snprintf(req.url, sizeof(req.url), "%s", url);
    snprintf(req.title, sizeof(req.title), "%s", title ? title : "RADYO");
    return enqueue_exclusive(&req);
}

void oguz_net_stop_radio(void) {
    taskENTER_CRITICAL(&s_lock);
    s_radio_abort = true;
    if (s_radio_session) s_radio_session->abort = true;
    taskEXIT_CRITICAL(&s_lock);
    oguz_audio_stop();
}

esp_err_t oguz_net_sync_time(void) {
    const net_request_t req = {.type = REQ_NTP};
    return enqueue_exclusive(&req);
}
