#include "oguz_preferences.h"

#include "nvs.h"

#define OGUZ_PREFERENCES_NAMESPACE "oguz_cep"
#define OGUZ_PREFERENCES_THEME_KEY "theme"

static bool valid_theme(uint8_t value) {
    return value == OGUZ_THEME_NIGHT || value == OGUZ_THEME_PARCHMENT;
}

void oguz_preferences_defaults(oguz_preferences_t *preferences) {
    if (preferences) preferences->theme = OGUZ_THEME_NIGHT;
}

esp_err_t oguz_preferences_load(oguz_preferences_t *preferences) {
    if (!preferences) return ESP_ERR_INVALID_ARG;
    oguz_preferences_defaults(preferences);
    nvs_handle_t handle;
    esp_err_t result = nvs_open(OGUZ_PREFERENCES_NAMESPACE, NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;

    uint8_t stored_theme = OGUZ_THEME_NIGHT;
    result = nvs_get_u8(handle, OGUZ_PREFERENCES_THEME_KEY, &stored_theme);
    if (result == ESP_ERR_NVS_NOT_FOUND) {
        result = ESP_OK;
    } else if (result == ESP_OK && valid_theme(stored_theme)) {
        preferences->theme = (oguz_shell_theme_t)stored_theme;
    } else if (result == ESP_OK) {
        /* A future/invalid value is not trusted as a theme selection. */
        result = ESP_OK;
    }
    nvs_close(handle);
    return result;
}

esp_err_t oguz_preferences_save(const oguz_preferences_t *preferences) {
    if (!preferences || !valid_theme((uint8_t)preferences->theme)) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t result = nvs_open(OGUZ_PREFERENCES_NAMESPACE, NVS_READWRITE, &handle);
    if (result == ESP_OK) {
        result = nvs_set_u8(handle, OGUZ_PREFERENCES_THEME_KEY, (uint8_t)preferences->theme);
        if (result == ESP_OK) result = nvs_commit(handle);
        nvs_close(handle);
    }
    return result;
}
