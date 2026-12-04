#pragma once

#include "esp_err.h"
#include "oguz_preferences.h"
#include "oguz_shell.h"

/* Owns display/LVGL integration and the small keyboard-first shell. */
esp_err_t oguz_lvgl_init(const oguz_preferences_t *preferences);
void oguz_lvgl_show_boot_status(const char *status);
void oguz_lvgl_handle_key(oguz_shell_key_t key, void *context);
