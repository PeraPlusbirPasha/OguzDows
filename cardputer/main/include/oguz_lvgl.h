#pragma once

#include "esp_err.h"

/* Owns display/LVGL integration and the deliberately small initial shell. */
esp_err_t oguz_lvgl_init(void);
void oguz_lvgl_show_boot_status(const char *status);
