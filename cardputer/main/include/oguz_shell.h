#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Small, hardware-independent navigation model for the first OğuzDows Cep
 * shell. Keeping it outside LVGL makes the keyboard policy testable on a host
 * and lets later handheld profiles reuse the same Turkish-first structure.
 */
typedef enum {
    OGUZ_THEME_NIGHT = 0,
    OGUZ_THEME_PARCHMENT = 1,
} oguz_shell_theme_t;

typedef enum {
    OGUZ_SHELL_HOME = 0,
    OGUZ_SHELL_MEDIA,
    OGUZ_SHELL_RADIO,
    OGUZ_SHELL_NEWS,
    OGUZ_SHELL_SETTINGS,
    OGUZ_SHELL_GAMES,
} oguz_shell_page_t;

typedef enum {
    OGUZ_SHELL_KEY_LEFT = 0,
    OGUZ_SHELL_KEY_RIGHT,
    OGUZ_SHELL_KEY_UP,
    OGUZ_SHELL_KEY_DOWN,
    OGUZ_SHELL_KEY_ENTER,
    OGUZ_SHELL_KEY_BACK,
} oguz_shell_key_t;

typedef struct {
    oguz_shell_page_t page;
    oguz_shell_theme_t theme;
    uint8_t home_selection;
} oguz_shell_state_t;

#define OGUZ_SHELL_HOME_ITEM_COUNT 5

void oguz_shell_init(oguz_shell_state_t *state, oguz_shell_theme_t theme);
bool oguz_shell_handle_key(oguz_shell_state_t *state, oguz_shell_key_t key);
const char *oguz_shell_page_title(const oguz_shell_state_t *state);
const char *oguz_shell_page_detail(const oguz_shell_state_t *state);
const char *oguz_shell_home_item(uint8_t index);
const char *oguz_shell_home_detail(uint8_t index);
