#include "oguz_i2c.h"
#include "oguz_cardputer_adv.h"

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define MAX_DEVICES 4
#define IO_TIMEOUT_MS 150

static const char *TAG = "oguz_i2c";
static i2c_master_bus_handle_t s_bus;
static SemaphoreHandle_t s_mutex;

typedef struct {
    uint8_t addr;
    i2c_master_dev_handle_t handle;
} device_slot_t;

static device_slot_t s_devices[MAX_DEVICES];

esp_err_t oguz_i2c_init(void) {
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateRecursiveMutex();
        if (!s_mutex) return ESP_ERR_NO_MEM;
    }
    if (s_bus) return ESP_OK;
    const i2c_master_bus_config_t config = {
        .i2c_port = OGUZ_I2C_PORT,
        .sda_io_num = OGUZ_I2C_PIN_SDA,
        .scl_io_num = OGUZ_I2C_PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags = {.enable_internal_pullup = true},
    };
    esp_err_t err = i2c_new_master_bus(&config, &s_bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "internal I2C bus init failed: %s", esp_err_to_name(err));
        return err;
    }
    return ESP_OK;
}

i2c_master_bus_handle_t oguz_i2c_bus(void) {
    return s_bus;
}

void oguz_i2c_lock(void) {
    if (s_mutex) xSemaphoreTakeRecursive(s_mutex, portMAX_DELAY);
}

void oguz_i2c_unlock(void) {
    if (s_mutex) xSemaphoreGiveRecursive(s_mutex);
}

static esp_err_t get_device(uint8_t addr, i2c_master_dev_handle_t *out) {
    if (!s_bus || !out) return ESP_ERR_INVALID_STATE;
    for (size_t i = 0; i < MAX_DEVICES; ++i) {
        if (s_devices[i].handle && s_devices[i].addr == addr) {
            *out = s_devices[i].handle;
            return ESP_OK;
        }
    }
    for (size_t i = 0; i < MAX_DEVICES; ++i) {
        if (!s_devices[i].handle) {
            const i2c_device_config_t cfg = {
                .dev_addr_length = I2C_ADDR_BIT_LEN_7,
                .device_address = addr,
                .scl_speed_hz = OGUZ_I2C_FREQ_HZ,
            };
            esp_err_t err = i2c_master_bus_add_device(s_bus, &cfg, &s_devices[i].handle);
            if (err != ESP_OK) return err;
            s_devices[i].addr = addr;
            *out = s_devices[i].handle;
            return ESP_OK;
        }
    }
    return ESP_ERR_NO_MEM;
}

esp_err_t oguz_i2c_probe(uint8_t addr7) {
    if (!s_bus) return ESP_ERR_INVALID_STATE;
    oguz_i2c_lock();
    esp_err_t err = i2c_master_probe(s_bus, addr7, IO_TIMEOUT_MS);
    oguz_i2c_unlock();
    return err;
}

esp_err_t oguz_i2c_write_reg(uint8_t addr7, uint8_t reg, const uint8_t *data, size_t len) {
    if ((!data && len > 0) || len > 32) return ESP_ERR_INVALID_ARG;
    i2c_master_dev_handle_t dev = NULL;
    oguz_i2c_lock();
    esp_err_t err = get_device(addr7, &dev);
    if (err == ESP_OK) {
        uint8_t frame[33];
        frame[0] = reg;
        if (len) memcpy(frame + 1, data, len);
        err = i2c_master_transmit(dev, frame, len + 1, IO_TIMEOUT_MS);
    }
    oguz_i2c_unlock();
    return err;
}

esp_err_t oguz_i2c_read_reg(uint8_t addr7, uint8_t reg, uint8_t *data, size_t len) {
    if (!data || len == 0 || len > 64) return ESP_ERR_INVALID_ARG;
    i2c_master_dev_handle_t dev = NULL;
    oguz_i2c_lock();
    esp_err_t err = get_device(addr7, &dev);
    if (err == ESP_OK) {
        err = i2c_master_transmit_receive(dev, &reg, 1, data, len, IO_TIMEOUT_MS);
    }
    oguz_i2c_unlock();
    return err;
}

esp_err_t oguz_i2c_write_reg8(uint8_t addr7, uint8_t reg, uint8_t value) {
    return oguz_i2c_write_reg(addr7, reg, &value, 1);
}

esp_err_t oguz_i2c_read_reg8(uint8_t addr7, uint8_t reg, uint8_t *value) {
    return oguz_i2c_read_reg(addr7, reg, value, 1);
}
