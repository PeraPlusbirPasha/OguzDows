#pragma once

#include "esp_err.h"

/* TCA8418 matrix keyboard adapter; maps hardware events to semantic keys. */
esp_err_t oguz_input_init(void);
