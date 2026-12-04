#pragma once

#include "esp_err.h"
#include "oguz_shell.h"

/* Only non-sensitive local presentation preferences live in NVS. Network
 * credentials, microphone notes and user media are deliberately not stored by
 * this first shell. */
typedef struct {
    oguz_shell_theme_t theme;
} oguz_preferences_t;

void oguz_preferences_defaults(oguz_preferences_t *preferences);
esp_err_t oguz_preferences_load(oguz_preferences_t *preferences);
esp_err_t oguz_preferences_save(const oguz_preferences_t *preferences);
