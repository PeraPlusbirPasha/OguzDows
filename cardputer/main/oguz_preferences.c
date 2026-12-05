#include "oguz_preferences.h"

#include "nvs.h"

#define NS "oguz_cep"

static bool valid_theme(uint8_t value) {
    return value == OGUZ_THEME_NIGHT || value == OGUZ_THEME_PARCHMENT || value == OGUZ_THEME_COPPER;
}

void oguz_preferences_defaults(oguz_preferences_t *p) {
    if (!p) return;
    p->theme = OGUZ_THEME_NIGHT;
    p->brightness = 60;
    p->volume = 50;
    p->key_sound = false;
    p->snake_high_score = 0;
}

esp_err_t oguz_preferences_load(oguz_preferences_t *p) {
    if (!p) return ESP_ERR_INVALID_ARG;
    oguz_preferences_defaults(p);
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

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
    if (!p || !valid_theme((uint8_t)p->theme) || p->brightness < 10 || p->brightness > 100 || p->volume > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    if ((err = nvs_set_u8(handle, "theme", (uint8_t)p->theme)) == ESP_OK
        && (err = nvs_set_u8(handle, "bright", p->brightness)) == ESP_OK
        && (err = nvs_set_u8(handle, "volume", p->volume)) == ESP_OK
        && (err = nvs_set_u8(handle, "keysnd", p->key_sound ? 1 : 0)) == ESP_OK
        && (err = nvs_set_u16(handle, "snake_hi", p->snake_high_score)) == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}
