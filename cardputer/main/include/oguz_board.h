#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct {
    const char *name;
    const char *id;
    int screen_width;
    int screen_height;
    bool expected_psram;
    uint32_t flash_size_bytes;
} oguz_board_profile_t;

const oguz_board_profile_t *oguz_board_profile(void);
esp_err_t oguz_board_init(void);
esp_err_t oguz_board_set_backlight(unsigned int percent);
bool oguz_board_g0_pressed(void);
void oguz_board_confirm_ota(void);
