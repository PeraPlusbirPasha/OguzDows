#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t oguz_ir_init(void);
esp_err_t oguz_ir_send_nec(uint16_t address, uint8_t command, bool extended_address);
esp_err_t oguz_ir_send_preset(uint8_t preset);
