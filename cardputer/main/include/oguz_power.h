#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct {
    uint16_t millivolts;
    uint8_t percent;
    bool plausible;
    bool low;
    bool calibrated;
} oguz_power_status_t;

esp_err_t oguz_power_init(void);
esp_err_t oguz_power_read(oguz_power_status_t *out);

/* Idle backlight management (dim after 90 s without input; wake on activity). */
void oguz_power_set_brightness(uint8_t percent);
void oguz_power_notify_activity(void);
void oguz_power_idle_tick(void);

void oguz_power_set_idle_timeout(uint16_t seconds);
