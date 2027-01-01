#include "oguz_net.h"
#include "oguz_ai.h"
#include "oguz_audio.h"
#include "oguz_hls.h"
#include "oguz_m3u.h"          /* rc80: playlist ilk-URL + ICY baslik */
#include "oguz_charts.h"       /* rc80: radio-browser top liste */
#include "oguz_radio_catalog.h" /* rc80: istasyon havuzu (add_custom) */
#include "oguz_radio_catalog.h" /* rc56: preset codec degerleri */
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
#include "nvs.h" /* rc82: kayitli Wi-Fi (acilisda otomatik baglanma) */
#if __has_include("esp_netif_dns.h")
#include "esp_netif_dns.h" /* rc82: DHCP DNS yedegi */
#endif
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
static oguz_net_text_cb_t s_article_cb; /* rc57 */
static void *s_cb_ctx;
static bool s_sntp_started;
static bool s_sntp_pending;
static atomic_bool s_radio_abort;
static atomic_bool s_news_abort; /* rc86: haber oturumu stop'u (RADYO'ya geciste cekme yarim birakilir) */
/* Shared read buffer. Keeping 2 KiB off the 12 KiB net-task stack leaves room
 * for the mbedTLS handshake on the no-PSRAM board; also holds HLS manifests. */
static uint8_t s_io_buf[4096];
static bool s_job_reserved; /* covers queued as well as running TLS/NTP jobs */
static oguz_stream_session_t *s_radio_session;
/* rc66: rc41 olcusu — 12 KiB dinamik halka, baglantidan sonra kurulur
 * (radio_ring_create). rc56 statik 16 KiB BSS halkasi omur boyu heap'i
 * vergilendirdi; rc64 48/32 KiB heap halkalari TLS baglanma aninda heap'i
 * bosaltti. rc41'in dinamik 12 KiB deseni bilinen-iyidir. */
#define RADIO_RING_BYTES (16u * 1024u) /* rc73: 12K -> 16K jitter cover */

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
    REQ_ARTICLE, /* rc57: haber makale govdesi */
    REQ_CHARTS,  /* rc80: radio-browser top liste */
} net_request_type_t;

typedef struct {
    net_request_type_t type;
    char url[OGUZ_HLS_URL];
    char title[192]; /* rc54: ceviri metni/soru uzun olabilir */
    uint8_t source;
    uint8_t codec; /* rc56: 0=bilinmiyor/MP3, OGUZ_RADIO_CODEC_AAC=2 */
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

/* rc80: ICY StreamTitle ayrimi (Archy Radio mimarisinden esinlenme).
 * Metainterval header'dan gelir; blok sinirinda baslik ayiklanir ve status
 * ile mesaj alanina yazilir. Ses baytlari yerinde sikistirilir. */
static int s_icy_metaint;
static int s_icy_count;       /* sonraki uzunluk baytina kalan ses bayti */
static int s_icy_block_left;  /* guncel metadata blogunda kalan bayt */
static uint8_t s_icy_block[512];
static size_t s_icy_block_len;
static void icy_reset_window(int metaint) {
    s_icy_metaint = metaint > 0 ? metaint : 0;
    s_icy_count = s_icy_metaint;
    s_icy_block_left = 0;
    s_icy_block_len = 0;
}
static void icy_finish_block(void) {
    char t[64];
    if (oguz_icy_title((const char *)s_icy_block, s_icy_block_len, t, sizeof(t)) && t[0]) {
        taskENTER_CRITICAL(&s_lock);
        snprintf(s_status.icytitle, sizeof(s_status.icytitle), "%s", t);
        taskEXIT_CRITICAL(&s_lock);
        set_job(OGUZ_NET_JOB_RADIO, t);
    }
    s_icy_block_len = 0;
}
static size_t icy_strip(uint8_t *buf, size_t len) {
    if (s_icy_metaint <= 0) return len;
    size_t outp = 0;
    for (size_t i = 0; i < len; ++i) {
        const uint8_t b = buf[i];
        if (s_icy_block_left > 0) {
            if (s_icy_block_len < sizeof(s_icy_block)) s_icy_block[s_icy_block_len++] = b;
            if (--s_icy_block_left == 0) { icy_finish_block(); s_icy_count = s_icy_metaint; }
        } else if (s_icy_count > 0) {
            --s_icy_count;
            buf[outp++] = b;
        } else {
            s_icy_block_left = (int)b * 16;
            s_icy_block_len = 0;
            if (s_icy_block_left == 0) { icy_finish_block(); s_icy_count = s_icy_metaint; }
        }
    }
    return outp;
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
        /* rc82: DHCP DNS vermediyse 1.1.1.1/8.8.8.8 yedegi yaz. DNSsiz
         * "bagli" Wi-Fi radyo+haberi ayni anda oldurur (hostlar cozulemez). */
        {
            esp_netif_dns_info_t dnsinfo;
            memset(&dnsinfo, 0, sizeof(dnsinfo));
            if (esp_netif_get_dns_info(s_netif, ESP_NETIF_DNS_MAIN, &dnsinfo) == ESP_OK) {
                uint8_t db[4];
                memcpy(db, &dnsinfo.ip.u_addr.ip4.addr, sizeof(db));
                ESP_LOGI(TAG, "DNS ana: %u.%u.%u.%u", db[0], db[1], db[2], db[3]);
                if (dnsinfo.ip.u_addr.ip4.addr == 0) {
                    esp_netif_dns_info_t fb;
                    memset(&fb, 0, sizeof(fb));
                    fb.ip.type = ESP_IPADDR_TYPE_V4;
                    fb.ip.u_addr.ip4.addr = 0x01010101u; /* 1.1.1.1 (simetrik baytlar) */
                    esp_netif_set_dns_info(s_netif, ESP_NETIF_DNS_MAIN, &fb);
                    fb.ip.u_addr.ip4.addr = 0x08080808u; /* 8.8.8.8 */
                    esp_netif_set_dns_info(s_netif, ESP_NETIF_DNS_BACKUP, &fb);
                    ESP_LOGW(TAG, "DNS DHCPden gelmedi; 1.1.1.1/8.8.8.8 yedegi yazildi");
                }
            }
        }
        notify_user("Wi-Fi bağlandı");
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        /* Event task has only 2304 bytes. Never build record/sort arrays
         * or call UI callbacks here; the network worker owns scan results. */
        xEventGroupSetBits(s_wifi_events,WIFI_SCAN_READY_BIT);
    }
}

static void net_heap_settle(void); /* rc68: tanimi asagida; wifi init oncesi kullanilir */

static bool ensure_wifi_initialized(void) {
    if (s_wifi_initialized) return true;
    /* rc68: gecikmis (lazy) init, UI gezinmesi sonrasi parcali heap'te
     * ESP_ERR_NO_MEM verebiliyordu ("Wi-Fi icin yeterli bellek yok").
     * Once toparla; ilk deneme duserse bir kez daha toparlayip dene.
     * Heap sayilari her durumda loga duser (tani icin). */
    net_heap_settle();
    ESP_LOGI(TAG,"Wi-Fi pre-init heap=%u largest=%u",(unsigned)esp_get_free_heap_size(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    const wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err=esp_wifi_init(&cfg);
    if (err!=ESP_OK) {
        ESP_LOGW(TAG,"Wi-Fi init ilk deneme: %s heap=%u largest=%u; settle sonrasi tekrar",esp_err_to_name(err),(unsigned)esp_get_free_heap_size(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        net_heap_settle();
        err=esp_wifi_init(&cfg);
    }
    if (err!=ESP_OK) {
        ESP_LOGE(TAG,"Wi-Fi init basarisiz: %s heap=%u largest=%u",esp_err_to_name(err),(unsigned)esp_get_free_heap_size(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        notify_user("Wi-Fi için yeterli bellek yok veya sürücü açılamadı");
        return false;
    }
    s_wifi_initialized=true;
    (void)esp_wifi_set_storage(WIFI_STORAGE_RAM);
    (void)esp_wifi_set_ps(WIFI_PS_NONE);
    /* rc77: IDF 5.4 destekli ulke tablosunda "TR" yok (esp_wifi.h:1569
     * listesi AT..US) -> set_country_code("TR") ESP_ERR_INVALID_ARG dondu ve
     * phy_init "TR" dizgesi "invalid country code string cc=TR" uyarisi
     * uretti. TR ile ayni ETSI kanal planini (1-13) kullanan destekli kod
     * "DE" secildi; 802.11d kapali (AP ulke IE'si runtime'i degistirmesin). */
    ESP_LOGI(TAG, "Wi-Fi country DE(ETSI): %s", esp_err_to_name(esp_wifi_set_country_code("DE", false)));
    return true;
}

static bool ensure_wifi_started(void) {
    if (!ensure_wifi_initialized()) return false;
    /* 12/13 channels are legal in TR; world default can prevent joining an
     * AP discovered on these channels. Keep 802.11d auto country policy. */
    /* rc81: init'teki DE (ETSI 1-13) ile ayni plan; MANUAL politika AP'nin
     * 802.11d IE'sinin calisma aninda ulkeyi degistirmesini engeller. Eski
     * TR blogu IDF 5.4 tablosunda olmadigi icin sessizce basarisiz oluyordu. */
    const wifi_country_t country={.cc="DE",.schan=1,.nchan=13,.max_tx_power=20,.policy=WIFI_COUNTRY_POLICY_MANUAL};
    (void)esp_wifi_set_country(&country);
    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) == ESP_OK && (mode == WIFI_MODE_STA || mode == WIFI_MODE_APSTA) && s_wifi_started) return true;
    if (esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK) return false;
    net_heap_settle(); /* rc69: start oncesi parcali heap'i toparla */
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
    /* rc81: init'teki DE (ETSI 1-13) ile ayni plan; MANUAL politika AP'nin
     * 802.11d IE'sinin calisma aninda ulkeyi degistirmesini engeller. Eski
     * TR blogu IDF 5.4 tablosunda olmadigi icin sessizce basarisiz oluyordu. */
    const wifi_country_t country={.cc="DE",.schan=1,.nchan=13,.max_tx_power=20,.policy=WIFI_COUNTRY_POLICY_MANUAL};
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
/* rc82: kayitli Wi-Fi hedefi — radyo/haber acilista yeniden baglanabilsin
 * diye son basarili baglanma NVS'e yazilir (parola yalniz kendi cihazinda).
 * rc87: ayni bilgi SD'deki /sdcard/oguz/wifi.txt'e de yazilir: ilk satir
 * SSID, ikinci satir sifre, ucuncu satir bssid(hex)+kanal. NVS cihaza
 * ozgudur; SD aynasi kullanicinin sifreyi gordu/firindirdi katmanidir
 * ve her oturumda parola girme sorununu ikinci yedekten giderir. SD
 * takili degilse fopen NULL doner, sessizce gecilir. */
static void wifi_cfg_save(void) {
    nvs_handle_t h;
    if (nvs_open("oguzwifi", NVS_READWRITE, &h) != ESP_OK) return;
    (void)nvs_set_str(h, "ssid", s_target_ssid);
    (void)nvs_set_str(h, "pass", s_target_pass);
    (void)nvs_set_blob(h, "bssid", s_target_bssid, 6);
    (void)nvs_set_u8(h, "chan", s_target_channel);
    (void)nvs_set_u8(h, "pinned", s_target_pinned ? 1u : 0u);
    (void)nvs_commit(h);
    nvs_close(h);
    /* rc87: SD aynasi — /sdcard/oguz/wifi.txt (SSID / sifre / bssid+kanal).
     * Kart takili degilse fopen NULL doner, sessizce gecilir. */
    {
        char bssid_hex[13];
        snprintf(bssid_hex, sizeof(bssid_hex), "%02x%02x%02x%02x%02x%02x",
                 s_target_bssid[0], s_target_bssid[1], s_target_bssid[2],
                 s_target_bssid[3], s_target_bssid[4], s_target_bssid[5]);
        FILE *f = fopen("/sdcard/oguz/wifi.txt", "w");
        if (f) {
            fprintf(f, "%s\n%s\n%s %u\n", s_target_ssid, s_target_pass, bssid_hex, (unsigned)s_target_channel);
            fclose(f);
        }
    }
}

static void wifi_cfg_forget(void) {
    (void)remove("/sdcard/oguz/wifi.txt"); /* rc87: SD aynasini da sil (unutma gercekten unutsun) */
    nvs_handle_t h;
    if (nvs_open("oguzwifi", NVS_READWRITE, &h) != ESP_OK) return;
    (void)nvs_erase_all(h);
    (void)nvs_commit(h);
    nvs_close(h);
}

static bool wifi_cfg_load(void) {
    nvs_handle_t h;
    if (nvs_open("oguzwifi", NVS_READONLY, &h) != ESP_OK) return false;
    char ssid[OGUZ_SSID_BYTES] = "";
    char pass[OGUZ_PASS_BYTES] = "";
    size_t n = sizeof(ssid);
    const bool ok = nvs_get_str(h, "ssid", ssid, &n) == ESP_OK && ssid[0] != '\0';
    if (ok) { n = sizeof(pass); if (nvs_get_str(h, "pass", pass, &n) != ESP_OK) pass[0] = '\0'; }
    uint8_t bssid[6] = {0};
    size_t bn = sizeof(bssid);
    (void)nvs_get_blob(h, "bssid", bssid, &bn);
    uint8_t chan = 0, pinned = 0;
    (void)nvs_get_u8(h, "chan", &chan);
    (void)nvs_get_u8(h, "pinned", &pinned);
    nvs_close(h);
    if (!ok) {
        /* rc87: NVS bos (flas / ilk kurulum) -> SD aynasini dene. Satirlar:
         * 1) SSID  2) sifre  3) bssidhex kanal. */
        FILE *f = fopen("/sdcard/oguz/wifi.txt", "r");
        if (!f) return false;
        char l_ssid[OGUZ_SSID_BYTES] = "", l_pass[OGUZ_PASS_BYTES] = "", l_bssid[16] = "";
        unsigned l_chan = 0;
        bool got = fgets(l_ssid, sizeof(l_ssid), f) != NULL;
        if (got) {
            l_ssid[strcspn(l_ssid, "\r\n")] = '\0';
            if (!fgets(l_pass, sizeof(l_pass), f)) l_pass[0] = '\0';
            l_pass[strcspn(l_pass, "\r\n")] = '\0';
            if (fgets(l_bssid, sizeof(l_bssid), f)) {
                l_bssid[strcspn(l_bssid, "\r\n")] = ' ';
                unsigned bv[6] = {0};
                if (sscanf(l_bssid, "%02x%02x%02x%02x%02x%02x %u",
                           &bv[0], &bv[1], &bv[2], &bv[3], &bv[4], &bv[5], &l_chan) == 7) {
                    for (int i = 0; i < 6; ++i) s_target_bssid[i] = (uint8_t)bv[i];
                    s_target_channel = (uint8_t)l_chan;
                    s_target_pinned = l_chan != 0;
                }
            }
            fclose(f);
            if (l_ssid[0] == '\0') return false;
            snprintf(s_target_ssid, sizeof(s_target_ssid), "%s", l_ssid);
            snprintf(s_target_pass, sizeof(s_target_pass), "%s", l_pass);
            ESP_LOGI(TAG, "Kayitli Wi-Fi (SD): %s - otomatik baglanma", s_target_ssid);
            return true;
        }
        fclose(f);
        return false;
    }
    snprintf(s_target_ssid, sizeof(s_target_ssid), "%s", ssid);
    snprintf(s_target_pass, sizeof(s_target_pass), "%s", pass);
    memset(pass, 0, sizeof(pass));
    s_target_channel = chan;
    s_target_pinned = pinned != 0;
    memcpy(s_target_bssid, bssid, 6);
    ESP_LOGI(TAG, "Kayitli Wi-Fi: %s kanal %u - otomatik baglanma", s_target_ssid, (unsigned)chan);
    return true;
}

bool oguz_net_wifi_configured(void) {
    taskENTER_CRITICAL(&s_lock);
    const bool yes = s_target_ssid[0] != '\0';
    taskEXIT_CRITICAL(&s_lock);
    return yes;
}

static bool wait_for_wifi(uint32_t timeout_ms) {
    taskENTER_CRITICAL(&s_lock);
    bool connected=s_status.wifi==OGUZ_WIFI_CONNECTED;
    taskEXIT_CRITICAL(&s_lock);
    if(connected)return true;
    if(!s_target_ssid[0] || !ensure_wifi_started())return false;
    if(timeout_ms<70000)timeout_ms=70000;
    for(unsigned attempt=1;attempt<=3;++attempt){ /* rc87: 3. deneme = acik-aga dusus */
        taskENTER_CRITICAL(&s_lock);
        oguz_wifi_flow_reset(&s_join,attempt);
        s_status.wifi=OGUZ_WIFI_CONNECTING;s_status.connect_attempt=(uint8_t)attempt;
        s_status.ip[0]='\0';s_status.disconnect_reason=0;
        snprintf(s_status.message,sizeof(s_status.message),"Bağlanıyor %u/3 · 2.4 GHz",attempt);
        taskEXIT_CRITICAL(&s_lock);
        if(attempt==3){
            /* rc87 dusus: kayitli ag ulasilamazsa once tum aglari tara, en
             * guclu ACIK ag varsa ona baglan (parola gerekmez). Sifreli
             * yabanci aglara sifresiz deneme yapilmaz. Bulunamazsa vazgec. */
            const wifi_scan_config_t fcfg={.show_hidden=true,.scan_type=WIFI_SCAN_TYPE_ACTIVE,.scan_time={.active={.min=60,.max=200}}};
            bool found=false;
            if(esp_wifi_scan_start(&fcfg,true)==ESP_OK){
                uint16_t num=0;
                if(esp_wifi_scan_get_ap_num(&num)==ESP_OK && num){
                    const uint16_t want=num>32u?32u:num;
                    wifi_ap_record_t *recs=(wifi_ap_record_t*)heap_caps_malloc(sizeof(wifi_ap_record_t)*want,MALLOC_CAP_INTERNAL);
                    if(recs){
                        uint16_t got=want;
                        if(esp_wifi_scan_get_ap_records(&got,recs)==ESP_OK){
                            int best=-1;int8_t best_rssi=-128;
                            for(unsigned i=0;i<got;++i){
                                if(recs[i].authmode==WIFI_AUTH_OPEN && recs[i].ssid[0] && recs[i].rssi>best_rssi){best=(int)i;best_rssi=recs[i].rssi;}
                            }
                            if(best>=0){
                                snprintf(s_target_ssid,sizeof(s_target_ssid),"%s",(const char*)recs[best].ssid);
                                memset(s_target_pass,0,sizeof(s_target_pass));
                                s_target_channel=recs[best].primary;s_target_pinned=true;
                                memcpy(s_target_bssid,recs[best].bssid,6);
                                found=true;
                                ESP_LOGI(TAG,"Wi-Fi dusus: acik ag %s kanal %u rssi %d",(const char*)recs[best].ssid,(unsigned)s_target_channel,(int)best_rssi);
                            }
                        }
                        heap_caps_free(recs);
                    }
                }
            }
            if(!found)break;
        }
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
        if(attempt!=2 && s_target_pinned){cfg.sta.channel=s_target_channel;cfg.sta.bssid_set=true;memcpy(cfg.sta.bssid,s_target_bssid,6);} /* rc87: 3. deneme de pinli */
        if(esp_wifi_set_config(WIFI_IF_STA,&cfg)!=ESP_OK)break;
        memset(&cfg,0,sizeof(cfg)); /* no password copies linger on worker stack */
        xEventGroupClearBits(s_wifi_events,WIFI_DONE_BITS);
        taskENTER_CRITICAL(&s_lock);s_join.phase=OGUZ_JOIN_WAIT;taskEXIT_CRITICAL(&s_lock);
        esp_err_t connect_err=esp_wifi_connect();
        ESP_LOGI(TAG,"Join attempt=%u channel=%u pinned=%d result=%s",attempt,
            attempt!=2?s_target_channel:0,attempt!=2&&s_target_pinned,esp_err_to_name(connect_err));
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
static struct { char content_type[96]; int http_status, tls_code, tls_flags, icy_metaint; } s_http_meta; /* rc80: +icy-metaint */
static esp_err_t on_http_event(esp_http_client_event_t *ev) {
    if (ev->event_id==HTTP_EVENT_ON_HEADER && ev->header_key && ev->header_value
        && !strcasecmp(ev->header_key,"Content-Type"))
        snprintf(s_http_meta.content_type,sizeof(s_http_meta.content_type),"%s",ev->header_value);
    if (ev->event_id==HTTP_EVENT_ON_HEADER && ev->header_key && ev->header_value
        && !strcasecmp(ev->header_key,"icy-metaint"))
        s_http_meta.icy_metaint = atoi(ev->header_value); /* rc80 */
    if (ev->event_id==HTTP_EVENT_ERROR)
        (void)esp_http_client_get_and_clear_last_tls_error(ev->client,&s_http_meta.tls_code,&s_http_meta.tls_flags);
    return ESP_OK;
}
static bool is_http_url(const char *url) {
    return url && (!strncmp(url,"http://",7) || !strncmp(url,"https://",8));
}
/* rc61: heap toparlama — IDF 5.4'te trim API'si yok; en buyuk bloga yakin
 * gecici tahsis/birakma komsu bos bloklarin birlesmesini tetikler. */
static void net_heap_settle(void) {
    for (int i = 0; i < 3; ++i) {
        const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
        if (largest < 8192u) return;
        void *probe = heap_caps_malloc(largest - 1024u, MALLOC_CAP_INTERNAL);
        if (!probe) return;
        heap_caps_free(probe);
    }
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
            .timeout_ms = 12000, /* rc57: wttr.in ilk cevap bazen 8 sn'yi asar */
            .buffer_size = 1024,
            .buffer_size_tx = 512,
            .disable_auto_redirect = true,
            .max_authorization_retries = 0,
            .keep_alive_enable = false,
            .skip_cert_common_name_check = true,
            .user_agent = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0 Safari/537.36",
        };
        esp_http_client_handle_t client = esp_http_client_init(&cfg);
        if (!client) return ESP_ERR_NO_MEM;
        esp_http_client_set_header(client, "Accept-Encoding", "identity");
        esp_http_client_set_header(client,"Icy-MetaData","1"); /* rc80: StreamTitle blogu */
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
    /* rc56: tam CA paketi PSRAM'siz kartta onceki denemeyi bellek baskisiyla
     * zehirliyordu (paket ayristirma heap'i parcaliyor, guvenli deneme de
     * dusuyordu). Paket yalnizca en buyuk blok bolken VE saat gecerliyken
     * denenir; diger durumlarda dogrudan guvenli-fre profil (Archy Radio
     * duzeni: herkese acik akis/RSS/ceviri, gizli bilgi yok). */
    const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    const bool clock_ok = time(NULL) > 1735689600;
    if (!clock_ok || largest < 40960u) {
        ESP_LOGI(TAG, "TLS: CA paketi atlaniyor (largest=%u clock_ok=%d) -> guvensiz profil",
                 (unsigned)largest, clock_ok ? 1 : 0);
        return open_url_once(url, out_client, final_url, final_cap, max_body, out_status, true);
    }
    esp_err_t err = open_url_once(url, out_client, final_url, final_cap, max_body, out_status, false);
    if (err == ESP_OK) return ESP_OK;
    if (err == ESP_ERR_INVALID_ARG || err == ESP_ERR_INVALID_SIZE || err == ESP_ERR_HTTP_MAX_REDIRECT) return err;
    if (err == ESP_FAIL && *out_status >= 400) return err;
    ESP_LOGW(TAG, "Verified TLS failed (%s); retrying insecure for public feed", esp_err_to_name(err));
    net_heap_settle();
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
/* rc64: esp_http_client_read gecici zaman asiminda -ESP_ERR_HTTP_EAGAIN
 * doner (IDF 5.4 esp_http_client.c:1312); bu, akisin bittigi anlamina
 * gelmez — cagiranlar kisa sure yeniden dener. */
static bool http_read_retryable(int got) {
    return got == -ESP_ERR_HTTP_EAGAIN || errno == EAGAIN
        || errno == EWOULDBLOCK || errno == ETIMEDOUT;
}

/* rc41: tek bir feed'in açılması + akışlı ayrıştırılması. Kategori boş
 * dönerse run_news_job() aynı iş alanını (union) yeniden kullanarak Son Dakika
 * akışını dener; ikinci bir RSS ayrıştırıcısı için heap ayrılmaz. */
static esp_err_t read_one_feed(const char *url, oguz_rss_parser_t *parser, int *status) {
    esp_http_client_handle_t client = NULL;
    char final_url[256];
    /* rc62: max_body=0 — akan okuyucu zaten RSS_MAX_WIRE_BYTES/tel sinirini
     * uygular; >128K feed'lerin ESP_ERR_INVALID_SIZE ile toptan reddi kaldirildi.
     * Bundle-free profil: CA paketi ayristirmasi heap'i parcaliyordu. */
    esp_err_t err = open_url(url, &client, final_url, sizeof(final_url),
                             0, status, false);
    if (err != ESP_OK) return err;
    oguz_rss_init(parser);
    char *chunk = (char *)s_io_buf;
    const size_t chunk_size = sizeof(s_io_buf);
    size_t total = 0;
    int64_t last_data = esp_timer_get_time();
    while (!s_news_abort && total < RSS_MAX_WIRE_BYTES && !(parser->count >= OGUZ_RSS_MAX_ITEMS && !parser->_in_item)) { /* rc86: abort kontrolu */
        const int got = esp_http_client_read(client, chunk, (int)chunk_size);
        if (got < 0) {
            if (http_read_retryable(got) && esp_timer_get_time() - last_data < 8000000) {
                vTaskDelay(pdMS_TO_TICKS(20));
                continue;
            }
            err = ESP_FAIL; break;
        }
        if (got == 0) {
            if (!esp_http_client_is_complete_data_received(client)) err = ESP_ERR_TIMEOUT;
            break;
        }
        last_data = esp_timer_get_time();
        oguz_rss_feed(parser, chunk, (size_t)got);
        total += (size_t)got;
    }
    if (parser->_in_item && parser->count) { --parser->count; parser->_in_item = false; parser->truncated = true; }
    oguz_rss_finish(parser);
    esp_http_client_cleanup(client);
    if (s_news_abort) return ESP_ERR_INVALID_STATE; /* rc86: kullanici baska oturuma gecti; yarim feed cop */
    /* rc63: akis yarim kalsa (zaman asimi/kopma) bile tamamlanmis haberler
     * cop atilmaz — ayrıştırıcı kanitli saglam; daha once yarim akis
     * "kaynak bos" gorunuyordu. */
    if (err != ESP_OK && parser->count > 0) {
        ESP_LOGW(TAG, "RSS yarim akis: %u haber kurtarildi (%s)",
                 (unsigned)parser->count, esp_err_to_name(err));
        return ESP_OK;
    }
    return err;
}

static void run_news_job(uint8_t source) {
    s_news_abort = false; /* rc86: onceki oturumun iptali bu cekmeyi dusurmesin */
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
    /* rc62: yedek zinciri — kaynak https/http, Son Dakika https/http, BBC Turkce.
     * HTTP hic TLS heap'i kullanmaz; https bundle-free profille acilir. */
    const char *src_url = NEWS_URLS[source < OGUZ_NEWS_SOURCES ? source : 0];
    char src_http[160], fb_http[160];
    snprintf(src_http, sizeof(src_http), "%s", src_url);
    if (!strncmp(src_http, "https://", 8)) memmove(src_http + 7, src_http + 8, strlen(src_http + 8) + 1u);
    snprintf(fb_http, sizeof(fb_http), "%s", OGUZ_TRT_FALLBACK_URL);
    if (!strncmp(fb_http, "https://", 8)) memmove(fb_http + 7, fb_http + 8, strlen(fb_http + 8) + 1u);
    const char *const urls[6] = {src_url, src_http, OGUZ_TRT_FALLBACK_URL, fb_http,
                                 "https://feeds.bbci.co.uk/turkce/rss.xml",
                                 "http://feeds.bbci.co.uk/turkce/rss.xml"};
    oguz_rss_parser_t *parser = &s_rss_parser;
    esp_err_t err = ESP_FAIL;
    int status = 0;
    /* rc90: en az bir deneme HTTP yaniti aldiysa (200-bos / 4xx / 5xx) ikinci
     * tur ayni listeyi yeniden indirir; sunucu yaniti degismedikce bu yalniz
     * bekleme suresidir ("haber gec yukleniyor" zincirinin yarisi). Ikinci tur
     * yalniz hic yanit alinamayan (tasima/TLS kopuklugu; rc55 parcali-heap
     * senaryosu) zincire saklanir. */
    bool server_answered = false;
    for (unsigned round = 0u; round < 2u && !s_news_abort && !(err == ESP_OK && parser->count); ++round) { /* rc86 */
        for (unsigned attempt = 0u; attempt < 6u; ++attempt) {
            if (s_news_abort) break; /* rc86 */
            net_heap_settle();
            status = 0;
            err = read_one_feed(urls[attempt], parser, &status);
            if (status > 0) server_answered = true; /* rc90: sunucu cevap verdi */
            if (s_news_abort) break; /* rc86 */
            if (err == ESP_OK && parser->count) break;
            ESP_LOGW(TAG, "RSS url %u round %u fail (%s HTTP %d TLS 0x%x)",
                     attempt, round, esp_err_to_name(err), status, s_http_meta.tls_code);
            if (round == 0u && attempt == 0u)
                notify_user("İlk kaynak açılamadı; alternatifler deneniyor...");
        }
        if (round == 0u && !(err == ESP_OK && parser->count)) {
            if (server_answered) {
                ESP_LOGI(TAG, "RSS: sunucu yaniti alindi (HTTP %d); ikinci tur atlaniyor", status);
                break;
            }
            wait_radio_retired();
            vTaskDelay(pdMS_TO_TICKS(400));
        }
    }

    if (s_news_abort) { /* rc86: oturum degisti; sessizce bitir, zincirin geri kalanini kosma */
        set_job(OGUZ_NET_JOB_NONE, "HABER IPTAL");
        if (s_news_cb) s_news_cb(NULL, ESP_ERR_INVALID_STATE, s_cb_ctx);
        return;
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



/* rc54: kucuk GET + govdeyi s_io_buf'a oku (REQ_TRANSLATE/WEATHER ortak) */
/* rc56: kucuk GET helper'i — open_url (yonlendirme + TLS politikasi) uzerinden.
 * Eski we_http_get yalnizca CA-paketli TLS kullaniyor, yonlendirme izlemiyor
 * ve hata nedenini gizliyordu: saat senkronsuzken tum sertifikalar reddedilip
 * ceviri/hava sessizce ESP_FAIL ile dusuyordu. */
static esp_err_t small_http_get_ex(const char *url, oguz_net_job_t job, const char *busy_msg, size_t *out_total, int *out_status, bool verify_first) {
    set_job(job, busy_msg);
    esp_http_client_handle_t c = NULL;
    char final_url[OGUZ_HLS_URL];
    int status = 0;
    /* max_body=0: uzun govdeler (orn. MyMemory matches[]) reddedilmez;
     * okuma asagida s_io_buf kapasitesinde kesilir, ayristiricilar ilk
     * anlamli parcada zaten durur. */
    esp_err_t err = open_url(url, &c, final_url, sizeof(final_url), 0, &status, verify_first);
    size_t total = 0;
    if (err == ESP_OK) {
        while (total + 1u < sizeof(s_io_buf)) {
            const int n = esp_http_client_read(c, (char *)s_io_buf + total,
                                               (int)(sizeof(s_io_buf) - 1u - total));
            if (n < 0) { err = ESP_FAIL; break; }
            if (n == 0) break;
            total += (size_t)n;
        }
        s_io_buf[total] = '\0';
        esp_http_client_cleanup(c);
    }
    if (out_total) *out_total = total;
    if (out_status) *out_status = status;
    if (err != ESP_OK || total == 0u) {
        char detail[64];
        if (status >= 400) snprintf(detail, sizeof(detail), "%s HTTP %d", busy_msg, status);
        else if (s_http_meta.tls_code) snprintf(detail, sizeof(detail), "%s TLS 0x%x", busy_msg, s_http_meta.tls_code);
        else snprintf(detail, sizeof(detail), "%s %s", busy_msg, esp_err_to_name(err != ESP_OK ? err : ESP_ERR_NOT_FOUND));
        set_job(OGUZ_NET_JOB_NONE, detail);
        ESP_LOGW(TAG, "small_http_get fail: %s (largest=%u free=%u)",
                 detail, (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                 (unsigned)esp_get_free_heap_size());
        return err != ESP_OK ? err : ESP_ERR_NOT_FOUND;
    }
    set_job(OGUZ_NET_JOB_NONE, "HAZIR");
    return ESP_OK;
}

static esp_err_t small_http_get(const char *url, oguz_net_job_t job, const char *busy_msg, size_t *out_total, int *out_status) {
    return small_http_get_ex(url, job, busy_msg, out_total, out_status, true);
}

/* "sl=xx&tl=yy" govdesinden bir dil kodunu '&' sinirina kadar alir.
 * Kodlar iki harften uzun olabilir (zh-CN, fil, tdk, all). */
static void tr_token(const char *url, const char *key, const char *def, char *out, size_t cap) {
    out[0] = '\0';
    const char *p = url ? strstr(url, key) : NULL;
    if (p) {
        p += strlen(key);
        size_t n = 0u;
        while (p[n] && p[n] != '&' && n + 1u < cap) { out[n] = p[n]; ++n; }
        out[n] = '\0';
    }
    if (!out[0]) snprintf(out, cap, "%s", def ? def : "tr");
}

static void run_translate_job(const net_request_t *req) {
    static char result[OGUZ_AI_MAX_ANSWER_BYTES + 64u];
    result[0] = '\0';
    oguz_net_text_cb_t cb = s_translate_cb;
    char sl[16], tl[16];
    tr_token(req->url, "sl=", "tr", sl, sizeof(sl));
    tr_token(req->url, "tl=", "en", tl, sizeof(tl));
    if (s_status.wifi != OGUZ_WIFI_CONNECTED) {
        set_job(OGUZ_NET_JOB_NONE, "CEVIRI WIFI YOK");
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

    /* rc63: Ctrl+ENTER sozlugu — ozel sl=tdk yolu. Once TDK'ya dogrudan
     * sorulur; bulunamazsa kelime Turkceye cevrilip TDK'da oyle aranir. */
    if (!strcmp(sl, "tdk")) {
        /* rc63: anlam listesi dogrudan result'a ayristirilir, "TDK: "
         * on eki basta yer acarak eklenir (yeni statik tampon yok —
         * DIRAM kapisi 60 KiB sinirinda). */
        char term[256];
        char term_enc[384];
        esp_err_t derr = ESP_FAIL;
        oguz_ai_url_encode(term_enc, sizeof(term_enc), req->title);
        snprintf(url, sizeof(url), "https://sozluk.gov.tr/gts?ara=%s", term_enc);
        derr = small_http_get_ex(url, OGUZ_NET_JOB_TRANSLATE, "SOZLUK ARANIYOR", &total, &status, false);
        if (derr == ESP_OK && total > 0u) {
            const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
            if (oguz_ai_parse_tdk((const char *)s_io_buf, clean_len, result, sizeof(result) - 5u)) {
                const size_t mlen = strlen(result);
                memmove(result + 5, result, mlen + 1u);
                memcpy(result, "TDK: ", 5);
                if (cb) cb(result, ESP_OK, s_cb_ctx);
                return;
            }
            derr = ESP_ERR_INVALID_RESPONSE;
        }
        term[0] = '\0';
        snprintf(url, sizeof(url),
                 "https://translate.googleapis.com/translate_a/single?client=gtx&sl=auto&tl=tr&dt=t&q=%.*s",
                 (int)(sizeof(enc) - 1u), enc);
        total = 0u; status = 0;
        const esp_err_t e2 = small_http_get(url, OGUZ_NET_JOB_TRANSLATE, "SOZLUK CEVRILIYOR", &total, &status);
        if (e2 == ESP_OK && total > 0u) {
            const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
            (void)oguz_ai_parse_gtx((const char *)s_io_buf, clean_len, term, sizeof(term));
        } else {
            derr = e2;
        }
        if (term[0]) {
            char term2_enc[384];
            oguz_ai_url_encode(term2_enc, sizeof(term2_enc), term);
            snprintf(url, sizeof(url), "https://sozluk.gov.tr/gts?ara=%s", term2_enc);
            total = 0u; status = 0;
            derr = small_http_get_ex(url, OGUZ_NET_JOB_TRANSLATE, "SOZLUK ARANIYOR", &total, &status, false);
            if (derr == ESP_OK && total > 0u) {
                const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
                char prefix[288];
                snprintf(prefix, sizeof(prefix), "TDK (%s): ", term);
                const size_t plen = strlen(prefix);
                if (plen + 1u < sizeof(result) &&
                    oguz_ai_parse_tdk((const char *)s_io_buf, clean_len, result, sizeof(result) - plen)) {
                    const size_t mlen = strlen(result);
                    memmove(result + plen, result, mlen + 1u);
                    memcpy(result, prefix, plen);
                    if (cb) cb(result, ESP_OK, s_cb_ctx);
                    return;
                }
            }
            snprintf(result, sizeof(result), "%s (TDK'da anlam bulunamadi)", term);
            if (cb) cb(result, ESP_OK, s_cb_ctx);
            return;
        }
        {
            char detail[64];
            snprintf(detail, sizeof(detail), "SOZLUK %s HTTP %d", esp_err_to_name(derr), status);
            set_job(OGUZ_NET_JOB_NONE, detail);
        }
        ESP_LOGW(TAG, "tdk failed: %s (HTTP %d)", esp_err_to_name(derr), status);
        if (cb) cb(NULL, derr, s_cb_ctx);
        return;
    }

    /* rc63: Aa+ENTER coklu ceviri — ozel tl=all yolu. Ayni metin 12
     * buyuk dile sirayla cevrilir, sonuclar alt alta eklenir. */
    if (!strcmp(tl, "all")) {
        static const struct { const char *code; const char *label; } kMulti[] = {
            {"en", "İngilizce"}, {"de", "Almanca"}, {"fr", "Fransızca"},
            {"es", "İspanyolca"}, {"it", "İtalyanca"}, {"pt", "Portekizce"},
            {"ru", "Rusça"}, {"ar", "Arapça"}, {"zh-CN", "Çince"},
            {"ja", "Japonca"}, {"ko", "Korece"}, {"hi", "Hintçe"},
        };
        char one[512];
        bool any = false;
        esp_err_t merr = ESP_FAIL;
        int mstatus = 0;
        for (size_t i = 0u; i < sizeof(kMulti) / sizeof(kMulti[0]); ++i) {
            net_heap_settle();
            snprintf(url, sizeof(url),
                     "https://translate.googleapis.com/translate_a/single?client=gtx&sl=%s&tl=%s&dt=t&q=%.*s",
                     sl, kMulti[i].code, (int)(sizeof(enc) - 1u), enc);
            total = 0u; mstatus = 0;
            merr = small_http_get(url, OGUZ_NET_JOB_TRANSLATE, "COKLU CEVIRI YAPILIYOR", &total, &mstatus);
            if (merr == ESP_OK && total > 0u) {
                const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
                if (oguz_ai_parse_gtx((const char *)s_io_buf, clean_len, one, sizeof(one))) {
                    const size_t used = strlen(result);
                    if (used + 1u < sizeof(result)) {
                        (void)snprintf(result + used, sizeof(result) - used, "%s%s: %s\n",
                                       used ? "" : "", kMulti[i].label, one);
                    }
                    any = true;
                }
            }
            ESP_LOGW(TAG, "coklu ceviri %s: %s", kMulti[i].code, esp_err_to_name(merr));
        }
        if (any) {
            if (cb) cb(result, ESP_OK, s_cb_ctx);
            return;
        }
        err = merr;
        status = mstatus;
        goto fail;
    }

    /* 1) Google gtx ucu (parcalarin tamami birlestirilir) */
    snprintf(url, sizeof(url), "https://translate.googleapis.com/translate_a/single?client=gtx&sl=%s&tl=%s&dt=t&q=%.*s",
             sl, tl, (int)(sizeof(enc) - 1u), enc);
    err = small_http_get(url, OGUZ_NET_JOB_TRANSLATE, "CEVIRI YAPILIYOR", &total, &status);
    if (err == ESP_OK && total > 0u) {
        const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
        if (oguz_ai_parse_gtx((const char *)s_io_buf, clean_len, result, sizeof(result))) {
            if (cb) cb(result, ESP_OK, s_cb_ctx);
            return;
        }
        err = ESP_ERR_INVALID_RESPONSE;
        ESP_LOGW(TAG, "gtx parse failed (len=%u)", (unsigned)clean_len);
    }
    /* 2) MyMemory yedegi (farkli saglayici) */
    {
        char lp_enc[48];
        char lp[32];
        snprintf(lp, sizeof(lp), "%s|%s", sl, tl);
        oguz_ai_url_encode(lp_enc, sizeof(lp_enc), lp);
        snprintf(url, sizeof(url), "https://api.mymemory.translated.net/get?q=%.*s&langpair=%s",
                 (int)(sizeof(enc) - 1u), enc, lp_enc);
        total = 0u; status = 0;
        const esp_err_t err2 = small_http_get(url, OGUZ_NET_JOB_TRANSLATE, "CEVIRI YAPILIYOR", &total, &status);
        if (err2 == ESP_OK && total > 0u) {
            const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
            const bool ok = oguz_ai_parse_mymemory((const char *)s_io_buf, clean_len, result, sizeof(result))
                && !strstr(result, "MYMEMORY WARNING")
                && !strstr(result, "INVALID EMAIL")
                && strcmp(result, "s1_intro") != 0;
            if (ok) {
                if (cb) cb(result, ESP_OK, s_cb_ctx);
                return;
            }
            err = ESP_ERR_INVALID_RESPONSE;
            ESP_LOGW(TAG, "mymemory gecersiz sonuc (len=%u)", (unsigned)clean_len);
        } else if (err == ESP_FAIL) {
            err = err2;
        }
    }
    /* 3) rc56: ag tamamen dusse bile ekran bos kalmaz — cekirdek sozluk.
     * rc63: yalnizca TR<->EN ciftinde; baska dilde Ingilizce kelime
     * uretmek yaniltici olurdu. */
    if ((!strcmp(sl, "tr") && !strcmp(tl, "en")) || (!strcmp(sl, "en") && !strcmp(tl, "tr"))) {
        static char offline[OGUZ_AI_MAX_ANSWER_BYTES + 64u];
        if (oguz_ai_translate_offline(req->title, sl, tl, offline, sizeof(offline))) {
            char noted[OGUZ_AI_MAX_ANSWER_BYTES + 96u];
            snprintf(noted, sizeof(noted), "[Cevrimdisi sozluk] %s", offline);
            ESP_LOGW(TAG, "translate: ag basarisiz (%s), sozluk kullanildi", esp_err_to_name(err));
            set_job(OGUZ_NET_JOB_NONE, "CEVIRI SOZLUK MODU");
            if (cb) cb(noted, ESP_OK, s_cb_ctx);
            return;
        }
    }
fail:
    {
        char detail[64];
        snprintf(detail, sizeof(detail), "CEVIRI %s HTTP %d", esp_err_to_name(err), status);
        set_job(OGUZ_NET_JOB_NONE, detail);
    }
    ESP_LOGW(TAG, "translate failed: %s (HTTP %d)", esp_err_to_name(err), status);
    if (cb) cb(NULL, err, s_cb_ctx);
}

/* rc57: sehir -> koordinat tablosu (buyuk iller). Open-Meteo geocode cagrisi
 * cogunlukla atlanir; tablo disindaki yerler geocoding API ile cozulur. */
typedef struct { const char *name; float lat, lon; } wx_city_t;
static const wx_city_t WX_CITIES[] = {
    {"İstanbul", 41.0082f, 28.9784f}, {"Ankara", 39.9208f, 32.8541f},
    {"İzmir", 38.4237f, 27.1428f}, {"Bursa", 40.1885f, 29.0610f},
    {"Antalya", 36.8841f, 30.7056f}, {"Adana", 37.0000f, 35.3213f},
    {"Konya", 37.8746f, 32.4932f}, {"Gaziantep", 37.0662f, 37.3833f},
    {"Mersin", 36.8121f, 34.6415f}, {"Kayseri", 38.7223f, 35.4787f},
    {"Eskişehir", 39.7767f, 30.5206f}, {"Samsun", 41.2867f, 36.3300f},
    {"Trabzon", 41.0027f, 39.7168f}, {"Erzurum", 39.9044f, 41.2679f},
    {"Diyarbakır", 37.9144f, 40.2306f}, {"Şanlıurfa", 37.1590f, 38.7965f},
    {"Van", 38.4891f, 43.4109f}, {"Balıkesir", 39.6484f, 27.8822f},
    {"Tekirdağ", 40.9782f, 27.5110f}, {"Aydın", 37.8450f, 27.8450f},
    {"Denizli", 37.7765f, 29.0861f}, {"Muğla", 37.2154f, 28.2111f},
    {"Bodrum", 37.0344f, 27.4000f}, {"Kars", 40.6013f, 43.0975f},
    {"Rize", 41.0201f, 40.5234f}, {"Sinop", 42.0265f, 35.1513f},
    {"Edirne", 41.6771f, 26.5557f}, {"Çanakkale", 40.1553f, 26.4142f},
    {"Isparta", 37.7648f, 30.5566f}, {"Kahramanmaraş", 37.5753f, 36.9233f},
    {"Elazığ", 38.6748f, 39.2225f}, {"Malatya", 38.3550f, 38.3093f},
    {"Batman", 37.8812f, 41.1287f}, {"Şırnak", 37.5188f, 42.4617f},
    {"Hakkari", 37.5739f, 43.7373f}, {"Hatay", 36.2024f, 36.1600f},
};

/* Sehir adini kucuk harf ASCII iskeletine cevirir (İ->i, ş->s, ğ->g...). */
static void wx_city_fold(const char *in, char *out, size_t cap) {
    size_t o = 0u;
    for (size_t i = 0u; in && in[i] && o + 1u < cap;) {
        const unsigned char c = (unsigned char)in[i];
        if (c >= 0x80u) {
            const unsigned char n = (unsigned char)in[i + 1u];
            char m = 0;
            if (c == 0xC3u && (n == 0xA7u || n == 0x87u)) m = 'c';
            else if (c == 0xC3u && (n == 0xB6u || n == 0x96u)) m = 'o';
            else if (c == 0xC3u && (n == 0xBCu || n == 0x9Cu)) m = 'u';
            else if (c == 0xC4u && (n == 0x9Fu || n == 0x9Eu)) m = 'g';
            else if (c == 0xC4u && (n == 0xB1u || n == 0xB0u)) m = 'i';
            else if (c == 0xC5u && (n == 0x9Fu || n == 0x9Eu)) m = 's';
            if (m) { out[o++] = m; i += 2u; continue; }
            ++i;
            continue;
        }
        out[o++] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : (char)c;
        ++i;
    }
    if (cap) out[o] = '\0';
}

static bool wx_find_city(const char *name, float *lat, float *lon) {
    char want[48], have[48];
    wx_city_fold(name, want, sizeof(want));
    if (!want[0]) return false;
    for (size_t i = 0u; i < sizeof(WX_CITIES) / sizeof(WX_CITIES[0]); ++i) {
        wx_city_fold(WX_CITIES[i].name, have, sizeof(have));
        if (strcmp(want, have) == 0) { *lat = WX_CITIES[i].lat; *lon = WX_CITIES[i].lon; return true; }
    }
    return false;
}

typedef bool (*wx_parser_fn)(const char *, size_t, char *, size_t);

static bool wx_try_url(const char *url, bool verify_first, wx_parser_fn parser,
                       const char *busy, char *parsed, size_t cap,
                       esp_err_t *err_out, int *status_out) {
    net_heap_settle();
    size_t total = 0u;
    int status = 0;
    const esp_err_t err = small_http_get_ex(url, OGUZ_NET_JOB_WEATHER, busy, &total, &status, verify_first);
    if (err_out) *err_out = err;
    if (status_out) *status_out = status;
    if (err != ESP_OK || total == 0u) return false;
    const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
    if (parser && parser((const char *)s_io_buf, clean_len, parsed, cap)) return true;
    if (err_out) *err_out = ESP_ERR_INVALID_RESPONSE;
    return false;
}

/* rc63: her kaynak "@@ETIKET|tek satir" bolumu olarak eklenir; Fn tusu
 * arayuzde bu bolumler arasinda dolasir. Bolum basina 110 bayt siniri
 * dort kaynagin da 640 baytlik sonuc alanina sigmasi icindir. */
static bool wx_append_section(char *result, size_t cap, const char *tag, const char *parsed) {
    const size_t used = strlen(result);
    if (used + 1u >= cap) return false;
    const int n = snprintf(result + used, cap - used, "%s@@%s|%.110s\n", used ? "" : "", tag, parsed);
    return n > 0;
}

static bool wx_try_source(char *result, size_t cap, const char *tag, const char *url,
                          bool verify_first, wx_parser_fn parser, const char *busy,
                          esp_err_t *err_out, int *status_out) {
    char parsed[384];
    if (!wx_try_url(url, verify_first, parser, busy, parsed, sizeof(parsed), err_out, status_out)) {
        ESP_LOGW(TAG, "weather %s failed (%s HTTP %d)", tag,
                 esp_err_to_name(err_out ? *err_out : ESP_FAIL),
                 status_out ? *status_out : 0);
        return false;
    }
    return wx_append_section(result, cap, tag, parsed);
}

static bool wx_deadline_ok(bool any, int64_t started_ms) {
    if (!any) return true;
    return (esp_timer_get_time() / 1000 - started_ms) < 30000;
}

static void run_weather_job(const net_request_t *req) {
    /* rc63: dort ayri kaynaktan hava alinir ve hepsi tek sonuc metninde
     * bolum bolum doner; Fn tusu arayuzde kaynaklar arasinda gezer.
     * Sira: Open-Meteo (HTTP), MET Norway (HTTPS), 7Timer civillight
     * (HTTP), wttr.in (HTTPS). Hicbiri basaramazsa Open-Meteo HTTPS
     * bir kez daha denenir. AccuWeather/Google resmi API'leri anahtar
     * istedigi icin anahtarsiz ulasilabilir saglayicilar kullanilir. */
    static char result[640];
    result[0] = '\0';
    oguz_net_text_cb_t cb = s_weather_cb;
    if (s_status.wifi != OGUZ_WIFI_CONNECTED) {
        set_job(OGUZ_NET_JOB_NONE, "HAVA WIFI YOK");
        if (cb) cb(NULL, ESP_ERR_INVALID_STATE, s_cb_ctx);
        return;
    }
    wait_radio_retired();
    const int64_t started_ms = esp_timer_get_time() / 1000;
    char enc[128];
    oguz_ai_url_encode(enc, sizeof(enc), req->title);
    char url[OGUZ_HLS_URL];
    float lat = 0.0f, lon = 0.0f;
    bool have_coords = wx_find_city(req->title, &lat, &lon);
    esp_err_t last_err = ESP_FAIL;
    int last_status = 0;
    if (!have_coords) {
        static const char *const kGeoSchemes[2] = {"http://", "https://"};
        for (int si = 0; si < 2 && !have_coords; ++si) {
            net_heap_settle();
            snprintf(url, sizeof(url), "%sgeocoding-api.open-meteo.com/v1/search?name=%s&count=1&language=tr&format=json",
                     kGeoSchemes[si], enc);
            size_t total = 0u;
            int status = 0;
            const esp_err_t gerr = small_http_get_ex(url, OGUZ_NET_JOB_WEATHER, "SEHIR ARANIYOR", &total, &status, false);
            last_err = gerr;
            last_status = status;
            if (gerr == ESP_OK && total > 0u) {
                const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
                have_coords = oguz_ai_parse_geocode((const char *)s_io_buf, clean_len, &lat, &lon);
            }
            if (!have_coords) ESP_LOGW(TAG, "weather: geocode (%s) bulunamadi (%s)", kGeoSchemes[si], esp_err_to_name(gerr));
        }
    }
    bool any = false;
    if (have_coords) {
        snprintf(url, sizeof(url),
                 "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m&timezone=Europe%%2FIstanbul",
                 (double)lat, (double)lon);
        any = wx_try_source(result, sizeof(result), "OM", url, false,
                            oguz_ai_parse_openmeteo, "HAVA OPEN-METEO",
                            &last_err, &last_status) || any;
    }
    if (have_coords && wx_deadline_ok(any, started_ms)) {
        snprintf(url, sizeof(url),
                 "https://api.met.no/weatherapi/locationforecast/2.0/compact?lat=%.4f&lon=%.4f",
                 (double)lat, (double)lon);
        any = wx_try_source(result, sizeof(result), "MET", url, false,
                            oguz_ai_parse_metno, "HAVA MET NORWAY",
                            &last_err, &last_status) || any;
    }
    if (have_coords && wx_deadline_ok(any, started_ms)) {
        snprintf(url, sizeof(url),
                 "http://www.7timer.info/bin/civillight.php?lon=%.4f&lat=%.4f&unit=metric&output=json",
                 (double)lon, (double)lat);
        any = wx_try_source(result, sizeof(result), "7T", url, false,
                            oguz_ai_parse_7timer, "HAVA 7TIMER",
                            &last_err, &last_status) || any;
    }
    if (wx_deadline_ok(any, started_ms)) {
        snprintf(url, sizeof(url), "https://wttr.in/%s?format=%%C,%%t,%%h,%%w&lang=tr&m", enc);
        any = wx_try_source(result, sizeof(result), "WT", url, false,
                            oguz_ai_parse_wttr, "HAVA WTTR",
                            &last_err, &last_status) || any;
    }
    if (!any && have_coords) {
        snprintf(url, sizeof(url),
                 "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m&timezone=Europe%%2FIstanbul",
                 (double)lat, (double)lon);
        any = wx_try_source(result, sizeof(result), "OM", url, false,
                            oguz_ai_parse_openmeteo, "HAVA OPEN-METEO",
                            &last_err, &last_status) || any;
    }
    if (any) {
        set_job(OGUZ_NET_JOB_NONE, "HAVA ALINDI");
        if (cb) cb(result, ESP_OK, s_cb_ctx);
        return;
    }
    if (last_err == ESP_FAIL && !have_coords) last_err = ESP_ERR_NOT_FOUND;
    {
        char detail[64];
        snprintf(detail, sizeof(detail), "HAVA %s HTTP %d", esp_err_to_name(last_err), last_status);
        set_job(OGUZ_NET_JOB_NONE, detail);
    }
    ESP_LOGW(TAG, "weather failed: %s (HTTP %d)", esp_err_to_name(last_err), last_status);
    if (cb) cb(NULL, last_err, s_cb_ctx);
}

/* rc57: haber makale govdesi — HTML <p> metinlerini akisli cikarir.
 * Ezber: haberin tam metni isteniyor; baglanti (URL) ekranda hic gosterilmez. */
#define ARTICLE_TEXT_CAP 3072u
#define ARTICLE_WIRE_CAP (120u * 1024u)
/* rc90: makale govdesi gecici heap tamponu (bkz. article_buf_ensure).
 * 3072 baytlik kalici BSS kalkti; tampon is bitince birakilir, bos heap'te
 * durmaz. Callback metni senkron kopyaladigi icin omur guvenlidir. */
static char *s_article_buf;
static char *article_buf_ensure(void) {
    if (!s_article_buf) {
        for (int attempt = 0; attempt < 4 && !s_article_buf; ++attempt) {
            s_article_buf = (char *)malloc(ARTICLE_TEXT_CAP);
            if (!s_article_buf) { net_heap_settle(); vTaskDelay(pdMS_TO_TICKS(50)); }
        }
        if (!s_article_buf)
            ESP_LOGW(TAG, "article buf alloc basarisiz (free=%u largest=%u)",
                     (unsigned)esp_get_free_heap_size(),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    }
    return s_article_buf;
}
typedef struct {
    size_t out;
    bool in_tag, closing, in_p, skip, pending_space;
    bool in_ent;
    char tag[12];
    uint8_t taglen;
    char ent[12];
    uint8_t entlen;
} article_xt_t;

static void article_putc(article_xt_t *x, char ch) {
    if (x->out + 1u < ARTICLE_TEXT_CAP) s_article_buf[x->out++] = ch;
}

static void article_feed(article_xt_t *x, const unsigned char *data, size_t len) {
    for (size_t i = 0u; i < len; ++i) {
        const char c = (char)data[i];
        if (x->in_tag) {
            if (c == '>') {
                x->tag[x->taglen] = '\0';
                const bool is_p = strcmp(x->tag, "p") == 0;
                const bool is_skip = strcmp(x->tag, "script") == 0 || strcmp(x->tag, "style") == 0;
                if (!x->closing && is_p) {
                    x->in_p = true;
                    x->pending_space = x->out > 0u;
                } else if (x->closing && is_p) {
                    x->in_p = false;
                    if (x->out > 0u && s_article_buf[x->out - 1u] != '\n') {
                        article_putc(x, '\n');
                        article_putc(x, '\n');
                    }
                    x->pending_space = false;
                } else if (!x->closing && is_skip) {
                    x->skip = true;
                } else if (x->closing && is_skip) {
                    x->skip = false;
                }
                x->in_tag = false;
                x->taglen = 0u;
            } else if (x->taglen == 0u && c == '/') {
                x->closing = true;
            } else if (x->taglen + 1u < sizeof(x->tag)) {
                const char lc = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
                if ((lc >= 'a' && lc <= 'z') || (lc >= '0' && lc <= '9')) x->tag[x->taglen++] = lc;
            }
            continue;
        }
        if (c == '<') {
            x->in_tag = true;
            x->closing = false;
            x->in_ent = false;
            if (x->in_p) x->pending_space = true;
            continue;
        }
        if (!x->in_p || x->skip) continue;
        if (x->in_ent) {
            if (c == ';') {
                x->ent[x->entlen] = '\0';
                char decoded = 0;
                if (strcmp(x->ent, "amp") == 0) decoded = '&';
                else if (strcmp(x->ent, "lt") == 0) decoded = '<';
                else if (strcmp(x->ent, "gt") == 0) decoded = '>';
                else if (strcmp(x->ent, "quot") == 0) decoded = '"';
                else if (strcmp(x->ent, "apos") == 0 || strcmp(x->ent, "#39") == 0) decoded = '\'';
                else if (strcmp(x->ent, "nbsp") == 0) decoded = ' ';
                if (decoded == ' ') {
                    x->pending_space = true;
                } else if (decoded != 0) {
                    if (x->pending_space && x->out > 0u && s_article_buf[x->out - 1u] != '\n') article_putc(x, ' ');
                    x->pending_space = false;
                    article_putc(x, decoded);
                }
                x->in_ent = false;
                x->entlen = 0u;
            } else if (x->entlen + 1u < sizeof(x->ent)) {
                x->ent[x->entlen++] = c;
            } else {
                x->in_ent = false;
                x->entlen = 0u;
            }
            continue;
        }
        if (c == '&') { x->in_ent = true; x->entlen = 0u; continue; }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { x->pending_space = true; continue; }
        if (x->pending_space && x->out > 0u && s_article_buf[x->out - 1u] != '\n') article_putc(x, ' ');
        x->pending_space = false;
        article_putc(x, c);
    }
}

static void run_article_job(const net_request_t *req) {
    oguz_net_text_cb_t cb = s_article_cb;
    if (s_status.wifi != OGUZ_WIFI_CONNECTED) {
        set_job(OGUZ_NET_JOB_NONE, "HABER WIFI YOK");
        if (cb) cb(NULL, ESP_ERR_INVALID_STATE, s_cb_ctx);
        return;
    }
    wait_radio_retired();
    set_job(OGUZ_NET_JOB_NEWS, "HABER METNI INDIRILIYOR");
    esp_http_client_handle_t client = NULL;
    char final_url[OGUZ_HLS_URL];
    int status = 0;
    esp_err_t err = open_url(req->url, &client, final_url, sizeof(final_url), 0, &status, false); /* rc65: RSS ile ayni hafif TLS profili */
    article_xt_t x;
    memset(&x, 0, sizeof(x));
    size_t wire = 0u;
    if (err == ESP_OK && !article_buf_ensure()) { /* rc90: gecici tampon (TLS acildiktan sonra) */
        err = ESP_ERR_NO_MEM;
        esp_http_client_cleanup(client);
        client = NULL;
    }
    if (err == ESP_OK) {
        int64_t last_data = esp_timer_get_time();
        while (wire < ARTICLE_WIRE_CAP && x.out + 1u < ARTICLE_TEXT_CAP) {
            const int got = esp_http_client_read(client, (char *)s_io_buf, (int)sizeof(s_io_buf));
            if (got < 0) {
                if (http_read_retryable(got) && esp_timer_get_time() - last_data < 8000000) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
                err = ESP_FAIL; break;
            }
            if (got == 0) break;
            last_data = esp_timer_get_time();
            wire += (size_t)got;
            article_feed(&x, s_io_buf, (size_t)got);
        }
        esp_http_client_cleanup(client);
    }
    if (s_article_buf) s_article_buf[x.out] = '\0'; /* rc90: tampon yoksa (alloc yolunda dusus) dokunma */
    while (s_article_buf && x.out > 0u && (s_article_buf[x.out - 1u] == ' ' || s_article_buf[x.out - 1u] == '\n' || s_article_buf[x.out - 1u] == '\r')) {
        s_article_buf[--x.out] = '\0';
    }
    ESP_LOGI(TAG, "article: wire=%u text=%u err=%s HTTP %d", (unsigned)wire, (unsigned)x.out, esp_err_to_name(err), status);
    if (x.out >= 40u) { /* rc65: yeterli metin varsa kuyruktaki gecici hata onu cop etmez */
        set_job(OGUZ_NET_JOB_NONE, "HAZIR");
        if (cb) cb(s_article_buf, ESP_OK, s_cb_ctx);
        free(s_article_buf); /* rc90: callback senkron kopyalar; tampon artik gerekli degil */
        s_article_buf = NULL;
        return;
    }
    free(s_article_buf); /* rc90 */
    s_article_buf = NULL;
    set_job(OGUZ_NET_JOB_NONE, x.out > 0u ? "HABER METNI KISA" : "HABER METNI ALINAMADI");
    if (cb) cb(NULL, err != ESP_OK ? err : ESP_ERR_INVALID_RESPONSE, s_cb_ctx);
}

void oguz_net_set_article_cb(oguz_net_text_cb_t cb) { s_article_cb = cb; }

esp_err_t oguz_net_fetch_article(const char *url) {
    if (!is_http_url(url) || strlen(url) >= OGUZ_HLS_URL) return ESP_ERR_INVALID_ARG;
    net_request_t req;
    memset(&req, 0, sizeof(req));
    req.type = REQ_ARTICLE;
    snprintf(req.url, sizeof(req.url), "%s", url);
    snprintf(req.title, sizeof(req.title), "HABER");
    return enqueue_exclusive(&req);
}

void oguz_net_set_translate_cb(oguz_net_text_cb_t cb) { s_translate_cb = cb; }
void oguz_net_set_weather_cb(oguz_net_text_cb_t cb) { s_weather_cb = cb; }

esp_err_t oguz_net_translate(const char *text, const char *src, const char *dst) {
    if (!text || !text[0]) return ESP_ERR_INVALID_ARG;
    net_request_t req;
    memset(&req, 0, sizeof(req));
    req.type = REQ_TRANSLATE;
    snprintf(req.title, sizeof(req.title), "%s", text);
    snprintf(req.url, sizeof(req.url), "sl=%s&tl=%s", src ? src : "tr", dst ? dst : "en");
    return enqueue_exclusive(&req);
}

esp_err_t oguz_net_weather(const char *city) {
    if (!city || !city[0]) return ESP_ERR_INVALID_ARG;
    net_request_t req;
    memset(&req, 0, sizeof(req));
    req.type = REQ_WEATHER;
    snprintf(req.title, sizeof(req.title), "%s", city);
    return enqueue_exclusive(&req);
}

static void run_ai_web_job(const char *question) {
    if (s_status.wifi != OGUZ_WIFI_CONNECTED) {
        if (s_ai_cb) s_ai_cb(NULL, NULL, ESP_ERR_INVALID_STATE, s_cb_ctx);
        return;
    }
    {
        char cloud_title[OGUZ_AI_MAX_TITLE_BYTES];
        char cloud_answer[OGUZ_AI_MAX_ANSWER_BYTES];
        if (ai_try_cloud(question, cloud_title, sizeof(cloud_title),
                         cloud_answer, sizeof(cloud_answer))) {
            set_job(OGUZ_NET_JOB_NONE, "HAZIR");
            if (s_ai_cb) s_ai_cb(cloud_title, cloud_answer, ESP_OK, s_cb_ctx);
            return;
        }
        /* Bulut yok/hatali: Wikipedia ozeti, ardindan cevrimdisi yerel. */
    }
    char url[OGUZ_HLS_URL];
    if (!oguz_ai_build_wiki_url(question, url, sizeof(url))) {
        if (s_ai_cb) s_ai_cb(NULL, NULL, ESP_ERR_INVALID_ARG, s_cb_ctx);
        return;
    }
    set_job(OGUZ_NET_JOB_AI, "AI WEB ARANIYOR");
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 8000,
        .buffer_size = 1024,
        .buffer_size_tx = 512,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "OguzDows-Cardputer/1.0",
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) {
        set_job(OGUZ_NET_JOB_NONE, "AI BELLEK YOK");
        if (s_ai_cb) s_ai_cb(NULL, NULL, ESP_ERR_NO_MEM, s_cb_ctx);
        return;
    }
    esp_err_t err = esp_http_client_open(c, 0);
    size_t total = 0;
    int status = 0;
    if (err == ESP_OK) {
        (void)esp_http_client_fetch_headers(c);
        status = esp_http_client_get_status_code(c);
        if (status == 200) {
            while (total + 1u < sizeof(s_io_buf)) {
                const int n = esp_http_client_read(c, (char *)s_io_buf + total, (int)(sizeof(s_io_buf) - 1u - total));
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

    if (err != ESP_OK || total == 0) {
        if (s_ai_cb) s_ai_cb(NULL, NULL, err != ESP_OK ? err : ESP_ERR_NOT_FOUND, s_cb_ctx);
        return;
    }
    /* Chunked transfer encoding artıklarını yerinde (0 ek stack) güvenli şekilde soy */
    const size_t clean_len = oguz_ai_strip_chunked((const char *)s_io_buf, total, (char *)s_io_buf, sizeof(s_io_buf));
    oguz_ai_result_t res;
    if (oguz_ai_parse_wiki_json((const char *)s_io_buf, clean_len, &res)) {
        char safe_title[OGUZ_AI_MAX_TITLE_BYTES];
        char safe_answer[OGUZ_AI_MAX_ANSWER_BYTES];
        oguz_ai_sanitize_utf8(res.title, safe_title, sizeof(safe_title));
        oguz_ai_sanitize_utf8(res.answer, safe_answer, sizeof(safe_answer));
        if (s_ai_cb) s_ai_cb(safe_title, safe_answer, ESP_OK, s_cb_ctx);
    } else {
        if (s_ai_cb) s_ai_cb(NULL, NULL, ESP_ERR_NOT_FOUND, s_cb_ctx);
    }
}

/* Last resort when every NTP server is unreachable: a build-date clock keeps
 * certificate date checks meaningful for images published near this build.
 * It never marks the clock as synced, so the UI keeps the time hidden. */
static bool set_build_time(void) {
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *d = __DATE__;
    const int day = atoi(d + 4);
    int month = 0;
    for (int i = 0; i < 12; ++i)
        if (strncmp(d, months + 3 * i, 3) == 0) { month = i + 1; break; }
    const int year = atoi(d + 7);
    if (year < 2024 || month < 1 || day < 1) return false;
    /* newlib here does not declare timegm; UTC epoch by hand. */
    static const int mdays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    long days = 0;
    for (int y = 1970; y < year; ++y) days += 365 + ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0);
    for (int m = 1; m < month; ++m) days += mdays[m - 1] + (m == 2 && leap ? 1 : 0);
    days += day - 1;
    const time_t t = (time_t)(days * 86400L + 12 * 3600L);
    if (t < 1735689600) return false;
    const struct timeval tv = {.tv_sec = t, .tv_usec = 0};
    return settimeofday(&tv, NULL) == 0;
}

/* HTTPS needs a plausible clock for certificate dates. The build date is
 * enough for certificate validity, so use it before NTP: waiting 12 s for
 * blocked NTP servers made the first RSS/radio request look dead. */
static esp_err_t on_http_date_event(esp_http_client_event_t *evt) {
    if (evt->event_id == HTTP_EVENT_ON_HEADER && evt->user_data && evt->header_key && evt->header_value) {
        if ((evt->header_key[0] == 'D' || evt->header_key[0] == 'd') &&
            (evt->header_key[1] == 'A' || evt->header_key[1] == 'a') &&
            (evt->header_key[2] == 'T' || evt->header_key[2] == 't') &&
            (evt->header_key[3] == 'E' || evt->header_key[3] == 'e') &&
            evt->header_key[4] == '\0') {
            snprintf((char *)evt->user_data, 48, "%s", evt->header_value);
        }
    }
    return ESP_OK;
}

static bool sync_clock_via_http_date(void) {
    char date_hdr[48] = {0};
    const esp_http_client_config_t cfg = {
        .url = "http://connectivitycheck.gstatic.com/generate_204",
        .method = HTTP_METHOD_HEAD,
        .event_handler = on_http_date_event,
        .user_data = date_hdr,
        .timeout_ms = 4000,
        .buffer_size = 512,
        .buffer_size_tx = 256,
        .keep_alive_enable = false,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return false;
    const esp_err_t err = esp_http_client_perform(c);
    esp_http_client_cleanup(c);
    if (err != ESP_OK || !date_hdr[0]) return false;

    char mon[4] = {0};
    int day = 0, year = 0, hh = 0, mm = 0, ss = 0;
    if (sscanf(date_hdr, "%*[^,], %d %3s %d %d:%d:%d", &day, mon, &year, &hh, &mm, &ss) != 6) return false;
    static const char *const mnames = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *mpos = strstr(mnames, mon);
    if (!mpos || year < 2025) return false;
    const int m = (int)((mpos - mnames) / 3) + 1;
    int y = year - (m <= 2 ? 1 : 0);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153u * (unsigned)(m + (m > 2 ? -3 : 9)) + 2u) / 5u + (unsigned)day - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    const int64_t days = (int64_t)era * 146097 + (int64_t)doe - 719468;
    const time_t epoch = (time_t)(days * 86400LL + hh * 3600LL + mm * 60LL + ss);
    if (epoch <= 1735689600) return false;
    const struct timeval tv = {.tv_sec = epoch, .tv_usec = 0};
    settimeofday(&tv, NULL);
    taskENTER_CRITICAL(&s_lock);
    s_status.clock_synced = true;
    taskEXIT_CRITICAL(&s_lock);
    ESP_LOGI(TAG, "HTTP Date sync ok: %s", date_hdr);
    return true;
}

static bool sync_network_clock_impl(bool force_ntp) {
    setenv("TZ", "<+03>-3", 1); /* Türkiye: sabit UTC+3 */
    tzset();
    if (!force_ntp && time(NULL) > 1735689600) return true;
    /* rc56: once HTTP Date basligi (genelde <1 sn) — eski sira 4 NTP sunucusunu
     * 7'ser saniye deneyip ag gorevini 20+ sn kilitliyordu; bu arada kullanici
     * radyo/haber istese de istek kuyruga giremiyor (pending zaman asimi)
     * veya "ag mesgul" goruyordu. HTTP tarihi basarisizsa NTP'ye dusulur. */
    if (sync_clock_via_http_date()) return true;
    if (!force_ntp && set_build_time()) {
        ESP_LOGW(TAG, "NTP beklemeden derleme tarihi kullanıldı");
        return true;
    }
    static const char *const servers[] = {"tr.pool.ntp.org", "pool.ntp.org", "time.cloudflare.com", "time.google.com"};
    for (size_t i = 0; i < sizeof(servers) / sizeof(servers[0]); ++i) {
        esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(servers[i]);
        cfg.start = false;
        cfg.sync_cb = NULL;
        cfg.wait_for_sync = false; /* start() must never block without a timeout */
        cfg.num_of_servers = 1;
        cfg.server_from_dhcp = false;
        if (esp_netif_sntp_init(&cfg) != ESP_OK) continue;
        s_sntp_started = true;
        esp_err_t err = ESP_FAIL;
        if (esp_netif_sntp_start() == ESP_OK) {
            s_sntp_pending = true;
            /* rc90: 7 sn -> 4 sn. Ulasilabilir NTP saniyenin altinda yanitlar;
             * 7 sn yalniz olu sunucuda ag gorevini (haber/radyo zinciri) kilitliyordu.
             * Kontrat: cardputer/tests/radio_policy_host.py (ms==4000). */
            err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(4000));
        }
        esp_netif_sntp_deinit();
        s_sntp_started = false;
        s_sntp_pending = false;
        if (err == ESP_OK && time(NULL) > 1735689600) {
            taskENTER_CRITICAL(&s_lock);
            s_status.clock_synced = true;
            taskEXIT_CRITICAL(&s_lock);
            ESP_LOGI(TAG, "SNTP ok via %s", servers[i]);
            return true;
        }
        ESP_LOGW(TAG, "SNTP %s failed: %s", servers[i], esp_err_to_name(err));
    }
    /* rc56: son care olarak derleme tarihi — TLS sertifika tarih kontrolleri
     * icin yeterli; clock_synced bayragi isaretlenmez (saat gizli kalir). */
    if (set_build_time()) {
        ESP_LOGW(TAG, "HTTP Date ve NTP basarisiz; derleme tarihi kullanildi");
        return true;
    }
    return false;
}

static void run_ntp_job(void) {
    set_job(OGUZ_NET_JOB_NTP, "SAAT ESITLENIYOR");
    notify_user("Saat NTP ile eşitleniyor...");
    if (!wait_for_wifi(12000)) {
        set_job(OGUZ_NET_JOB_NONE, "WIFI YOK");
        notify_user("NTP için Wi-Fi gerekli");
        return;
    }
    const bool ok=sync_network_clock_impl(true);
    set_job(OGUZ_NET_JOB_NONE, ok ? "SAAT ESITLENDI" : "NTP ZAMAN ASIMI");
    notify_user(ok ? "Saat Türkiye (UTC+3) eşitlendi" : "NTP eşitleme başarısız");
}

/* HLS çalışma alanı yukarıdaki union'da; görev yığınına ek yük yok. */
/* rc89 radyo paketi kaybı incelemesi (ayrıntı: RADYO_PAKET_KAYBI_RC89.md).
 * Bellek düzeni DEĞİŞMEDİ: halka baytları, görev yığınları ve tampon
 * boyutları aynen korunur; değişen yalnız gönderim ayrıştırıcısıdır.
 * Eski davranış: 1024/1536 baytlık tek parça halka doluysa 5 sn boyunca
 * hiç sığmayıp ESP_ERR_TIMEOUT ile tüm TLS bağlantısını koparıyordu;
 * kopma = saniyelerce sessizlik + yeniden bağlanma kaybı. Yeni davranış:
 *  1) Parça önce bütün gönderilir (tüketici verimi rc41 deseninde kalır).
 *  2) ~500 ms baskı sürerse gönderim 512 baytlık dilimlere bölünür;
 *     tüketici boşalttıkça küçük dilim büyük parçadan önce sığar ve
 *     üretici TCP/TLS penceresini kilitlemez.
 *  3) 5 sn'lik üst sınır yine korunur ama süre dolarsa kalan dilim
 *     düşürülür (sayaç + tek satır günlük) ve akış BAĞLANTI KOPMADAN
 *     sürer; AAC/MP3 çözücüleri sonraki senkronda kendiliğinden toparlanır.
 *     Durdurma/abort yolları eskisi gibi hemen ve katı bırakan davranır. */
#define RADIO_EMIT_SLICE_BYTES 512u
#define RADIO_EMIT_SLICE_AFTER_US 500000
static unsigned s_radio_drop_episodes;
static size_t s_radio_dropped_bytes;
static bool s_radio_drop_active;
static size_t ring_emit_slice(size_t remaining, bool pressure) {
    return (pressure && remaining > RADIO_EMIT_SLICE_BYTES) ? RADIO_EMIT_SLICE_BYTES : remaining;
}
static bool ring_emit(const uint8_t *data, size_t size, void *ctx) {
    oguz_stream_session_t *session=ctx;
    if (!session || !session->ring) return false;
    const int64_t started=esp_timer_get_time();
    const int64_t deadline=started+5000000;
    size_t sent=0;
    bool pressure=false;
    while (sent<size) {
        if (s_radio_abort || session->abort || session->consumer_done) return false;
        const size_t slice=ring_emit_slice(size-sent,pressure);
        if (xRingbufferSend(session->ring,data+sent,slice,pdMS_TO_TICKS(100))==pdTRUE) {
            sent+=slice;
            /* rc90: olay bayragi yalniz parca TAMAMEN halkaya girince kapanir.
             * rc89 her basarili dilimde sifirliyordu; uzun baski bolumunde
             * kismi ilerleme sonrasi gelen her dusus yeni bolum + log sayiliyordu. */
            if (sent>=size) s_radio_drop_active=false;
            continue;
        }
        /* rc90: ilk basarisizlikta dilime gec. rc89 ~500 ms boyunca butun
         * parcayi yeniden denerken en buyuk parca 5 ek tick kilitleniyordu;
         * dilimleme ayni 5 sn ust sinirda ilk dilimi erken sokar. */
        pressure=true;
        const int64_t now=esp_timer_get_time();
        if (now>=deadline) {
            const size_t dropped=size-sent;
            s_radio_dropped_bytes+=dropped;
            if (!s_radio_drop_active) {
                s_radio_drop_active=true;
                ++s_radio_drop_episodes;
                ESP_LOGW(TAG, "radio ring full: dropping %u bytes (episode %u) to keep stream alive; decoder resyncs",
                         (unsigned)dropped, s_radio_drop_episodes);
            }
            return true; /* bağlantı yaşar; bozuk çerçeve çözücü senkronunda düşer */
        }
    }
    return true;
}
/* 2 KiB ortak okuma tamponu: manifest artık ayrı 6 KiB BSS tutmuyor. */
static bool s_hls_have_body; /* rc80: playlist govdesi zaten s_io_buf'ta */
static esp_err_t read_manifest(esp_http_client_handle_t client) {
    if (s_hls_have_body) { s_hls_have_body = false; return s_io_buf[0] ? ESP_OK : ESP_ERR_INVALID_SIZE; }
    size_t used=0;
    int64_t last_data=esp_timer_get_time();
    while (used+1<sizeof(s_io_buf) && !s_radio_abort) {
        int n=esp_http_client_read(client,(char *)s_io_buf+used,(int)(sizeof(s_io_buf)-used-1));
        if (n<0) {
            if (http_read_retryable(n) && esp_timer_get_time()-last_data<8000000) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
            return ESP_FAIL;
        }
        if (!n) {
            if (!esp_http_client_is_complete_data_received(client)) return ESP_ERR_TIMEOUT;
            s_io_buf[used]=0; return ESP_OK;
        }
        last_data=esp_timer_get_time();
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
            err=open_url(media_url,&client,final_url,sizeof(final_url),sizeof(s_io_buf)-1,&status,false);
            if (err!=ESP_OK) break;
            snprintf(media_url,sizeof(media_url),"%s",final_url);
        }
        err=read_manifest(client); esp_http_client_cleanup(client); client=NULL;
        if (err!=ESP_OK) break;
        if (!oguz_hls_parse((const char *)s_io_buf,media_url,&s_hls_list)) { err=ESP_ERR_NOT_SUPPORTED; break; }
        if (s_hls_list.master) {
            if (++master_hops>3) { err=ESP_ERR_HTTP_MAX_REDIRECT; break; }
            snprintf(media_url,sizeof(media_url),"%.*s",(int)(OGUZ_HLS_URL-1),s_hls_list.urls[0]); continue;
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
            err=open_url(s_hls_list.urls[i],&segment,final_url,sizeof(final_url),4u*1024u*1024u,&status,false);
            if (err!=ESP_OK) break;
            s_ts.used=0; s_ts.last_cc=-1; s_ts.pes_ready=false; s_ts.pes_len=0;
            s_ts.pat_len=s_ts.pmt_len=0;
            uint8_t *buf=s_io_buf; size_t total=0; bool first=true, transport_stream=false;
            (void)esp_http_client_set_timeout_ms(segment, 2000); /* rc86: Stop gecikmesi kisalir */
            int64_t seg_last=esp_timer_get_time();
            while (!s_radio_abort && !session->abort && !session->consumer_done) {
                int n=esp_http_client_read(segment,(char *)buf,(int)sizeof(s_io_buf));
                if (n<0) {
                    if (http_read_retryable(n) && esp_timer_get_time()-seg_last<8000000) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
                    err=ESP_FAIL; break;
                }
                if (!n) { if (!esp_http_client_is_complete_data_received(segment)) err=ESP_ERR_TIMEOUT; break; }
                seg_last=esp_timer_get_time();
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

/* rc66: rc41 deseni — dinamik 12 KiB halka, olusmazsa 8 KiB yedek.
 * Statik BSS halkasi (rc56) ve buyuk heap halkalari (rc64) kaldirildi. */
static RingbufHandle_t radio_ring_create(bool secure) {
    /* rc85: HTTPS akista TLS ~26 KB alir; halka 12K'dan baslar (8K yedek).
     * HTTP akista 16K jitter kapsami korunur. */
    RingbufHandle_t h = NULL;
    if (secure) {
        h = xRingbufferCreate(12u * 1024u, RINGBUF_TYPE_BYTEBUF);
        if (!h) h = xRingbufferCreate(8u * 1024u, RINGBUF_TYPE_BYTEBUF);
        return h;
    }
    h = xRingbufferCreate(RADIO_RING_BYTES, RINGBUF_TYPE_BYTEBUF);
    if (h) return h;
    h = xRingbufferCreate(12u * 1024u, RINGBUF_TYPE_BYTEBUF); /* rc73 */
    if (h) return h;
    return xRingbufferCreate(8u * 1024u, RINGBUF_TYPE_BYTEBUF);
}

/* rc80: goreceli playlist URL'sini taban URL'ye gore coz (Archy resolve). */
static void resolve_relative_url(const char *base, const char *rel, char *out, size_t cap) {
    if (!out || cap == 0) return;
    size_t o = 0;
    const char *copy_n = NULL; /* rc80: snprintf'siz (format-truncation) */
    size_t copy_len = 0;
    bool slash = false;
    if (strncmp(rel, "//", 2) == 0) {
        const char *colon = strchr(base, ':');
        if (colon) { copy_n = base; copy_len = (size_t)(colon - base); }
        for (size_t i = 0; i < copy_len && o + 1u < cap; ++i) out[o++] = copy_n[i];
        if (colon && o + 1u < cap) out[o++] = ':';
        for (size_t i = 0; rel[i] && o + 1u < cap; ++i) out[o++] = rel[i];
        out[o] = '\0';
        return;
    }
    while (strncmp(rel, "./", 2) == 0) rel += 2;
    const char *scheme_end = strstr(base, "://");
    if (!scheme_end) { copy_n = rel; copy_len = strlen(rel); }
    else {
        const char *host = scheme_end + 3;
        const char *path = strchr(host, '/');
        if (rel[0] == '/') { copy_n = base; copy_len = (size_t)(host - base); }
        else if (!path) { copy_n = base; copy_len = strlen(base); slash = true; }
        else {
            const char *last = path;
            for (const char *p = path; *p && *p != '?'; ++p) if (*p == '/') last = p;
            copy_n = base; copy_len = (size_t)(last - base + 1);
        }
    }
    for (size_t i = 0; i < copy_len && o + 1u < cap; ++i) out[o++] = copy_n[i];
    if (slash && o + 1u < cap) out[o++] = '/';
    for (size_t i = 0; rel[i] && o + 1u < cap; ++i) out[o++] = rel[i];
    out[o] = '\0';
}

/* rc85: top-liste indirme isi kalkti — 64 KiB'lik govde heap'i
 * parcaliyordu; katalog artik flash'ta gomulu (77 preset). */
static void run_radio_job(const net_request_t *req) {
    set_job(OGUZ_NET_JOB_RADIO, "RADYO BAGLANIYOR");
    notify_user("Radyo akışına bağlanılıyor...");
    taskENTER_CRITICAL(&s_lock);
    const bool have_target = s_target_ssid[0] != '\0';
    taskEXIT_CRITICAL(&s_lock);
    if (!have_target) {
        set_job(OGUZ_NET_JOB_NONE, "WIFI BAGLI DEGIL");
        notify_user("Önce Ayarlar > Wi-Fi ile bağlanın");
        return;
    }
    taskENTER_CRITICAL(&s_lock);
    const bool busy = s_radio_job_alive;
    if (!busy) s_radio_job_alive = true;
    taskEXIT_CRITICAL(&s_lock);
    if (busy) {
        set_job(OGUZ_NET_JOB_NONE, "RADYO KAPANIYOR");
        notify_user("Önceki radyo hâlâ kapanıyor; bir saniye sonra deneyin");
        return;
    }
    /* Clear the previous Stop only once, at the start of this job. Resetting it
     * after wait_for_wifi used to swallow a Stop pressed while joining. */
    s_radio_abort = false;
    s_radio_drop_episodes = 0; s_radio_dropped_bytes = 0; s_radio_drop_active = false; /* rc89 */
    if (!wait_for_wifi(12000) || s_radio_abort) {
        set_job(OGUZ_NET_JOB_NONE, "WIFI YOK");
        notify_user(s_radio_abort ? "Radyo durduruldu" : "Radyo için Wi-Fi gerekli");
        s_radio_job_alive = false;
        return;
    }

    taskENTER_CRITICAL(&s_lock);
    oguz_stream_session_t *retired = s_radio_session;
    if (retired && retired->consumer_done) {
        if (retired->ring) {
            vRingbufferDelete(retired->ring);
            retired->ring = NULL;
        }
        s_radio_session = NULL;
    }
    taskEXIT_CRITICAL(&s_lock);
    if (retired && !retired->consumer_done) {
        set_job(OGUZ_NET_JOB_NONE, "SES DURMASI BEKLENIYOR");
        notify_user("Ses görevi hâlâ kapanıyor; daha sonra deneyin");
        s_radio_job_alive = false;
        return;
    }

    /* Static session + static ring: no per-station heap allocation. */
    oguz_stream_session_t *session = &s_radio_session_storage;
    memset(session, 0, sizeof(*session));
    atomic_init(&session->codec, req->codec == OGUZ_RADIO_CODEC_AAC ? 2 : 0);
    atomic_init(&session->producer_done, false);
    atomic_init(&session->consumer_done, true);
    atomic_init(&session->abort, false);
    taskENTER_CRITICAL(&s_lock);
    s_radio_session = session;
    taskEXIT_CRITICAL(&s_lock);

    /* rc86: codec calisma alanlari TLS ACILDIKTAN sonra hazirlanir. rc71
     * deseni (arena/scratch once) 21K/15K bitisik blogu TLS'in 16K record
     * tamponundan once kapiyor; parcali heap'te el sikisma ALLOC_FAILED ile
     * dusuyordu. Sira TLS->arena olunca blok yetmezse asagidaki yol baglantiyi
     * kapatip settle ile acilisi bir kez daha dener. */
    bool aac_ready = false; /* preset codec asagida is_aac hesabina katilir (rc82 koruma) */

    char radio_url[OGUZ_HLS_URL];
    snprintf(radio_url, sizeof(radio_url), "%s", req->url);
    unsigned playlist_hops = 0;
    bool force_hls = false; /* rc80: .m3u govdesi HLS manifesti cikti */

    bool started = false;
    esp_err_t err = ESP_OK;
    unsigned attempt = 0;
    enum { RADIO_RECONNECT_MAX = 5 };
    while (!s_radio_abort && !session->abort && (!started || !session->consumer_done)) {
        if (attempt) {
            if (attempt > RADIO_RECONNECT_MAX) { err = ESP_ERR_TIMEOUT; break; }
            set_job(OGUZ_NET_JOB_RADIO, "YAYIN KOPTU · YENIDEN BAGLANIYOR");
            notify_user(attempt == 1 ? "Yayın koptu; yeniden bağlanılıyor..."
                                     : "Yeniden bağlanma denemesi...");
            const unsigned wait_ms = attempt * 800u;
            for (unsigned waited = 0; waited < wait_ms && !s_radio_abort
                 && !session->abort && (!started || !session->consumer_done); waited += 100)
                vTaskDelay(pdMS_TO_TICKS(100));
            if (s_radio_abort || session->abort || (started && session->consumer_done)) break;
        }

        net_heap_settle(); /* rc61: kopma sonrasi heap toparla */
        esp_http_client_handle_t client = NULL;
        char final_url[OGUZ_HLS_URL];
        int status = 0;
        err = open_url(radio_url, &client, final_url, sizeof(final_url), 0, &status, false);
        if (err == ESP_OK && (strstr(s_http_meta.content_type, "text/html")
                              || strstr(s_http_meta.content_type, "application/json"))) {
            esp_http_client_cleanup(client);
            client = NULL;
            err = ESP_ERR_NOT_SUPPORTED;
        }
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "radio open fail err=%s status=%d tls=0x%x heap=%u largest=%u url=%.40s",
                     esp_err_to_name(err), status, (unsigned)s_http_meta.tls_code,
                     (unsigned)esp_get_free_heap_size(),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), radio_url);
            /* 404/410 and other 4xx answers will not improve by retrying. */
            if (status >= 400 && status < 500 && status != 408 && status != 429) break;
            if (!started && attempt >= 1u) break; /* rc79: tek otomatik yeniden baglanma */
            ++attempt;
            continue;
        }

        /* rc80 (Archy Radio): .m3u/.pls playlist ise ilk URL'e gec; govde
         * HLS manifesti ise s_io_buf uzerinden run_hls'e ver (okunmus govde
         * geri alinamaz; bu yuzden govde once okunup sonra karar verilir).
         * https->http downgrade yasagi open_url'de aynen korunur. */
        {
            const char *ctype0 = s_http_meta.content_type;
            bool could_playlist = false;
            if (ctype0 && (strstr(ctype0, "mpegurl") || strstr(ctype0, "x-scpls")
                           || strstr(ctype0, "audio/x-pls") || strstr(ctype0, "application/pls"))) could_playlist = true;
            if (!could_playlist) {
                const char *qmark = strchr(final_url, '?');
                const size_t plen = qmark ? (size_t)(qmark - final_url) : strlen(final_url);
                if (plen > 4u) {
                    const char *ext = final_url + plen - 4u;
                    const bool is_m3u8 = plen > 5u && !strncasecmp(final_url + plen - 5u, ".m3u8", 5u);
                    if ((!strncasecmp(ext, ".m3u", 4u) && !is_m3u8) || !strncasecmp(ext, ".pls", 4u)) could_playlist = true;
                }
            }
            if (could_playlist && playlist_hops < 3u && !force_hls) {
                size_t used = 0;
                int64_t pl_last = esp_timer_get_time();
                esp_err_t perr = ESP_OK;
                while (used + 1u < sizeof(s_io_buf) && !s_radio_abort && !session->abort) {
                    const int n = esp_http_client_read(client, (char *)s_io_buf + used,
                                                       (int)(sizeof(s_io_buf) - used - 1u));
                    if (n < 0) {
                        if (http_read_retryable(n) && esp_timer_get_time() - pl_last < 8000000) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
                        perr = ESP_FAIL; break;
                    }
                    if (!n) break;
                    pl_last = esp_timer_get_time();
                    used += (size_t)n;
                }
                esp_http_client_cleanup(client);
                client = NULL;
                if (perr != ESP_OK || used == 0) { err = perr != ESP_OK ? perr : ESP_ERR_TIMEOUT; break; }
                s_io_buf[used] = '\0';
                char pl_url[OGUZ_HLS_URL];
                const int pr = oguz_m3u_first_url((const char *)s_io_buf, used, pl_url, sizeof(pl_url));
                if (pr == 1) {
                    if (!strncasecmp(pl_url, "http://", 7u) || !strncasecmp(pl_url, "https://", 8u))
                        snprintf(radio_url, sizeof(radio_url), "%s", pl_url);
                    else
                        resolve_relative_url(final_url, pl_url, radio_url, sizeof(radio_url));
                    ++playlist_hops;
                    continue;
                }
                if (pr == -1) {
                    /* Govde HLS manifesti: baglantiyi yenile, run_hls govdeyi
                     * s_io_buf'tan alsin (read_manifest bayragi). */
                    s_hls_have_body = true;
                    force_hls = true;
                    err = open_url(radio_url, &client, final_url, sizeof(final_url), 0, &status, false);
                    if (err != ESP_OK) { s_hls_have_body = false; break; }
                } else {
                    err = ESP_ERR_NOT_SUPPORTED;
                    break;
                }
            }
        }

        const char *ctype = s_http_meta.content_type;
        const bool hls = force_hls || strstr(final_url, ".m3u8")
                         || (ctype && (strstr(ctype, "mpegurl") || strstr(ctype, "vnd.apple")));
        const bool is_aac = hls || req->codec == OGUZ_RADIO_CODEC_AAC /* rc82: preset esastir */ || (ctype && strstr(ctype, "aac")) || strstr(final_url, "aac"); /* rc86: +preset (erken hazirlik kalkti) */
        if (is_aac && !aac_ready) {
            aac_ready = oguz_audio_prepare_aac() == ESP_OK;
            if (!aac_ready) {
                ESP_LOGW(TAG, "AAC arena acilis sonrasi ayrilamadi heap=%u largest=%u",
                         (unsigned)esp_get_free_heap_size(),
                         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
                esp_http_client_cleanup(client);
                client = NULL;
                err = ESP_ERR_NO_MEM;
                /* rc86: TLS blogu bosalinca arena sigabilir; acilisi bir kez daha dene */
                if (started || attempt >= 1u) break;
                ++attempt;
                continue;
            }
        } else if (!is_aac && oguz_audio_prepare_mp3() != ESP_OK) {
            ESP_LOGW(TAG, "MP3 scratch acilis sonrasi ayrilamadi heap=%u largest=%u",
                     (unsigned)esp_get_free_heap_size(),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
            esp_http_client_cleanup(client);
            client = NULL;
            err = ESP_ERR_NO_MEM;
            if (started || attempt >= 1u) break; /* rc86: ayni yeniden-acilis denemesi */
            ++attempt;
            continue;
        }

        if (is_aac) session->codec = 2; /* rc56: tuketici baslamadan once */
        ESP_LOGI(TAG, "radio connected: %s codec=%d ctype=%.40s heap=%u largest=%u",
                 final_url, (int)session->codec, ctype ? ctype : "-",
                 (unsigned)esp_get_free_heap_size(),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        (void)esp_http_client_set_timeout_ms(client, 1000); /* rc86: 3sn->1sn; EAGAIN 8sn toleransi korunur, Stop 1sn icinde gorulur */
        icy_reset_window(s_http_meta.icy_metaint); /* rc80: ICY StreamTitle penceresi */
        if (!started) {
            /* rc64: halka ilk baglantidan sonra kurulur (bkz. radio_ring_create). */
            session->ring = radio_ring_create(strncmp(final_url, "https://", 8u) == 0); /* rc85 */
            ESP_LOGI(TAG, "radio ring=%u heap=%u largest=%u",
                     session->ring ? (unsigned)xRingbufferGetMaxItemSize(session->ring) : 0u,
                     (unsigned)esp_get_free_heap_size(),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
            if (!session->ring) {
                esp_http_client_cleanup(client);
                client = NULL;
                err = ESP_ERR_NO_MEM;
                break;
            }
            session->consumer_done = false;
            const esp_err_t ae = oguz_audio_play_stream(session, req->title);
            if (ae != ESP_OK) {
                session->consumer_done = true;
                esp_http_client_cleanup(client);
                client = NULL;
                err = ae;
                break;
            }
            started = true;
        }

        const int64_t connected_at = esp_timer_get_time();
        if (hls) {
            set_job(OGUZ_NET_JOB_RADIO, "HLS AAC AKISI");
            notify_user("HLS/AAC-LC yayınına bağlanıldı");
            err = run_hls(client, final_url, session);
            client = NULL;
            if (err == ESP_OK) break; /* finite #EXT-X-ENDLIST */
        } else {
            set_job(OGUZ_NET_JOB_RADIO, "CANLI SES AKISI");
            notify_user("Canlı ses akışı başladı");
            uint8_t buf[1536];
            int64_t last_data = esp_timer_get_time();
            while (!s_radio_abort && !session->abort && !session->consumer_done) {
                const int got = esp_http_client_read(client, (char *)buf, sizeof(buf));
                if (got < 0) {
                    const bool retry = got == -(int)ESP_ERR_HTTP_EAGAIN || errno == EAGAIN
                                       || errno == EWOULDBLOCK || errno == ETIMEDOUT;
                    if (retry && esp_timer_get_time() - last_data < 8000000) {
                        vTaskDelay(pdMS_TO_TICKS(10));
                        continue;
                    }
                    err = ESP_FAIL;
                    break;
                }
                if (!got) {
                    if (esp_http_client_is_complete_data_received(client)) break;
                    if (esp_timer_get_time() - last_data > 8000000) { err = ESP_ERR_TIMEOUT; break; }
                    vTaskDelay(pdMS_TO_TICKS(10));
                    continue;
                }
                last_data = esp_timer_get_time();
                { const size_t audible = icy_strip(buf, (size_t)got); /* rc80: ICY ayikla */
                  if (audible == 0) continue;
                  if (!ring_emit(buf, audible, session)) { err = ESP_ERR_TIMEOUT; break; } }
            }
            esp_http_client_cleanup(client);
            client = NULL;
        }

        if (s_radio_abort || session->abort || session->consumer_done) {
            err = ESP_ERR_INVALID_STATE;
            break;
        }
        /* A long healthy session starts a fresh retry budget; a server close
         * after a few seconds is a real reconnect, not a new station. */
        if (esp_timer_get_time() - connected_at > 30000000) attempt = 0;
        if (err == ESP_OK) err = ESP_ERR_TIMEOUT; /* live server closed cleanly */
        if (err == ESP_ERR_NOT_SUPPORTED || err == ESP_ERR_NO_MEM) break;
        ++attempt;
    }

    session->producer_done = true;
    session->abort = true;
    if (!session->consumer_done) oguz_audio_stop();
    for (unsigned i = 0; i < 60 && !session->consumer_done; ++i) vTaskDelay(pdMS_TO_TICKS(50));

    bool session_reaped = false;
    taskENTER_CRITICAL(&s_lock);
    if (session->consumer_done) {
        if (session->ring) {
            vRingbufferDelete(session->ring);
            session->ring = NULL;
        }
        s_radio_session = NULL;
        session_reaped = true;
    }
    taskEXIT_CRITICAL(&s_lock);
    if (!session_reaped) {
        /* Retain ownership rather than touching memory still used by audio.
         * The next explicit radio start reaps it after consumer_done. */
        ESP_LOGE(TAG, "Audio stop acknowledgement timed out; retaining stream buffers");
    } else if (aac_ready && session_reaped) {
        oguz_audio_release_aac();
    }
    if (session_reaped && !started) oguz_audio_release_mp3(); /* rc86: hazirlik scratch'i sizmasin */

    taskENTER_CRITICAL(&s_lock);
    s_status.icytitle[0] = '\0'; /* rc80 */
    taskEXIT_CRITICAL(&s_lock);
    const bool user_stopped = s_radio_abort;
    set_job(OGUZ_NET_JOB_NONE, user_stopped ? "RADYO DURDU"
                                           : err == ESP_OK ? "RADYO DURDU" : "RADYO AKIS HATASI");
    if (user_stopped || err == ESP_OK) {
        notify_user("Radyo durduruldu");
    } else if (err == ESP_ERR_NOT_SUPPORTED) {
        notify_user("Yayın biçimi desteklenmiyor; başka kanal seçin");
    } else if (err == ESP_ERR_NO_MEM) {
        notify_user("AAC/TLS için yeterli bellek yok");
    } else {
        char detail[100];
        if (s_http_meta.tls_code)
            snprintf(detail, sizeof(detail), "TLS hatası 0x%x · kanal açılamadı", s_http_meta.tls_code);
        else if (s_http_meta.http_status >= 400)
            snprintf(detail, sizeof(detail), "Sunucu HTTP %d döndürdü", s_http_meta.http_status);
        else if (err == ESP_ERR_TIMEOUT)
            snprintf(detail, sizeof(detail), "Zaman aşımı · kanal açılamadı");
        else
            snprintf(detail, sizeof(detail), "Bağlantı hatası: %s", esp_err_to_name(err));
        ESP_LOGW(TAG, "Radio stop: err=%s status=%d tls=0x%x heap=%u dropped=%uB/%u", esp_err_to_name(err),
                 s_http_meta.http_status, s_http_meta.tls_code, (unsigned)esp_get_free_heap_size(),
                 (unsigned)s_radio_dropped_bytes, s_radio_drop_episodes); /* rc89 */
        notify_user(detail);
    }
    s_radio_job_alive = false;
}

static void collect_scan_results(void){
    if(!(xEventGroupGetBits(s_wifi_events)&WIFI_SCAN_READY_BIT))return;
    xEventGroupClearBits(s_wifi_events,WIFI_SCAN_READY_BIT);
    uint16_t count=0;oguz_ap_info_t sorted[OGUZ_NET_MAX_APS]={0};unsigned kept=0;
    if(esp_wifi_scan_get_ap_num(&count)==ESP_OK && count){
        /* rc81: coklu okuma (esp_wifi_scan_get_ap_records). Eski tekil
         * esp_wifi_scan_get_ap_record dongusu bazi dizilimlerde kayitlari
         * eksik donduruyordu; heap gecici dizisi alinamazsa tekil okumaya dusulur. */
        const uint16_t want = count > 48u ? 48u : count; /* rc87: 32 -> 48 kayit oku */
        wifi_ap_record_t *records=(wifi_ap_record_t *)heap_caps_malloc(sizeof(wifi_ap_record_t)*want,MALLOC_CAP_INTERNAL);
        bool copied=false;
        if(records){
            uint16_t got=want;
            if(esp_wifi_scan_get_ap_records(&got,records)==ESP_OK){
                copied=true;
                /* rc87: RSSI'ye gore azalan sirala; WALKS ilk 20 en guclu agi alir
                 * (eskiden surucu sirasindaki ilk 10 kesiliyordu -> "sadece 2 ag"). */
                for(unsigned i=0;i<got;++i)for(unsigned j=i+1;j<got;++j){
                    if(records[j].rssi>records[i].rssi){const wifi_ap_record_t tmp=records[i];records[i]=records[j];records[j]=tmp;}
                }
                for(unsigned i=0;i<got && kept<OGUZ_NET_MAX_APS;++i){
                    const wifi_ap_record_t *r=&records[i];
                    oguz_ap_info_t *a=&sorted[kept++];
                    snprintf(a->ssid,sizeof(a->ssid),"%s",(char*)r->ssid);
                    a->rssi=r->rssi;a->secure=r->authmode!=WIFI_AUTH_OPEN;
                    a->channel=r->primary;a->authmode=r->authmode;memcpy(a->bssid,r->bssid,6);
                    ESP_LOGI(TAG,"scan ap ch=%u rssi=%d auth=%d %.16s",(unsigned)r->primary,(int)r->rssi,(int)r->authmode,(char*)r->ssid);
                }
            }
            heap_caps_free(records);
        }
        if(!copied){
            wifi_ap_record_t record;
            for(unsigned i=0;i<count;i++){
                if(esp_wifi_scan_get_ap_record(&record)!=ESP_OK)break;
                if(kept<OGUZ_NET_MAX_APS){
                    oguz_ap_info_t *a=&sorted[kept++];
                    snprintf(a->ssid,sizeof(a->ssid),"%s",(char*)record.ssid);
                    a->rssi=record.rssi;a->secure=record.authmode!=WIFI_AUTH_OPEN;
                    a->channel=record.primary;a->authmode=record.authmode;memcpy(a->bssid,record.bssid,6);
                    ESP_LOGI(TAG,"scan ap ch=%u rssi=%d auth=%d %.16s",(unsigned)record.primary,(int)record.rssi,(int)record.authmode,(char*)record.ssid);
                }
            }
        }
    }
    ESP_LOGI(TAG,"scan tamam: ap_num=%u kept=%u",(unsigned)count,kept); /* rc81 tani logu */
    esp_wifi_clear_ap_list();
    taskENTER_CRITICAL(&s_lock);
    /* rc87: tekil-okuma yolunu da RSSI azalan sirala (coklu yol yukarida sirali). */
    for(unsigned i=0;i<kept;++i)for(unsigned j=i+1;j<kept;++j){
        if(sorted[j].rssi>sorted[i].rssi){const oguz_ap_info_t tmp=sorted[i];sorted[i]=sorted[j];sorted[j]=tmp;}
    }
    memcpy(s_aps,sorted,sizeof(sorted));s_status.ap_count=(uint8_t)kept;s_scanning=false;
    if(s_status.wifi!=OGUZ_WIFI_CONNECTING)snprintf(s_status.message,sizeof(s_status.message),"%u ağ bulundu",kept);
    taskEXIT_CRITICAL(&s_lock);
    notify_user("Wi-Fi taraması tamamlandı");
}

static void net_task(void *arg) {
    (void)arg;
    net_request_t req;
    int8_t rssi = 0;
    TickType_t last_rssi = 0;
    for (;;) {
        collect_scan_results();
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
                taskENTER_CRITICAL(&s_lock);s_scan_pending=false;taskEXIT_CRITICAL(&s_lock);
                /* rc81: SoftAP (APSTA) acikken STA scan yalnizca AP kanalinda
                 * (kanal 1) tarama yapar -> listede 1-3 ag kalir. Wi-Fi
                 * ekranindan tarama istendiyse once AP'yi kapatip STA'ya don. */
                if (oguz_net_ap_active()) oguz_net_ap_stop();
                if (ensure_wifi_started() && !s_scanning && s_status.wifi != OGUZ_WIFI_CONNECTING) {
                    set_job(OGUZ_NET_JOB_NONE, "WIFI TARANIYOR");
                    taskENTER_CRITICAL(&s_lock);
                    s_scanning = true;
                    taskEXIT_CRITICAL(&s_lock);
                    /* rc81: gizli SSID'ler de listelensin; aktif-olcum suresi
                     * yogun ortamda probe yanitlarini kacirmamak icin acikca verilir. */
                    /* rc87: kanal basi olcu suresi 40/150 -> 100/350 ms; yogun
                     * ortamda probe yanitlari kaybolmayip tum aglar listelenir. */
                    const wifi_scan_config_t scan_cfg = {.show_hidden = true, .scan_type = WIFI_SCAN_TYPE_ACTIVE,
                                                         .scan_time = {.active = {.min = 100, .max = 350}}};
                    if (esp_wifi_scan_start(&scan_cfg, false) != ESP_OK) {
                        s_scanning = false;
                        notify_user("Wi-Fi taraması başlatılamadı");
                    }
                }
                break;
            case REQ_CONNECT:
                snprintf(s_target_ssid,sizeof(s_target_ssid),"%s",req.ssid);
                snprintf(s_target_pass,sizeof(s_target_pass),"%s",req.password);
                memset(req.password,0,sizeof(req.password));
                s_target_channel=req.channel;s_target_pinned=req.pinned;memcpy(s_target_bssid,req.bssid,6);
                /* rc87: kayit ANCAK basarili baglanmada (asagida). Eskiden
                 * deneme ONCESI yaziliyordu -> yanlis sifre iyi kaydi eziyordu. */
                taskENTER_CRITICAL(&s_lock);
                s_status.wifi=OGUZ_WIFI_CONNECTING;
                snprintf(s_status.connected_ssid,sizeof(s_status.connected_ssid),"%s",s_target_ssid);
                taskEXIT_CRITICAL(&s_lock);
                if(wait_for_wifi(30000)){
                    /* rc87: basariyla baglanilan hedefi kaydet (NVS + SD aynasi);
                     * dusus (acik-ag yedegi) hedefi ezmesin diye SSID eslesmesi sart. */
                    if(!strcmp(s_target_ssid,req.ssid))wifi_cfg_save();
                    run_ntp_job();
                }
                else {oguz_net_status_t status;oguz_net_get_status(&status);notify_user(status.message);}
                taskENTER_CRITICAL(&s_lock);s_connect_pending=false;taskEXIT_CRITICAL(&s_lock);
                break;
            case REQ_DISCONNECT:
                s_radio_abort = true;
                s_target_ssid[0] = '\0';
                memset(s_target_pass, 0, sizeof(s_target_pass));
                wifi_cfg_forget(); /* rc82: kullanici Wi-Fi'yi kapatti; kayitli hedefi de sil */
                xEventGroupClearBits(s_wifi_events, WIFI_DONE_BITS);
                taskENTER_CRITICAL(&s_lock);
                s_join.phase=OGUZ_JOIN_OFF;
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
            case REQ_AI_WEB:
                run_ai_web_job(req.title);
                taskENTER_CRITICAL(&s_lock);
                s_job_reserved = false;
                taskEXIT_CRITICAL(&s_lock);
                break;
            case REQ_TRANSLATE:
                run_translate_job(&req);
                taskENTER_CRITICAL(&s_lock);
                s_job_reserved = false;
                taskEXIT_CRITICAL(&s_lock);
                break;
            case REQ_WEATHER:
                run_weather_job(&req);
                taskENTER_CRITICAL(&s_lock);
                s_job_reserved = false;
                taskEXIT_CRITICAL(&s_lock);
                break;
            case REQ_ARTICLE:
                run_article_job(&req);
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
    err=esp_event_handler_instance_register(OGUZ_NET_CONTROL,ESP_EVENT_ANY_ID,on_wifi_event,NULL,NULL);
    if(err!=ESP_OK)return err;
    err=esp_event_handler_instance_register(IP_EVENT,IP_EVENT_STA_GOT_IP,on_wifi_event,NULL,NULL);
    if (err!=ESP_OK) return err;
    /* rc69: surucu yapilarini heap henuz butunblokken (boot) ayir; RF yine
     * kapali (start scan/connect'te). Gecikmis init, UI gezinmesi sonrasi
     * parcali heap'te ESP_ERR_NO_MEM veriyordu ("Wi-Fi bellek hatasi").
     * Basarisiz olursa ilk kullanimda settle+tekrar yolu (rc68) devreye girer. */
    if (!ensure_wifi_initialized()) {
        ESP_LOGW(TAG, "Wi-Fi surucusu boot'ta acilamadi; ilk kullanimda tekrar denenecek");
    }
    /* Deliberately do not esp_wifi_start(): zero RF and zero DHCP at boot. */
    s_req_queue = xQueueCreate(2, sizeof(net_request_t));
    if (!s_req_queue) return ESP_ERR_NO_MEM;
    /* rc56: 12 KiB — 10240, CA-denetimli TLS el sikismasinda tasma riski
     * tasiyordu (yigin tasmasi = gorev olumu, "calismiyor" belirtisi). */
    if (xTaskCreatePinnedToCore(net_task, "oguz_net", 12288, s_req_queue, 4, &s_net_task, 0) != pdPASS) return ESP_ERR_NO_MEM;
    s_inited = true;
    /* rc82: kayitli Wi-Fi hedefi varsa arka planda baglan; boylece radyo ve
     * haber her acilista Ayarlar'a ugramadan calisir (isler wait_for_wifi ile
     * yine senkron bekler). */
    if (wifi_cfg_load()) {
        oguz_ap_info_t ap;
        memset(&ap, 0, sizeof(ap));
        snprintf(ap.ssid, sizeof(ap.ssid), "%s", s_target_ssid);
        ap.channel = s_target_channel;
        ap.secure = s_target_pass[0] != '\0';
        memcpy(ap.bssid, s_target_bssid, 6);
        (void)oguz_net_wifi_connect_ap(&ap, s_target_pass);
    }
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
    const bool busy = s_connect_pending || s_scanning || s_scan_pending || s_job_reserved || s_status.job != OGUZ_NET_JOB_NONE;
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
    taskENTER_CRITICAL(&s_lock);
    bool busy=s_connect_pending||s_scanning||s_scan_pending||s_job_reserved||s_status.job!=OGUZ_NET_JOB_NONE;
    if(!busy)s_scan_pending=true;
    taskEXIT_CRITICAL(&s_lock);
    if(busy)return ESP_ERR_INVALID_STATE;
    const net_request_t req = {.type = REQ_SCAN};
    esp_err_t err=enqueue(&req);
    if(err!=ESP_OK){taskENTER_CRITICAL(&s_lock);s_scan_pending=false;taskEXIT_CRITICAL(&s_lock);}
    return err;
}

esp_err_t oguz_net_wifi_connect_ap(const oguz_ap_info_t *ap,const char *password) {
    if(!ap || !ap->ssid[0] || strnlen(ap->ssid,sizeof(ap->ssid))>32)return ESP_ERR_INVALID_ARG;
    size_t n=password?strlen(password):0;
    if(n>64)return ESP_ERR_INVALID_ARG;
    if(ap->secure && n<8)return ESP_ERR_INVALID_SIZE;
    if(ap->authmode==WIFI_AUTH_WPA2_ENTERPRISE || ap->authmode==WIFI_AUTH_WEP)return ESP_ERR_NOT_SUPPORTED;
    taskENTER_CRITICAL(&s_lock);
    bool busy=s_connect_pending||s_scanning||s_scan_pending||s_job_reserved||s_status.job!=OGUZ_NET_JOB_NONE;
    if(!busy)s_connect_pending=true;
    taskEXIT_CRITICAL(&s_lock);
    if(busy)return ESP_ERR_INVALID_STATE;
    net_request_t req={.type=REQ_CONNECT,.channel=ap->channel,.pinned=ap->channel>0};
    snprintf(req.ssid,sizeof(req.ssid),"%s",ap->ssid);
    snprintf(req.password,sizeof(req.password),"%s",password?password:"");memcpy(req.bssid,ap->bssid,6);
    esp_err_t err=enqueue(&req);memset(req.password,0,sizeof(req.password));
    taskENTER_CRITICAL(&s_lock);
    if(err!=ESP_OK)s_connect_pending=false;
    else {s_status.wifi=OGUZ_WIFI_CONNECTING;snprintf(s_status.message,sizeof(s_status.message),"Bağlantı isteği sırada");}
    taskEXIT_CRITICAL(&s_lock);
    return err;
}
esp_err_t oguz_net_wifi_connect(const char *ssid,const char *password){
    if(!ssid || strlen(ssid)>32)return ESP_ERR_INVALID_ARG;
    oguz_ap_info_t ap={0};snprintf(ap.ssid,sizeof(ap.ssid),"%s",ssid);ap.secure=password && password[0];
    return oguz_net_wifi_connect_ap(&ap,password);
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
    return oguz_net_play_radio_ex(url, title, 0);
}

esp_err_t oguz_net_play_radio_ex(const char *url, const char *title, uint8_t preset_codec) {
    if (!is_http_url(url) || strlen(url) >= OGUZ_HLS_URL) return ESP_ERR_INVALID_ARG;
    net_request_t req;
    memset(&req, 0, sizeof(req));
    req.type = REQ_RADIO;
    req.codec = preset_codec; /* rc56: katalog codec'i tuketiciye onceden bildirilir */
    snprintf(req.url, sizeof(req.url), "%s", url);
    snprintf(req.title, sizeof(req.title), "%s", title ? title : "RADYO");
    return enqueue_exclusive(&req);
}

/* rc86: haber oturumu stop'u — net gorevi okuma dongusunde bayragi gorup
 * cekmeyi birakir; boylece RADYO kapisi bekleyen RSS zincirine (6 URL x
 * 2 tur, TLS zaman asimlari) takilmaz. */
void oguz_net_abort_news(void) {
    s_news_abort = true;
}

void oguz_net_stop_radio(void) {
    taskENTER_CRITICAL(&s_lock);
    s_radio_abort = true;
    if (s_radio_session) s_radio_session->abort = true;
    taskEXIT_CRITICAL(&s_lock);
    oguz_audio_stop();
    /* rc85: SENKRON stop — halka/arena gercekten birakilip oturum emekli
     * olana dek bekle; yoksa cagiran (oturum kapisi/reclaim) bosaldi sanip
     * olcuyor, kisa sure sonra "bellek yok" diyordu. Uretici gorevinden
     * cagrilirsa bekleme (kendini bekler); cagiran LVGL gorevidir. */
    if (s_net_task && xTaskGetCurrentTaskHandle() == s_net_task) return;
    for (unsigned i = 0u; i < 120u; ++i) {
        taskENTER_CRITICAL(&s_lock);
        const bool alive = s_radio_session != NULL;
        taskEXIT_CRITICAL(&s_lock);
        if (!alive) break;
        vTaskDelay(pdMS_TO_TICKS(25));
    }
    net_heap_settle();
}

esp_err_t oguz_net_sync_time(void) {
    const net_request_t req = {.type = REQ_NTP};
    return enqueue_exclusive(&req);
}

void oguz_net_set_ai_cb(oguz_net_ai_cb_t ai_cb) {
    s_ai_cb = ai_cb;
}


/* rc50: M.LAUNCHER .bin indirici. UI gorevinden senkron cagrilir; en cok
 * 3 yonlendirme izlenir, govde parca parca dosyaya yazilir. */
esp_err_t oguz_net_download_file(const char *url, const char *dest_path, uint32_t *out_bytes) {
    if (out_bytes) *out_bytes = 0;
    if (!url || strncmp(url, "https://", 8) != 0 || !dest_path || !dest_path[0]) {
        return ESP_ERR_INVALID_ARG;
    }
    char current[384];
    snprintf(current, sizeof(current), "%s", url);
    esp_err_t result = ESP_FAIL;
    for (int hop = 0; hop <= 3 && result != ESP_OK; ++hop) {
        esp_http_client_config_t cfg = {
            .url = current,
            .method = HTTP_METHOD_GET,
            .timeout_ms = 15000,
            .buffer_size = 1024,
            .buffer_size_tx = 512,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .user_agent = "OguzDows-Cardputer/1.0",
        };
        esp_http_client_handle_t c = esp_http_client_init(&cfg);
        if (!c) return ESP_ERR_NO_MEM;
        esp_err_t err = esp_http_client_open(c, 0);
        int status = 0;
        if (err == ESP_OK) {
            (void)esp_http_client_fetch_headers(c);
            status = esp_http_client_get_status_code(c);
        }
        if (err == ESP_OK && (status == 301 || status == 302 || status == 307 || status == 308)) {
            char *loc_value = NULL;
            const char *loc = esp_http_client_get_header(c, "Location", &loc_value) == ESP_OK ? loc_value : NULL;
            char next[384];
            bool have_next = false;
            if (loc && loc[0]) {
                if (strncmp(loc, "https://", 8) == 0) {
                    snprintf(next, sizeof(next), "%s", loc);
                    have_next = true;
                } else if (loc[0] == '/') {
                    const char *host = strstr(current, "://");
                    host = host ? host + 3 : current;
                    char origin[160];
                    const char *slash = strchr(host, '/');
                    const size_t hlen = slash ? (size_t)(slash - host) : strlen(host);
                    if (hlen + 9u < sizeof(origin)) {
                        memcpy(origin, current, 8u + hlen);
                        origin[8u + hlen] = '\0';
                        snprintf(next, sizeof(next), "%s%s", origin, loc);
                        have_next = true;
                    }
                }
            }
            esp_http_client_close(c);
            esp_http_client_cleanup(c);
            if (!have_next) return ESP_FAIL;
            snprintf(current, sizeof(current), "%s", next);
            continue;
        }
        if (err != ESP_OK || status != 200) {
            ESP_LOGE(TAG, "bin indirme HTTP %d: %s", status, esp_err_to_name(err));
            esp_http_client_close(c);
            esp_http_client_cleanup(c);
            return err != ESP_OK ? err : ESP_FAIL;
        }
        FILE *f = fopen(dest_path, "wb");
        if (!f) {
            esp_http_client_close(c);
            esp_http_client_cleanup(c);
            return ESP_FAIL;
        }
        uint32_t total = 0;
        char buf[1024];
        bool write_ok = true;
        int n = 0;
        while ((n = esp_http_client_read(c, buf, (int)sizeof(buf))) > 0) {
            if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) {
                write_ok = false;
                break;
            }
            total += (uint32_t)n;
        }
        fclose(f);
        esp_http_client_close(c);
        esp_http_client_cleanup(c);
        if (!write_ok || n < 0 || total == 0) {
            remove(dest_path);
            return ESP_FAIL;
        }
        if (out_bytes) *out_bytes = total;
        result = ESP_OK;
    }
    return result;
}

esp_err_t oguz_net_ai_query(const char *question) {
    if (!question || !question[0]) return ESP_ERR_INVALID_ARG;
    net_request_t req;
    memset(&req, 0, sizeof(req));
    req.type = REQ_AI_WEB;
    snprintf(req.title, sizeof(req.title), "%s", question);
    return enqueue_exclusive(&req);
}
