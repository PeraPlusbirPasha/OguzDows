#include "oguz_shell.h"

#include <stddef.h>

static const char *const HOME_ITEMS[OGUZ_SHELL_HOME_ITEM_COUNT] = {
    "MEDYA", "RADYO", "HABER", "AYAR", "OYUN",
};

static const char *const HOME_DETAILS[OGUZ_SHELL_HOME_ITEM_COUNT] = {
    "SD muzigi fiziksel kabul bekliyor.",
    "Turkiye katalog girisleri henuz oynatilmaz.",
    "Turkce RSS kaynaklari cihaz kabulunu bekliyor.",
    "Tema yerelde saklanir; ag ayri onay ister.",
    "Yalniz homebrew, public-domain veya kullanici icerigi.",
};

static const oguz_shell_page_t HOME_PAGES[OGUZ_SHELL_HOME_ITEM_COUNT] = {
    OGUZ_SHELL_MEDIA,
    OGUZ_SHELL_RADIO,
    OGUZ_SHELL_NEWS,
    OGUZ_SHELL_SETTINGS,
    OGUZ_SHELL_GAMES,
};

static bool valid_theme(oguz_shell_theme_t theme) {
    return theme == OGUZ_THEME_NIGHT || theme == OGUZ_THEME_PARCHMENT;
}

void oguz_shell_init(oguz_shell_state_t *state, oguz_shell_theme_t theme) {
    if (!state) return;
    state->page = OGUZ_SHELL_HOME;
    state->theme = valid_theme(theme) ? theme : OGUZ_THEME_NIGHT;
    state->home_selection = 0;
}

bool oguz_shell_handle_key(oguz_shell_state_t *state, oguz_shell_key_t key) {
    if (!state) return false;
    if (state->page == OGUZ_SHELL_HOME) {
        switch (key) {
            case OGUZ_SHELL_KEY_LEFT:
            case OGUZ_SHELL_KEY_UP:
                state->home_selection = (state->home_selection + OGUZ_SHELL_HOME_ITEM_COUNT - 1)
                                        % OGUZ_SHELL_HOME_ITEM_COUNT;
                return true;
            case OGUZ_SHELL_KEY_RIGHT:
            case OGUZ_SHELL_KEY_DOWN:
                state->home_selection = (state->home_selection + 1) % OGUZ_SHELL_HOME_ITEM_COUNT;
                return true;
            case OGUZ_SHELL_KEY_ENTER:
                state->page = HOME_PAGES[state->home_selection];
                return true;
            case OGUZ_SHELL_KEY_BACK:
                return false;
        }
    }

    if (state->page == OGUZ_SHELL_SETTINGS) {
        switch (key) {
            case OGUZ_SHELL_KEY_LEFT:
            case OGUZ_SHELL_KEY_UP:
                if (state->theme != OGUZ_THEME_NIGHT) {
                    state->theme = OGUZ_THEME_NIGHT;
                    return true;
                }
                return false;
            case OGUZ_SHELL_KEY_RIGHT:
            case OGUZ_SHELL_KEY_DOWN:
            case OGUZ_SHELL_KEY_ENTER:
                if (state->theme != OGUZ_THEME_PARCHMENT) {
                    state->theme = OGUZ_THEME_PARCHMENT;
                    return true;
                }
                return false;
            case OGUZ_SHELL_KEY_BACK:
                state->page = OGUZ_SHELL_HOME;
                return true;
        }
    }

    if (key == OGUZ_SHELL_KEY_BACK || key == OGUZ_SHELL_KEY_LEFT) {
        state->page = OGUZ_SHELL_HOME;
        return true;
    }
    return false;
}

const char *oguz_shell_page_title(const oguz_shell_state_t *state) {
    if (!state) return "OĞUZDOWS CEP";
    switch (state->page) {
        case OGUZ_SHELL_HOME: return "OğuzDows Cep";
        case OGUZ_SHELL_MEDIA: return "Medya";
        case OGUZ_SHELL_RADIO: return "Radyo";
        case OGUZ_SHELL_NEWS: return "Haber";
        case OGUZ_SHELL_SETTINGS: return "Ayarlar";
        case OGUZ_SHELL_GAMES: return "Oyun";
    }
    return "OğuzDows Cep";
}

const char *oguz_shell_page_detail(const oguz_shell_state_t *state) {
    if (!state) return "Durum bilinmiyor.";
    switch (state->page) {
        case OGUZ_SHELL_HOME:
            return "Klavye odakli, yerel retro ana ekran.";
        case OGUZ_SHELL_MEDIA:
            return "SD medya yolu ve codec siniri fiziksel kabul bekliyor.";
        case OGUZ_SHELL_RADIO:
            return "Yalniz kaynak sahibi dogrulanmis, cihazda kabul edilmis akislar acilir.";
        case OGUZ_SHELL_NEWS:
            return "Turkce RSS/Atom kaynaklari TLS ve ayrıştırıcı kabulunu bekliyor.";
        case OGUZ_SHELL_SETTINGS:
            return state->theme == OGUZ_THEME_NIGHT
                       ? "Tema: Gece. Sag/Enter ile Acik tema; tercih NVS'de saklanir."
                       : "Tema: Acik. Sol ile Gece tema; tercih NVS'de saklanir.";
        case OGUZ_SHELL_GAMES:
            return "ROM veya BIOS dagitilmaz; yalniz hukuka uygun kullanici icerigi.";
    }
    return "Durum bilinmiyor.";
}

const char *oguz_shell_home_item(uint8_t index) {
    return index < OGUZ_SHELL_HOME_ITEM_COUNT ? HOME_ITEMS[index] : "";
}

const char *oguz_shell_home_detail(uint8_t index) {
    return index < OGUZ_SHELL_HOME_ITEM_COUNT ? HOME_DETAILS[index] : "";
}
