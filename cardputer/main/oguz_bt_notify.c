#include "oguz_bt_notify.h"
#include "oguz_ai.h"

#include <stdio.h>
#include <string.h>

static oguz_notif_t s_notifs[OGUZ_NOTIF_MAX];
static size_t s_count = 0;
static oguz_bt_link_state_t s_link = OGUZ_BT_STATE_OFF;
static oguz_call_info_t s_call;
static oguz_tone_play_fn s_tone_cb = NULL;
static void *s_tone_ctx = NULL;

void oguz_bt_notify_init(oguz_tone_play_fn tone_cb, void *ctx) {
    memset(s_notifs, 0, sizeof(s_notifs));
    memset(&s_call, 0, sizeof(s_call));
    s_count = 0;
    s_link = OGUZ_BT_STATE_ADVERTISING;
    s_tone_cb = tone_cb;
    s_tone_ctx = ctx;
}

void oguz_bt_set_link_state(oguz_bt_link_state_t state) {
    s_link = state;
    if (s_tone_cb && (state == OGUZ_BT_STATE_CONNECTED_BLE || state == OGUZ_BT_STATE_BRIDGE_WIFI)) {
        s_tone_cb(OGUZ_TONE_SYNC, s_tone_ctx);
    }
}

oguz_bt_link_state_t oguz_bt_link_state(void) {
    return s_link;
}

bool oguz_notif_push(const char *app, const char *title, const char *body, uint32_t ts_sec) {
    if (!title && !body) return false;
    /* En yeni bildirimi 0. indekse al (sabit bellek, kaydırmalı halka) */
    if (s_count < OGUZ_NOTIF_MAX) ++s_count;
    for (size_t i = s_count - 1; i > 0; --i) {
        s_notifs[i] = s_notifs[i - 1];
    }
    memset(&s_notifs[0], 0, sizeof(s_notifs[0]));
    oguz_ai_sanitize_utf8(app ? app : "Telefon", s_notifs[0].app, sizeof(s_notifs[0].app));
    oguz_ai_sanitize_utf8(title ? title : "Bildirim", s_notifs[0].title, sizeof(s_notifs[0].title));
    oguz_ai_sanitize_utf8(body ? body : "", s_notifs[0].body, sizeof(s_notifs[0].body));
    s_notifs[0].ts_sec = ts_sec;
    s_notifs[0].unread = true;

    if (s_tone_cb) s_tone_cb(OGUZ_TONE_NOTIF, s_tone_ctx);
    return true;
}

size_t oguz_notif_count(void) {
    return s_count;
}

size_t oguz_notif_unread_count(void) {
    size_t u = 0;
    for (size_t i = 0; i < s_count; ++i) {
        if (s_notifs[i].unread) ++u;
    }
    return u;
}

const oguz_notif_t *oguz_notif_get(size_t index) {
    return index < s_count ? &s_notifs[index] : NULL;
}

void oguz_notif_mark_all_read(void) {
    for (size_t i = 0; i < s_count; ++i) s_notifs[i].unread = false;
}

void oguz_notif_clear(void) {
    memset(s_notifs, 0, sizeof(s_notifs));
    s_count = 0;
}

void oguz_call_set_incoming(const char *caller, const char *number) {
    s_call.state = OGUZ_CALL_RINGING;
    s_call.muted = false;
    oguz_ai_sanitize_utf8(caller ? caller : "Bilinmeyen", s_call.caller, sizeof(s_call.caller));
    oguz_ai_sanitize_utf8(number ? number : "", s_call.number, sizeof(s_call.number));
    if (s_tone_cb) s_tone_cb(OGUZ_TONE_CALL_RING, s_tone_ctx);
}

void oguz_call_accept(void) {
    if (s_call.state == OGUZ_CALL_RINGING) {
        s_call.state = OGUZ_CALL_ACTIVE;
        if (s_tone_cb) s_tone_cb(OGUZ_TONE_SYNC, s_tone_ctx);
    }
}

void oguz_call_reject(void) {
    if (s_call.state == OGUZ_CALL_RINGING || s_call.state == OGUZ_CALL_ACTIVE) {
        s_call.state = OGUZ_CALL_ENDED;
    }
}

void oguz_call_toggle_mute(void) {
    s_call.muted = !s_call.muted;
}

void oguz_call_set_route(oguz_audio_route_t route) {
    s_call.route = route;
}

const oguz_call_info_t *oguz_call_info(void) {
    return &s_call;
}

const char *oguz_audio_route_label(oguz_audio_route_t route) {
    switch (route) {
        case OGUZ_AUDIO_ROUTE_BT_HEADSET:       return "BT Kulaklık";
        case OGUZ_AUDIO_ROUTE_CARDPUTER_BRIDGE: return "Cardputer Köprü";
        default:                                return "Telefon";
    }
}

void oguz_notif_tone_params(oguz_notif_tone_t tone, uint16_t *freq_hz, uint16_t *dur_ms, uint8_t *repeats) {
    switch (tone) {
        case OGUZ_TONE_CALL_RING:
            if (freq_hz) *freq_hz = 1320;
            if (dur_ms) *dur_ms = 180;
            if (repeats) *repeats = 3;
            break;
        case OGUZ_TONE_ALERT:
            if (freq_hz) *freq_hz = 880;
            if (dur_ms) *dur_ms = 220;
            if (repeats) *repeats = 2;
            break;
        case OGUZ_TONE_SYNC:
            if (freq_hz) *freq_hz = 1046;
            if (dur_ms) *dur_ms = 70;
            if (repeats) *repeats = 2;
            break;
        case OGUZ_TONE_NOTIF:
        default:
            /* Ayırt edilebilir çift-nota Cardputer bildirim sesi */
            if (freq_hz) *freq_hz = 1568;
            if (dur_ms) *dur_ms = 90;
            if (repeats) *repeats = 2;
            break;
    }
}

const char *oguz_bt_companion_requirement(void) {
    return "Bildirim için telefonda yardımcı uygulama (mobile/launcher) "
           "veya OğuzKöprü BLE servisi gerekli; kendiliğinden düşmez.";
}

static int bt_split_fields(char *buf, char *fields[], int max_fields) {
    int n = 0;
    fields[n++] = buf;
    for (char *p = buf; *p && n < max_fields; ++p) {
        if (*p == '|') {
            *p = '\0';
            fields[n++] = p + 1;
        }
    }
    return n;
}

bool oguz_bt_parse_gatt_payload(const char *payload) {
    if (!payload || !payload[0]) return false;
    char buf[OGUZ_NOTIF_BODY_MAX + OGUZ_NOTIF_TITLE_MAX + OGUZ_NOTIF_APP_MAX + 8];
    snprintf(buf, sizeof(buf), "%s", payload);
    char *f[5] = {0};
    const int n = bt_split_fields(buf, f, 5);
    if (strcmp(f[0], "NOTIF") == 0 && n >= 4) {
        return oguz_notif_push(f[1], f[2], f[3], 0);
    }
    if (strcmp(f[0], "CALL") == 0 && n >= 3) {
        oguz_call_set_incoming(f[1], f[2]);
        return true;
    }
    if (strcmp(f[0], "HANGUP") == 0) {
        s_call.state = OGUZ_CALL_ENDED;
        return true;
    }
    return false;
}
