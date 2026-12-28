#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "oguz_keymap.h"
#include "oguz_shell.h"

/* Full 56-key TCA8418 + G0 button adapter emitting decoded key events. */
typedef void (*oguz_input_handler_t)(const oguz_key_output_t *event, void *context);
typedef bool (*oguz_input_mode_query_t)(void *context);

#ifdef __cplusplus
extern "C" {
#endif
esp_err_t oguz_input_init(void);
esp_err_t oguz_input_set_handler(oguz_input_handler_t handler,
                                 oguz_input_mode_query_t text_mode_query,
                                 void *context);
bool oguz_input_keyboard_present(void);
uint8_t oguz_input_modifiers(void);
/* rc83: arcade oyunlari icin basili-tus anlik goruntusu (sorgu temelli). */
bool oguz_input_nav_down(oguz_shell_key_t nav);
bool oguz_input_char_down(char c); /* kucuk harf duyarsiz; TEXT aksiyonlari */
#ifdef __cplusplus
}
#endif
