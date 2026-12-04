#pragma once

#include "esp_err.h"
#include "oguz_shell.h"

/* TCA8418 matrix keyboard adapter. It exposes semantic navigation only; text
 * entry is intentionally deferred until the physical ADV mapping is accepted. */
typedef void (*oguz_input_handler_t)(oguz_shell_key_t key, void *context);

esp_err_t oguz_input_init(void);
esp_err_t oguz_input_set_handler(oguz_input_handler_t handler, void *context);
