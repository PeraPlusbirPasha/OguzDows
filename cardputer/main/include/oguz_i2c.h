#pragma once

#include <stddef.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

/*
 * Shared internal I2C bus (GPIO8/9) for TCA8418, ES8311 and BMI270.
 * Device handles are cached by 7-bit address; bus operations are serialized.
 */
esp_err_t oguz_i2c_init(void);
i2c_master_bus_handle_t oguz_i2c_bus(void);
esp_err_t oguz_i2c_probe(uint8_t addr7);
esp_err_t oguz_i2c_write_reg(uint8_t addr7, uint8_t reg, const uint8_t *data, size_t len);
esp_err_t oguz_i2c_read_reg(uint8_t addr7, uint8_t reg, uint8_t *data, size_t len);
esp_err_t oguz_i2c_write_reg8(uint8_t addr7, uint8_t reg, uint8_t value);
esp_err_t oguz_i2c_read_reg8(uint8_t addr7, uint8_t reg, uint8_t *value);

/* Hold across multi-register configuration sequences. */
void oguz_i2c_lock(void);
void oguz_i2c_unlock(void);
