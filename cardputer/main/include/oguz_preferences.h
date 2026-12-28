#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "oguz_shell.h"

/* Only non-sensitive local presentation/game preferences live in NVS. Wi-Fi
 * passwords stay in RAM for the session; notes and recordings live on SD only. */
typedef struct {
    oguz_shell_theme_t theme;
    uint8_t brightness;
    uint8_t volume;
    bool key_sound;
    uint16_t snake_high_score;
    uint16_t platform_high_score;
    uint16_t tetris_high_score;
    uint16_t race_high_score;
    uint8_t last_radio_station;
    uint8_t last_news_feed;
    uint16_t idle_timeout_seconds;
    /* rc84: FM radyo hafiza tuslari (MHz*10, -1 = bos) */
    int16_t fm_mem[6];
} oguz_preferences_t;

void oguz_preferences_defaults(oguz_preferences_t *preferences);
esp_err_t oguz_preferences_load(oguz_preferences_t *preferences);
esp_err_t oguz_preferences_save(const oguz_preferences_t *preferences);
