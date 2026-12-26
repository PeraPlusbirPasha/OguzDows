#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* OğuzDows 3.0 "Devrim" · Bluetooth / BLE + OğuzKöprü Bildirim ve Arama Katmanı
 *
 * DONANIM NOTU (M5Stack Cardputer ADV · ESP32-S3FN8):
 * ESP32-S3 yongası yalnızca Bluetooth 5.0 LE (BLE) destekler; Klasik Bluetooth
 * (BR/EDR · A2DP / HFP / HSP) donanım düzeyinde mevcut değildir. Bu nedenle:
 * - Doğrudan BLE üzerinden: bildirim alma, gelen arama metaverisi, kabul/red
 *   komutları, medya kumandası ve pil/durum eşitlemesi yapılır.
 * - Sesli iletişim (hoparlör/mikrofon) ve BT kulaklık/hoparlör yönlendirmesi
 *   OğuzKöprü (Android / OğuzDows) üzerinden Wi-Fi + BLE hibrit köprüyle sağlanır. */

#define OGUZ_NOTIF_MAX 12
#define OGUZ_NOTIF_APP_MAX 24
#define OGUZ_NOTIF_TITLE_MAX 40
#define OGUZ_NOTIF_BODY_MAX 128

typedef enum {
    OGUZ_BT_STATE_OFF = 0,
    OGUZ_BT_STATE_ADVERTISING,
    OGUZ_BT_STATE_CONNECTED_BLE,
    OGUZ_BT_STATE_BRIDGE_WIFI,
} oguz_bt_link_state_t;

typedef enum {
    OGUZ_AUDIO_ROUTE_PHONE = 0,
    OGUZ_AUDIO_ROUTE_BT_HEADSET,
    OGUZ_AUDIO_ROUTE_CARDPUTER_BRIDGE,
} oguz_audio_route_t;

typedef enum {
    OGUZ_CALL_IDLE = 0,
    OGUZ_CALL_RINGING,
    OGUZ_CALL_ACTIVE,
    OGUZ_CALL_ENDED,
} oguz_call_state_t;

typedef enum {
    OGUZ_TONE_NOTIF = 0,
    OGUZ_TONE_CALL_RING,
    OGUZ_TONE_ALERT,
    OGUZ_TONE_SYNC,
} oguz_notif_tone_t;

typedef struct {
    char app[OGUZ_NOTIF_APP_MAX];
    char title[OGUZ_NOTIF_TITLE_MAX];
    char body[OGUZ_NOTIF_BODY_MAX];
    uint32_t ts_sec;
    bool unread;
} oguz_notif_t;

typedef struct {
    oguz_call_state_t state;
    char caller[OGUZ_NOTIF_TITLE_MAX];
    char number[24];
    bool muted;
    oguz_audio_route_t route;
} oguz_call_info_t;

typedef void (*oguz_tone_play_fn)(oguz_notif_tone_t tone, void *ctx);

void oguz_bt_notify_init(oguz_tone_play_fn tone_cb, void *ctx);
void oguz_bt_set_link_state(oguz_bt_link_state_t state);
oguz_bt_link_state_t oguz_bt_link_state(void);

bool oguz_notif_push(const char *app, const char *title, const char *body, uint32_t ts_sec);
size_t oguz_notif_count(void);
size_t oguz_notif_unread_count(void);
const oguz_notif_t *oguz_notif_get(size_t index);
void oguz_notif_mark_all_read(void);
void oguz_notif_clear(void);

void oguz_call_set_incoming(const char *caller, const char *number);
void oguz_call_accept(void);
void oguz_call_reject(void);
void oguz_call_toggle_mute(void);
void oguz_call_set_route(oguz_audio_route_t route);
const oguz_call_info_t *oguz_call_info(void);
const char *oguz_audio_route_label(oguz_audio_route_t route);
void oguz_notif_tone_params(oguz_notif_tone_t tone, uint16_t *freq_hz, uint16_t *dur_ms, uint8_t *repeats);

/* --- rc50: yardımcı uygulama sınırı + hafif GATT yük ayrıştırıcısı -------
 * Bildirimler telefon tarafındaki yardımcı uygulama (mobile/launcher köprüsü
 * veya OğuzKöprü BLE servisi) olmadan kendiliğinden düşmez; CONFIG_BT_ENABLED=n
 * olduğu için gerçek BLE yığını bu imajda kapalıdır. Aşağıdaki ayrıştırıcı,
 * köprü/GATT karakteristiğinden gelen metin yükünü tek satırda kuyruğa alır:
 *   "NOTIF|uygulama|başlık|gövde"  /  "CALL|arayan|numara"  /  "HANGUP" */
const char *oguz_bt_companion_requirement(void);
bool oguz_bt_parse_gatt_payload(const char *payload);
