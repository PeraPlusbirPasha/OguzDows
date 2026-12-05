#include "oguz_imu.h"
#include "oguz_cardputer_adv.h"
#include "oguz_i2c.h"

#include <math.h>
#include <string.h>

#include "bmi270.h"
#include "bmi2_defs.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "oguz_imu";
static struct bmi2_dev s_dev;
static bool s_ready;

static BMI2_INTF_RETURN_TYPE imu_read(uint8_t reg_addr, uint8_t *reg_data, uint32_t len, void *intf_ptr) {
    (void)intf_ptr;
    if (len == 0 || len > 64) return BMI2_E_COM_FAIL;
    return oguz_i2c_read_reg(OGUZ_IMU_I2C_ADDRESS, reg_addr, reg_data, len) == ESP_OK ? BMI2_INTF_RET_SUCCESS : BMI2_E_COM_FAIL;
}

static BMI2_INTF_RETURN_TYPE imu_write(uint8_t reg_addr, const uint8_t *reg_data, uint32_t len, void *intf_ptr) {
    (void)intf_ptr;
    if (len == 0 || len > 32) return BMI2_E_COM_FAIL;
    return oguz_i2c_write_reg(OGUZ_IMU_I2C_ADDRESS, reg_addr, reg_data, len) == ESP_OK ? BMI2_INTF_RET_SUCCESS : BMI2_E_COM_FAIL;
}

static void imu_delay_us(uint32_t period, void *intf_ptr) {
    (void)intf_ptr;
    if (period >= 1000) vTaskDelay(pdMS_TO_TICKS((period + 999u) / 1000u));
    else esp_rom_delay_us(period);
}

esp_err_t oguz_imu_init(void) {
    s_ready = false;
    if (oguz_i2c_probe(OGUZ_IMU_I2C_ADDRESS) != ESP_OK) {
        ESP_LOGW(TAG, "BMI270 not detected at 0x%02x", OGUZ_IMU_I2C_ADDRESS);
        return ESP_ERR_NOT_FOUND;
    }
    memset(&s_dev, 0, sizeof(s_dev));
    s_dev.intf = BMI2_I2C_INTF;
    s_dev.read = imu_read;
    s_dev.write = imu_write;
    s_dev.delay_us = imu_delay_us;
    s_dev.read_write_len = 32;
    s_dev.intf_ptr = NULL;
    s_dev.config_file_ptr = NULL;

    int8_t rc = bmi270_init(&s_dev);
    if (rc != BMI2_OK) {
        ESP_LOGW(TAG, "BMI270 config upload failed (%d)", rc);
        return ESP_FAIL;
    }
    struct bmi2_sens_config cfg[2];
    memset(cfg, 0, sizeof(cfg));
    cfg[0].type = BMI2_ACCEL;
    cfg[1].type = BMI2_GYRO;
    if (bmi270_get_sensor_config(cfg, 2, &s_dev) != BMI2_OK) return ESP_FAIL;
    cfg[0].cfg.acc.odr = BMI2_ACC_ODR_100HZ;
    cfg[0].cfg.acc.range = BMI2_ACC_RANGE_4G;
    cfg[0].cfg.acc.bwp = BMI2_ACC_NORMAL_AVG4;
    cfg[0].cfg.acc.filter_perf = BMI2_PERF_OPT_MODE;
    cfg[1].cfg.gyr.odr = BMI2_GYR_ODR_100HZ;
    cfg[1].cfg.gyr.range = BMI2_GYR_RANGE_1000;
    cfg[1].cfg.gyr.bwp = BMI2_GYR_NORMAL_MODE;
    cfg[1].cfg.gyr.noise_perf = BMI2_POWER_OPT_MODE;
    cfg[1].cfg.gyr.filter_perf = BMI2_PERF_OPT_MODE;
    if (bmi270_set_sensor_config(cfg, 2, &s_dev) != BMI2_OK) return ESP_FAIL;
    const uint8_t sensors[2] = {BMI2_ACCEL, BMI2_GYRO};
    if (bmi270_sensor_enable(sensors, 2, &s_dev) != BMI2_OK) return ESP_FAIL;
    s_ready = true;
    ESP_LOGI(TAG, "BMI270 initialized (100 Hz, +/-4g, +/-1000 dps)");
    return ESP_OK;
}

bool oguz_imu_available(void) {
    return s_ready;
}

esp_err_t oguz_imu_read(oguz_imu_sample_t *out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    struct bmi2_sens_data data;
    memset(&data, 0, sizeof(data));
    if (bmi2_get_sensor_data(&data, &s_dev) != BMI2_OK) return ESP_FAIL;

    const float ax = (float)data.acc.x / 8192.0f;
    const float ay = (float)data.acc.y / 8192.0f;
    const float az = (float)data.acc.z / 8192.0f;
    out->accel_g[0] = ax;
    out->accel_g[1] = ay;
    out->accel_g[2] = az;
    out->gyro_dps[0] = (float)data.gyr.x / 32.768f;
    out->gyro_dps[1] = (float)data.gyr.y / 32.768f;
    out->gyro_dps[2] = (float)data.gyr.z / 32.768f;

    const float norm_yz = sqrtf(ay * ay + az * az);
    if (norm_yz > 0.001f) {
        out->pitch_deg_x10 = (int16_t)(atan2f(-ax, norm_yz) * 1800.0f / 3.14159265f);
        out->roll_deg_x10 = (int16_t)(atan2f(ay, az) * 1800.0f / 3.14159265f);
    }
    out->available = true;
    return ESP_OK;
}
