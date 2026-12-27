#include "oguz_net.h"
#include "oguz_ai.h"
#include "oguz_audio.h"
#include "oguz_hls.h"
#include "oguz_wifi_flow.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <sys/time.h>
#include <errno.h>

#include "esp_event.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_system.h"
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
#define WIFI_STOPPED_BIT BIT2
#define WIFI_STARTED_BIT BIT3
#define WIFI_ASSOCIATED_BIT BIT4
#define WIFI_DISCONNECT_ACK_BIT BIT5
#define WIFI_FENCE_BIT BIT6
#define WIFI_SCAN_READY_BIT BIT7
ESP_EVENT_DEFINE_BASE(OGUZ_NET_CONTROL);
#define WIFI_DONE_BITS (WIFI_CONNECTED_BIT | WIFI_FAILED_BIT)
#define RSS_MAX_WIRE_BYTES (128 * 1024)
#define REDIRECT_MAX 3

static const char *TAG = "oguz_net";
static EventGroupHandle_t s_wifi_events;
static esp_netif_t *s_netif;
static esp_netif_t *s_ap_netif;
static bool s_ap_active;
static TaskHandle_t s_net_task;
static QueueHandle_t s_req_queue;
static bool s_inited;
static bool s_wifi_initialized;
static bool s_wifi_started;
static bool s_scanning;
static bool s_scan_pending;
static bool s_connect_pending;
static oguz_wifi_flow_t s_join;
static uint8_t s_target_channel,s_target_bssid[6];
static bool s_target_pinned;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static oguz_net_status_t s_status;
static oguz_ap_info_t s_aps[OGUZ_NET_MAX_APS];
static char s_target_ssid[OGUZ_SSID_BYTES];
static char s_target_pass[OGUZ_PASS_BYTES];
static oguz_net_news_cb_t s_news_cb;
static oguz_net_event_cb_t s_event_cb;
static oguz_net_ai_cb_t s_ai_cb;
static oguz_net_text_cb_t s_translate_cb;
static oguz_net_text_cb_t s_weather_cb;
static void *s_cb_ctx;
static bool s_sntp_started;
static bool s_sntp_pending;
static atomic_bool s_radio_abort;
/* Shared read buffer. Keeping 2 KiB off the 12 KiB net-task stack leaves room
 * for the mbedTLS handshake on the no-PSRAM board; also holds HLS manifests. */
static uint8_t s_io_buf[4096];
static bool s_job_reserved; /* covers queued as well as running TLS/NTP jobs */
static oguz_stream_session_t *s_radio_session;
/* Archy Radio allocates its stream buffer before Wi-Fi and TLS fragment the
 * heap. This 12 KiB static ring is the same idea: one contiguous block for the
 * firmware lifetime, never a per-session malloc on the no-PSRAM board. */
#define RADIO_RING_BYTES (24u * 1024u)

/* One session object for the firmware lifetime. It is only reused after the
 * audio task acknowledged the previous consumer_done, so no heap calloc/free
 * is needed for each station change. */
static oguz_stream_session_t s_radio_session_storage;

/* rc55: onceki radyo oturumu tamamen birakilmadan (ring silinmeden) TLS
 * acma; heap parcaliysa RSS/radio handshake'i ESP_FAIL ile duser. */
static void wait_radio_retired(void) {
    for (unsigned i = 0u; i < 60u; ++i) {
        taskENTER_CRITICAL(&s_lock);
        oguz_stream_session_t *s = s_radio_session;
        taskEXIT_CRITICAL(&s_lock);
        if (!s) return;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    ESP_LOGW(TAG, "radio retired wait timed out (heap %u largest %u)",
             (unsigned)esp_get_free_heap_size(),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}
static volatile bool s_radio_job_alive;

typedef enum {
    REQ_NONE = 0,
    REQ_SCAN,
    REQ_CONNECT,
    REQ_DISCONNECT,
    REQ_NEWS,
    REQ_RADIO,
    REQ_NTP,
    REQ_AI_WEB,
    REQ_TRANSLATE,
    REQ_WEATHER,
} net_request_type_t;

typedef struct {
    net_request_type_t type;
    char url[OGUZ_HLS_URL];
    char title[192]; /* rc54: ceviri metni/soru uzun olabilir */
    uint8_t source;
    char ssid[OGUZ_SSID_BYTES],password[OGUZ_PASS_BYTES];
    uint8_t channel,bssid[6];
    bool pinned;
} net_request_t;
static esp_err_t enqueue_exclusive(const net_request_t *req); /* rc54: asagidaki job API'leri kullanir */

static void set_job(oguz_net_job_t job, const char *message) {
    taskENTER_CRITICAL(&s_lock);
    s_status.job = job;
    if (message) snprintf(s_status.message, sizeof(s_status.message), "%s", message);
    taskEXIT_CRITICAL(&s_lock);
}

static void notify_user(const char *message) {
    if (s_event_cb) s_event_cb(message, s_cb_ctx);
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    if(base==OGUZ_NET_CONTROL){xEventGroupSetBits(s_wifi_events,WIFI_FENCE_BIT);return;}
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        xEventGroupSetBits(s_wifi_events,WIFI_STARTED_BIT);
        taskENTER_CRITICAL(&s_lock);
        if (s_status.wifi == OGUZ_WIFI_OFF) s_status.wifi = OGUZ_WIFI_IDLE;
        taskEXIT_CRITICAL(&s_lock);
    } else if(base==WIFI_EVENT && id==WIFI_EVENT_STA_CONNECTED){
        taskENTER_CRITICAL(&s_lock);
        bool accepted=oguz_wifi_flow_associated(&s_join);
        if(accepted)snprintf(s_status.message,sizeof(s_status.message),"Modeme bağlı · IP bekleniyor (DHCP)");
        taskEXIT_CRITICAL(&s_lock);
        if(accepted){xEventGroupSetBits(s_wifi_events,WIFI_ASSOCIATED_BIT);ESP_LOGI(TAG,"STA associated; waiting DHCP");notify_user("Modeme bağlandı; IP alınıyor...");}
    } else if(base==WIFI_EVENT && id==WIFI_EVENT_STA_STOP){
        xEventGroupSetBits(s_wifi_events,WIFI_STOPPED_BIT);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *ev=data;
        uint16_t reason=ev?ev->reason:0;
        ESP_LOGW(TAG,"STA disconnected reason=%u",reason);
        xEventGroupSetBits(s_wifi_events,WIFI_DISCONNECT_ACK_BIT);
        xEventGroupClearBits(s_wifi_events,WIFI_CONNECTED_BIT);
        taskENTER_CRITICAL(&s_lock);
        bool failed=oguz_wifi_flow_disconnected(&s_join,reason);
        s_status.rssi=0;s_status.ip[0]='\0';
        if(failed){s_status.wifi=OGUZ_WIFI_FAILED;s_status.disconnect_reason=reason;
            snprintf(s_status.message,sizeof(s_status.message),"%s (%u)",oguz_wifi_reason(reason),reason);}
        taskEXIT_CRITICAL(&s_lock);
        if(failed)xEventGroupSetBits(s_wifi_events,WIFI_FAILED_BIT);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = data;
        taskENTER_CRITICAL(&s_lock);
        if(!oguz_wifi_flow_ip(&s_join)){taskEXIT_CRITICAL(&s_lock);return;}
        s_status.wifi = OGUZ_WIFI_CONNECTED;
        s_status.disconnect_reason=0;
        snprintf(s_status.ip, sizeof(s_status.ip), IPSTR, IP2STR(&ev->ip_info.ip));
        snprintf(s_status.message, sizeof(s_status.message), "Bağlandı · " IPSTR,IP2STR(&ev->ip_info.ip));
        taskEXIT_CRITICAL(&s_lock);
        xEventGroupClearBits(s_wifi_events, WIFI_FAILED_BIT);
        xEventGroupSetBits(s_wifi_events, WIFI_CONNECTED_BIT);
        notify_user("Wi-Fi bağlandı");
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        /* Event task has only 2304 bytes. Never build record/sort arrays
         * or call UI callbacks here; the network worker owns scan results. */
        xEventGroupSetBits(s_wifi_events,WIFI_SCAN_READY_BIT);
    }
}

static bool ensure_wifi_initialized(void) {
    if (s_wifi_initialized) return true;
    ESP_LOGI(TAG,"Wi-Fi pre-init heap=%u largest=%u",(unsigned)esp_get_free_heap_size(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    const wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err=esp_wifi_init(&cfg);
    if (err!=ESP_OK) {
        ESP_LOGE(TAG,"Wi-Fi init deferred request failed: %s",esp_err_to_name(err));
        notify_user("Wi-Fi için yeterli bellek yok veya sürücü açılamadı");
        return false;
    }
    s_wifi_initialized=true;
    (void)esp_wifi_set_storage(WIFI_STORAGE_RAM);
    (void)esp_wifi_set_ps(WIFI_PS_NONE);
    return true;
}

static bool ensure_wifi_started(void) {
    if (!ensure_wifi_initialized()) return false;
    /* 12/13 channels are legal in TR; world default can prevent joining an
     * AP discovered on these channels. Keep 802.11d auto country policy. */
    const wifi_country_t country={.cc="TR",.schan=1,.nchan=13,.max_tx_power=20,.policy=WIFI_COUNTRY_POLICY_AUTO};
    (void)esp_wifi_set_country(&country);
    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) == ESP_OK && (mode == WIFI_MODE_STA || mode == WIFI_MODE_APSTA) && s_wifi_started) return true;
    if (esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK) return false;
    esp_err_t err = esp_wifi_start();
    s_wifi_started=err==ESP_OK;
    return s_wifi_started;
}


/* rc50 SoftAP: oguz_fileserver captive portal icin APSTA ac/kapa. */
esp_err_t oguz_net_ap_start(const char *ssid, const char *password) {
    if (!ssid || !ssid[0]) return ESP_ERR_INVALID_ARG;
    if (!s_inited) return ESP_ERR_INVALID_STATE;
    if (!s_ap_netif) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
        if (!s_ap_netif) return ESP_ERR_NO_MEM;
    }
    if (!ensure_wifi_initialized()) return ESP_FAIL;
    const wifi_country_t country={.cc="TR",.schan=1,.nchan=13,.max_tx_power=20,.policy=WIFI_COUNTRY_POLICY_AUTO};
    (void)esp_wifi_set_country(&country);
    wifi_config_t cfg = {0};
    const size_t slen = strlen(ssid) < 32u ? strlen(ssid) : 32u;
    memcpy(cfg.ap.ssid, ssid, slen);
    cfg.ap.ssid_len = (uint8_t)slen;
    cfg.ap.channel = 1;
    cfg.ap.max_connection = 4;
    cfg.ap.pmf_cfg.required = false;
    if (password && strlen(password) >= 8u) {
        const size_t plen = strlen(password) < 64u ? strlen(password) : 64u;
        memcpy(cfg.ap.password, password, plen);
        cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
    } else {
        cfg.ap.authmode = WIFI_AUTH_OPEN;
    }
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SoftAP mode failed: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_wifi_set_config(WIFI_IF_AP, &cfg);
    memset(&cfg, 0, sizeof(cfg));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SoftAP config failed: %s", esp_err_to_name(err));
        return err;
    }
    if (!s_wifi_started) {
        err = esp_wifi_start();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "SoftAP start failed: %s", esp_err_to_name(err));
            return err;
        }
        s_wifi_started = true;
    }
    /* rc53: AP adresini acikca 192.168.4.1/24'e sabitle — varsayilan
     * netif IP'sine guvenmek PC'den baglantiyi belirsizlestiriyordu */
    {
        esp_netif_ip_info_t ipi;
        if (esp_netif_get_ip_info(s_ap_netif, &ipi) == ESP_OK) {
            /* lwip adresi little-endian bayt duzeninde saklar */
            ipi.ip.addr = 192u | (168u << 8) | (4u << 16) | (1u << 24);
            ipi.netmask.addr = 255u | (255u << 8) | (255u << 16);
            ipi.gw.addr = ipi.ip.addr;
            esp_netif_set_ip_info(s_ap_netif, &ipi);
        }
    }
    const esp_err_t derr = esp_netif_dhcps_start(s_ap_netif);
    if (derr != ESP_OK && derr != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "SoftAP DHCP server: %s", esp_err_to_name(derr));
    }
    s_ap_active = true;
    ESP_LOGI(TAG, "SoftAP acildi: %s", ssid);
    return ESP_OK;
}

void oguz_net_ap_stop(void) {
    if (!s_ap_active) return;
    if (s_ap_netif) {
        const esp_err_t err = esp_netif_dhcps_stop(s_ap_netif);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            ESP_LOGW(TAG, "SoftAP DHCP stop: %s", esp_err_to_name(err));
        }
    }
    if (s_wifi_started) {
        (void)esp_wifi_set_mode(WIFI_MODE_STA);
    }
    s_ap_active = false;
}

bool oguz_net_ap_active(void) { return s_ap_active; }

/* Bruce-style persistent STA scan -> selected BSSID/channel -> bounded join.
 * IDF event fence drains old events without cycling the Wi-Fi driver. */
static bool wait_for_wifi(uint32_t timeout_ms) {
    taskENTER_CRITICAL(&s_lock);
    bool connected=s_status.wifi==OGUZ_WIFI_CONNECTED;
    taskEXIT_CRITICAL(&s_lock);
    if(connected)return true;
    if(!s_target_ssid[0] || !ensure_wifi_started())return false;
    if(timeout_ms<70000)timeout_ms=70000;
    for(unsigned attempt=1;attempt<=2;++attempt){
        taskENTER_CRITICAL(&s_lock);
        oguz_wifi_flow_reset(&s_join,attempt);
        s_status.wifi=OGUZ_WIFI_CONNECTING;s_status.connect_attempt=(uint8_t)attempt;
        s_status.ip[0]='\0';s_status.disconnect_reason=0;
        snprintf(s_status.message,sizeof(s_status.message),"Bağlanıyor %u/2 · 2.4 GHz",attempt);
        taskEXIT_CRITICAL(&s_lock);
        /* Bruce WiFi.mode(STA), delay(10), WiFi.begin(...): keep the
         * already-started STA from scanning. Do NOT stop/start the driver or
         * tear down netif/DHCP after selecting an AP. */
        (void)esp_wifi_scan_stop();
        xEventGroupClearBits(s_wifi_events,WIFI_DONE_BITS|WIFI_ASSOCIATED_BIT|WIFI_DISCONNECT_ACK_BIT|WIFI_FENCE_BIT);
        wifi_ap_record_t prior;
        bool was_associated=esp_wifi_sta_get_ap_info(&prior)==ESP_OK;
        esp_err_t disc=esp_wifi_disconnect();
        if(was_associated && disc==ESP_OK){
            if(!(xEventGroupWaitBits(s_wifi_events,WIFI_DISCONNECT_ACK_BIT,pdFALSE,pdFALSE,pdMS_TO_TICKS(2000))&WIFI_DISCONNECT_ACK_BIT))break;
        }
        if(esp_event_post(OGUZ_NET_CONTROL,0,NULL,0,pdMS_TO_TICKS(500))!=ESP_OK)break;
        if(!(xEventGroupWaitBits(s_wifi_events,WIFI_FENCE_BIT,pdFALSE,pdFALSE,pdMS_TO_TICKS(2000))&WIFI_FENCE_BIT))break;
        s_scanning=false;
        vTaskDelay(pdMS_TO_TICKS(10));
        (void)esp_wifi_set_ps(WIFI_PS_NONE);
        (void)esp_wifi_set_bandwidth(WIFI_IF_STA,WIFI_BW_HT20);
        wifi_config_t cfg={0};
        memcpy(cfg.sta.ssid,s_target_ssid,strnlen(s_target_ssid,sizeof(cfg.sta.ssid)));
        memcpy(cfg.sta.password,s_target_pass,strnlen(s_target_pass,sizeof(cfg.sta.password)));
        cfg.sta.scan_method=WIFI_ALL_CHANNEL_SCAN;
        cfg.sta.failure_retry_cnt=2;
        cfg.sta.listen_interval=3;
        cfg.sta.threshold.authmode=s_target_pass[0]?WIFI_AUTH_WPA_PSK:WIFI_AUTH_OPEN;
        cfg.sta.pmf_cfg.capable=true;cfg.sta.pmf_cfg.required=false;
        cfg.sta.sae_pwe_h2e=WPA3_SAE_PWE_BOTH;
        if(attempt==1 && s_target_pinned){cfg.sta.channel=s_target_channel;cfg.sta.bssid_set=true;memcpy(cfg.sta.bssid,s_target_bssid,6);}
        if(esp_wifi_set_config(WIFI_IF_STA,&cfg)!=ESP_OK)break;
        memset(&cfg,0,sizeof(cfg)); /* no password copies linger on worker stack */
        xEventGroupClearBits(s_wifi_events,WIFI_DONE_BITS);
        taskENTER_CRITICAL(&s_lock);s_join.phase=OGUZ_JOIN_WAIT;taskEXIT_CRITICAL(&s_lock);
        esp_err_t connect_err=esp_wifi_connect();
        ESP_LOGI(TAG,"Join attempt=%u channel=%u pinned=%d result=%s",attempt,
            attempt==1?s_target_channel:0,attempt==1&&s_target_pinned,esp_err_to_name(connect_err));
        if(connect_err!=ESP_OK){ESP_LOGE(TAG,"STA connect start failed: %s",esp_err_to_name(connect_err));break;}
        /* Association and DHCP are independent deadlines. Do not report a
         * password error for an AP that accepted us but did not lease an IP. */
        EventBits_t bits=xEventGroupWaitBits(s_wifi_events,WIFI_DONE_BITS|WIFI_ASSOCIATED_BIT,pdFALSE,pdFALSE,pdMS_TO_TICKS(20000));
        if(bits&WIFI_CONNECTED_BIT)return true;
        if((bits&WIFI_ASSOCIATED_BIT) && !(bits&WIFI_FAILED_BIT)){
            esp_netif_dhcp_status_t dhcp;
            if(esp_netif_dhcpc_get_status(s_netif,&dhcp)==ESP_OK && dhcp!=ESP_NETIF_DHCP_STARTED){
                esp_err_t e=esp_netif_dhcpc_start(s_netif);ESP_LOGI(TAG,"DHCP start: %s",esp_err_to_name(e));
            }
            bits=xEventGroupWaitBits(s_wifi_events,WIFI_DONE_BITS,pdFALSE,pdFALSE,pdMS_TO_TICKS(30000));
            if(bits&WIFI_CONNECTED_BIT)return true;
        }
        taskENTER_CRITICAL(&s_lock);
        if(s_join.phase==OGUZ_JOIN_WAIT || s_join.phase==OGUZ_JOIN_DHCP){s_join.reason=s_join.phase==OGUZ_JOIN_DHCP?65534:65535;s_join.phase=OGUZ_JOIN_FAILED;}
        s_status.disconnect_reason=s_join.reason;
        taskEXIT_CRITICAL(&s_lock);
        ESP_LOGW(TAG,"Join attempt %u ended, reason=%u",attempt,s_join.reason);
    }
    taskENTER_CRITICAL(&s_lock);
    s_status.wifi=OGUZ_WIFI_FAILED;
    if(!s_join.reason)s_join.reason=65535;
    s_join.phase=OGUZ_JOIN_FAILED;s_status.disconnect_reason=s_join.reason;
    snprintf(s_status.message,sizeof(s_status.message),"%s (%u)",oguz_wifi_reason(s_join.reason),s_join.reason);
    taskEXIT_CRITICAL(&s_lock);
    return false;
}

/* One HTTP GET for radio and RSS. This follows the Archy Radio architecture:
 * both http:// and https:// are accepted, HTTP may upgrade to HTTPS, and the
 * radio path deliberately skips certificate verification. The full CA bundle
 * does not fit comfortably on this no-PSRAM board, and a clock-less device must
 * not turn a public stream into a dead end. HTTPS never downgrades to HTTP. */
static struct { char content_type[96]; int http_status, tls_code, tls_flags; } s_http_meta;
static esp_err_t on_http_event(esp_http_client_event_t *ev) {
    if (ev->event_id==HTTP_EVENT_ON_HEADER && ev->header_key && ev->header_value
        && !strcasecmp(ev->header_key,"Content-Type"))
        snprintf(s_http_meta.content_type,sizeof(s_http_meta.content_type),"%s",ev->header_value);
    if (ev->event_id==HTTP_EVENT_ERROR)
        (void)esp_http_client_get_and_clear_last_tls_error(ev->client,&s_http_meta.tls_code,&s_http_meta.tls_flags);
    return ESP_OK;
}
static bool is_http_url(const char *url) {
    return url && (!strncmp(url,"http://",7) || !strncmp(url,"https://",8));
}
static esp_err_t open_url_once(const char *url, esp_http_client_handle_t *out_client,
                               char *final_url, size_t final_cap, size_t max_body, int *out_status,
                               bool insecure) {
    if (!is_http_url(url)) return ESP_ERR_INVALID_ARG;
    snprintf(final_url, final_cap, "%s", url);
    for (int hop = 0; hop <= REDIRECT_MAX; ++hop) {
        memset(&s_http_meta,0,sizeof(s_http_meta));
        const esp_http_client_config_t cfg = {
            .event_handler = on_http_event,
            .url = final_url,
            .crt_bundle_attach = insecure ? NULL : esp_crt_bundle_attach,
            .timeout_ms = 8000,
            .buffer_size = 1024,
            .buffer_size_tx = 512,
            .disable_auto_redirect = true,
            .max_authorization_retries = 0,
            .keep_alive_enable = false,
            .skip_cert_common_name_check = true,
            .user_agent = "OguzDows-Cep/0.2 (M5Cardputer-ADV)",
        };
        esp_http_client_handle_t client = esp_http_client_init(&cfg);
        if (!client) return ESP_ERR_NO_MEM;
        esp_http_client_set_header(client, "Accept-Encoding", "identity");
        esp_http_client_set_header(client,"Icy-MetaData","0");
        esp_err_t err = esp_http_client_open(client, 0);
        if (err != ESP_OK) {
            int tls_error = 0, tls_flags = 0;
            (void)esp_http_client_get_and_clear_last_tls_error(client, &tls_error, &tls_flags);
            ESP_LOGE(TAG, "HTTP open failure: %s, TLS=0x%x, verify=0x%x", esp_err_to_name(err), tls_error, tls_flags);
            esp_http_client_cleanup(client);
            return err;
        }
        const int64_t content_len = esp_http_client_fetch_headers(client);
        const int status = esp_http_client_get_status_code(client);
        s_http_meta.http_status=status;
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            if (hop == REDIRECT_MAX) {
                esp_http_client_cleanup(client);
                return ESP_ERR_HTTP_MAX_REDIRECT;
            }
            if (esp_http_client_set_redirection(client) != ESP_OK) {
                esp_http_client_cleanup(client);
                return ESP_ERR_INVALID_ARG;
            }
            char next[OGUZ_HLS_URL];
            if (esp_http_client_get_url(client, next, sizeof(next)) != ESP_OK
                || !is_http_url(next) || strlen(next) >= final_cap
                || (!strncmp(final_url, "https://", 8) && strncmp(next, "https://", 8) != 0)) {
                esp_http_client_cleanup(client);
                return ESP_ERR_INVALID_ARG;
            }
            snprintf(final_url, final_cap, "%s", next);
            esp_http_client_cleanup(client);
            continue;
        }
        /* Icecast sometimes answers 206 for a live stream even without Range. */
        if (status != 200 && status != 206) {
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

/* RSS tries the normal CA bundle first and only falls back to the Archy-style
 * verification-free profile when the handshake cannot fit or the certificate
 * chain is rejected. Radio passes verify_first=false: a public stream must not
 * spend the last 30 KiB of internal heap on a CA bundle. */
static esp_err_t open_url(const char *url, esp_http_client_handle_t *out_client,
                          char *final_url, size_t final_cap, size_t max_body,
                          int *out_status, bool verify_first) {
    if (!verify_first) {
        return open_url_once(url, out_client, final_url, final_cap, max_body, out_status, true);
    }
    esp_err_t err = open_url_once(url, out_client, final_url, final_cap, max_body, out_status, false);
    if (err == ESP_OK) return ESP_OK;
    if (err == ESP_ERR_INVALID_ARG || err == ESP_ERR_INVALID_SIZE || err == ESP_ERR_HTTP_MAX_REDIRECT) return err;
    if (err == ESP_FAIL && *out_status >= 400) return err;
    ESP_LOGW(TAG, "Verified TLS failed (%s); retrying insecure for public feed", esp_err_to_name(err));
    return open_url_once(url, out_client, final_url, final_cap, max_body, out_status, true);
}

static const char *const NEWS_URLS[OGUZ_NEWS_SOURCES] = {
    OGUZ_TRT_NEWS_URL, OGUZ_TRT_ECONOMY_URL,
    OGUZ_TRT_SPORT_URL, OGUZ_TRT_TECH_URL
};
const char *oguz_net_news_source_name(uint8_t source) {
    static const char *const names[]={"TRT Gündem","TRT Ekonomi","TRT Spor","TRT Teknoloji"};
    return names[source<OGUZ_NEWS_SOURCES?source:0];
}
/* Mutually exclusive network jobs share ONE static workspace on the no-PSRAM
 * board. RSS parsing and the HLS playlist/TS demuxer are never live together;
 * the 2 KiB manifest uses the existing s_io_buf instead of a second 6 KiB BSS
 * allocation. This returns ~6 KiB of permanently reserved DIRAM to the heap. */
typedef struct {
    oguz_hls_playlist_t list;
    oguz_ts_t ts;
} hls_workspace_t;
typedef union {
    oguz_rss_parser_t rss;
    hls_workspace_t hls;
} net_workspace_t;
static net_workspace_t s_workspace_pool;
static net_workspace_t *s_net_workspace = &s_workspace_pool;
#define s_rss_parser s_net_workspace->rss
#define s_hls_list s_net_workspace->hls.list
#define s_ts s_net_workspace->hls.ts
/* rc41: tek bir feed'in açılması + akışlı ayrıştırılması. Kategori boş
 * dönerse run_news_job() aynı iş alanını (union) yeniden kullanarak Son Dakika
 * akışını dener; ikinci bir RSS ayrıştırıcısı için heap ayrılmaz. */
static esp_err_t read_one_feed(const char *url, oguz_rss_parser_t *parser, int *status) {
    esp_http_client_handle_t client = NULL;
    char final_url[256];
    esp_err_t err = open_url(url, &client, final_url, sizeof(final_url),
                             RSS_MAX_WIRE_BYTES, status, true);
    if (err != ESP_OK) return err;
    oguz_rss_init(parser);
    char *chunk = (char *)s_io_buf;
    const size_t chunk_size = sizeof(s_io_buf);
    size_t total = 0;
    while (total < RSS_MAX_WIRE_BYTES && !(parser->count >= OGUZ_RSS_MAX_ITEMS && !parser->_in_item)) {
        const int got = esp_http_client_read(client, chunk, (int)chunk_size);
        if (got < 0) { err = ESP_FAIL; break; }
        if (got == 0) {
            if (!esp_http_client_is_complete_data_received(client)) err = ESP_ERR_TIMEOUT;
            break;
        }
        oguz_rss_feed(parser, chunk, (size_t)got);
        total += (size_t)got;
    }
    if (parser->_in_item && parser->count) { --parser->count; parser->_in_item = false; parser->truncated = true; }
    oguz_rss_finish(parser);
    esp_http_client_cleanup(client);
    return err;
}

static void run_news_job(uint8_t source) {
    set_job(OGUZ_NET_JOB_NEWS, "RSS INDIRILIYOR");
    notify_user("Haber RSS indiriliyor...");
    taskENTER_CRITICAL(&s_lock);
    const bool have_target = s_target_ssid[0] != '\0';
    taskEXIT_CRITICAL(&s_lock);
    if (!have_target) {
        set_job(OGUZ_NET_JOB_NONE, "WIFI BAGLI DEGIL");
        notify_user("Önce Ayarlar > Wi-Fi ile bağlanın");
        if (s_news_cb) s_news_cb(NULL, ESP_ERR_INVALID_STATE, s_cb_ctx);
        return;
    }
    if (!wait_for_wifi(12000)) {
        set_job(OGUZ_NET_JOB_NONE, "WIFI YOK");
        if (s_news_cb) s_news_cb(NULL, ESP_ERR_INVALID_STATE, s_cb_ctx);
        return;
    }

    /* rc55: radyo halkasi/TLS kalintisi tamamen birakilsin; sonra bir kez
     * daha tum zincir denenir (parcali heap'te ilk deneme ESP_FAIL verebiliyor). */
    wait_radio_retired();
    ESP_LOGI(TAG, "RSS start heap=%u largest=%u",
             (unsigned)esp_get_free_heap_size(),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    const char *const urls[2] = {
        NEWS_URLS[source < OGUZ_NEWS_SOURCES ? source : 0], OGUZ_TRT_FALLBACK_URL
    };
    oguz_rss_parser_t *parser = &s_rss_parser;
    esp_err_t err = ESP_FAIL;
    int status = 0;
    for (unsigned round = 0u; round < 2u; ++round) {
        for (unsigned attempt = 0u; attempt < 2u; ++attempt) {
            status = 0;
            err = read_one_feed(urls[attempt], parser, &status);
            if (err == ESP_OK && parser->count) break;
            if (attempt == 0u && round == 0u) {
                ESP_LOGW(TAG, "RSS source %u empty/failed (HTTP %d, TLS 0x%x); trying Son Dakika",
                         (unsigned)source, status, s_http_meta.tls_code);
                notify_user("Kaynak boş; TRT Son Dakika deneniyor...");
            }
        }
        if (err == ESP_OK && parser->count) break;
        if (round == 0u) {
            ESP_LOGW(TAG, "RSS round1 failed (%s HTTP %d TLS 0x%x); reclaim+retry",
                     esp_err_to_name(err), status, s_http_meta.tls_code);
            wait_radio_retired();
            vTaskDelay(pdMS_TO_TICKS(400));
        }
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "RSS HTTPS open failed: %s (HTTP %d, TLS 0x%x, heap %u)", esp_err_to_name(err),
                 status, s_http_meta.tls_code, (unsigned)esp_get_free_heap_size());
        char detail[96];
        if (status >= 400) snprintf(detail, sizeof(detail), "RSS: HTTP %d", status);
        else if (s_http_meta.tls_code) snprintf(detail, sizeof(detail), "RSS: TLS 0x%x", s_http_meta.tls_code);
        else snprintf(detail, sizeof(detail), "RSS: %s", esp_err_to_name(err));
        set_job(OGUZ_NET_JOB_NONE, detail);
        notify_user(detail);
        if (s_news_cb) s_news_cb(NULL, err, s_cb_ctx);
        return;
    }
    set_job(OGUZ_NET_JOB_NONE, parser->count ? "HABERLER GUNCEL" : "HABER BULUNAMADI");
    if (parser->count == 0) err = ESP_ERR_NOT_FOUND;
    if (s_news_cb) s_news_cb(parser, err, s_cb_ctx);
    notify_user(err == ESP_OK ? "Haberler güncellendi" : "Haber akışı okunamadı");
}


static char s_ai_cloud_err[48] = "";
static void ai_cloud_set_err(const char *msg) {
    snprintf(s_ai_cloud_err, sizeof(s_ai_cloud_err), "%s", msg ? msg : "");
}

/* rc50: ai.json tanimli ise once bulut API denenir; hata/timeout durumunda
 * cagiran eski Wikipedia ozetine (ardindan cevrimdisi yerele) duser. */
static bool ai_try_cloud(const char *question, char *title, size_t tcap,
                         char *answer, size_t acap) {
    oguz_ai_cloud_cfg_t ccfg;
    if (!oguz_ai_load_cloud_config(OGUZ_AI_CLOUD_JSON_PATH, &ccfg)) {
        ai_cloud_set_err(oguz_ai_cloud_file_exists(OGUZ_AI_CLOUD_JSON_PATH)
                             ? "ai.json eksik alanlar"
                             : "ai.json yok (PgDn: sablon)");
        return false;
    }
    size_t body_len = 0;
    if (!oguz_ai_build_chat_request(&ccfg, question, (char *)s_io_buf,
                                    OGUZ_AI_CLOUD_REQ_BYTES, &body_len)) {
        ai_cloud_set_err("istek kurulamadi (soru uzun?)");
        return false;
    }
    /* rc52: mbedTLS dinamik tamponlarla calisir; 24 KiB bitisik blok
     * sarti parcalanmis heap'te bulutu surekli reddediyordu. NEWS
     * oturumuyla ayni 8 KiB baraji yeterli. */
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < 8192u) {
        ai_cloud_set_err("bellek: TLS alani yok");
        return false;
    }
    set_job(OGUZ_NET_JOB_AI, "AI BULUTA SORULUYOR");
    esp_http_client_config_t cfg = {
        .url = ccfg.endpoint,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 12000,
        .buffer_size = 1024,
        .buffer_size_tx = 1024,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "OguzDows-Cardputer/1.0",
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) { ai_cloud_set_err("HTTP istemcisi yok"); return false; }
    esp_http_client_set_header(c, "Content-Type", "application/json");
    char auth[OGUZ_AI_CLOUD_KEY_BYTES + 16];
    if (ccfg.api_key[0]) {
        snprintf(auth, sizeof(auth), "Bearer %s", ccfg.api_key);
        esp_http_client_set_header(c, "Authorization", auth);
    }
    esp_err_t err = esp_http_client_open(c, (int)body_len);
    int status = 0;
    size_t total = 0;
    if (err == ESP_OK && esp_http_client_write(c, (const char *)s_io_buf, (int)body_len) < 0) {
        err = ESP_FAIL;
    }
    if (err == ESP_OK) {
        (void)esp_http_client_fetch_headers(c);
        status = esp_http_client_get_status_code(c);
        if (status == 200) {
            while (total + 1u < sizeof(s_io_buf)) {
                const int n = esp_http_client_read(c, (char *)s_io_buf + total,
                                                   (int)(sizeof(s_io_buf) - 1u - total));
                if (n <= 0) break;
                total += (size_t)n;
            }
            s_io_buf[total] = '\0';
        } else {
            err = ESP_FAIL;
        }
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    if (err != ESP_OK || total == 0) {
        char det[48];
        if (status >= 400) snprintf(det, sizeof(det), "HTTP %d", status);
        else snprintf(det, sizeof(det), "%s", esp_err_to_name(err));
        ai_cloud_set_err(det);
        ESP_LOGW(TAG, "bulut AI HTTP %d: %s", status, esp_err_to_name(err));
        return false;
    }
    const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total,
                                                   (char *)s_io_buf, sizeof(s_io_buf));
    oguz_ai_result_t res;
    if (!oguz_ai_parse_chat_json((const char *)s_io_buf, clean_len, &res)) {
        ai_cloud_set_err("yanit ayristirilamadi");
        return false;
    }
    oguz_ai_sanitize_utf8(res.title, title, tcap);
    oguz_ai_sanitize_utf8(res.answer, answer, acap);
    if (answer[0] != '\0') {
        s_ai_cloud_err[0] = '\0';
        return true;
    }
    ai_cloud_set_err("bos yanit");
    return false;
}

const char *oguz_net_ai_cloud_error(void) { return s_ai_cloud_err; }


/* rc54: URL icin yuzde query-encoding (kucuk alt cubuklar korunur) */


/* rc54: kucuk GET + govdeyi s_io_buf'a oku (REQ_TRANSLATE/WEATHER ortak) */
static esp_err_t we_http_get(const char *url, const char *busy_msg, size_t *out_total, int *out_status) {
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < 6144u) return ESP_ERR_NO_MEM; /* rc55: NEWS oturum kapisiyla ayni */
    set_job(OGUZ_NET_JOB_TRANSLATE, busy_msg);
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 10000,
        .buffer_size = 1024,
        .buffer_size_tx = 512,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "OguzDows-Cardputer/1.0",
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return ESP_ERR_NO_MEM;
    esp_err_t err = esp_http_client_open(c, 0);
    size_t total = 0;
    int status = 0;
    if (err == ESP_OK) {
        (void)esp_http_client_fetch_headers(c);
        status = esp_http_client_get_status_code(c);
        if (status == 200) {
            while (total + 1u < sizeof(s_io_buf)) {
                const int n = esp_http_client_read(c, (char *)s_io_buf + total,
                                                   (int)(sizeof(s_io_buf) - 1u - total));
                if (n <= 0) break;
                total += (size_t)n;
            }
            s_io_buf[total] = '\0';
        } else {
            err = status == 404 ? ESP_ERR_NOT_FOUND : ESP_FAIL;
        }
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    set_job(OGUZ_NET_JOB_NONE, "HAZIR");
    *out_total = total;
    *out_status = status;
    return total ? ESP_OK : (err != ESP_OK ? err : ESP_ERR_NOT_FOUND);
}

static void run_translate_job(const net_request_t *req) {
    static char result[OGUZ_AI_MAX_ANSWER_BYTES + 64u];
    result[0] = '\0';
    oguz_net_text_cb_t cb = s_translate_cb;
    if (s_status.wifi != OGUZ_WIFI_CONNECTED) {
        if (cb) cb(NULL, ESP_ERR_INVALID_STATE, s_cb_ctx);
        return;
    }
    wait_radio_retired();
    char enc[384];
    oguz_ai_url_encode(enc, sizeof(enc), req->title);
    char url[OGUZ_HLS_URL];
    size_t total = 0;
    int status = 0;
    esp_err_t err = ESP_FAIL;
    /* 1) Google gtx ucu */
    snprintf(url, sizeof(url), "https://translate.googleapis.com/translate_a/single?client=gtx&%.31s&dt=t&q=%.*s",
             req->url, (int)(sizeof(enc) - 1u), enc);
    err = we_http_get(url, "CEVIRI YAPILIYOR", &total, &status);
    if (err == ESP_OK && total > 0u) {
        const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
        if (oguz_ai_parse_gtx((const char *)s_io_buf, clean_len, result, sizeof(result))) {
            if (cb) cb(result, ESP_OK, s_cb_ctx);
            return;
        }
        err = ESP_ERR_INVALID_RESPONSE;
    }
    /* 2) MyMemory yedegi (farkli saglayici, ayni metin) */
    {
        char lp[32];
        /* req.url = "sl=xx&tl=yy" — dil ciftini ayikla */
        const char *sl = strstr(req->url, "sl=");
        const char *tl = strstr(req->url, "tl=");
        snprintf(lp, sizeof(lp), "%.2s|%.2s", sl ? sl + 3 : "tr", tl ? tl + 3 : "en");
        char lp_enc[48];
        oguz_ai_url_encode(lp_enc, sizeof(lp_enc), lp);
        snprintf(url, sizeof(url), "https://api.mymemory.translated.net/get?q=%.*s&langpair=%s",
                 (int)(sizeof(enc) - 1u), enc, lp_enc);
        total = 0u; status = 0;
        const esp_err_t err2 = we_http_get(url, "CEVIRI YAPILIYOR", &total, &status);
        if (err2 == ESP_OK && total > 0u) {
            const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
            if (oguz_ai_parse_mymemory((const char *)s_io_buf, clean_len, result, sizeof(result))) {
                if (cb) cb(result, ESP_OK, s_cb_ctx);
                return;
            }
            err = ESP_ERR_INVALID_RESPONSE;
        } else if (err == ESP_FAIL) {
            err = err2;
        }
    }
    ESP_LOGW(TAG, "translate failed: %s (HTTP %d)", esp_err_to_name(err), status);
    if (cb) cb(NULL, err, s_cb_ctx);
}





static void run_weather_job(const net_request_t *req) {
    static char result[512];
    result[0] = '\0';
    oguz_net_text_cb_t cb = s_weather_cb;
    if (s_status.wifi != OGUZ_WIFI_CONNECTED) {
        if (cb) cb(NULL, ESP_ERR_INVALID_STATE, s_cb_ctx);
        return;
    }
    wait_radio_retired();
    char enc[128];
    oguz_ai_url_encode(enc, sizeof(enc), req->title);
    char url[OGUZ_HLS_URL];
    /* format: kosul,sicaklik,nem,ruzgar — virguller ayirici */
    snprintf(url, sizeof(url), "https://wttr.in/%s?format=%%C,%%t,%%h,%%w&lang=tr", enc);
    size_t total = 0;
    int status = 0;
    esp_err_t err = we_http_get(url, "HAVA DURUMU ALINIYOR", &total, &status);
    if (err != ESP_OK || total == 0u) {
        if (cb) cb(NULL, err != ESP_OK ? err : ESP_ERR_NOT_FOUND, s_cb_ctx);
        return;
    }
    const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
    if (oguz_ai_parse_wttr((const char *)s_io_buf, clean_len, result, sizeof(result))) {
        if (cb) cb(result, ESP_OK, s_cb_ctx);
    } else {
        if (cb) cb(NULL, ESP_ERR_INVALID_RESPONSE, s_cb_ctx);
    }
}

