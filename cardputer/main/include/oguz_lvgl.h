#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "oguz_input.h"
#include "oguz_keymap.h"
#include "oguz_preferences.h"
#include "oguz_shell.h"

/* Owns ST7789 + LVGL 9 rendering; every LVGL call runs on the single UI task. */
esp_err_t oguz_lvgl_init(const oguz_preferences_t *preferences);
void oguz_lvgl_show_boot_status(const char *status);
void oguz_lvgl_handle_input(const oguz_key_output_t *event, void *context);
bool oguz_lvgl_text_mode_query(void *context);
