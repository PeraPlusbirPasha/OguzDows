#include "oguz_keymap.h"

#include <string.h>

typedef struct {
    char base;
    char shifted;
    char fn;            /* special punctuation on Fn layer; 0 = none */
    uint8_t tr;         /* Alt/Opt Turkish pair index; 0 = none */
} key_entry_t;

/* Turkish UTF-8 pairs indexed by key_entry_t.tr: lowercase, uppercase. */
static const char *const TR_PAIRS[][2] = {
    {NULL, NULL},
    {"\xc3\xa7", "\xc3\x87"}, /* 1: c -> ç / Ç */
    {"\xc4\x9f", "\xc4\x9e"}, /* 2: g -> ğ / Ğ */
    {"\xc4\xb1", "\xc4\xb0"}, /* 3: i -> ı / İ */
    {"\xc3\xb6", "\xc3\x96"}, /* 4: o -> ö / Ö */
    {"\xc5\x9f", "\xc5\x9e"}, /* 5: s -> ş / Ş */
    {"\xc3\xbc", "\xc3\x9c"}, /* 6: u -> ü / Ü */
};

enum {
    K_NONE = 0,
    K_ENTER,
    K_BACKSPACE,
    K_TAB,
    K_SPACE,
    K_MOD,
};

#define M(c) { (c), (c), 0, 0 }
#define L(c) { (c), 0, 0, 0 }   /* letter: case handled by Shift/Caps */
#define S(b, s, f) { (b), (s), (f), 0 }
#define T(c, tr) { (c), 0, 0, (tr) }

static const key_entry_t MATRIX[4][14] = {
    /* Row 0: ` 1..0 - = del */
    {
        S('`', '~', 0), S('1', '!', 0), S('2', '@', 0), S('3', '#', 0), S('4', '$', 0),
        S('5', '%', 0), S('6', '^', 0), S('7', '&', 0), S('8', '*', 0), S('9', '(', 0),
        S('0', ')', 0), S('-', '_', 0), S('=', '+', 0), M(K_BACKSPACE),
    },
    /* Row 1: tab q..p [ ] \ */
    {
        M(K_TAB), L('q'), L('w'), L('e'), L('r'), L('t'), L('y'), T('u', 6), T('i', 3),
        T('o', 4), L('p'), S('[', '{', 0), S(']', '}', 0), S('\\', '|', 0),
    },
    /* Row 2: fn Aa a..l ; ' enter */
    {
        M(K_MOD), M(K_MOD), L('a'), T('s', 5), L('d'), L('f'), T('g', 2), L('h'),
        L('j'), L('k'), L('l'), S(';', ':', 0), S('\'', '"', 0), M(K_ENTER),
    },
    /* Row 3: ctrl opt alt z..m , . / space */
    {
        M(K_MOD), M(K_MOD), M(K_MOD), L('z'), L('x'), T('c', 1), L('v'), L('b'),
        L('n'), L('m'), S(',', '<', 0), S('.', '>', 0), S('/', '?', 0), M(K_SPACE),
    },
};

#undef M
#undef L
#undef S
#undef T

static bool is_modifier(uint8_t row, uint8_t col) {
    return (row == 2 && (col == 0 || col == 1)) || (row == 3 && col <= 2);
}

static uint8_t modifier_bit(uint8_t row, uint8_t col) {
    if (row == 2 && col == 0) return OGUZ_MOD_FN;
    if (row == 2 && col == 1) return OGUZ_MOD_SHIFT;
    if (row == 3 && col == 0) return OGUZ_MOD_CTRL;
    if (row == 3 && col == 1) return OGUZ_MOD_OPT;
    if (row == 3 && col == 2) return OGUZ_MOD_ALT;
    return 0;
}

static bool is_letter(const key_entry_t *entry) {
    return entry->base >= 'a' && entry->base <= 'z' && entry->shifted == 0;
}

void oguz_keymap_init(oguz_keymap_state_t *state) {
    if (!state) return;
    memset(state, 0, sizeof(*state));
}

bool oguz_keymap_position(uint8_t raw_event, uint8_t *row, uint8_t *col, bool *pressed) {
    if (!row || !col || !pressed) return false;
    const uint8_t code = raw_event & 0x7fu;
    if (code == 0 || code > 80) return false;
    const uint8_t matrix_row = (uint8_t)((code - 1u) / 10u);
    const uint8_t matrix_col = (uint8_t)((code - 1u) % 10u);
    if (matrix_row > 6 || matrix_col > 7) return false;
    const uint8_t mapped_col = (uint8_t)(matrix_row * 2u + (matrix_col > 3u ? 1u : 0u));
    const uint8_t mapped_row = (uint8_t)((matrix_col + 4u) % 4u);
    if (mapped_col >= 14) return false;
    *row = mapped_row;
    *col = mapped_col;
    *pressed = (raw_event & 0x80u) != 0;
    return true;
}

static void decode(const oguz_keymap_state_t *state, uint8_t row, uint8_t col,
                   bool text_mode, oguz_key_output_t *out) {
    memset(out, 0, sizeof(*out));
    if (!state || row > 3 || col > 13) return;
    out->modifiers = state->modifiers;
    if (is_modifier(row, col)) {
        out->action = OGUZ_KEY_ACTION_MODIFIER;
        return;
    }

    const key_entry_t *entry = &MATRIX[row][col];
    const uint8_t mods = state->modifiers;

    const bool shift = ((mods & (OGUZ_MOD_SHIFT | OGUZ_MOD_CAPS)) == OGUZ_MOD_SHIFT)
                       || ((mods & (OGUZ_MOD_SHIFT | OGUZ_MOD_CAPS)) == OGUZ_MOD_CAPS);

    /* Navigation layer: works in every screen, even while editing text. */
    oguz_shell_key_t nav = OGUZ_SHELL_KEY_NONE;
    if (entry->base == K_ENTER) nav = text_mode ? OGUZ_SHELL_KEY_NONE : OGUZ_SHELL_KEY_ENTER;
    else if (row == 0 && col == 0 && !text_mode && !(mods & OGUZ_MOD_CTRL)) nav = OGUZ_SHELL_KEY_BACK;
    else if (entry->base == K_TAB && !text_mode) nav = shift ? OGUZ_SHELL_KEY_UP : OGUZ_SHELL_KEY_DOWN;
    if (nav != OGUZ_SHELL_KEY_NONE) {
        out->action = OGUZ_KEY_ACTION_NAV;
        out->nav = nav;
        out->repeatable = nav != OGUZ_SHELL_KEY_ENTER;
        return;
    }

    /* Printed arrows: ; up, , left, . down, / right. In text fields,
     * preserve literal punctuation unless Ctrl is held. Fn remains disabled. */
    if((!text_mode || (mods&OGUZ_MOD_CTRL)) && !(mods&(OGUZ_MOD_ALT|OGUZ_MOD_OPT|OGUZ_MOD_SHIFT))){
        oguz_shell_key_t arrow=OGUZ_SHELL_KEY_NONE;
        if(entry->base==';')arrow=OGUZ_SHELL_KEY_UP;
        else if(entry->base==',')arrow=OGUZ_SHELL_KEY_LEFT;
        else if(entry->base=='.')arrow=OGUZ_SHELL_KEY_DOWN;
        else if(entry->base=='/')arrow=OGUZ_SHELL_KEY_RIGHT;
        if(arrow!=OGUZ_SHELL_KEY_NONE){out->action=OGUZ_KEY_ACTION_NAV;out->nav=arrow;out->repeatable=true;return;}
    }

    /* Fn-free editor navigation: Ctrl+I/J/K/L and U/O/H/E. */
    if (mods & OGUZ_MOD_CTRL) {
        oguz_shell_key_t cursor=OGUZ_SHELL_KEY_NONE;
        switch(entry->base) {
            case 'i': cursor=OGUZ_SHELL_KEY_UP;break;
            case 'j': cursor=OGUZ_SHELL_KEY_LEFT;break;
            case 'k': cursor=OGUZ_SHELL_KEY_DOWN;break;
            case 'l': cursor=OGUZ_SHELL_KEY_RIGHT;break;
            case 'u': cursor=OGUZ_SHELL_KEY_PAGE_UP;break;
            case 'o': cursor=OGUZ_SHELL_KEY_PAGE_DOWN;break;
            case 'h': cursor=OGUZ_SHELL_KEY_HOME;break;
            case 'e': cursor=OGUZ_SHELL_KEY_END;break;
            default:break;
        }
        if(cursor!=OGUZ_SHELL_KEY_NONE){out->action=OGUZ_KEY_ACTION_NAV;out->nav=cursor;out->repeatable=true;return;}
    }

    /* Ctrl shortcuts are semantic even in text fields (save/submit/cancel). */
    if ((mods & OGUZ_MOD_CTRL) != 0) {
        if(entry->base==K_BACKSPACE){out->action=OGUZ_KEY_ACTION_BACKSPACE;out->repeatable=true;return;}
        if (entry->base == 's') { out->action = OGUZ_KEY_ACTION_SUBMIT; return; }
        if ((row == 0 && col == 0) || entry->base == 'q') {
            out->action = OGUZ_KEY_ACTION_NAV; out->nav = OGUZ_SHELL_KEY_BACK; return;
        }
        return;
    }

    switch (entry->base) {
        case K_ENTER:
            out->action = OGUZ_KEY_ACTION_SUBMIT;
            return;
        case K_BACKSPACE:
            out->action = OGUZ_KEY_ACTION_BACKSPACE;
            out->repeatable = true;
            return;
        case K_TAB:
            out->action = OGUZ_KEY_ACTION_TAB;
            out->repeatable = true;
            return;
        case K_SPACE:
            out->action = OGUZ_KEY_ACTION_TEXT;
            out->text[0] = ' ';
            out->repeatable = true;
            return;
        default:
            break;
    }

    if (!text_mode) {
        /* Quick navigation on lists and games without Fn: bare Tab/Shift+Tab and
         * unmodified WASD move focus/snake direction; they never confirm an action. */
        oguz_shell_key_t wasd = OGUZ_SHELL_KEY_NONE;
        if ((mods & (OGUZ_MOD_ALT | OGUZ_MOD_OPT)) == 0) {
            if (entry->base == 'w') wasd = OGUZ_SHELL_KEY_UP;
            else if (entry->base == 'a') wasd = OGUZ_SHELL_KEY_LEFT;
            else if (entry->base == 's') wasd = OGUZ_SHELL_KEY_DOWN;
            else if (entry->base == 'd') wasd = OGUZ_SHELL_KEY_RIGHT;
        }
        if (wasd != OGUZ_SHELL_KEY_NONE) {
            out->action = OGUZ_KEY_ACTION_NAV;
            out->nav = wasd;
            out->repeatable = true;
        }
        return;
    }

    if ((mods & (OGUZ_MOD_ALT | OGUZ_MOD_OPT)) != 0 && entry->tr != 0) {
        const char *utf8 = TR_PAIRS[entry->tr][shift ? 1 : 0];
        out->action = OGUZ_KEY_ACTION_TEXT;
        out->text[0] = utf8[0];
        out->text[1] = utf8[1];
        out->text[2] = '\0';
        out->repeatable = true;
        return;
    }

    char ch = 0;
    if (is_letter(entry)) ch = shift ? (char)(entry->base - 'a' + 'A') : entry->base;
    else ch = shift && entry->shifted ? entry->shifted : entry->base;

    if (ch >= 0x20 && ch < 0x7f) {
        out->action = OGUZ_KEY_ACTION_TEXT;
        out->text[0] = ch;
        out->repeatable = true;
    }
}

bool oguz_keymap_feed(oguz_keymap_state_t *state, uint8_t raw_event,
                      bool text_mode, oguz_key_output_t *out) {
    if (out) memset(out, 0, sizeof(*out));
    if (!state || !out) return false;
    uint8_t row = 0, col = 0;
    bool pressed = false;
    if (!oguz_keymap_position(raw_event, &row, &col, &pressed)) return false;

    /* Fn akorlari yutulmaya devam eder (eski gereksinim); rc55: Fn'in kendisi
     * artik FN_PRESS olayı uretir — ekranlar bunu konusma tetigi olarak kullanir.
     * Birakma hâlâ sessizce tuketilir (takili kalma olmaz). */
    if (row==2 && col==0) {
        state->fn_down=pressed;
        state->has_held=false;
        state->modifiers &= (uint8_t)~OGUZ_MOD_FN;
        if (!pressed) return false;
        out->action=OGUZ_KEY_ACTION_FN_PRESS;
        out->modifiers=(uint8_t)(state->modifiers|OGUZ_MOD_FN);
        return true;
    }
    if (is_modifier(row,col)) {
        const uint8_t bit=modifier_bit(row,col);
        if (!pressed) state->modifiers &= (uint8_t)~bit;
        else if (!state->fn_down) state->modifiers |= bit;
        if (state->fn_down) return false;
        out->action=OGUZ_KEY_ACTION_MODIFIER;
        out->modifiers=state->modifiers;
        return true;
    }
    if (state->fn_down) {
        state->has_held=false;
        return false;
    }

    if (!pressed) {
        if (state->has_held && state->held_row == row && state->held_col == col) {
            state->has_held = false;
        }
        return false;
    }

    state->held_row = row;
    state->held_col = col;
    state->has_held = true;
    decode(state, row, col, text_mode, out);
    return out->action != OGUZ_KEY_ACTION_NONE;
}

bool oguz_keymap_repeat(const oguz_keymap_state_t *state, bool text_mode,
                        oguz_key_output_t *out) {
    if (out) memset(out, 0, sizeof(*out));
    if (!state || !out || !state->has_held || state->fn_down) return false;
    decode(state, state->held_row, state->held_col, text_mode, out);
    if (out->action == OGUZ_KEY_ACTION_NONE || !out->repeatable) {
        memset(out, 0, sizeof(*out));
        return false;
    }
    return true;
}
