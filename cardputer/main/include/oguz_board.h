#pragma once

#include "esp_err.h"
#include <stdbool.h>

/* Each handheld gets its own board implementation/profile. */
typedef struct {
    const char *name;
    int screen_width;
    int screen_height;
    bool expected_psram;
} oguz_board_profile_t;

const oguz_board_profile_t *oguz_board_profile(void);
esp_err_t oguz_board_init(void);
esp_err_t oguz_board_set_backlight(unsigned int percent);
