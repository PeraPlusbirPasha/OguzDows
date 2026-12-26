#include "oguz_shell.h"

#include <stdio.h>
#include <string.h>

static const char *const HOME_ITEMS[OGUZ_SHELL_HOME_ITEM_COUNT] = {
    "MEDYA", "RADYO", "HABER", "ARAÇLAR", "OYUN", "AYARLAR", "BELLEK", "M.LAUNCH", "SD APPS",
};

static const char *const HOME_DETAILS[OGUZ_SHELL_HOME_ITEM_COUNT] = {
    "SD karttan MP3/WAV çal veya mikrofonla WAV kaydet.",
    "Doğrulanmış HTTPS kanallar; codec ilk çerçeveden otomatik seçilir.",
    "Wi-Fi açıkken TRT Haber gündem, ekonomi, spor ve teknoloji başlıkları.",
    "SD dosya yöneticisi, hesap makinesi, notlar, kronometre, AI.",
    "Tüm oyunlar tek galeride: 7 pixel-art oyun + yılan, platform, tetris, yarış.",
    "Tema, parlaklık, ses, Wi-Fi, saat ve donanım öz-testi.",
    "Canlı bellek ölçümü ve tek tuşla oturum/önbellek tazeleme.",
    "M.Launcher: /sdcard/oguz/magaza.json kataloğu ve .bin başlatma.",
    "SD Apps: /sdcard/apps/*.bin uygulamalarını listele ve başlat.",
};

static const oguz_shell_page_t HOME_PAGES[OGUZ_SHELL_HOME_ITEM_COUNT] = {
    OGUZ_SHELL_MEDIA,
    OGUZ_SHELL_RADIO,
    OGUZ_SHELL_NEWS,
    OGUZ_SHELL_TOOLS,
    OGUZ_SHELL_GAMES,
    OGUZ_SHELL_SETTINGS,
    OGUZ_SHELL_RAM_CLEAN,
    OGUZ_SHELL_MLAUNCHER,
    OGUZ_SHELL_SD_APPS,
};

static const char *const SETTING_LABELS[OGUZ_SHELL_SETTINGS_COUNT] = {
    "Tema",
    "Parlaklık",
    "Ses düzeyi",
    "Tuş sesi",
    "Wi-Fi ağı",
    "Saati eşitle (NTP)",
    "Donanım öz-testi",
    "Boşta saat süresi",
};

static const char *const TOOL_LABELS[OGUZ_SHELL_TOOLS_COUNT] = {
    "SD dosya yöneticisi",
    "Hesap makinesi",
    "Not defteri",
    "Kronometre",
    "Hareket / BMI270 IMU",
    "Klavye ve Türkçe kılavuzu",
    "Köprü · yakındaki cihaz",
    "Oğuz AI (yerel + web)",
    "Bildirim / Arama (BLE+Wi-Fi)",
    "Wi-Fi Dosya Sunucusu",
};

static bool valid_theme(oguz_shell_theme_t theme) {
    return (unsigned)theme < OGUZ_THEME_COUNT;
}

static void queue(oguz_shell_state_t *s, oguz_shell_action_t action) {
    /* Higher-priority stop/save actions are not lost behind cosmetic beeps. */
    if (action != OGUZ_ACTION_BEEP || s->pending_action == OGUZ_ACTION_NONE) {
        s->pending_action = action;
    }
}

static uint8_t clamp_u8(int value, uint8_t lo, uint8_t hi) {
    if (value < lo) return lo;
    if (value > hi) return hi;
    return (uint8_t)value;
}

static uint8_t list_total(const oguz_shell_state_t *s) {
    switch (s->page) {
        case OGUZ_SHELL_SETTINGS: return OGUZ_SHELL_SETTINGS_COUNT;
        case OGUZ_SHELL_TOOLS:
            if (s->view == OGUZ_VIEW_ROOT) return OGUZ_SHELL_TOOLS_COUNT;
            return s->list_count;
        default:
            return s->list_count;
    }
}

static void fix_scroll(oguz_shell_state_t *s) {
    const uint8_t total = list_total(s);
    if (total == 0) { s->cursor = 0; s->scroll = 0; return; }
    if (s->cursor >= total) s->cursor = (uint8_t)(total - 1);
    const uint8_t rows = oguz_shell_visible_rows();
    if (s->cursor < s->scroll) s->scroll = s->cursor;
    if (s->cursor >= s->scroll + rows) s->scroll = (uint8_t)(s->cursor - rows + 1u);
    if (s->scroll + rows > total && total > rows) s->scroll = (uint8_t)(total - rows);
}

static void move_cursor(oguz_shell_state_t *s, int delta) {
    const uint8_t total = list_total(s);
    if (!total) return;
    const int next = (int)s->cursor + delta;
    s->cursor = next < 0 ? 0 : (next >= total ? (uint8_t)(total - 1) : (uint8_t)next);
    fix_scroll(s);
    if (s->key_sound) queue(s, OGUZ_ACTION_BEEP);
}

void oguz_shell_set_status(oguz_shell_state_t *s, const char *status) {
    if (!s) return;
    if (!status || !status[0]) status = "HAZIR";
    snprintf(s->status, sizeof(s->status), "%s", status);
}

oguz_shell_action_t oguz_shell_take_action(oguz_shell_state_t *s) {
    if (!s) return OGUZ_ACTION_NONE;
    const oguz_shell_action_t a = s->pending_action;
    s->pending_action = OGUZ_ACTION_NONE;
    return a;
}

void oguz_shell_init(oguz_shell_state_t *s, oguz_shell_theme_t theme) {
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->page = OGUZ_SHELL_HOME;
    s->view = OGUZ_VIEW_ROOT;
    s->idle_timeout_seconds = 90;
    s->theme = valid_theme(theme) ? theme : OGUZ_THEME_NIGHT;
    s->brightness = 60;
    s->volume = 50;
    s->key_sound = true;
    oguz_shell_set_status(s, "YEREL KABUK");
}

uint8_t oguz_shell_visible_rows(void) {
    return 4;
}

void oguz_shell_enter_page(oguz_shell_state_t *s, oguz_shell_page_t page) {
    if (!s) return;
    s->page = page;
    s->view = OGUZ_VIEW_ROOT;
    s->cursor = 0;
    s->scroll = 0;
    switch (page) {
        case OGUZ_SHELL_MEDIA:
            s->list_count = 2; /* [Yenile], [Ses kaydet] + SD files appended by HAL */
            queue(s, OGUZ_ACTION_SD_REFRESH);
            break;
        case OGUZ_SHELL_RADIO:
            s->list_count = 3; /* [radyo.m3u yenile] + TRT info entries unless M3U loaded */
            queue(s, OGUZ_ACTION_RADIO_STOP);
            break;
        case OGUZ_SHELL_NEWS:
            if (s->list_count == 0) s->list_count = 1; /* [RSS yenile] */
            /* Sayfayı açmak açık kullanıcı isteğidir: Wi-Fi varsa bir kez
             * yenile, yoksa SD önbelleğindeki başlıklar gösterilsin. */
            if (s->wifi_connected) queue(s, OGUZ_ACTION_NEWS_FETCH);
            break;
        case OGUZ_SHELL_TOOLS:
            s->list_count = OGUZ_SHELL_TOOLS_COUNT;
            break;
        case OGUZ_SHELL_GAMES:
            s->snake_dirty = false;
            break;
        case OGUZ_SHELL_SETTINGS:
            s->list_count = OGUZ_SHELL_SETTINGS_COUNT;
            break;
        case OGUZ_SHELL_RAM_CLEAN:
            /* rc50: canlı bellek paneli; HAL her yenilemede güncel sayıları basar. */
            s->list_count = 0;
            break;
        case OGUZ_SHELL_MLAUNCHER:
            /* rc50: /sdcard/oguz/magaza.json kataloğu; HAL tarama sonucunu yazar. */
            if (s->list_count == 0) s->list_count = 1;
            break;
        case OGUZ_SHELL_SD_APPS:
            /* rc50: /sdcard/apps altındaki .bin dosyaları; HAL tarama sonucunu yazar. */
            if (s->list_count == 0) s->list_count = 1;
            break;
        case OGUZ_SHELL_HOME:
        default:
            s->page = OGUZ_SHELL_HOME;
            break;
    }
}

static void adjust_setting(oguz_shell_state_t *s, int dir) {
    switch (s->cursor) {
        case OGUZ_SETTING_IDLE: {
            int value = (int)s->idle_timeout_seconds + dir * 30;
            s->idle_timeout_seconds = (uint16_t)(value < 30 ? 30 : value > 600 ? 600 : value);
            queue(s, OGUZ_ACTION_SAVE_PREFS);
            break;
        }
        case OGUZ_SETTING_THEME:
            s->theme = (oguz_shell_theme_t)(((int)s->theme + (dir > 0 ? 1 : OGUZ_THEME_COUNT - 1)) % OGUZ_THEME_COUNT);
            queue(s, OGUZ_ACTION_SAVE_PREFS);
            oguz_shell_set_status(s, "TEMA KAYDEDİLDİ");
            break;
        case OGUZ_SETTING_BRIGHTNESS:
            s->brightness = clamp_u8((int)s->brightness + dir * 10, 10, 100);
            queue(s, OGUZ_ACTION_BACKLIGHT);
            break;
        case OGUZ_SETTING_VOLUME:
            s->volume = clamp_u8((int)s->volume + dir * 5, 0, 100);
            queue(s, OGUZ_ACTION_VOLUME);
            break;
        case OGUZ_SETTING_KEY_SOUND:
            if (dir != 0) {
                s->key_sound = !s->key_sound;
                queue(s, OGUZ_ACTION_SAVE_PREFS);
                if (s->key_sound) queue(s, OGUZ_ACTION_BEEP);
            }
            break;
        default:
            break;
    }
}

void oguz_shell_open_context_help(oguz_shell_state_t *s) {
    if (!s || s->view == OGUZ_VIEW_CONTEXT_HELP) return;
    s->help_page = s->page;
    s->help_view = s->view;
    s->help_cursor = s->cursor;
    s->view = OGUZ_VIEW_CONTEXT_HELP;
    oguz_shell_set_status(s, "BU EKRAN NE İŞE YARAR?");
}

static void activate_root(oguz_shell_state_t *s) {
    switch (s->page) {
        case OGUZ_SHELL_MEDIA:
            if (s->cursor == 0) queue(s, OGUZ_ACTION_SD_REFRESH);
            else if (s->cursor == 1) { s->view = OGUZ_VIEW_RECORDER; oguz_shell_set_status(s, "KAYIT HAZIR"); }
            /* The player view opens only after the HAL has copied the selected
             * path and started playback; switching here made the handler
             * treat the same Enter as pause/resume and nothing ever played. */
            else queue(s, OGUZ_ACTION_MEDIA_PLAY);
            break;
        case OGUZ_SHELL_RADIO:
            if (s->cursor == 0) { queue(s, OGUZ_ACTION_SD_REFRESH); oguz_shell_set_status(s, "M3U OKUNUYOR"); }
            else queue(s, OGUZ_ACTION_RADIO_PLAY);
            break;
        case OGUZ_SHELL_NEWS:
            if (s->cursor == 0) queue(s, OGUZ_ACTION_NEWS_FETCH);
            else s->view = OGUZ_VIEW_NEWS_ITEM;
            break;
        case OGUZ_SHELL_TOOLS:
            switch (s->cursor) {
                case OGUZ_TOOL_FILES: s->view = OGUZ_VIEW_FILES; s->cursor = 0; s->scroll = 0;
                                      queue(s, OGUZ_ACTION_SD_REFRESH); break;
                case OGUZ_TOOL_NOTES: s->view = OGUZ_VIEW_NOTE_LIST; s->cursor = 0; queue(s, OGUZ_ACTION_NOTE_LIST); break;
                case OGUZ_TOOL_STOPWATCH: s->view = OGUZ_VIEW_STOPWATCH; break;
                case OGUZ_TOOL_IMU: s->view = OGUZ_VIEW_IMU; break;
                case OGUZ_TOOL_CALC: s->view = OGUZ_VIEW_CALC; break;
                case OGUZ_TOOL_HELP: s->view = OGUZ_VIEW_HELP; break;
                case OGUZ_TOOL_KOPRU: s->view = OGUZ_VIEW_KOPRU; s->cursor = 0; s->list_count = 1; break;
                case OGUZ_TOOL_AI: s->view = OGUZ_VIEW_AI; s->cursor = 0; s->scroll = 0; break;
                case OGUZ_TOOL_BT_NOTIFY: s->view = OGUZ_VIEW_BT_NOTIFY; s->cursor = 0; s->scroll = 0; break;
                case OGUZ_TOOL_FILESRV: s->view = OGUZ_VIEW_FILESRV; s->cursor = 0; s->scroll = 0; break;
                default: break;
            }
            break;
        case OGUZ_SHELL_SETTINGS:
            if (s->cursor <= OGUZ_SETTING_KEY_SOUND) adjust_setting(s, 1);
            else if (s->cursor == OGUZ_SETTING_WIFI) {
                if (s->wifi_connected) queue(s, OGUZ_ACTION_WIFI_DISCONNECT);
                else { s->view = OGUZ_VIEW_WIFI_LIST; s->cursor = 0; queue(s, OGUZ_ACTION_WIFI_SCAN); }
            } else if (s->cursor == OGUZ_SETTING_NTP) {
                queue(s, OGUZ_ACTION_NTP_SYNC);
            } else if (s->cursor == OGUZ_SETTING_DIAG) {
                s->view = OGUZ_VIEW_DIAG;
                queue(s, OGUZ_ACTION_DIAG_RUN);
            }
            break;
        case OGUZ_SHELL_GAMES:
            /* rc50: OYUNLAR kökü tüm oyunların galerisidir; seçim HAL'de yapılır. */
            break;
        case OGUZ_SHELL_RAM_CLEAN:
        case OGUZ_SHELL_MLAUNCHER:
        case OGUZ_SHELL_SD_APPS:
            /* rc50: bu üç sayfanın Enter eylemi HAL tarafından yürütülür
             * (bellek tazeleme, katalog/uygulama başlatma). Kabuk yalnızca
             * durumu ve seçimi tutar; böylece host testleri donanımsız kalır. */
            break;
        default:
            break;
    }
}

bool oguz_shell_handle_key(oguz_shell_state_t *s, oguz_shell_key_t key) {
    if (!s || key == OGUZ_SHELL_KEY_NONE) return false;

    /* "? Nedir?" tek tuşu: bulunduğun ekrana geri döner. */
    if (s->view == OGUZ_VIEW_CONTEXT_HELP) {
        if (key == OGUZ_SHELL_KEY_BACK || key == OGUZ_SHELL_KEY_ENTER) {
            s->page = s->help_page;
            s->view = s->help_view;
            s->cursor = s->help_cursor;
            s->scroll = 0;
        }
        return true;
    }

    /* Modal Wi-Fi password editor consumes Enter (connect) and Back (cancel). */
    if (s->view == OGUZ_VIEW_WIFI_PASS) {
        if (key == OGUZ_SHELL_KEY_ENTER) { queue(s, OGUZ_ACTION_WIFI_CONNECT); return true; }
        if (key == OGUZ_SHELL_KEY_BACK) { s->view = OGUZ_VIEW_WIFI_LIST; s->cursor = 0; return true; }
        return true; /* arrows/edit keys handled by the text buffer in LVGL */
    }
    if (s->view == OGUZ_VIEW_NOTE_EDIT) {
        if (key == OGUZ_SHELL_KEY_BACK) { s->view = OGUZ_VIEW_NOTE_LIST; s->cursor = 0; queue(s, OGUZ_ACTION_NOTE_LIST); return true; }
        return true;
    }

    if (s->view == OGUZ_VIEW_GAMES_V3 || s->view == OGUZ_VIEW_BT_NOTIFY || s->view == OGUZ_VIEW_FILESRV) {
        if (key == OGUZ_SHELL_KEY_BACK) {
            if (s->view == OGUZ_VIEW_GAMES_V3) {
                /* rc50: oyun galerisi artık Araçlar'da değil, OYUNLAR sayfasında. */
                s->page = OGUZ_SHELL_GAMES;
                s->view = OGUZ_VIEW_ROOT;
                s->cursor = 0;
                s->scroll = 0;
                return true;
            }
            uint8_t cur = OGUZ_TOOL_FILESRV;
            if (s->view == OGUZ_VIEW_BT_NOTIFY) cur = OGUZ_TOOL_BT_NOTIFY;
            s->page = OGUZ_SHELL_TOOLS;
            s->view = OGUZ_VIEW_ROOT;
            s->cursor = cur;
            s->scroll = 0;
        }
        return true;
    }

    if (key == OGUZ_SHELL_KEY_BACK) {
        if (s->page == OGUZ_SHELL_HOME) return false;
        if (s->page == OGUZ_SHELL_GAMES && s->snake_dirty) queue(s, OGUZ_ACTION_SNAKE_SAVE);
        if (s->page == OGUZ_SHELL_MEDIA && s->view == OGUZ_VIEW_PLAYER) queue(s, OGUZ_ACTION_MEDIA_STOP);
        if (s->page == OGUZ_SHELL_MEDIA && s->view == OGUZ_VIEW_RECORDER) queue(s, OGUZ_ACTION_RECORD_TOGGLE);
        if (s->page == OGUZ_SHELL_RADIO) queue(s, OGUZ_ACTION_RADIO_STOP);
        if (s->view == OGUZ_VIEW_KOPRU) queue(s, OGUZ_ACTION_KOPRU_REJECT);
        if (s->view != OGUZ_VIEW_ROOT) {
            if (s->view == OGUZ_VIEW_NOTE_LIST || s->view == OGUZ_VIEW_STOPWATCH || s->view == OGUZ_VIEW_IMU
                || s->view == OGUZ_VIEW_HELP || s->view == OGUZ_VIEW_CALC || s->view == OGUZ_VIEW_KOPRU
                || s->view == OGUZ_VIEW_FILES) {
                s->page = OGUZ_SHELL_TOOLS;
                s->cursor = 0;
            } else if (s->view == OGUZ_VIEW_WIFI_LIST || s->view == OGUZ_VIEW_DIAG) {
                s->page = OGUZ_SHELL_SETTINGS;
                s->cursor = 0;
            }
            s->view = OGUZ_VIEW_ROOT;
            s->scroll = 0;
            return true;
        }
        if (s->page == OGUZ_SHELL_RADIO) s->list_count = 0;
        s->page = OGUZ_SHELL_HOME;
        s->view = OGUZ_VIEW_ROOT;
        s->cursor = 0;
        s->scroll = 0;
        return true;
    }

    if (s->view == OGUZ_VIEW_NEWS_ITEM) {
        if (key == OGUZ_SHELL_KEY_BACK || key == OGUZ_SHELL_KEY_ENTER || key == OGUZ_SHELL_KEY_LEFT) {
            s->view = OGUZ_VIEW_ROOT;
        }
        return true; /* keep cursor on the selected headline */
    }

    if (s->page == OGUZ_SHELL_HOME) {
        uint8_t step = 0;
        switch (key) {
            case OGUZ_SHELL_KEY_LEFT:  step = OGUZ_SHELL_HOME_ITEM_COUNT - 1u; break;
            case OGUZ_SHELL_KEY_RIGHT: step = 1u; break;
            case OGUZ_SHELL_KEY_UP:    step = OGUZ_SHELL_HOME_ITEM_COUNT - 3u; break;
            case OGUZ_SHELL_KEY_DOWN:  step = 3u; break;
            default: break;
        }
        if (step) {
            s->home_selection = (uint8_t)((s->home_selection + step) % OGUZ_SHELL_HOME_ITEM_COUNT);
            if (s->key_sound) queue(s, OGUZ_ACTION_BEEP);
            return true;
        }
        switch (key) {
            case OGUZ_SHELL_KEY_ENTER:
                oguz_shell_enter_page(s, HOME_PAGES[s->home_selection]);
                return true;
            default:
                return false;
        }
    }

    /* Sub-views */
    if (s->view == OGUZ_VIEW_PLAYER) {
        if (key == OGUZ_SHELL_KEY_ENTER) queue(s, OGUZ_ACTION_MEDIA_PLAY); /* pause/resume */
        else if (s->page == OGUZ_SHELL_MEDIA && key == OGUZ_SHELL_KEY_LEFT) queue(s, OGUZ_ACTION_MEDIA_PREV);
        else if (s->page == OGUZ_SHELL_MEDIA && key == OGUZ_SHELL_KEY_RIGHT) queue(s, OGUZ_ACTION_MEDIA_NEXT);
        else if (key == OGUZ_SHELL_KEY_UP) { s->volume = clamp_u8((int)s->volume + 5, 0, 100); queue(s, OGUZ_ACTION_VOLUME); }
        else if (key == OGUZ_SHELL_KEY_DOWN) { s->volume = clamp_u8((int)s->volume - 5, 0, 100); queue(s, OGUZ_ACTION_VOLUME); }
        return true;
    }
    if (s->view == OGUZ_VIEW_RECORDER) {
        if (key == OGUZ_SHELL_KEY_ENTER) queue(s, OGUZ_ACTION_RECORD_TOGGLE);
        return true;
    }
    if (s->view == OGUZ_VIEW_FILES) {
        if (key == OGUZ_SHELL_KEY_UP || key == OGUZ_SHELL_KEY_PAGE_UP) move_cursor(s, -1);
        else if (key == OGUZ_SHELL_KEY_DOWN || key == OGUZ_SHELL_KEY_PAGE_DOWN) move_cursor(s, 1);
        else if (key == OGUZ_SHELL_KEY_ENTER) queue(s, OGUZ_ACTION_FILES_OPEN);
        else if (key == OGUZ_SHELL_KEY_LEFT) queue(s, OGUZ_ACTION_FILES_UP);
        else if (key == OGUZ_SHELL_KEY_BACK) {
            s->page = OGUZ_SHELL_TOOLS;
            s->view = OGUZ_VIEW_ROOT;
            s->cursor = 0;
            s->scroll = 0;
        }
        return true;
    }
    if (s->view == OGUZ_VIEW_AI) {
        if (key == OGUZ_SHELL_KEY_BACK) {
            s->page = OGUZ_SHELL_TOOLS;
            s->view = OGUZ_VIEW_ROOT;
            s->cursor = OGUZ_TOOL_AI;
            s->scroll = 0;
        }
        return true;
    }
    if (s->view == OGUZ_VIEW_NOTE_LIST) {
        if (key == OGUZ_SHELL_KEY_UP || key == OGUZ_SHELL_KEY_LEFT) move_cursor(s, -1);
        else if (key == OGUZ_SHELL_KEY_DOWN || key == OGUZ_SHELL_KEY_RIGHT) move_cursor(s, 1);
        else if (key == OGUZ_SHELL_KEY_ENTER) {
            if (s->cursor == 0) { s->view = OGUZ_VIEW_NOTE_EDIT; queue(s, OGUZ_ACTION_NOTE_NEW); }
            else { s->view = OGUZ_VIEW_NOTE_EDIT; queue(s, OGUZ_ACTION_NOTE_OPEN); }
        }
        return true;
    }
    if (s->view == OGUZ_VIEW_WIFI_LIST) {
        if (key == OGUZ_SHELL_KEY_UP) move_cursor(s, -1);
        else if (key == OGUZ_SHELL_KEY_DOWN) move_cursor(s, 1);
        else if (key == OGUZ_SHELL_KEY_ENTER) {
            if (s->cursor == 0) queue(s, OGUZ_ACTION_WIFI_SCAN);
            else { s->view = OGUZ_VIEW_WIFI_PASS; oguz_shell_set_status(s, "PAROLA GİRİN"); }
        } else if (key == OGUZ_SHELL_KEY_LEFT || key == OGUZ_SHELL_KEY_RIGHT) {
            oguz_shell_handle_key(s, OGUZ_SHELL_KEY_BACK);
        }
        return true;
    }
    if (s->view == OGUZ_VIEW_KOPRU) {
        if (key == OGUZ_SHELL_KEY_UP) move_cursor(s, -1);
        else if (key == OGUZ_SHELL_KEY_DOWN) move_cursor(s, 1);
        else if (key == OGUZ_SHELL_KEY_ENTER) {
            queue(s, s->cursor == 0 ? OGUZ_ACTION_KOPRU_ACCEPT : OGUZ_ACTION_KOPRU_SEND);
        } else if (key == OGUZ_SHELL_KEY_LEFT || key == OGUZ_SHELL_KEY_RIGHT) {
            oguz_shell_handle_key(s, OGUZ_SHELL_KEY_BACK);
        }
        return true;
    }
    if (s->view == OGUZ_VIEW_STOPWATCH || s->view == OGUZ_VIEW_IMU || s->view == OGUZ_VIEW_DIAG
        || s->view == OGUZ_VIEW_HELP || s->view == OGUZ_VIEW_CALC) {
        if (s->view == OGUZ_VIEW_DIAG && key == OGUZ_SHELL_KEY_ENTER) queue(s, OGUZ_ACTION_DIAG_RUN);
        return s->view == OGUZ_VIEW_DIAG && key == OGUZ_SHELL_KEY_ENTER;
    }

    /* Root lists (Settings / Tools / Media / Radio / News). */
    if (s->page == OGUZ_SHELL_GAMES) return false; /* game loop consumes keys directly */
    switch (key) {
        case OGUZ_SHELL_KEY_UP:
            move_cursor(s, -1);
            return true;
        case OGUZ_SHELL_KEY_DOWN:
            move_cursor(s, 1);
            return true;
        case OGUZ_SHELL_KEY_PAGE_UP:
            move_cursor(s, -3);
            return true;
        case OGUZ_SHELL_KEY_PAGE_DOWN:
            move_cursor(s, 3);
            return true;
        case OGUZ_SHELL_KEY_LEFT:
        case OGUZ_SHELL_KEY_RIGHT:
            if (s->page == OGUZ_SHELL_SETTINGS && s->cursor <= OGUZ_SETTING_KEY_SOUND) {
                adjust_setting(s, key == OGUZ_SHELL_KEY_RIGHT ? 1 : -1);
                return true;
            }
            if (s->page == OGUZ_SHELL_RADIO) {
                if (key == OGUZ_SHELL_KEY_LEFT) { s->volume = clamp_u8((int)s->volume - 5, 0, 100); queue(s, OGUZ_ACTION_VOLUME); }
                else { s->volume = clamp_u8((int)s->volume + 5, 0, 100); queue(s, OGUZ_ACTION_VOLUME); }
                return true;
            }
            oguz_shell_handle_key(s, OGUZ_SHELL_KEY_BACK);
            return true;
        case OGUZ_SHELL_KEY_ENTER:
            activate_root(s);
            return true;
        default:
            return false;
    }
}

const char *oguz_shell_theme_name(oguz_shell_theme_t theme) {
    switch (theme) {
        case OGUZ_THEME_NIGHT: return "Oğuz Yeşil";
        case OGUZ_THEME_PARCHMENT: return "Parşömen";
        case OGUZ_THEME_COPPER: return "Bakır";
        case OGUZ_THEME_DARK_NEON: return "Dark Neon";
        case OGUZ_THEME_RETRO_AMBER: return "Retro Amber";
        case OGUZ_THEME_RETRO_GREEN: return "Retro Green";
        case OGUZ_THEME_CYBER_CYAN: return "Cyber Cyan";
        case OGUZ_THEME_SUNSET: return "Sunset";
        case OGUZ_THEME_HIGH_CONTRAST: return "Yüksek Kontrast";
        default: return "Oğuz Yeşil";
    }
}

const char *oguz_shell_page_title(const oguz_shell_state_t *s) {
    if (!s) return "OğuzDows Cep";
    if (s->view == OGUZ_VIEW_PLAYER) return "Medya Oynatıcı";
    if (s->view == OGUZ_VIEW_RECORDER) return "Ses Kaydı";
    if (s->view == OGUZ_VIEW_WIFI_LIST) return "Wi-Fi Ağları";
    if (s->view == OGUZ_VIEW_WIFI_PASS) return "Wi-Fi Parolası";
    if (s->view == OGUZ_VIEW_NOTE_LIST) return "Notlar";
    if (s->view == OGUZ_VIEW_NOTE_EDIT) return "Not Düzenle";
    if (s->view == OGUZ_VIEW_IMU) return "BMI270 Hareket";
    if (s->view == OGUZ_VIEW_STOPWATCH) return "Kronometre";
    if (s->view == OGUZ_VIEW_DIAG) return "Donanım Öz-Testi";
    if (s->view == OGUZ_VIEW_CALC) return "Hesap Makinesi";
    if (s->view == OGUZ_VIEW_HELP) return "Klavye Kılavuzu";
    if (s->view == OGUZ_VIEW_NEWS_ITEM) return "Haber Özeti";
    if (s->view == OGUZ_VIEW_KOPRU) return "OğuzKöprü";
    if (s->view == OGUZ_VIEW_FILES) return "SD Dosya Yöneticisi";
    if (s->view == OGUZ_VIEW_AI) return "Oğuz AI";
    if (s->view == OGUZ_VIEW_GAMES_V3) return "Oyunlar 3.0";
    if (s->view == OGUZ_VIEW_BT_NOTIFY) return "Bildirim / Arama";
    if (s->view == OGUZ_VIEW_FILESRV) return "Wi-Fi Dosya Sunucusu";
    if (s->view == OGUZ_VIEW_CONTEXT_HELP) return "Nedir? / Bu ekran";
    switch (s->page) {
        case OGUZ_SHELL_HOME: return "OğuzDows Cep";
        case OGUZ_SHELL_RAM_CLEAN: return "Bellek Tazele";
        case OGUZ_SHELL_MLAUNCHER: return "M.Launcher";
        case OGUZ_SHELL_SD_APPS: return "İndirilenler";
        case OGUZ_SHELL_MEDIA: return "Medya";
        case OGUZ_SHELL_RADIO: return "Radyo";
        case OGUZ_SHELL_NEWS: return "Haber";
        case OGUZ_SHELL_TOOLS: return "Araçlar";
        case OGUZ_SHELL_GAMES: return "Oyunlar";
        case OGUZ_SHELL_SETTINGS: return "Ayarlar";
    }
    return "OğuzDows Cep";
}

const char *oguz_shell_page_detail(const oguz_shell_state_t *s) {
    if (!s) return "Durum bilinmiyor.";
    switch (s->page) {
        case OGUZ_SHELL_HOME: return "Klavye odaklı, Türkçe cep kabuğu.";
        case OGUZ_SHELL_RAM_CLEAN: return "Oturumları kapatıp RAM temizler.";
        case OGUZ_SHELL_MLAUNCHER: return "SD kart .bin mağaza/yükleyici.";
        case OGUZ_SHELL_SD_APPS: return "/sdcard/apps/*.bin listesi.";
        case OGUZ_SHELL_MEDIA: return s->sd_mounted ? "MP3/WAV listede. Enter: çal · Geri: durdur." : "SD kart takılı değil. Kart takıp Yenile'yi seçin.";
        case OGUZ_SHELL_RADIO: return "26 doğrulanmış kanal; /sdcard/oguz/radyo.m3u ek akış verir.";
        case OGUZ_SHELL_NEWS: return s->wifi_connected ? "Enter: seç · İlk satır: RSS yenile." : "Wi-Fi kapalı. Ayarlar > Wi-Fi ile kullanıcı onaylı bağlanın.";
        case OGUZ_SHELL_TOOLS: return "Dosya yöneticisi SD'nin tamamını gösterir; mikrofon/ağ açılmaz.";
        case OGUZ_SHELL_GAMES: return "Enter: başlat/duraklat · WASD: yön · Geri: çık.";
        case OGUZ_SHELL_SETTINGS: return "Sol/Sağ: değiştir · Enter: uygula · Geri: ana ekran.";
    }
    return "";
}

const char *oguz_shell_home_item(uint8_t index) {
    return index < OGUZ_SHELL_HOME_ITEM_COUNT ? HOME_ITEMS[index] : "";
}

const char *oguz_shell_home_detail(uint8_t index) {
    return index < OGUZ_SHELL_HOME_ITEM_COUNT ? HOME_DETAILS[index] : "";
}

const char *oguz_shell_setting_label(uint8_t index) {
    return index < OGUZ_SHELL_SETTINGS_COUNT ? SETTING_LABELS[index] : "";
}

const char *oguz_shell_tool_label(uint8_t index) {
    return index < OGUZ_SHELL_TOOLS_COUNT ? TOOL_LABELS[index] : "";
}
