#include "oguz_preferences.h"

#include "nvs.h"
#include <string.h>

#define NS "oguz_cep"

static bool valid_theme(uint8_t value) {
    return value < OGUZ_THEME_COUNT;
}

void oguz_preferences_defaults(oguz_preferences_t *p) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->idle_timeout_seconds = 90;
    p->theme = OGUZ_THEME_NIGHT;
    p->brightness = 60;
    p->volume = 50;
    p->key_sound = true;
    p->snake_high_score = 0;
    for (int i = 0; i < 6; ++i) p->fm_mem[i] = -1; /* rc84: FM hafiza bos */
}

/* Stable little-endian wire format: never persist compiler padding or enums.
 * rc84: v2 = v1 alanlari + fm_mem[6] (22..33), CRC 40..43. v1 (32B) okunur. */
#define PREF_BYTES 44
#define PREF_V1_BYTES 32
#define PREF_VERSION 2
static uint32_t prefs_crc(const uint8_t *data, size_t length) {
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xedb88320) : 0u);
    }
    return ~crc;
}
static uint16_t get16(const uint8_t *b) { return (uint16_t)((uint16_t)b[0] | (uint16_t)((uint16_t)b[1] << 8)); }
static void put16(uint8_t *b, uint16_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }
static uint32_t get32(const uint8_t *b) {
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
static void put32(uint8_t *b, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b[i] = (uint8_t)(v >> (i * 8));
}

esp_err_t oguz_preferences_load(oguz_preferences_t *p) {
    if (!p) return ESP_ERR_INVALID_ARG;
    oguz_preferences_defaults(p);
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    uint8_t blob[PREF_BYTES];
    size_t length = sizeof(blob);
    err = nvs_get_blob(handle, "prefs_v1", blob, &length);
    if (err != ESP_ERR_NVS_NOT_FOUND) {
        const bool ok_v2 = err == ESP_OK && length == PREF_BYTES && memcmp(blob, "OGP1", 4) == 0
            && blob[4] == PREF_VERSION && blob[5] == PREF_BYTES
            && length >= 44u && get32(blob + 40) == prefs_crc(blob, 40);
        const bool ok_v1 = err == ESP_OK && length == PREF_V1_BYTES && memcmp(blob, "OGP1", 4) == 0
            && blob[4] == 1 && blob[5] == PREF_V1_BYTES
            && get32(blob + 28) == prefs_crc(blob, 28);
        if ((ok_v1 || ok_v2)
            && valid_theme(blob[6]) && blob[7] >= 10 && blob[7] <= 100
            && blob[8] <= 100 && blob[9] <= 1
            && get16(blob + 12) >= 15 && get16(blob + 12) <= 3600) {
            p->theme = (oguz_shell_theme_t)blob[6];
            p->brightness = blob[7]; p->volume = blob[8]; p->key_sound = blob[9] != 0;
            p->last_radio_station = blob[10]; p->last_news_feed = blob[11];
            p->idle_timeout_seconds = get16(blob + 12);
            p->snake_high_score = get16(blob + 14); p->platform_high_score = get16(blob + 16);
            p->tetris_high_score = get16(blob + 18); p->race_high_score = get16(blob + 20);
            if (ok_v2) { /* rc84: FM hafiza tuslari (gecersiz deger bos sayilir) */
                for (int i = 0; i < 6; ++i) {
                    const int16_t v = (int16_t)get16(blob + 22 + i * 2);
                    p->fm_mem[i] = (v == -1 || (v >= 875 && v <= 1080)) ? v : -1;
                }
            }
        }
        /* A corrupt or unknown blob cannot resurrect stale legacy preferences. */
        nvs_close(handle);
        return err == ESP_OK || err == ESP_ERR_NVS_INVALID_LENGTH ? ESP_OK : err;
    }
    /* Read-only migration: legacy values are written as a blob at the next save. */
    uint8_t u8 = 0;
    uint16_t u16 = 0;
    if (nvs_get_u8(handle, "theme", &u8) == ESP_OK && valid_theme(u8)) p->theme = (oguz_shell_theme_t)u8;
    if (nvs_get_u8(handle, "bright", &u8) == ESP_OK && u8 >= 10 && u8 <= 100) p->brightness = u8;
    if (nvs_get_u8(handle, "volume", &u8) == ESP_OK && u8 <= 100) p->volume = u8;
    if (nvs_get_u8(handle, "keysnd", &u8) == ESP_OK && u8 <= 1) p->key_sound = u8 != 0;
    if (nvs_get_u16(handle, "snake_hi", &u16) == ESP_OK) p->snake_high_score = u16;
    nvs_close(handle);
    return ESP_OK;
}

esp_err_t oguz_preferences_save(const oguz_preferences_t *p) {
    if (!p || (unsigned)p->theme >= OGUZ_THEME_COUNT || p->brightness < 10 || p->brightness > 100 || p->volume > 100
        || p->idle_timeout_seconds < 15 || p->idle_timeout_seconds > 3600) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    uint8_t blob[PREF_BYTES] = {0};
    memcpy(blob, "OGP1", 4); blob[4] = PREF_VERSION; blob[5] = PREF_BYTES;
    blob[6] = (uint8_t)p->theme; blob[7] = p->brightness; blob[8] = p->volume;
    blob[9] = p->key_sound ? 1 : 0; blob[10] = p->last_radio_station; blob[11] = p->last_news_feed;
    put16(blob + 12, p->idle_timeout_seconds); put16(blob + 14, p->snake_high_score);
    put16(blob + 16, p->platform_high_score); put16(blob + 18, p->tetris_high_score);
    put16(blob + 20, p->race_high_score);
    for (int i = 0; i < 6; ++i) put16(blob + 22 + i * 2, (uint16_t)p->fm_mem[i]); /* rc84 */
    put32(blob + 40, prefs_crc(blob, 40));
    uint8_t existing[PREF_BYTES]; size_t length = sizeof(existing);
    if (nvs_get_blob(handle, "prefs_v1", existing, &length) == ESP_OK
        && length == sizeof(blob) && memcmp(existing, blob, sizeof(blob)) == 0) {
        nvs_close(handle);
        return ESP_OK;
    }
    err = nvs_set_blob(handle, "prefs_v1", blob, sizeof(blob));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
