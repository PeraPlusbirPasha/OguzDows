#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "oguz_shell.h"

/*
 * Hardware-independent TCA8418 -> Cardputer ADV 4x14 keymap state machine.
 * Pure C11: compiled both by ESP-IDF and by host unit tests.
 */
typedef enum {
    OGUZ_KEY_ACTION_NONE = 0,
    OGUZ_KEY_ACTION_NAV,       /* semantic navigation key in out->nav */
    OGUZ_KEY_ACTION_TEXT,      /* printable UTF-8 sequence in out->text */
    OGUZ_KEY_ACTION_BACKSPACE,
    OGUZ_KEY_ACTION_DELETE,    /* Fn + Del in a text editor */
    OGUZ_KEY_ACTION_TAB,
    OGUZ_KEY_ACTION_SUBMIT,    /* Enter in a text editor */
    OGUZ_KEY_ACTION_MODIFIER,  /* Shift/Fn/Ctrl/Alt/Opt/Caps changed */
    OGUZ_KEY_ACTION_FN_PRESS,  /* rc55: Fn tusu tek basina basildi (konusma tetigi) */
} oguz_key_action_t;

typedef struct {
    oguz_key_action_t action;
    oguz_shell_key_t nav;
    char text[4];              /* UTF-8 sequence (1-2 bytes + NUL) */
    bool repeatable;
    uint8_t modifiers;
} oguz_key_output_t;

enum {
    OGUZ_MOD_SHIFT = 1u << 0,
    OGUZ_MOD_FN    = 1u << 1,
    OGUZ_MOD_CTRL  = 1u << 2,
    OGUZ_MOD_OPT   = 1u << 3,
    OGUZ_MOD_ALT   = 1u << 4,
    OGUZ_MOD_CAPS  = 1u << 5,
};

typedef struct {
    uint8_t modifiers;
    uint8_t held_row;
    uint8_t held_col;
    bool has_held;
    bool fn_down; /* physical suppression only: Fn never emits an action */
} oguz_keymap_state_t;

void oguz_keymap_init(oguz_keymap_state_t *state);

/* Decode one raw TCA8418 KEY_EVENT_A byte (bit 7 = press, bits 6:0 = 1..80). */
bool oguz_keymap_feed(oguz_keymap_state_t *state, uint8_t raw_event,
                      bool text_mode, oguz_key_output_t *out);

/* Regenerate the currently held non-modifier key for auto-repeat. */
bool oguz_keymap_repeat(const oguz_keymap_state_t *state, bool text_mode,
                        oguz_key_output_t *out);

/* Map ADV electrical matrix code (1..80) to printed row (0..3) / col (0..13). */
bool oguz_keymap_position(uint8_t raw_event, uint8_t *row, uint8_t *col, bool *pressed);
