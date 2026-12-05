#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct {
    bool available;
    float accel_g[3];
    float gyro_dps[3];
    int16_t pitch_deg_x10;
    int16_t roll_deg_x10;
} oguz_imu_sample_t;

esp_err_t oguz_imu_init(void);
bool oguz_imu_available(void);
esp_err_t oguz_imu_read(oguz_imu_sample_t *out);
