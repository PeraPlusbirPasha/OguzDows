#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "oguz_preferences.h"
#include "nvs.h"
static unsigned char stored[64];
static size_t stored_len;
static bool has_blob;
static unsigned commits;
static esp_err_t write_error;
esp_err_t nvs_open(const char *name, int mode, nvs_handle_t *handle) {
    (void)name; (void)mode; *handle = 1; return ESP_OK;
}
void nvs_close(nvs_handle_t handle) { (void)handle; }
esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *v) {
    (void)h;
    if (strcmp(key, "theme") == 0) { *v = OGUZ_THEME_COPPER; return ESP_OK; }
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_get_u16(nvs_handle_t h, const char *key, uint16_t *v) {
    (void)h; (void)key; *v = 77; return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out, size_t *len) {
    (void)h; assert(strcmp(key, "prefs_v1") == 0);
    if (!has_blob) return ESP_ERR_NVS_NOT_FOUND;
    if (*len < stored_len) { *len = stored_len; return ESP_ERR_NVS_INVALID_LENGTH; }
    *len = stored_len; memcpy(out, stored, stored_len); return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *in, size_t len) {
    (void)h; (void)key;
    if (write_error) return write_error;
    assert(len <= sizeof(stored)); memcpy(stored, in, len); stored_len = len; has_blob = true;
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; ++commits; return ESP_OK; }
int main(void) {
    oguz_preferences_t a, b;
    assert(oguz_preferences_load(NULL) == ESP_ERR_INVALID_ARG);
    assert(oguz_preferences_save(NULL) == ESP_ERR_INVALID_ARG);
    assert(oguz_preferences_load(&a) == ESP_OK);
    assert(a.theme == OGUZ_THEME_COPPER && a.snake_high_score == 77 && commits == 0);
    a.theme = OGUZ_THEME_HIGH_CONTRAST; a.platform_high_score = 123;
    a.tetris_high_score = 456; a.race_high_score = 789;
    a.last_radio_station = 3; a.last_news_feed = 2; a.idle_timeout_seconds = 180;
    assert(oguz_preferences_save(&a) == ESP_OK && commits == 1);
    assert(oguz_preferences_save(&a) == ESP_OK && commits == 1);
    assert(oguz_preferences_load(&b) == ESP_OK);
    assert(b.theme == a.theme && b.snake_high_score == 77);
    assert(b.platform_high_score == 123 && b.tetris_high_score == 456 && b.race_high_score == 789);
    assert(b.last_radio_station == 3 && b.last_news_feed == 2 && b.idle_timeout_seconds == 180);
    unsigned char good[32]; memcpy(good, stored, sizeof(good));
    for (size_t i = 0; i < sizeof(good); ++i) {
        memcpy(stored, good, sizeof(good)); stored[i] ^= 1;
        assert(oguz_preferences_load(&b) == ESP_OK);
        assert(b.theme == OGUZ_THEME_NIGHT && b.snake_high_score == 0);
    }
    for (size_t i = 0; i < sizeof(good); ++i) {
        memcpy(stored, good, sizeof(good)); stored_len = i;
        assert(oguz_preferences_load(&b) == ESP_OK && b.theme == OGUZ_THEME_NIGHT);
    }
    stored_len = sizeof(stored);
    assert(oguz_preferences_load(&b) == ESP_OK && b.theme == OGUZ_THEME_NIGHT);
    a.theme = OGUZ_THEME_COUNT;
    assert(oguz_preferences_save(&a) == ESP_ERR_INVALID_ARG);
    a.theme = (oguz_shell_theme_t)256;
    assert(oguz_preferences_save(&a) == ESP_ERR_INVALID_ARG);
    a.theme = OGUZ_THEME_NIGHT; write_error = 91;
    assert(oguz_preferences_save(&a) == 91 && commits == 1);
    puts("PASS: NVS migration, round trip, no-op writes, CRC corruption, truncation, invalid values, write failure");
}
