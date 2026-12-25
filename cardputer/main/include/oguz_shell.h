#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Hardware-independent OğuzDows Cep shell model (pure C11).
 * LVGL + ESP-IDF execute the emitted oguz_shell_action_t commands and push
 * asynchronous results back into this state.
 */
typedef enum {
    OGUZ_THEME_NIGHT = 0,
    OGUZ_THEME_PARCHMENT = 1,
    OGUZ_THEME_COPPER = 2,
    OGUZ_THEME_DARK_NEON,
    OGUZ_THEME_RETRO_AMBER,
    OGUZ_THEME_RETRO_GREEN,
    OGUZ_THEME_CYBER_CYAN,
    OGUZ_THEME_SUNSET,
    OGUZ_THEME_HIGH_CONTRAST,
    OGUZ_THEME_COUNT,
} oguz_shell_theme_t;

typedef enum {
    OGUZ_SHELL_HOME = 0,
    OGUZ_SHELL_MEDIA,
    OGUZ_SHELL_RADIO,
    OGUZ_SHELL_NEWS,
    OGUZ_SHELL_TOOLS,
    OGUZ_SHELL_GAMES,
    OGUZ_SHELL_SETTINGS,
    OGUZ_SHELL_RAM_CLEAN,
    OGUZ_SHELL_MLAUNCHER,
    OGUZ_SHELL_SD_APPS,
} oguz_shell_page_t;

typedef enum {
    OGUZ_SHELL_KEY_NONE = 0,
    OGUZ_SHELL_KEY_LEFT,
    OGUZ_SHELL_KEY_RIGHT,
    OGUZ_SHELL_KEY_UP,
    OGUZ_SHELL_KEY_DOWN,
    OGUZ_SHELL_KEY_ENTER,
    OGUZ_SHELL_KEY_BACK,
    OGUZ_SHELL_KEY_HOME,
    OGUZ_SHELL_KEY_END,
    OGUZ_SHELL_KEY_PAGE_UP,
    OGUZ_SHELL_KEY_PAGE_DOWN,
} oguz_shell_key_t;

typedef enum {
    OGUZ_VIEW_ROOT = 0,
    OGUZ_VIEW_PLAYER,
    OGUZ_VIEW_RECORDER,
    OGUZ_VIEW_WIFI_LIST,
    OGUZ_VIEW_WIFI_PASS,
    OGUZ_VIEW_NOTE_LIST,
    OGUZ_VIEW_NOTE_EDIT,
    OGUZ_VIEW_IMU,
    OGUZ_VIEW_STOPWATCH,
    OGUZ_VIEW_DIAG,
    OGUZ_VIEW_HELP,
    OGUZ_VIEW_CALC,
    OGUZ_VIEW_NEWS_ITEM,
    OGUZ_VIEW_KOPRU,
    OGUZ_VIEW_FILES,          /* rc41: SD dosya yöneticisi */
    OGUZ_VIEW_CONTEXT_HELP,   /* rc41: alt çubuktaki tek "? Nedir?" tuşu */
    OGUZ_VIEW_AI,             /* SD tabanlı çevrimdışı Türkçe asistan */
    OGUZ_VIEW_GAMES_V3,       /* 3.0 Devrim: 7 pixel-art oyun */
    OGUZ_VIEW_BT_NOTIFY,      /* 3.0 Devrim: BLE/Wi-Fi bildirim & arama */
    OGUZ_VIEW_FILESRV,        /* 3.0 Devrim: Wi-Fi acil dosya sunucusu */
} oguz_shell_view_t;

typedef enum {
    OGUZ_ACTION_NONE = 0,
    OGUZ_ACTION_SAVE_PREFS,
    OGUZ_ACTION_BACKLIGHT,
    OGUZ_ACTION_VOLUME,
    OGUZ_ACTION_BEEP,
    OGUZ_ACTION_SD_REFRESH,
    OGUZ_ACTION_MEDIA_PLAY,
    OGUZ_ACTION_MEDIA_PREV,
    OGUZ_ACTION_MEDIA_NEXT,
    OGUZ_ACTION_MEDIA_STOP,
    OGUZ_ACTION_RECORD_TOGGLE,
    OGUZ_ACTION_RADIO_PLAY,
    OGUZ_ACTION_RADIO_STOP,
    OGUZ_ACTION_NEWS_FETCH,
    OGUZ_ACTION_WIFI_SCAN,
    OGUZ_ACTION_WIFI_CONNECT,
    OGUZ_ACTION_WIFI_DISCONNECT,
    OGUZ_ACTION_NTP_SYNC,
    OGUZ_ACTION_NOTE_LIST,
    OGUZ_ACTION_NOTE_NEW,
    OGUZ_ACTION_NOTE_OPEN,
    OGUZ_ACTION_NOTE_SAVE,
    OGUZ_ACTION_DIAG_RUN,
    OGUZ_ACTION_SNAKE_SAVE,
    OGUZ_ACTION_KOPRU_SEND,
    OGUZ_ACTION_KOPRU_ACCEPT,
    OGUZ_ACTION_KOPRU_REJECT,
    OGUZ_ACTION_FILES_OPEN,   /* klasöre gir / dosyayı çal veya incele */
    OGUZ_ACTION_FILES_UP,     /* üst klasör */
} oguz_shell_action_t;

#define OGUZ_SHELL_HOME_ITEM_COUNT 9
#define OGUZ_SHELL_SETTINGS_COUNT 8
#define OGUZ_SHELL_TOOLS_COUNT 11
#define OGUZ_SHELL_MAX_LIST 32
#define OGUZ_SHELL_STATUS_BYTES 48

typedef enum {
    OGUZ_SETTING_THEME = 0,
    OGUZ_SETTING_BRIGHTNESS,
    OGUZ_SETTING_VOLUME,
    OGUZ_SETTING_KEY_SOUND,
    OGUZ_SETTING_WIFI,
    OGUZ_SETTING_NTP,
    OGUZ_SETTING_DIAG,
    OGUZ_SETTING_IDLE,
} oguz_setting_id_t;

typedef enum {
    OGUZ_TOOL_FILES = 0,
    OGUZ_TOOL_CALC = 1,
    OGUZ_TOOL_NOTES,
    OGUZ_TOOL_STOPWATCH,
    OGUZ_TOOL_IMU,
    OGUZ_TOOL_HELP,
    OGUZ_TOOL_KOPRU,
    OGUZ_TOOL_AI,
    OGUZ_TOOL_GAMES_V3,
    OGUZ_TOOL_BT_NOTIFY,
    OGUZ_TOOL_FILESRV,
} oguz_tool_id_t;

typedef struct {
    oguz_shell_page_t page;
    oguz_shell_view_t view;
    oguz_shell_theme_t theme;
    uint8_t home_selection;
    uint8_t cursor;          /* list/settings/tool selection */
    uint8_t scroll;          /* first visible row */
    uint8_t list_count;      /* items available in the current list */
    uint8_t brightness;      /* 10..100 */
    uint16_t idle_timeout_seconds;
    uint8_t volume;          /* 0..100 */
    bool key_sound;
    bool wifi_connected;
    bool sd_mounted;
    bool busy;
    oguz_shell_page_t help_page;   /* "? Nedir?" kapanınca dönülecek yer */
    oguz_shell_view_t help_view;
    uint8_t help_cursor;
    oguz_shell_action_t pending_action;
    bool snake_dirty;
    char status[OGUZ_SHELL_STATUS_BYTES];
} oguz_shell_state_t;

void oguz_shell_init(oguz_shell_state_t *state, oguz_shell_theme_t theme);
void oguz_shell_set_status(oguz_shell_state_t *state, const char *status);
oguz_shell_action_t oguz_shell_take_action(oguz_shell_state_t *state);
bool oguz_shell_handle_key(oguz_shell_state_t *state, oguz_shell_key_t key);
void oguz_shell_enter_page(oguz_shell_state_t *state, oguz_shell_page_t page);
void oguz_shell_open_context_help(oguz_shell_state_t *state);
uint8_t oguz_shell_visible_rows(void);

const char *oguz_shell_theme_name(oguz_shell_theme_t theme);
const char *oguz_shell_page_title(const oguz_shell_state_t *state);
const char *oguz_shell_page_detail(const oguz_shell_state_t *state);
const char *oguz_shell_home_item(uint8_t index);
const char *oguz_shell_home_detail(uint8_t index);
const char *oguz_shell_setting_label(uint8_t index);
const char *oguz_shell_tool_label(uint8_t index);
