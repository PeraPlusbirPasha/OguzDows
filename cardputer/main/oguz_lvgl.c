#include "oguz_lvgl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <time.h>

#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "oguz_kopru.h"
#include "oguz_lcd.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "nvs.h" /* rc59: boot-loop korumasi sayaci */
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "portmacro.h"

#include "oguz_audio.h"
#include "oguz_battery.h"
#include "oguz_boot_art.h" /* rc51: oguz_boot_pixel icin boot_palette/boot_pixels */
#include "oguz_board.h"
#include "oguz_cardputer_adv.h"
#include "oguz_font_tr.h"
#include "oguz_imu.h"
#include "oguz_m3u.h"
/* rc84: oguz_png include kalkti (SD tile yolu yok; poster PNG'leri baska katmandan) */
#include "oguz_radio_catalog.h"
#include "oguz_net.h"
#include "oguz_session.h"
#include "oguz_path.h"
#include "oguz_power.h"
#include "oguz_calc.h"
#include "oguz_storage.h"
#include "oguz_ai.h"
#include "oguz_textbuf.h"
#include "oguz_ui_icons.h"
#include "oguz_games_v3.h"
/* rc84: rc83 AD-Arcade shim/canvas yolu kaldirildi; 6 oyun yerli yazildi */
#include "oguz_posters.h" /* rc78: UNO/Blok const afisler */
#include "oguz_input.h" /* rc78: oguz_input_modifiers (FN/CTRL) */
#include <math.h>
#include "oguz_bt_notify.h"
#include "oguz_fileserver.h"

#define DRAW_LINES 8
#define DRAW_PIXELS (OGUZ_LCD_WIDTH * DRAW_LINES)
#define UI_QUEUE_LEN 8
#define TOAST_MS 2600
#define PREF_FLUSH_MS 1200
#define VISIBLE_ROWS 4
#define EDITOR_COLS 38
#define DIAG_MAX_LINES 22
#define HELP_MAX_LINES 12

static const char *TAG = "oguz_lvgl";
/* LVGL olayı içinde ekranı yeniden kurmak güvenli değildir; tıklama UI
 * görevinde bir sonraki döngüde işlenir. */
static volatile bool s_help_clicked;
static int64_t s_session_since_ms;

typedef struct {
    uint32_t ink, bg, panel, border, metal, accent, text, muted, danger, ok;
} palette_t;

/* Default rc40 theme: olive field, stone tiles, cream engraving and an amber
 * selection, matching the Cardputer ADV reference screen. */
static const palette_t PALETTES[OGUZ_THEME_COUNT] = {
    {0x1a2019, 0x3c4738, 0x4c5747, 0x7f8a70, 0x87927a, 0xe0a23a, 0xece5cc, 0xaeb49b, 0xd05a4a, 0x8fbf72}, /* Oğuz Yeşil */
    {0x2a1c10, 0xf3e9ce, 0xe4d3a8, 0x72522e, 0xc9b184, 0x613d1f, 0x233440, 0x536675, 0xb3261e, 0x2e6b3a}, /* Parşömen */
    {0x120a06, 0x21120b, 0x3a2114, 0xe08a4c, 0x8a5a3a, 0xffb877, 0xfbe9d9, 0xcfa186, 0xff6f61, 0x8ce99a}, /* Bakır */
    {0x05050c, 0x080912, 0x171329, 0x7542ac, 0x3a2f5a, 0x36f9cc, 0xf4f4ff, 0xb2a3cf, 0xff517d, 0x6bffb0}, /* Dark Neon */
    {0x0a0700, 0x100b00, 0x241900, 0x9a6500, 0x6b4a00, 0xffb000, 0xffd580, 0xcba65a, 0xff6655, 0xb8df65}, /* Retro Amber */
    {0x010803, 0x021006, 0x082510, 0x26703a, 0x145a28, 0x39ff70, 0xc0ffd0, 0x7fc992, 0xff6767, 0x72ffa0}, /* Retro Green */
    {0x010a0d, 0x03121a, 0x082b38, 0x167f95, 0x0d5566, 0x00e5ff, 0xd5fbff, 0x82c6d2, 0xff6b7d, 0x6df5ad}, /* Cyber Cyan */
    {0x120812, 0x201020, 0x3d2038, 0xa8546a, 0x6e3a55, 0xffb36b, 0xffe8db, 0xd8a7b4, 0xff7070, 0xa9ed9e}, /* Sunset */
    {0x000000, 0x000000, 0x101010, 0xffffff, 0x808080, 0xffff00, 0xffffff, 0xcccccc, 0xff7575, 0x72ff72}, /* Yüksek Kontrast */
};

typedef enum {
    EV_KEY = 0,
    EV_STATUS,
    EV_NEWS_DONE,
    EV_REFRESH_LISTS,
} ui_event_type_t;

typedef struct {
    ui_event_type_t type;
    oguz_key_output_t key;
    esp_err_t result;
    char status[OGUZ_SHELL_STATUS_BYTES];
} ui_event_t;

typedef struct {
    oguz_shell_state_t shell;
    oguz_preferences_t prefs;
    oguz_file_entry_t audio[OGUZ_STORAGE_MAX_ITEMS];
    uint8_t audio_count;
    /* rc41: araçlar > SD dosya yöneticisi (tüm dosya türleri). */
    oguz_file_entry_t files[OGUZ_STORAGE_MAX_ITEMS];
    uint8_t files_count;
    uint16_t files_offset;
    uint16_t files_total;
    char files_dir[OGUZ_STORAGE_PATH_BYTES];
    oguz_file_entry_t notes[OGUZ_STORAGE_MAX_ITEMS];
    uint8_t note_count;
    oguz_m3u_entry_t radios[OGUZ_M3U_MAX_ENTRIES];
    uint8_t radio_count,radio_custom_count;
    uint8_t radio_cat; /* oguz_radio_cat_t; A/D ile degisir (rc50) */
    bool radio_from_m3u;
    bool news_loading;
    bool news_from_cache;
    /* rc54: ceviri / hava durumu / harita durumu */
    oguz_textbuf_t tr_buf;
    char tr_result[OGUZ_AI_MAX_ANSWER_BYTES + 64u];
    bool tr_busy;
    uint16_t tr_src_idx, tr_dst_idx; /* rc63: 1./2. dil yuvalari */
    bool tr_focus_dst; /* rc63: false=1. dil odakta, true=2. dil odakta */
    oguz_textbuf_t wx_buf;
    char wx_result[512];
    bool wx_busy;
    /* rc57: hava ekrani alanlari (callback metni ayristirir) */
    char wx_city[48];
    char wx_temp[16];
    char wx_cond[96];
    char wx_detail[128];
    uint8_t wx_kind;
    bool wx_has;
    uint8_t wx_source_idx; /* rc63: Fn ile secili kaynak sirasi (0..3) */
    uint8_t wx_source_count;
    uint8_t wx_source_tag; /* 0..3 kaynak etiketi, 255=eski tek kaynak */
    bool wx_stale; /* rc63: TAB sifirlamasindan sonra eski callback yoksayilir */
    bool tr_dirty, wx_dirty; /* rc55: net callback sonucu UI'a isaretli */
    int16_t map_px, map_py;
    int16_t map_lon, map_lat; /* rc56: kure merkezi (derece) — ok tuslari dondurur */
    int16_t map_r; /* rc57: animasyonlu kure yaricapi (px) */
    /* rc57: haber makale govdesi onbellegi */
    char news_body[3072];
    int16_t news_body_idx;
    uint8_t news_body_feed;
    bool news_body_loading;
    bool news_dirty;
    /* rc57: oyun karusel gecisi */
    int16_t game_from;
    int16_t game_dir;
    uint8_t map_zoom; /* 0: tam, 1: 2x, 2: 4x */
    uint8_t map_focus; /* rc55: 0=Dunya, 1..8 gezegen, 9=Ay */
    oguz_ap_info_t aps[OGUZ_NET_MAX_APS];
    uint8_t ap_count;
    oguz_rss_parser_t news;
    oguz_textbuf_t pass_buf;
    oguz_textbuf_t note_buf;
    char note_name[48];
    bool note_modified;
    uint8_t note_top_line;
    char media_path[OGUZ_STORAGE_PATH_BYTES];
    char media_dir[OGUZ_STORAGE_PATH_BYTES];
    int8_t media_index;
    bool game_active;
    char calc_text[96];
    char calc_result[64];
    int64_t sw_accum_us;
    int64_t sw_start_us;
    bool sw_running;
    int64_t sw_laps[3];
    uint8_t sw_lap_count;
    uint8_t text_scroll; /* help / diag top line */
    uint8_t diag_count;
    char diag[DIAG_MAX_LINES][48];
    bool prefs_dirty;
    int64_t prefs_dirty_since_ms;
    int64_t toast_until_ms;
    char toast[OGUZ_SHELL_STATUS_BYTES];
    oguz_imu_sample_t imu;
} app_t;

static lv_display_t *s_disp;
static esp_err_t net_init_hook(void);
static void refresh_sd_lists(void);
static QueueHandle_t s_events;
static app_t s_app;
static int64_t s_last_input_ms;
static int s_pending_station=-1;
/* rc84: FM radyo durumu — klasik alici: 87.5..108.0 MHz, 0.1 adim */
static int16_t s_fm_freq10 = -1;
static bool s_fm_scan;
static int64_t s_fm_scan_last_ms;
static int16_t s_fm_scan_from = -1;
static bool session_gate(oguz_session_kind_t kind); /* rc84: FM bildirimi (tanimi asagida) */
static void refresh_live(void);
static int fm_total(void); /* rc84: FM yardimcilari refresh_radio_tv'den once bildirilir */
static int fm_index_at_freq(int f10);
static void fm_ensure_tuned(void);
static bool fm_is_playing_idx(int idx, const oguz_audio_status_t *au);
static void mark_prefs_dirty(void);
static uint16_t s_charts_seen; /* rc80: top-liste yenileme sayaci */
static int64_t s_station_deadline;
static lv_obj_t *s_idle_overlay;
static lv_obj_t *s_idle_clock;
/* The completed feed is ~5 KiB. Copying it through a task-stack temporary
 * overflowed the 12 KiB UI stack on the no-PSRAM board, so one mutex-protected
 * static buffer hands it over without a stack copy. */
static SemaphoreHandle_t s_news_mutex;
static oguz_rss_parser_t s_pending_news_storage;
static bool s_pending_news_valid;
static bool s_news_ready;
static esp_err_t s_news_result;

static char s_pass_storage[OGUZ_PASS_BYTES];
static char s_note_storage[OGUZ_NOTE_MAX_BYTES + 1];

/* Persistent widget references; screens are rebuilt only on structural change. */
static struct {
    lv_obj_t *bar;
    lv_obj_t *help_key;
    lv_obj_t *help_label;
    lv_obj_t *logo;
    lv_obj_t *ver;
    lv_obj_t *date;
    lv_obj_t *time;
    lv_obj_t *caps;
    lv_obj_t *wifi[4];
    lv_obj_t *sd;
    lv_obj_t *rec;
    lv_obj_t *bat_box;
    lv_obj_t *bat_fill;
    lv_obj_t *bat_txt;
    lv_obj_t *body;
    lv_obj_t *footer;
    lv_obj_t *footer_keys;
    lv_obj_t *heading;
    lv_obj_t *count;
    lv_obj_t *row_bg[VISIBLE_ROWS];
    lv_obj_t *row_lbl[VISIBLE_ROWS];
    lv_obj_t *detail;
    lv_obj_t *tiles[OGUZ_SHELL_HOME_ITEM_COUNT];
    lv_obj_t *tile_lbl[OGUZ_SHELL_HOME_ITEM_COUNT];
    lv_obj_t *big;
    lv_obj_t *sub;
    lv_obj_t *bar_prog;
    lv_obj_t *lines[6];
    lv_obj_t *canvas;
    lv_obj_t *article;
} w;

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    snprintf(dst, cap, "%.*s", (int)cap - 1, src);
}

static const palette_t *pal(void) {
    const uint8_t t = (uint8_t)s_app.shell.theme;
    return &PALETTES[t < OGUZ_THEME_COUNT ? t : 0];
}

static int64_t now_ms(void) {
    return esp_timer_get_time() / 1000;
}

/* --------------------------------------------------------------------------
 * Display plumbing
 * -------------------------------------------------------------------------- */
/* rc51: oguz_scene.c silinirken birlikte giden boot-art yardimcisi geri tasindi
 * (boot ekranindaki 240x135 branding cizimi bunu kullanir). */
static uint32_t oguz_boot_pixel(int x,int y){if(x<0||x>=240||y<0||y>=134)return 0x0b101b;return boot_palette[boot_pixels[(y/2)*120+x/2]];}
static esp_err_t lcd_draw_sync(int x1,int y1,int x2,int y2,const void *pixels) {
    return oguz_lcd_draw(x1,y1,x2,y2,pixels);
}
static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *pixels) {
    /* ST7789 consumes big-endian RGB565; LVGL's native buffer is little-endian. */
    lv_draw_sw_rgb565_swap(pixels,(uint32_t)lv_area_get_size(area));
    esp_err_t err=lcd_draw_sync(area->x1,area->y1,area->x2+1,area->y2+1,pixels);
    if (err!=ESP_OK) ESP_LOGE(TAG,"LCD flush: %s",esp_err_to_name(err));
    lv_display_flush_ready(disp); /* only UI task touches LVGL, never SPI ISR */
}

static void tick_cb(void *arg) {
    (void)arg;
    lv_tick_inc(2);
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int wdt, int hgt, uint32_t bg, uint32_t border, int bw, int radius) {
    /* rc41 hafif tema: yalnız logo daireleri yuvarlak kalır; küçük köşe
     * yarıçapları düzleştirilir, sıfır kenarlıkta gereksiz stil yazımı
     * atlanır. Her yeniden çizimde daha az LVGL stili ve hesabı. */
    if (radius > 0 && radius != LV_RADIUS_CIRCLE) radius = 0;
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, wdt, hgt);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, bw, 0);
    if (bw) lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
    return o;
}

static lv_obj_t *label(lv_obj_t *parent, int x, int y, int wdt, const char *txt, uint32_t color) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, &oguz_font_tr_14, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_pad_all(l, 0, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_size(l, wdt, 16);
    lv_label_set_text(l, txt ? txt : "");
    return l;
}

static lv_obj_t *small_label(lv_obj_t *parent,int x,int y,int width,const char *txt,uint32_t color) {
    lv_obj_t *o=label(parent,x,y,width,txt,color);
    lv_obj_set_style_text_font(o,&oguz_font_tr_10,0);
    lv_obj_set_height(o,12);
    return o;
}
static char s_footer_hint[128];
static void set_label(lv_obj_t *l, const char *txt) {
    if (!l) return;
    const char *text = txt ? txt : "";
    const char *old = lv_label_get_text(l);
    /* Live screens refresh at 10 Hz; skip the copy/invalidate when the text
     * is unchanged, otherwise every tick dirties the whole label area. */
    if (old && strcmp(old, text) == 0) return;
    lv_label_set_text(l, text);
}
static void set_footer(const char *text) {
    /* rc41: alt çubukta tek tuş var; eski çoklu tuş efsaneleri yalnızca
     * tanılama için saklanır, ekrana basılmaz. Toast/session refresh_chrome
     * tarafından gösterilir. */
    copy_str(s_footer_hint, sizeof(s_footer_hint), text ? text : "");
}

static void show_toast(const char *msg) {
    if (!msg || !msg[0]) return;
    copy_str(s_app.toast, sizeof(s_app.toast), msg);
    s_app.toast_until_ms = now_ms() + TOAST_MS;
    oguz_shell_set_status(&s_app.shell, msg);
}

/* --------------------------------------------------------------------------
 * Top status bar + footer
 * -------------------------------------------------------------------------- */
static uint32_t shade(uint32_t color, unsigned num, unsigned den) {
    const uint32_t r = ((color >> 16) & 0xffu) * num / den;
    const uint32_t g = ((color >> 8) & 0xffu) * num / den;
    const uint32_t b = (color & 0xffu) * num / den;
    return (r << 16) | (g << 8) | b;
}

static void help_key_cb(lv_event_t *e) {
    (void)e;
    s_help_clicked = true;
}


static void build_chrome(void) {
    const palette_t *c = pal();
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    memset(&w, 0, sizeof(w));
    lv_obj_set_style_bg_color(scr, lv_color_hex(c->ink), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(scr, &oguz_font_tr_14, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* rc41: sade çerçeve. Üst panel üç bölge, alt panel tek tuş. */
    box(scr, 0, 0, 240, 135, c->ink, c->ink, 0, 0);
    w.bar = box(scr, 3, 3, 234, 20, c->bg, c->border, 1, 0);
    box(scr, 3, 23, 234, 1, c->metal, c->metal, 0, 0);

    /* SOL: orantılı küçültülmüş ay-yıldız logo + OĞUZDOWS. */
    box(w.bar, 4, 6, 8, 8, c->accent, c->accent, 0, LV_RADIUS_CIRCLE);
    box(w.bar, 6, 5, 7, 7, c->bg, c->bg, 0, LV_RADIUS_CIRCLE);
    box(w.bar, 13, 8, 2, 2, c->accent, c->accent, 0, LV_RADIUS_CIRCLE);
    w.logo = small_label(w.bar, 17, 5, 52, "OĞUZDOWS", c->text);

    /* ORTA: 234px çubuğun tam ortası (69 + 48 = 117px). */
    w.date = small_label(w.bar, 69, 5, 96, "--.--.-- --:--", c->text);
    lv_obj_set_style_text_align(w.date, LV_TEXT_ALIGN_CENTER, 0);

    /* SAĞ: SD kart, Wi-Fi, pil. Simgeler her zaman görünür; kapalıyken soluk. */
    w.sd = box(w.bar, 168, 6, 8, 9, c->muted, c->muted, 0, 1);
    box(w.sd, 5, 0, 3, 2, c->bg, c->bg, 0, 0);
    for (int i = 0; i < 4; ++i) {
        w.wifi[i] = box(w.bar, 182 + i * 4, 13 - (i + 1) * 2, 3, (i + 1) * 2,
                        c->muted, c->muted, 0, 0);
    }
    w.bat_box = box(w.bar, 210, 6, 16, 9, c->bg, c->muted, 1, 1);
    lv_obj_set_style_bg_opa(w.bat_box, LV_OPA_TRANSP, 0);
    box(w.bar, 226, 8, 2, 5, c->muted, c->muted, 0, 0);
    w.bat_fill = box(w.bar, 212, 8, 12, 5, c->ok, c->ok, 0, 0);

    /* ALT: yalnızca "? Nedir?" tuşu + geçici durum/toast metni. */
    box(scr, 3, 110, 234, 1, c->metal, c->metal, 0, 0);
    box(scr, 3, 111, 234, 21, c->ink, c->ink, 0, 0);
    w.help_key = box(scr, 6, 114, 52, 15, c->panel, c->border, 1, 3);
    w.help_label = small_label(w.help_key, 7, 1, 44, "? Nedir?", c->accent);
    lv_obj_add_flag(w.help_key, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(w.help_key, help_key_cb, LV_EVENT_CLICKED, NULL);
    w.footer = small_label(scr, 64, 116, 170, "", c->text);

    const bool game_full = s_app.shell.page == OGUZ_SHELL_GAMES && s_app.game_active;
    if (game_full) {
        lv_obj_add_flag(w.help_key, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(w.footer, LV_OBJ_FLAG_HIDDEN);
    }
    w.body = box(scr, game_full ? 0 : 3, 24, game_full ? 240 : 234,
                 game_full ? 108 : 86, c->bg, c->bg, 0, 0);
    lv_obj_set_style_bg_opa(w.body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(w.body, 0, 0);
}

static void refresh_chrome(void) {
    const palette_t *c = pal();
    set_label(w.logo, "OĞUZDOWS");

    oguz_net_status_t net;
    oguz_net_get_status(&net);
    s_app.shell.wifi_connected = net.wifi == OGUZ_WIFI_CONNECTED;
    /* Köprü artık Wi-Fi bağlanır bağlanmaz açılmıyor: yalnızca Araçlar >
     * Köprü ekranındayken, kullanıcı istediğinde başlar. TLS sunucusu radyo,
     * RSS ve SD ile aynı anda heap yiyordu. */
    if (net.clock_synced) {
        time_t now = time(NULL);
        struct tm tmv;
        localtime_r(&now, &tmv);
        /* ESP-IDF -Werror=format-truncation: tm alanları int'tir; işaretsiz
         * ve sınırlanmış değerlerle en uzun çıktı 19 bayt + NUL olur. */
        char stamp[32];
        const unsigned day = (unsigned)(tmv.tm_mday < 1 || tmv.tm_mday > 31 ? 0 : tmv.tm_mday);
        const unsigned month = (unsigned)(tmv.tm_mon < 0 || tmv.tm_mon > 11 ? 0 : tmv.tm_mon + 1);
        const unsigned year = (unsigned)(tmv.tm_year + 1900 < 0 || tmv.tm_year + 1900 > 9999
                                         ? 0 : tmv.tm_year + 1900);
        const unsigned hour = (unsigned)(tmv.tm_hour < 0 || tmv.tm_hour > 23 ? 0 : tmv.tm_hour);
        const unsigned minute = (unsigned)(tmv.tm_min < 0 || tmv.tm_min > 59 ? 0 : tmv.tm_min);
        snprintf(stamp, sizeof(stamp), "%02u.%02u.%02u %02u:%02u",
                 day, month, year % 100u, hour, minute);
        set_label(w.date, stamp);
    } else {
        set_label(w.date, "--.--.-- --:--");
    }

    const int bars = oguz_wifi_bars(net.rssi, s_app.shell.wifi_connected);
    for (int i = 0; i < 4; ++i) {
        lv_obj_set_style_bg_color(w.wifi[i],
            lv_color_hex(i < bars ? (i == 3 && net.rssi < -55 ? c->text : c->accent) : c->muted), 0);
    }
    if (w.sd) {
        lv_obj_set_style_bg_color(w.sd,
            lv_color_hex(oguz_storage_is_mounted() ? c->ok : c->muted), 0);
    }

    oguz_power_status_t pwr;
    if (oguz_power_read(&pwr) == ESP_OK && pwr.plausible) {
        const uint32_t col = pwr.low ? c->danger : (pwr.percent < 35 ? c->accent : c->ok);
        const int width = 1 + (int)((uint32_t)pwr.percent * 11u / 100u);
        lv_obj_set_size(w.bat_fill, width, 5);
        lv_obj_set_style_bg_color(w.bat_fill, lv_color_hex(col), 0);
        lv_obj_remove_flag(w.bat_fill, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(w.bat_fill, LV_OBJ_FLAG_HIDDEN);
    }

    const bool toast = s_app.toast[0] && now_ms() < s_app.toast_until_ms;
    const oguz_session_kind_t active = oguz_session_current();
    set_label(w.footer, toast ? s_app.toast
                              : (active == OGUZ_SESSION_NONE ? ""
                                                             : oguz_session_name(active)));
    lv_obj_set_style_text_color(w.footer, lv_color_hex(toast ? c->accent : c->muted), 0);
}

/* --------------------------------------------------------------------------
 * List data providers
 * -------------------------------------------------------------------------- */


static const char *TOOL_HINTS[OGUZ_SHELL_TOOLS_COUNT] = {
    "SD kartın içindeki her klasör ve dosya · Enter: aç/çal.",
    "İşlem yaz · Enter: hesapla · Sol: temizle.",
    "SD /oguz/notlar altında UTF-8 .txt düzenle.",
    "Enter: başlat/dur · Sağ: tur/sıfırla.",
    "Söz yaz, Enter: sor · çeviri/sözlük (çevrimdışı yedek).", /* rc82: ipuclari Araclar etiketleriyle hizalandi */
    "Fn kapalı; WASD ve Ctrl ile gezinme.",
    "Yalnız bu ekranda açılır; kapanınca TLS uç noktası kapanır.",
    "Navigasyon: SD tile harita · ENTER yakın · BS uzak · / ara · s kaydet · l yerlerim.",
    "Şehir hava durumu · Enter: yenile.",
    "OğuzKöprü yoksa tarayıcıdan SD yükle/indir/sil.",
};

static void fmt_size(uint32_t bytes, char *out, size_t cap) {
    if (bytes >= 1024u * 1024u) snprintf(out, cap, "%lu.%lu MB", (unsigned long)(bytes >> 20),
                                         (unsigned long)(((bytes >> 10) & 1023u) * 10u / 1024u));
    else snprintf(out, cap, "%lu KB", (unsigned long)((bytes + 1023u) >> 10));
}

static size_t radio_filtered_count(void);
static const oguz_radio_preset_t *radio_filtered_preset(size_t filtered_index);
static int radio_filtered_global_index(size_t filtered_index);
static const oguz_m3u_entry_t *radio_filtered_station(size_t filtered_index);

static uint8_t current_list_total(void) {
    const oguz_shell_state_t *s = &s_app.shell;
    if (s->view == OGUZ_VIEW_WIFI_LIST) return (uint8_t)(1u + s_app.ap_count);
    if (s->view == OGUZ_VIEW_NOTE_LIST) return (uint8_t)(1u + s_app.note_count);
    if (s->view == OGUZ_VIEW_FILES) {
        const size_t prev_row = s_app.files_offset > 0 ? 1u : 0u;
        const size_t next_row = ((size_t)s_app.files_offset + s_app.files_count < (size_t)s_app.files_total) ? 1u : 0u;
        return (uint8_t)(2u + s_app.files_count + prev_row + next_row);
    }
    switch (s->page) {
        case OGUZ_SHELL_MEDIA: return (uint8_t)(2u + s_app.audio_count);
        case OGUZ_SHELL_RADIO: return s_app.radio_from_m3u ? (uint8_t)(2u + radio_filtered_count()) : 3;
        case OGUZ_SHELL_NEWS: return (uint8_t)(1u + s_app.news.count);
        case OGUZ_SHELL_TOOLS: return OGUZ_SHELL_TOOLS_COUNT;
        case OGUZ_SHELL_SETTINGS: return OGUZ_SHELL_SETTINGS_COUNT;
        default: return 0;
    }
}

static void sync_list_count(void) {
    s_app.shell.list_count = current_list_total();
}

static const oguz_m3u_entry_t *radio_station_at(unsigned index){
    const size_t total = oguz_radio_total_count();
    const oguz_radio_preset_t *p = (index < total) ? oguz_radio_entry(index) : NULL;
    if (p) return &p->stream;
    index -= (unsigned)total;
    return index < s_app.radio_custom_count ? &s_app.radios[index] : NULL;
}

/* rc50 kategori filtresi: Tümü görünümünde global sıra korunur; kategori
 * görünümünde yalnız o kategorideki yerleşik özel kayıtlar listelenir. */
static size_t radio_filtered_count(void) {
    if (!s_app.radio_from_m3u) return 0;
    if (s_app.radio_cat == OGUZ_RADIO_CAT_ALL) return s_app.radio_count;
    return oguz_radio_count_by_category((oguz_radio_cat_t)s_app.radio_cat);
}

static const oguz_radio_preset_t *radio_filtered_preset(size_t filtered_index) {
    if (s_app.radio_cat == OGUZ_RADIO_CAT_ALL) {
        return filtered_index < OGUZ_RADIO_PRESET_COUNT
                   ? oguz_radio_preset(filtered_index) : NULL;
    }
    return oguz_radio_preset_by_category((oguz_radio_cat_t)s_app.radio_cat, filtered_index);
}

static int radio_filtered_global_index(size_t filtered_index) {
    const oguz_radio_preset_t *preset = radio_filtered_preset(filtered_index);
    if (preset) {
        const size_t total = oguz_radio_total_count();
        for (size_t i = 0; i < total; ++i) {
            if (oguz_radio_entry(i) == preset) return (int)i;
        }
    }
    /* Tümü görünümünde filtrelenmemiş kayıtlar (özel JSON/M3U) kimliğini korur. */
    return (int)filtered_index;
}

static const oguz_m3u_entry_t *radio_filtered_station(size_t filtered_index) {
    return radio_station_at((unsigned)radio_filtered_global_index(filtered_index));
}

static void list_row_text(uint8_t index, char *out, size_t cap) {
    const oguz_shell_state_t *s = &s_app.shell;
    out[0] = '\0';
    if (s->view == OGUZ_VIEW_WIFI_LIST) {
        if (index == 0) copy_str(out, cap, "[Ağları yeniden tara]");
        else if (index - 1u < s_app.ap_count) {
            const oguz_ap_info_t *ap = &s_app.aps[index - 1u];
            const char *name = ap->ssid[0] ? ap->ssid : "<Gizli Ağ>"; /* rc77 */
            snprintf(out, cap, "%s %.*s (%d)", ap->secure ? "[kilit]" : "[açık] ", (int)cap - 20, name, ap->rssi);
        }
        return;
    }
    if (s->view == OGUZ_VIEW_NOTE_LIST) {
        if (index == 0) copy_str(out,cap,s_app.note_modified?"Taslağa devam et":"+ Yeni not / RAM taslak");
        else if (index - 1u < s_app.note_count) copy_str(out, cap, s_app.notes[index - 1u].name);
        return;
    }
    if (s->view == OGUZ_VIEW_FILES) {
        const size_t prev_row = s_app.files_offset > 0 ? 1u : 0u;
        const size_t next_row = ((size_t)s_app.files_offset + s_app.files_count < (size_t)s_app.files_total) ? 1u : 0u;
        if (index == 0) copy_str(out, cap, "[SD kartı yenile / tak]");
        else if (index == 1) copy_str(out, cap, "[.. Üst klasör]");
        else if (index - 2u < s_app.files_count) {
            const oguz_file_entry_t *e = &s_app.files[index - 2u];
            if (e->is_dir) snprintf(out, cap, "<%s>", e->name);
            else {
                char sz[16]; fmt_size(e->size_bytes, sz, sizeof(sz));
                snprintf(out, cap, "%s  %s", e->name, sz);
            }
        } else if (prev_row && index == 2u + s_app.files_count) {
            copy_str(out, cap, "[< Önceki sayfa]");
        } else if (next_row && index == 2u + s_app.files_count + prev_row) {
            copy_str(out, cap, "[Sonraki sayfa >]");
        }
        return;
    }
    switch (s->page) {
        case OGUZ_SHELL_MEDIA:
            if (index == 0) copy_str(out, cap, "[SD kartı yenile]");
            else if (index == 1) copy_str(out, cap, "[Mikrofon kaydı...]");
            else if (index - 2u < s_app.audio_count) {
                const oguz_file_entry_t *e = &s_app.audio[index - 2u];
                if (e->is_dir) snprintf(out, cap, "[%s] %s", e->name[0]=='.' ? ".." : "K", e->name);
                else copy_str(out, cap, e->name);
            }
            break;
        case OGUZ_SHELL_RADIO:
            if (index == 0) copy_str(out, cap, "[SD radyo listesini yenile]");
            else if (index == 1) copy_str(out, cap, "[Yayını durdur]");
            else if (index - 2u < radio_filtered_count()) {
                const oguz_m3u_entry_t *st = radio_filtered_station(index - 2u);
                copy_str(out, cap, st ? st->name : "");
            }
            break;
        case OGUZ_SHELL_NEWS:
            if (index == 0) snprintf(out, cap, "[%s · yenile]", oguz_net_news_source_name(s_app.prefs.last_news_feed));
            else if (index - 1u < s_app.news.count) copy_str(out, cap, s_app.news.items[index - 1u].title);
            break;
        case OGUZ_SHELL_TOOLS:
            copy_str(out, cap, oguz_shell_tool_label(index));
            break;
        case OGUZ_SHELL_SETTINGS: {
            const char *name = oguz_shell_setting_label(index);
            char val[28] = "";
            switch (index) {
                case OGUZ_SETTING_IDLE: snprintf(val, sizeof(val), "%u sn", s->idle_timeout_seconds); break;
                case OGUZ_SETTING_THEME: copy_str(val, sizeof(val), oguz_shell_theme_name(s->theme)); break;
                case OGUZ_SETTING_BRIGHTNESS: snprintf(val, sizeof(val), "%u%%", s->brightness); break;
                case OGUZ_SETTING_VOLUME: snprintf(val, sizeof(val), "%u%%", s->volume); break;
                case OGUZ_SETTING_KEY_SOUND: copy_str(val, sizeof(val), s->key_sound ? "Açık" : "Kapalı"); break;
                case OGUZ_SETTING_WIFI:
                    if (s->wifi_connected) {
                        oguz_net_status_t n; oguz_net_get_status(&n);
                        snprintf(val, sizeof(val), "Bağlı: %.12s", n.connected_ssid);
                    } else {oguz_net_status_t n;oguz_net_get_status(&n);copy_str(val,sizeof(val),n.wifi==OGUZ_WIFI_CONNECTING?"Bağlanıyor...":n.wifi==OGUZ_WIFI_FAILED?"Hata; tekrar seç":"Seç...");}
                    break;
                case OGUZ_SETTING_NTP: copy_str(val, sizeof(val), "UTC+3"); break;
                default: break;
            }
            if (val[0]) snprintf(out, cap, "%.*s: %.*s", (int)(cap / 2u), name, (int)(cap / 2u) - 4, val);
            else copy_str(out, cap, name);
            break;
        }
        default:
            break;
    }
}

static void list_detail_text(uint8_t index, char *out, size_t cap) {
    const oguz_shell_state_t *s = &s_app.shell;
    out[0] = '\0';
    if (s->view == OGUZ_VIEW_WIFI_LIST) {
        if (index == 0) copy_str(out, cap, "Enter: çevredeki ağları tara (yalnız istekle).");
        else if (index - 1u < s_app.ap_count) {
            const oguz_ap_info_t *ap = &s_app.aps[index - 1u];
            snprintf(out, cap, "%d dBm · 2.4 GHz · Parola RAM'de kalır.", ap->rssi);
        }
        return;
    }
    if (s->view == OGUZ_VIEW_FILES) {
        if (index == 0) {
            snprintf(out, cap, "%s · kartı takıp Enter", oguz_storage_last_error_text());
        } else if (index == 1) {
            copy_str(out, cap, "Sol veya Enter: bir klasör yukarı çık.");
        } else if (index - 2u < s_app.files_count) {
            const oguz_file_entry_t *e = &s_app.files[index - 2u];
            if (e->is_dir) {
                snprintf(out, cap, "Klasör · Toplam %u öğe · %u-%u",
                         (unsigned)s_app.files_total,
                         (unsigned)(s_app.files_total ? s_app.files_offset + 1u : 0u),
                         (unsigned)(s_app.files_offset + s_app.files_count));
            } else {
                oguz_media_probe_t probe;
                char sz[16]; fmt_size(e->size_bytes, sz, sizeof(sz));
                const esp_err_t perr = oguz_storage_probe_media(e->path, &probe);
                if (perr == ESP_OK && probe.playable) {
                    snprintf(out, cap, "%s · Enter: ÇAL", probe.note);
                } else if (perr == ESP_OK) {
                    snprintf(out, cap, "%s · %s", sz, probe.note);
                } else {
                    snprintf(out, cap, "%s · okunamadı; SD'yi yenileyin", sz);
                }
            }
        } else {
            copy_str(out, cap, "Kart boş veya takılı değil · Enter: yenile");
        }
        return;
    }
    if (s->view == OGUZ_VIEW_NOTE_LIST) {
        if (index == 0) copy_str(out, cap, "Klavye: yaz · Enter: yeni satır · SD varsa kaydet.");
        else if (index - 1u < s_app.note_count) {
            char sz[16]; fmt_size(s_app.notes[index - 1u].size_bytes, sz, sizeof(sz));
            snprintf(out, cap, "%s · Enter: aç ve düzenle", sz);
        }
        return;
    }
    switch (s->page) {
        case OGUZ_SHELL_MEDIA:
            if (index == 1) copy_str(out, cap, "Mikrofon yalnız açık onayla 16 kHz WAV kaydeder.");
            else if (index >= 2 && index - 2u < s_app.audio_count) {
                const oguz_file_entry_t *e = &s_app.audio[index - 2u];
                if (e->is_dir) copy_str(out, cap, e->name[0]=='.' ? "Üst klasör · Enter: çık"
                                                                  : "Klasör · Enter: aç");
                else {
                    char sz[16]; fmt_size(e->size_bytes, sz, sizeof(sz));
                    snprintf(out, cap, "%s · Enter: çal", sz);
                }
            } else snprintf(out, cap, "%s · %s",
                            s_app.shell.sd_mounted ? "MP3/WAV dosyası yok" : "SD görünmüyor",
                            s_app.shell.sd_mounted ? oguz_shell_page_detail(s)
                                                   : oguz_storage_last_error_text());
            break;
        case OGUZ_SHELL_RADIO:
            if (index == 1) {
                copy_str(out, cap, "A/D kategori değiştir · ENTER kanalı çalar.");
            } else if (index >= 2) {
                const oguz_radio_preset_t *preset = radio_filtered_preset(index - 2u);
                if (preset) snprintf(out, cap, "%s · %u kbps · %s · Enter: çal", preset->genre, preset->kbps,
                                     preset->codec == OGUZ_RADIO_CODEC_AAC ? "AAC-LC" : "MP3");
                else snprintf(out, cap, "%s (%u kanal) · Enter: seç",
                              oguz_radio_category_name((oguz_radio_cat_t)s_app.radio_cat),
                              (unsigned)radio_filtered_count());
            }
            break;
        case OGUZ_SHELL_NEWS:
            if (index == 0) copy_str(out, cap, s_app.news.channel_title[0] ? s_app.news.channel_title : "Başlık, tarih ve kısa özet · Sol/Sağ: kaynak");
            else if (index - 1u < s_app.news.count) {
                snprintf(out, cap, "%s · Enter: özeti oku", s_app.news.items[index - 1u].date);
            }
            break;
        case OGUZ_SHELL_TOOLS:
            if (index < OGUZ_SHELL_TOOLS_COUNT) copy_str(out, cap, TOOL_HINTS[index]);
            break;
        case OGUZ_SHELL_SETTINGS:
            if(index==OGUZ_SETTING_WIFI){oguz_net_status_t n;oguz_net_get_status(&n);snprintf(out,cap,"%s",n.message[0]?n.message:"Enter: 2.4 GHz ağ seç");}
            else if (index == OGUZ_SETTING_NTP) copy_str(out, cap, "Enter: pool.ntp.org ile saati eşitle.");
            else if (index == OGUZ_SETTING_DIAG) copy_str(out, cap, "Enter: donanım ve bellek öz-testini çalıştır.");
            else copy_str(out, cap, "Sol/Sağ: değiştir · NVS'ye otomatik kaydedilir.");
            break;
        default:
            break;
    }
}

/* --------------------------------------------------------------------------
 * Custom draw callbacks (zero extra framebuffer RAM)
 * -------------------------------------------------------------------------- */
/* rc59: guvenli acilis bayragi (NVS boot sayaci >=3 ise animasyonlar kapali) */
static bool s_safe_boot;
static int64_t s_ui_start_ms;
static bool s_boot_cleared;
/* rc59: tuval kenarindan tasan (kirpilan) cizimlerde yuvarlak-kose maske yolunu
 * kullanma. LVGL partial-render'da tasmis radius'lu dikdortgenlerin korner
 * maske hesabi draw-buffer disina yazabiliyor; draw_game_poster bunu 0'a indirir. */
static int s_rad_cap = 99;

static void fill_rect(lv_layer_t *layer, int x1, int y1, int x2, int y2, uint32_t color, int radius) {
    if (x2 < x1 || y2 < y1) return; /* rc59: ters alan savunmasi */
    if (radius > s_rad_cap) radius = s_rad_cap;
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(color);
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = radius;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &dsc, &a);
}

static oguz_pacman_t s_v3_pac;
static union {
    oguz_doom_t doom;
    oguz_solitaire_t sol;
    oguz_okey_t okey;
    oguz_mines_t mines;
    oguz_pinball_t pin;
    oguz_angry_t angry;
    oguz_race_t race;
    oguz_uno_t uno;    /* rc78 */
    oguz_blok_t blok;  /* rc78: en buyuk uyelik (~6.5K) — union boyutunu belirler */
    oguz_dino_t dino;       /* rc84 */
    oguz_flap_t flap;       /* rc84 */
    oguz_breakout_t brk;    /* rc84 */
    oguz_maze_t maze;       /* rc84 */
    oguz_stack_t stack;     /* rc84 */
    oguz_snake_t snake;     /* rc84 */
} s_v3_u;
static int8_t s_v3_active_game = -1;
static bool s_filesrv_ap_mode = true;
/* rc78: oyun katmani durumlari (sureler, pinball BEST/yay, blok basili-tus zamanlari) */
static uint32_t s_pin_best;
static uint16_t s_dino_best, s_flap_best, s_brk_best, s_maze_best, s_stack_best, s_snake_best; /* rc84 */
static int64_t s_pin_enter_ms;
static int64_t s_sol_start_ms;
static int64_t s_okey_turn_start_ms;
static int64_t s_okey_last_bot_ms;
static uint8_t s_okey_prev_turn;
static int64_t s_uno_deadline_ms;
static int64_t s_uno_last_bot_ms;
static uint8_t s_uno_last_current = 255;
static uint8_t s_uno_last_state = 255;
static int64_t s_timer_inv_ms;
static int64_t s_blok_last_tick;
static bool s_blok_has_save;
static int64_t s_blok_key_ms[11]; /* bit pozisyonu -> son tus olayi (tekrar dahil) */
/* rc79: Blok yukleme ekrani durumu (kurulum asil is tick'te yapilir) */
static int64_t s_blok_load_start_ms;
static uint8_t s_blok_load_pending; /* 0 yok, 1 SD yukle, 2 yeni dunya */
static uint32_t s_blok_load_seed;
static char s_filesrv_token[24] = "";
static char s_filesrv_ap_pass[24] = "";

static void bt_notify_tone_cb(oguz_notif_tone_t tone, void *ctx) {
    (void)ctx;
    uint16_t freq = 1400, dur = 60;
    uint8_t reps = 1;
    oguz_notif_tone_params(tone, &freq, &dur, &reps);
    (void)oguz_audio_beep(freq, dur);
}
/* rc52: oyun mantıgı sfx kodu yazar, burada oguz_audio_beep ile calınır. */
static void v3_sfx_play(uint8_t sfx, uint8_t aux) {
    switch ((oguz_sfx_t)sfx) {
        case OGUZ_SFX_SHOOT:    (void)oguz_audio_beep(920, 45); break;
        case OGUZ_SFX_MG:       (void)oguz_audio_beep(720, 30); break;
        case OGUZ_SFX_FLAME:    (void)oguz_audio_beep(190, 130); break;
        case OGUZ_SFX_MISSILE:  (void)oguz_audio_beep(320, 160); break;
        case OGUZ_SFX_EMPTY:    (void)oguz_audio_beep(260, 60); break;
        case OGUZ_SFX_EVIL_HIT: (void)oguz_audio_beep(520, 50); break;
        case OGUZ_SFX_EVIL_DIE: (void)oguz_audio_beep(210, 180); break;
        case OGUZ_SFX_HURT:     (void)oguz_audio_beep(150, 120); break;
        case OGUZ_SFX_PICKUP:   (void)oguz_audio_beep(1250, 80); break;
        case OGUZ_SFX_EXPLOSION:(void)oguz_audio_beep(85, 320); break;
        case OGUZ_SFX_WAKA:     (void)oguz_audio_beep(aux ? 620 : 840, 40); break;
        case OGUZ_SFX_POWER:    (void)oguz_audio_beep(600, 150); break;
        case OGUZ_SFX_GHOST_EAT:(void)oguz_audio_beep(1050, 120); break;
        case OGUZ_SFX_DEATH:    (void)oguz_audio_beep(125, 300); break;
        case OGUZ_SFX_WIN:      (void)oguz_audio_beep(880, 110); (void)oguz_audio_beep(1320, 180); break;
        case OGUZ_SFX_LAUNCH:   (void)oguz_audio_beep(500, 80); break;
        case OGUZ_SFX_DASH:     (void)oguz_audio_beep(950, 100); break;
        case OGUZ_SFX_SPLIT:    (void)oguz_audio_beep(1150, 80); break;
        case OGUZ_SFX_BUMP:     (void)oguz_audio_beep((uint16_t)(700u + (unsigned)aux * 60u), 60); break;
        case OGUZ_SFX_FLIP:     (void)oguz_audio_beep(620, 30); break;
        case OGUZ_SFX_CRASH:    (void)oguz_audio_beep(115, 260); break;
        case OGUZ_SFX_OVERTAKE: (void)oguz_audio_beep(1040, 70); break;
        case OGUZ_SFX_ENGINE:   (void)oguz_audio_beep((uint16_t)(55u + (unsigned)aux * 2u), 45); break;
        case OGUZ_SFX_CLICK:
        default:                (void)oguz_audio_beep(1000, 25); break;
    }
}

static void v3_sfx_drain(void) {
    uint8_t *sf = NULL;
    uint8_t *sa = NULL;
    switch (s_v3_active_game) {
        case OGUZ_V3_GAME_PACMAN:     sf = &s_v3_pac.sfx;          sa = &s_v3_pac.sfx_aux; break;
        case OGUZ_V3_GAME_DOOM:       sf = &s_v3_u.doom.sfx;       sa = &s_v3_u.doom.sfx_aux; break;
        case OGUZ_V3_GAME_SOLITAIRE:  sf = &s_v3_u.sol.sfx;        sa = &s_v3_u.sol.sfx_aux; break;
        case OGUZ_V3_GAME_OKEY:       sf = &s_v3_u.okey.sfx;       sa = &s_v3_u.okey.sfx_aux; break;
        case OGUZ_V3_GAME_MINESWEEPER:sf = &s_v3_u.mines.sfx;      sa = &s_v3_u.mines.sfx_aux; break;
        case OGUZ_V3_GAME_PINBALL:    sf = &s_v3_u.pin.sfx;        sa = &s_v3_u.pin.sfx_aux; break;
        case OGUZ_V3_GAME_ANGRY_BIRDS:sf = &s_v3_u.angry.sfx;      sa = &s_v3_u.angry.sfx_aux; break;
        case OGUZ_V3_GAME_RACE:       sf = &s_v3_u.race.sfx;       sa = &s_v3_u.race.sfx_aux; break;
        case OGUZ_V3_GAME_UNO:        sf = &s_v3_u.uno.sfx;        sa = &s_v3_u.uno.sfx_aux; break;
        case OGUZ_V3_GAME_BLOK:       sf = &s_v3_u.blok.sfx;       sa = &s_v3_u.blok.sfx_aux; break;
        case OGUZ_V3_GAME_DINO:       sf = &s_v3_u.dino.sfx;       sa = &s_v3_u.dino.sfx_aux; break; /* rc84 */
        case OGUZ_V3_GAME_FLAP:       sf = &s_v3_u.flap.sfx;       sa = &s_v3_u.flap.sfx_aux; break; /* rc84 */
        case OGUZ_V3_GAME_BREAKOUT:   sf = &s_v3_u.brk.sfx;        sa = &s_v3_u.brk.sfx_aux; break;  /* rc84 */
        case OGUZ_V3_GAME_MAZE:       sf = &s_v3_u.maze.sfx;       sa = &s_v3_u.maze.sfx_aux; break; /* rc84 */
        case OGUZ_V3_GAME_STACK:      sf = &s_v3_u.stack.sfx;      sa = &s_v3_u.stack.sfx_aux; break; /* rc84 */
        case OGUZ_V3_GAME_SNAKE:      sf = &s_v3_u.snake.sfx;      sa = &s_v3_u.snake.sfx_aux; break; /* rc84 */
        default: break;
    }
    if (sf && *sf != OGUZ_SFX_NONE) {
        v3_sfx_play(*sf, sa ? *sa : 0);
        *sf = OGUZ_SFX_NONE;
        if (sa) *sa = 0;
    }
}

static uint32_t s_v3_last_tick = 0;

/* rc84: yerli arcade oyunlari icin basili-tus maskesi + kenar algilama.
 * rc83'teki 64,8K framebuffer/canvas yolu kaldirildi (bkz. oguz_games_v3.h). */
static uint8_t arcade_held_mask(void) {
    uint8_t m = 0;
    if (oguz_input_nav_down(OGUZ_SHELL_KEY_LEFT)) m |= OGUZ_ARC_IN_LEFT;
    if (oguz_input_nav_down(OGUZ_SHELL_KEY_RIGHT)) m |= OGUZ_ARC_IN_RIGHT;
    if (oguz_input_nav_down(OGUZ_SHELL_KEY_UP)) m |= OGUZ_ARC_IN_UP;
    if (oguz_input_nav_down(OGUZ_SHELL_KEY_DOWN)) m |= OGUZ_ARC_IN_DOWN;
    if (oguz_input_nav_down(OGUZ_SHELL_KEY_ENTER) || oguz_input_char_down(' ')) m |= OGUZ_ARC_IN_ACT;
    if (oguz_input_char_down('b') || oguz_input_char_down('B')) m |= OGUZ_ARC_IN_ALT;
    if (oguz_input_char_down('w')) m |= OGUZ_ARC_IN_UP;
    if (oguz_input_char_down('a')) m |= OGUZ_ARC_IN_LEFT;
    if (oguz_input_char_down('s')) m |= OGUZ_ARC_IN_DOWN;
    if (oguz_input_char_down('d')) m |= OGUZ_ARC_IN_RIGHT;
    return m;
}
static bool s_arc_prev_act, s_arc_prev_alt, s_arc_prev_p;
static bool arcade_edge(bool now, bool *prev) {
    const bool e = now && !*prev;
    *prev = now;
    return e;
}

/* rc51: tuval içi 5x7 piksel yazıtımı (0-9, A-Z) — kart/taş/mayın değerleri */
static const uint8_t kPxFont[36][5] = {
    {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},
    {0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},
    {0x3E,0x49,0x49,0x49,0x32},{0x01,0x71,0x09,0x05,0x03},{0x36,0x49,0x49,0x49,0x36},
    {0x06,0x49,0x49,0x29,0x1E},{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},
    {0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40},{0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E},{0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},
    {0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63},{0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},
};
/* rc84: oguz_px_font_glyph kaldirildi (rc83 shim'i kullaniyordu) */
static void px_char(lv_layer_t *layer, int x, int y, char ch, uint32_t col) {
    int idx = -1;
    if (ch >= '0' && ch <= '9') idx = ch - '0';
    else if (ch >= 'A' && ch <= 'Z') idx = 10 + (ch - 'A');
    if (idx < 0) return;
    for (int cx = 0; cx < 5; ++cx) {
        const uint8_t bits = kPxFont[idx][cx];
        for (int cy = 0; cy < 7; ++cy)
            if (bits & (uint8_t)(1u << cy)) fill_rect(layer, x + cx, y + cy, x + cx, y + cy, col, 0);
    }
}
static void px_str(lv_layer_t *layer, int x, int y, const char *s, uint32_t col) {
    while (*s) { px_char(layer, x, y, *s, col); x += 6; ++s; }
}
static int px_str_w(const char *s) { int n = 0; while (s[n]) ++n; return n > 0 ? n * 6 - 1 : 0; }
static void px_str_c(lv_layer_t *layer, int cx, int y, const char *s, uint32_t col) {
    px_str(layer, cx - px_str_w(s) / 2, y, s, col);
}
static void px_circle(lv_layer_t *layer, int cx, int cy, int r, uint32_t col) {
    for (int dy = -r; dy <= r; ++dy) {
        const int dx = (int)sqrtf((float)(r * r - dy * dy));
        fill_rect(layer, cx - dx, cy + dy, cx + dx, cy + dy, col, 0);
    }
}
/* Fizik uzayı 240x135 -> tuval yüksekliği (96) dönüşümü (pinball/angry) */
static int gmap_y(const lv_area_t *o, int ly) {
    return o->y1 + (ly * (o->y2 - o->y1 + 1)) / 135;
}
static void px_rank_str(char *buf, size_t cap, uint8_t rank) {
    if (rank == 1) snprintf(buf, cap, "A");
    else if (rank == 11) snprintf(buf, cap, "J");
    else if (rank == 12) snprintf(buf, cap, "Q");
    else if (rank == 13) snprintf(buf, cap, "K");
    else snprintf(buf, cap, "%u", (unsigned)rank);
}

/* rc57: oyun afis karuseli — tek afis odakta, komsulardan kenar ucu, neon
 * << >> oklari, buyuk gradyan baslik ve sayfa noktalari. Afisler prosedurel
 * pixel-art sahnelerle ayni paletle cizilir (flash .rodata sprite yok; SRAM 0). */
static uint32_t map_shade(uint32_t c, int num, int den); /* rc57: asagida tanimli */
static uint32_t px565_to_24(uint32_t v) {
    return (((v >> 11) & 31u) << 19) | (((v >> 5) & 63u) << 10) | ((v & 31u) << 3);
}
static void px_sanitize_title(const char *in, char *out, size_t cap) {
    size_t o = 0u;
    for (size_t i = 0u; in && in[i] && o + 1u < cap;) {
        unsigned char c = (unsigned char)in[i];
        if (c >= 0x80u) {
            const unsigned char n = (unsigned char)in[i + 1u];
            char m = 0;
            if (c == 0xC3u && (n == 0xA7u || n == 0x87u)) m = 'C';
            else if (c == 0xC3u && (n == 0xB6u || n == 0x96u)) m = 'O';
            else if (c == 0xC3u && (n == 0xBCu || n == 0x9Cu)) m = 'U';
            else if (c == 0xC4u && (n == 0x9Fu || n == 0x9Eu)) m = 'G';
            else if (c == 0xC4u && (n == 0xB1u || n == 0xB0u)) m = 'I';
            else if (c == 0xC5u && (n == 0x9Fu || n == 0x9Eu)) m = 'S';
            if (m) out[o++] = m;
            i += 2u;
            continue;
        }
        if (c == '\'' || c == '`') { ++i; continue; }
        if (c == '-') c = ' ';
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
        out[o++] = (char)c;
        ++i;
    }
    if (cap) out[o] = '\0';
}
static void px_title_c(lv_layer_t *layer, int cx, int y, const char *title, uint32_t accent) {
    char buf[28];
    px_sanitize_title(title, buf, sizeof(buf));
    (void)accent;
    int n = 0;
    while (buf[n]) ++n;
    if (n == 0) return;
    const int total_w = n * 12 - 2;
    int x0 = cx - total_w / 2;
    for (int pass = 0; pass < 2; ++pass) {
        const int ox = x0 + (pass ? 2 : 0), oy = y + (pass ? 2 : 0);
        int x = ox;
        for (int ci = 0; buf[ci]; ++ci) {
            const char ch = buf[ci];
            int idx = -1;
            if (ch >= '0' && ch <= '9') idx = ch - '0';
            else if (ch >= 'A' && ch <= 'Z') idx = 10 + (ch - 'A');
            if (idx >= 0) {
                for (int gx = 0; gx < 5; ++gx) {
                    const uint8_t bits = kPxFont[idx][gx];
                    for (int gy = 0; gy < 7; ++gy) {
                        if (!(bits & (uint8_t)(1u << gy))) continue;
                        uint32_t col;
                        if (pass == 0) {
                            col = 0x14090A;
                        } else {
                            const int rC = 255, gC = 201 - (201 - 72) * gy / 6, bC = 59 + (84 - 59) * gy / 6;
                            col = (uint32_t)((rC << 16) | (gC << 8) | bC);
                        }
                        fill_rect(layer, x + gx * 2, oy + gy * 2, x + gx * 2 + 1, oy + gy * 2 + 1, col, 0);
                    }
                }
            }
            x += 12;
        }
    }
}
static void poster_chevron(lv_layer_t *layer, int cx, int cy, int dir, uint32_t col) {
    for (int i = 0; i < 7; ++i) {
        const int x = cx + dir * i * 2;
        fill_rect(layer, x - 1, cy - 10 + i * 2, x + 1, cy - 8 + i * 2, col, 0);
        fill_rect(layer, x - 1, cy + 8 - i * 2, x + 1, cy + 10 - i * 2, col, 0);
    }
}
/* rc78: const RGB565 afisi satir-run ile bas (LVGL surumu draw_image imzasi farkli;
 * run blit surumden bagimsiz ve duz renk bolgelerinde cok hizlidir) */
static void poster_blit_565(lv_layer_t *layer, int x0, int y0, const uint16_t *data) {
    for (int y = 0; y < 62; ++y) {
        const uint16_t *row = data + (size_t)y * 104u;
        int x = 0;
        while (x < 104) {
            const uint16_t col = row[x];
            int x2 = x + 1;
            while (x2 < 104 && row[x2] == col) ++x2;
            fill_rect(layer, x0 + x, y0 + y, x0 + x2 - 1, y0 + y, px565_to_24(col), 0);
            x = x2;
        }
    }
}
static void draw_game_poster(lv_layer_t *layer, const lv_area_t *o, int center_x, int top, int gi, bool selected) {
    /* rc59: tuval disindaki afis hic cizilmez; kenardan tasan afiste radius=0
     * (bkz. s_rad_cap). rc58'deki sabit -60/300 siniri gercek tuval koordinati
     * yerine varsayilan pencereye bakiyordu. */
    if (gi < 0 || gi >= OGUZ_V3_GAME_COUNT) return;
    if (center_x + 51 < o->x1 || center_x - 52 > o->x2 || top + 61 < o->y1 || top > o->y2) return;
    s_rad_cap = (center_x - 52 < o->x1 || center_x + 51 > o->x2 || top < o->y1 || top + 61 > o->y2) ? 0 : 99;
    const oguz_v3_game_meta_t *gm = oguz_v3_game_meta((oguz_v3_game_id_t)gi);
    const int x0 = center_x - 52, y0 = top;
    fill_rect(layer, x0, y0, x0 + 103, y0 + 61, px565_to_24(gm->bg_rgb565), 3);
    switch (gi) {
        case OGUZ_V3_GAME_PACMAN: {
            fill_rect(layer, x0, y0 + 34, x0 + 103, y0 + 61, 0x13235C, 0);
            const int maze[3][4] = {{8, 8, 30, 18}, {62, 8, 34, 16}, {12, 44, 26, 12}};
            for (int i = 0; i < 3; ++i) {
                fill_rect(layer, x0 + maze[i][0], y0 + maze[i][1], x0 + maze[i][0] + maze[i][2], y0 + maze[i][1] + maze[i][3], 0x2B4A8F, 2);
                fill_rect(layer, x0 + maze[i][0] + 3, y0 + maze[i][1] + 3, x0 + maze[i][0] + maze[i][2] - 3, y0 + maze[i][1] + maze[i][3] - 3, 0x0B1026, 2);
            }
            for (int i = 0; i < 7; ++i) fill_rect(layer, x0 + 56 + i * 7, y0 + 52, x0 + 57 + i * 7, y0 + 53, 0xF2E9C9, 0);
            px_circle(layer, x0 + 30, y0 + 20, 5, 0xFFE9A8);
            px_circle(layer, x0 + 22, y0 + 36, 11, 0xFFCC33);
            fill_rect(layer, x0 + 26, y0 + 33, x0 + 34, y0 + 34, 0x13235C, 0);
            fill_rect(layer, x0 + 28, y0 + 35, x0 + 34, y0 + 37, 0x13235C, 0);
            px_circle(layer, x0 + 72, y0 + 36, 10, 0xE5484D);
            fill_rect(layer, x0 + 62, y0 + 40, x0 + 82, y0 + 47, 0xE5484D, 0);
            fill_rect(layer, x0 + 68, y0 + 34, x0 + 71, y0 + 38, 0xFFFFFF, 0);
            fill_rect(layer, x0 + 75, y0 + 34, x0 + 78, y0 + 38, 0xFFFFFF, 0);
            fill_rect(layer, x0 + 69, y0 + 35, x0 + 70, y0 + 37, 0x1D3A75, 0);
            fill_rect(layer, x0 + 76, y0 + 35, x0 + 77, y0 + 37, 0x1D3A75, 0);
            px_circle(layer, x0 + 92, y0 + 20, 6, 0x35C4DC);
            fill_rect(layer, x0 + 90, y0 + 19, x0 + 91, y0 + 21, 0xFFFFFF, 0);
            fill_rect(layer, x0 + 94, y0 + 19, x0 + 95, y0 + 21, 0xFFFFFF, 0);
            break;
        }
        case OGUZ_V3_GAME_DOOM: {
            fill_rect(layer, x0, y0, x0 + 103, y0 + 17, 0x14161F, 0);
            fill_rect(layer, x0, y0 + 44, x0 + 103, y0 + 61, 0x3A2A20, 0);
            fill_rect(layer, x0 + 38, y0 + 14, x0 + 65, y0 + 40, 0x7A2A1A, 0);
            fill_rect(layer, x0 + 44, y0 + 19, x0 + 59, y0 + 35, 0xC25B33, 0);
            fill_rect(layer, x0, y0 + 18, x0 + 25, y0 + 44, 0x4A3A30, 0);
            fill_rect(layer, x0 + 78, y0 + 18, x0 + 103, y0 + 44, 0x4A3A30, 0);
            fill_rect(layer, x0 + 25, y0 + 18, x0 + 37, y0 + 44, 0x6B4A33, 0);
            fill_rect(layer, x0 + 66, y0 + 18, x0 + 78, y0 + 44, 0x6B4A33, 0);
            px_circle(layer, x0 + 16, y0 + 27, 5, 0x7A4A12);
            px_circle(layer, x0 + 16, y0 + 27, 3, 0xFF8C1A);
            px_circle(layer, x0 + 16, y0 + 27, 2, 0xFFD93B);
            px_circle(layer, x0 + 87, y0 + 27, 5, 0x7A4A12);
            px_circle(layer, x0 + 87, y0 + 27, 3, 0xFF8C1A);
            px_circle(layer, x0 + 87, y0 + 27, 2, 0xFFD93B);
            fill_rect(layer, x0 + 42, y0 + 36, x0 + 61, y0 + 54, 0x8C2B23, 2);
            px_circle(layer, x0 + 52, y0 + 31, 8, 0xA93226);
            fill_rect(layer, x0 + 43, y0 + 22, x0 + 45, y0 + 30, 0xD8D3C3, 0);
            fill_rect(layer, x0 + 59, y0 + 22, x0 + 61, y0 + 30, 0xD8D3C3, 0);
            fill_rect(layer, x0 + 48, y0 + 29, x0 + 50, y0 + 31, 0xFFD93B, 0);
            fill_rect(layer, x0 + 54, y0 + 29, x0 + 56, y0 + 31, 0xFFD93B, 0);
            fill_rect(layer, x0 + 72, y0 + 48, x0 + 99, y0 + 59, 0x565E68, 2);
            fill_rect(layer, x0 + 82, y0 + 42, x0 + 90, y0 + 49, 0x2B2F36, 1);
            break;
        }
        case OGUZ_V3_GAME_SOLITAIRE: {
            fill_rect(layer, x0, y0 + 30, x0 + 103, y0 + 61, 0x1B6B3A, 0);
            fill_rect(layer, x0 + 14, y0 + 12, x0 + 43, y0 + 52, 0xF2EDE3, 3);
            fill_rect(layer, x0 + 60, y0 + 12, x0 + 89, y0 + 52, 0xF2EDE3, 3);
            fill_rect(layer, x0 + 37, y0 + 9, x0 + 66, y0 + 54, 0xFBF7EC, 3);
            px_circle(layer, x0 + 47, y0 + 27, 4, 0xD64541);
            px_circle(layer, x0 + 56, y0 + 27, 4, 0xD64541);
            fill_rect(layer, x0 + 44, y0 + 29, x0 + 59, y0 + 34, 0xD64541, 0);
            fill_rect(layer, x0 + 47, y0 + 35, x0 + 56, y0 + 39, 0xD64541, 0);
            fill_rect(layer, x0 + 50, y0 + 40, x0 + 53, y0 + 44, 0xD64541, 0);
            fill_rect(layer, x0 + 46, y0 + 18, x0 + 48, y0 + 20, 0xD64541, 0);
            px_circle(layer, x0 + 28, y0 + 34, 4, 0x26282E);
            fill_rect(layer, x0 + 24, y0 + 36, x0 + 32, y0 + 40, 0x26282E, 0);
            fill_rect(layer, x0 + 26, y0 + 41, x0 + 30, y0 + 45, 0x26282E, 0);
            fill_rect(layer, x0 + 27, y0 + 46, x0 + 29, y0 + 49, 0x26282E, 0);
            px_char(layer, x0 + 68, y0 + 18, 'A', 0xD64541);
            fill_rect(layer, x0 + 73, y0 + 30, x0 + 77, y0 + 38, 0xD64541, 0);
            fill_rect(layer, x0 + 71, y0 + 32, x0 + 79, y0 + 36, 0xD64541, 0);
            break;
        }
        case OGUZ_V3_GAME_OKEY: {
            for (int i = 0; i < 5; ++i) fill_rect(layer, x0, y0 + i * 13, x0 + 103, y0 + i * 13 + 6, (i & 1) ? 0x7A4E2A : 0x96633A, 0);
            fill_rect(layer, x0 + 8, y0 + 10, x0 + 28, y0 + 34, 0xE3B341, 3);
            px_str_c(layer, x0 + 18, y0 + 19, "OK", 0x26282E);
            fill_rect(layer, x0 + 6, y0 + 40, x0 + 97, y0 + 58, 0x5A3A1F, 2);
            static const uint32_t kTileCol[6] = {0x26282E, 0xD64541, 0x2F7DE1, 0x3FA34D, 0x26282E, 0xD64541};
            static const char *const kTileNum[6] = {"1", "5", "9", "3", "7", "12"};
            for (int i = 0; i < 6; ++i) {
                const int tx = x0 + 11 + i * 15;
                fill_rect(layer, tx, y0 + 38, tx + 12, y0 + 56, 0xF2EDE3, 2);
                fill_rect(layer, tx, y0 + 38, tx + 12, y0 + 41, kTileCol[i], 2);
                px_str_c(layer, tx + 6, y0 + 45, kTileNum[i], kTileCol[i]);
            }
            break;
        }
        case OGUZ_V3_GAME_MINESWEEPER: {
            static const uint32_t kNum[4] = {0x4C8DFF, 0x46A758, 0xE5484D, 0x7C5CD6};
            for (int r = 0; r < 3; ++r) {
                for (int col = 0; col < 5; ++col) {
                    const int cx2 = x0 + 14 + col * 17, cy2 = y0 + 12 + r * 16;
                    fill_rect(layer, cx2, cy2, cx2 + 14, cy2 + 13, 0x39415A, 1);
                    fill_rect(layer, cx2, cy2, cx2 + 14, cy2 + 1, 0x5A6785, 0);
                    fill_rect(layer, cx2, cy2 + 12, cx2 + 14, cy2 + 13, 0x1B1F28, 0);
                    if (r == 1 && col == 2) {
                        px_circle(layer, cx2 + 7, cy2 + 7, 4, 0x111114);
                        fill_rect(layer, cx2 + 2, cy2 + 6, cx2 + 12, cy2 + 8, 0x111114, 0);
                        fill_rect(layer, cx2 + 6, cy2 + 2, cx2 + 8, cy2 + 12, 0x111114, 0);
                    } else if (r == 0 && col == 3) {
                        fill_rect(layer, cx2 + 7, cy2 + 2, cx2 + 7, cy2 + 11, 0xF2EDE3, 0);
                        fill_rect(layer, cx2 + 7, cy2 + 2, cx2 + 12, cy2 + 4, 0xFF5A4E, 0);
                        fill_rect(layer, cx2 + 7, cy2 + 5, cx2 + 10, cy2 + 6, 0xFF5A4E, 0);
                    } else if (r != 1 || col != 0) {
                        px_char(layer, cx2 + 5, cy2 + 3, (char)('1' + ((r * 5 + col) % 4)), kNum[(r * 5 + col) % 4]);
                    }
                }
            }
            break;
        }
        case OGUZ_V3_GAME_PINBALL: {
            fill_rect(layer, x0 + 3, y0 + 3, x0 + 100, y0 + 58, 0x1D2B5E, 3);
            fill_rect(layer, x0 + 6, y0 + 6, x0 + 97, y0 + 55, 0x101736, 3);
            const int bp[3][2] = {{30, 20}, {52, 14}, {74, 20}};
            for (int i = 0; i < 3; ++i) {
                px_circle(layer, x0 + bp[i][0], y0 + bp[i][1], 9, 0xFFD93B);
                px_circle(layer, x0 + bp[i][0], y0 + bp[i][1], 6, 0xF2EDE3);
                px_circle(layer, x0 + bp[i][0], y0 + bp[i][1], 3, 0xE5484D);
            }
            fill_rect(layer, x0 + 88, y0 + 6, x0 + 93, y0 + 40, 0x2F7DE1, 1);
            for (int i = 0; i < 6; ++i) {
                fill_rect(layer, x0 + 28 + i * 3, y0 + 50 - i, x0 + 31 + i * 3, y0 + 52 - i, 0xF2EDE3, 0);
                fill_rect(layer, x0 + 76 - i * 3, y0 + 50 - i, x0 + 73 - i * 3, y0 + 52 - i, 0xF2EDE3, 0);
            }
            px_circle(layer, x0 + 52, y0 + 38, 4, 0x565E68);
            px_circle(layer, x0 + 51, y0 + 37, 4, 0xF5F5F5);
            break;
        }
        case OGUZ_V3_GAME_ANGRY_BIRDS: {
            fill_rect(layer, x0, y0 + 26, x0 + 103, y0 + 42, 0xBFE8FF, 0);
            fill_rect(layer, x0, y0 + 48, x0 + 103, y0 + 61, 0x4A3A2A, 0);
            fill_rect(layer, x0, y0 + 46, x0 + 103, y0 + 49, 0x3FA34D, 0);
            px_circle(layer, x0 + 86, y0 + 12, 6, 0xFFD93B);
            px_circle(layer, x0 + 20, y0 + 12, 5, 0xFFFFFF);
            px_circle(layer, x0 + 27, y0 + 10, 4, 0xFFFFFF);
            px_circle(layer, x0 + 62, y0 + 16, 4, 0xFFFFFF);
            fill_rect(layer, x0 + 70, y0 + 34, x0 + 92, y0 + 40, 0x9A6B3F, 1);
            fill_rect(layer, x0 + 74, y0 + 26, x0 + 88, y0 + 34, 0xB07E4A, 1);
            px_circle(layer, x0 + 81, y0 + 23, 6, 0x6DBE5A);
            fill_rect(layer, x0 + 79, y0 + 22, x0 + 80, y0 + 23, 0x111114, 0);
            fill_rect(layer, x0 + 83, y0 + 22, x0 + 84, y0 + 23, 0x111114, 0);
            px_circle(layer, x0 + 26, y0 + 36, 9, 0xE5484D);
            fill_rect(layer, x0 + 22, y0 + 39, x0 + 30, y0 + 44, 0xF2D5A0, 1);
            fill_rect(layer, x0 + 32, y0 + 35, x0 + 37, y0 + 38, 0xE3B341, 0);
            fill_rect(layer, x0 + 23, y0 + 26, x0 + 25, y0 + 29, 0x8C2B23, 0);
            fill_rect(layer, x0 + 28, y0 + 25, x0 + 30, y0 + 28, 0x8C2B23, 0);
            fill_rect(layer, x0 + 12, y0 + 30, x0 + 14, y0 + 44, 0x6B4A2A, 0);
            fill_rect(layer, x0 + 8, y0 + 29, x0 + 11, y0 + 33, 0x6B4A2A, 0);
            fill_rect(layer, x0 + 15, y0 + 29, x0 + 18, y0 + 33, 0x6B4A2A, 0);
            break;
        }
        case OGUZ_V3_GAME_RACE: {
            fill_rect(layer, x0, y0 + 18, x0 + 103, y0 + 30, 0x8C4A6B, 0);
            fill_rect(layer, x0, y0 + 30, x0 + 103, y0 + 38, 0xE8873B, 0);
            px_circle(layer, x0 + 52, y0 + 30, 6, 0xFFB75E);
            fill_rect(layer, x0 + 6, y0 + 28, x0 + 34, y0 + 38, 0x2B2757, 0);
            fill_rect(layer, x0 + 70, y0 + 26, x0 + 98, y0 + 38, 0x2B2757, 0);
            fill_rect(layer, x0, y0 + 38, x0 + 103, y0 + 61, 0x2F7A35, 0);
            static const int kRoadW[5] = {22, 38, 58, 82, 104};
            for (int i = 0; i < 5; ++i) {
                const int ry = y0 + 40 + i * 5;
                fill_rect(layer, x0 + 52 - kRoadW[i] / 2, ry, x0 + 51 + kRoadW[i] / 2, ry + 5, (i & 1) ? 0x3B3F47 : 0x434854, 0);
                if (i > 0) fill_rect(layer, x0 + 50, ry, x0 + 53, ry + 5, 0xFFE9A8, 0);
            }
            fill_rect(layer, x0 + 34, y0 + 48, x0 + 69, y0 + 59, 0xC0392B, 2);
            fill_rect(layer, x0 + 42, y0 + 43, x0 + 61, y0 + 49, 0xC0392B, 1);
            fill_rect(layer, x0 + 45, y0 + 44, x0 + 58, y0 + 47, 0x9FC4D8, 0);
            fill_rect(layer, x0 + 31, y0 + 46, x0 + 72, y0 + 49, 0x2B2F36, 1);
            fill_rect(layer, x0 + 36, y0 + 52, x0 + 41, y0 + 55, 0xFFD93B, 0);
            fill_rect(layer, x0 + 62, y0 + 52, x0 + 67, y0 + 55, 0xFFD93B, 0);
            break;
        }
        case OGUZ_V3_GAME_UNO: /* rc78: uretilmis const pixel-art afis */
            poster_blit_565(layer, x0, y0, kPosterUno);
            break;
        case OGUZ_V3_GAME_BLOK: /* rc78: uretilmis const pixel-art afis */
            poster_blit_565(layer, x0, y0, kPosterBlok);
            break;
        case OGUZ_V3_GAME_DINO: { /* rc83: AD-Arcade prosedurel afis */
            fill_rect(layer, x0, y0 + 48, x0 + 103, y0 + 61, 0xD8C9A3, 0);
            fill_rect(layer, x0, y0 + 47, x0 + 103, y0 + 48, 0x8A7A52, 0);
            px_circle(layer, x0 + 78, y0 + 13, 6, 0xFFFFFF);
            px_circle(layer, x0 + 86, y0 + 11, 5, 0xFFFFFF);
            fill_rect(layer, x0 + 72, y0 + 28, x0 + 80, y0 + 47, 0x2F7A35, 2);
            fill_rect(layer, x0 + 66, y0 + 33, x0 + 71, y0 + 40, 0x2F7A35, 1);
            fill_rect(layer, x0 + 81, y0 + 30, x0 + 87, y0 + 41, 0x2F7A35, 1);
            fill_rect(layer, x0 + 18, y0 + 28, x0 + 38, y0 + 38, 0x333333, 2);
            fill_rect(layer, x0 + 34, y0 + 20, x0 + 46, y0 + 30, 0x333333, 2);
            fill_rect(layer, x0 + 14, y0 + 36, x0 + 20, y0 + 44, 0x333333, 2);
            fill_rect(layer, x0 + 12, y0 + 44, x0 + 19, y0 + 47, 0x333333, 1);
            fill_rect(layer, x0 + 30, y0 + 38, x0 + 37, y0 + 47, 0x333333, 1);
            fill_rect(layer, x0 + 40, y0 + 23, x0 + 43, y0 + 26, 0xFFFFFF, 0);
            break;
        }
        case OGUZ_V3_GAME_FLAP: {
            fill_rect(layer, x0, y0 + 34, x0 + 103, y0 + 61, 0x70B8E8, 0);
            px_circle(layer, x0 + 30, y0 + 48, 22, 0x3FA34D);
            px_circle(layer, x0 + 82, y0 + 52, 26, 0x3FA34D);
            fill_rect(layer, x0, y0 + 50, x0 + 103, y0 + 61, 0x2F7A35, 0);
            fill_rect(layer, x0 + 12, y0 + 0, x0 + 25, y0 + 18, 0x3FA34D, 1);
            fill_rect(layer, x0 + 10, y0 + 16, x0 + 27, y0 + 20, 0x3FA34D, 1);
            fill_rect(layer, x0 + 76, y0 + 38, x0 + 89, y0 + 61, 0x3FA34D, 1);
            fill_rect(layer, x0 + 74, y0 + 36, x0 + 91, y0 + 40, 0x3FA34D, 1);
            px_circle(layer, x0 + 50, y0 + 27, 10, 0xFFD93B);
            fill_rect(layer, x0 + 58, y0 + 25, x0 + 67, y0 + 29, 0xF28C28, 1);
            fill_rect(layer, x0 + 40, y0 + 30, x0 + 50, y0 + 36, 0xF28C28, 2);
            fill_rect(layer, x0 + 53, y0 + 22, x0 + 57, y0 + 26, 0x222222, 0);
            fill_rect(layer, x0 + 43, y0 + 35, x0 + 50, y0 + 37, 0xFFFFFF, 0);
            break;
        }
        case OGUZ_V3_GAME_BREAKOUT: {
            static const uint32_t kBrick[3] = {0xE5484D, 0xF28C28, 0xFFD93B};
            for (int r = 0; r < 3; ++r)
                for (int bxi = 0; bxi < 6; ++bxi)
                    fill_rect(layer, x0 + 8 + bxi * 15, y0 + 7 + r * 8, x0 + 19 + bxi * 15, y0 + 12 + r * 8, kBrick[r], 1);
            fill_rect(layer, x0 + 12, y0 + 52, x0 + 91, y0 + 56, 0xF2EDE3, 2);
            fill_rect(layer, x0 + 18, y0 + 52, x0 + 36, y0 + 56, 0xE5484D, 1);
            px_circle(layer, x0 + 58, y0 + 40, 4, 0xFFFFFF);
            px_circle(layer, x0 + 57, y0 + 39, 2, 0xFFFFFF);
            break;
        }
        case OGUZ_V3_GAME_MAZE: {
            fill_rect(layer, x0 + 4, y0 + 4, x0 + 99, y0 + 57, 0xF2EDE3, 2);
            fill_rect(layer, x0 + 10, y0 + 10, x0 + 93, y0 + 16, 0x2F7A35, 1);
            fill_rect(layer, x0 + 10, y0 + 10, x0 + 16, y0 + 51, 0x2F7A35, 1);
            fill_rect(layer, x0 + 10, y0 + 45, x0 + 62, y0 + 51, 0x2F7A35, 1);
            fill_rect(layer, x0 + 56, y0 + 10, x0 + 62, y0 + 36, 0x2F7A35, 1);
            fill_rect(layer, x0 + 42, y0 + 30, x0 + 93, y0 + 36, 0x2F7A35, 1);
            fill_rect(layer, x0 + 87, y0 + 30, x0 + 93, y0 + 51, 0x2F7A35, 1);
            fill_rect(layer, x0 + 42, y0 + 36, x0 + 48, y0 + 51, 0x2F7A35, 1);
            px_circle(layer, x0 + 28, y0 + 28, 6, 0xE5484D);
            fill_rect(layer, x0 + 25, y0 + 25, x0 + 28, y0 + 28, 0xFFFFFF, 0);
            px_circle(layer, x0 + 68, y0 + 43, 6, 0x35C4DC);
            fill_rect(layer, x0 + 64, y0 + 39, x0 + 72, y0 + 47, 0xBFE8FF, 1);
            break;
        }
        case OGUZ_V3_GAME_STACK: {
            static const uint32_t kStackCol[5] = {0xE5484D, 0xF28C28, 0xFFD93B, 0x3FA34D, 0x35C4DC};
            for (int sxi = 0; sxi < 5; ++sxi) {
                const int sx = x0 + 22 + (sxi & 1) * 8;
                fill_rect(layer, sx, y0 + 42 - sxi * 8, sx + 58, y0 + 48 - sxi * 8, kStackCol[sxi], 1);
                fill_rect(layer, sx, y0 + 42 - sxi * 8, sx + 58, y0 + 44 - sxi * 8, 0xFFFFFF, 0);
            }
            fill_rect(layer, x0 + 34, y0 + 4, x0 + 74, y0 + 9, 0xBFE8FF, 1);
            for (int sy = 12; sy < 30; sy += 5)
                fill_rect(layer, x0 + 53, y0 + sy, x0 + 54, y0 + sy + 2, 0x8A939C, 0);
            break;
        }
        case OGUZ_V3_GAME_SNAKE: {
            for (int ry = 0; ry < 8; ++ry)
                for (int rx = 0; rx < 13; ++rx)
                    if (((rx + ry) & 1) == 0)
                        fill_rect(layer, x0 + rx * 8, y0 + ry * 8, x0 + rx * 8 + 7, y0 + ry * 8 + 7, 0x3FA34D, 0);
            fill_rect(layer, x0, y0 + 56, x0 + 103, y0 + 61, 0x2F7A35, 0);
            px_circle(layer, x0 + 18, y0 + 18, 5, 0x7CFF4F);
            px_circle(layer, x0 + 30, y0 + 18, 5, 0x5ED63A);
            px_circle(layer, x0 + 42, y0 + 24, 5, 0x7CFF4F);
            px_circle(layer, x0 + 42, y0 + 36, 5, 0x5ED63A);
            px_circle(layer, x0 + 54, y0 + 36, 5, 0x7CFF4F);
            px_circle(layer, x0 + 66, y0 + 30, 6, 0x5ED63A);
            fill_rect(layer, x0 + 70, y0 + 28, x0 + 72, y0 + 30, 0x111111, 0);
            fill_rect(layer, x0 + 68, y0 + 24, x0 + 70, y0 + 26, 0x111111, 0);
            px_circle(layer, x0 + 88, y0 + 16, 5, 0xE5484D);
            fill_rect(layer, x0 + 90, y0 + 9, x0 + 94, y0 + 12, 0x3FA34D, 1);
            break;
        }
        default:
            break;
    }
    const uint32_t fc = selected ? 0xFF9F43u : 0x39415Au;
    const int ft = selected ? 3 : 1;
    fill_rect(layer, x0, y0, x0 + 103, y0 + ft - 1, fc, 0);
    fill_rect(layer, x0, y0 + 62 - ft, x0 + 103, y0 + 61, fc, 0);
    fill_rect(layer, x0, y0, x0 + ft - 1, y0 + 61, fc, 0);
    fill_rect(layer, x0 + 104 - ft, y0, x0 + 103, y0 + 61, fc, 0);
    s_rad_cap = 99; /* rc59: radius tavanini geri ac */
}
/* rc57/rc58 NOTU: lv_anim kaldirildi (elle interpolasyon). rc58 davranisi
 * kasitli olarak degistirmedi; reset rc58'de de surdu ve kullanici artik
 * cihazin acilir acilmaz resetledigini, menuden hicbir sey secilemedigini
 * bildirdi. Detayli analizde tum ok yollari (keymap, input gorevi, olay
 * kuyrugu, process_key, handle_nav_key, shell, rebuild/cizim) incelendi;
 * sinir kontrolleri saglam cikti, kesin kusur bulunamadi. rc59 katmanli
 * koruma uygular: (1) afis cizimi gercek tuval alani ile kirpilir + tasmada
 * radius=0 (LVGL korner maske yolu), (2) ters fill_rect alani savunmasi,
 * (3) UI gorev stack 8K -> 16K, (4) NVS boot sayacli guvenli acilis:
 * animasyonlar (karusel + harita zoom) ve agir periyodik isler kapanir.
 * lv_anim artik hic kullanilmiyor. */
/* rc84: konum tabanli kayma — tus tekrari animasyonu SIFIRLAMAZ (eski zaman
 * tabanli surumde basili tutmak kayisi surunduruyordu); 130 ms'de tam kayma. */
static float s_game_slide_f;
static int64_t s_game_slide_last_ms;
static void game_slide_start(void) {
    if (s_app.game_from < 0) s_game_slide_f = 0.0f;
    s_game_slide_last_ms = now_ms();
}
static int game_slide_offset(void) {
    if (s_safe_boot) { s_app.game_from = -1; return 240; } /* rc59 guvenli acilis */
    if (s_app.game_from < 0) return 240;
    const int64_t now = now_ms();
    int64_t el = now - s_game_slide_last_ms;
    s_game_slide_last_ms = now;
    if (el < 0) el = 0;
    if (el > 100) el = 100;
    s_game_slide_f += (float)el * (240.0f / 130.0f);
    if (s_game_slide_f >= 240.0f) { s_app.game_from = -1; s_game_slide_f = 240.0f; return 240; }
    const float t = s_game_slide_f / 240.0f;
    const float u = 1.0f - t;
    return (int)(240.0f * (1.0f - u * u * u));
}

/* rc57: solitaire gercek sembol sekilleri (S=maça H=kupa D=karo C=sinek) */
static void draw_suit_shape(lv_layer_t *layer, int x, int y, uint8_t suit, uint32_t col) {
    switch (suit) {
        case 1: /* kupa */
            px_circle(layer, x + 2, y + 2, 2, col);
            px_circle(layer, x + 6, y + 2, 2, col);
            fill_rect(layer, x + 1, y + 3, x + 7, y + 4, col, 0);
            fill_rect(layer, x + 2, y + 5, x + 6, y + 6, col, 0);
            fill_rect(layer, x + 3, y + 7, x + 5, y + 8, col, 0);
            fill_rect(layer, x + 4, y + 9, x + 4, y + 9, col, 0);
            break;
        case 2: /* karo */
            for (int r = 0; r < 9; ++r) {
                const int hw = r < 4 ? r : 8 - r;
                fill_rect(layer, x + 4 - hw, y + r, x + 4 + hw, y + r, col, 0);
            }
            break;
        case 3: /* sinek */
            px_circle(layer, x + 4, y + 2, 2, col);
            px_circle(layer, x + 1, y + 5, 2, col);
            px_circle(layer, x + 7, y + 5, 2, col);
            fill_rect(layer, x + 3, y + 6, x + 5, y + 9, col, 0);
            break;
        default: /* maca */
            fill_rect(layer, x + 4, y, x + 4, y + 2, col, 0);
            fill_rect(layer, x + 2, y + 2, x + 6, y + 4, col, 0);
            px_circle(layer, x + 2, y + 6, 2, col);
            px_circle(layer, x + 6, y + 6, 2, col);
            fill_rect(layer, x + 1, y + 6, x + 7, y + 7, col, 0);
            fill_rect(layer, x + 3, y + 8, x + 5, y + 9, col, 0);
            break;
    }
}

/* ================= rc78: UNO + Blok Dunya cizim yardimcilari ================= */
static const uint32_t kUnoColor565[5] = {0xE5484D, 0xF2C230, 0x3FA34D, 0x2F6FED, 0x26282E};

static void px_scaled(lv_layer_t *layer, int x, int y, char ch, int scale, uint32_t col) {
    int idx = -1;
    if (ch >= '0' && ch <= '9') idx = ch - '0';
    else if (ch >= 'A' && ch <= 'Z') idx = 10 + (ch - 'A');
    if (idx < 0) return;
    for (int gx = 0; gx < 5; ++gx) {
        const uint8_t bits = kPxFont[idx][gx];
        for (int gy = 0; gy < 7; ++gy) {
            if (!(bits & (uint8_t)(1u << gy))) continue;
            fill_rect(layer, x + gx * scale, y + gy * scale,
                      x + gx * scale + scale - 1, y + gy * scale + scale - 1, col, 0);
        }
    }
}

static void draw_uno_card_face(lv_layer_t *layer, int x, int y, int w, int h, uint8_t card) {
    const uint8_t color = oguz_uno_card_color(card);
    const uint8_t value = oguz_uno_card_value(card);
    const uint32_t col = kUnoColor565[color < 5u ? color : 4u];
    fill_rect(layer, x, y, x + w - 1, y + h - 1, 0xF5F2E8, 2);
    fill_rect(layer, x + 2, y + 2, x + w - 3, y + h - 3, col, 1);
    const int cx = x + w / 2, cy = y + h / 2;
    if (color >= 4u) {
        /* wild: 4 renk bolgesi */
        const int qw = w / 2 - 4, qh = h / 2 - 5;
        fill_rect(layer, cx - qw, cy - qh, cx - 1, cy - 1, 0xE5484D, 1);
        fill_rect(layer, cx + 1, cy - qh, cx + qw, cy - 1, 0xF2C230, 1);
        fill_rect(layer, cx - qw, cy + 1, cx - 1, cy + qh, 0x3FA34D, 1);
        fill_rect(layer, cx + 1, cy + 1, cx + qw, cy + qh, 0x2F6FED, 1);
        if (value == 14u) px_scaled(layer, cx - 2, y + 3, '4', 1, 0xFFFFFF);
        return;
    }
    /* beyaz merkez oval */
    for (int ry = -h / 3; ry <= h / 3; ++ry) {
        const int hw = (int)((w / 3) * (1.0f - (float)(ry * ry) / (float)((h / 3) * (h / 3) + 1)));
        fill_rect(layer, cx - hw, cy + ry, cx + hw, cy + ry, 0xFFFFFF, 0);
    }
    if (value <= 9u) {
        px_scaled(layer, cx - 2, cy - 4, (char)('0' + value), 2, col);
        px_scaled(layer, x + 3, y + 3, (char)('0' + value), 1, 0xFFFFFF);
    } else if (value == 10u) {
        fill_rect(layer, cx - 1, cy - 6, cx + 1, cy + 4, col, 0);
        fill_rect(layer, cx - 5, cy - 2, cx + 5, cy, col, 0);
        px_scaled(layer, cx + 5, cy - 4, '2', 2, col);
        px_scaled(layer, x + 3, y + 3, '2', 1, 0xFFFFFF);
    } else if (value == 11u) {
        /* atla: bos halka + egik cizgi */
        px_circle(layer, cx, cy, 8, 0xFFFFFF);
        px_circle(layer, cx, cy, 5, col);
        for (int t = -6; t <= 6; ++t) fill_rect(layer, cx + t - 1, cy - t, cx + t + 1, cy - t + 1, col, 0);
        px_scaled(layer, x + 3, y + 3, 'A', 1, 0xFFFFFF);
    } else if (value == 12u) {
        /* yon: karsi oklar */
        fill_rect(layer, cx - 8, cy - 5, cx + 4, cy - 3, col, 0);
        fill_rect(layer, cx - 4, cy + 3, cx + 8, cy + 5, col, 0);
        for (int i = 0; i < 4; ++i) {
            fill_rect(layer, cx + 5 + i, cy - 7 + i, cx + 6 + i, cy - 6 + i, col, 0);
            fill_rect(layer, cx - 8 + i, cy + 5 - i, cx - 7 + i, cy + 6 - i, col, 0);
        }
        px_scaled(layer, x + 3, y + 3, 'Y', 1, 0xFFFFFF);
    }
}

static void draw_uno_card_back(lv_layer_t *layer, int x, int y, int w, int h) {
    fill_rect(layer, x, y, x + w - 1, y + h - 1, 0xF5F2E8, 2);
    fill_rect(layer, x + 2, y + 2, x + w - 3, y + h - 3, 0x1E3A8A, 1);
    px_scaled(layer, x + w / 2 - 2, y + h / 2 - 4, 'U', 2, 0xFFD93B);
}

static const char *const kUnoNames[4] = {"SEN", "ECE", "KEREM", "LALE"};

static void draw_uno_game(lv_layer_t *layer, const lv_area_t *o) {
    const oguz_uno_t *un = &s_v3_u.uno;
    const int W2 = o->x2 - o->x1, H2 = o->y2 - o->y1;
    /* zümrüt çuha */
    fill_rect(layer, o->x1, o->y1, o->x2, o->y1 + H2 / 2, 0x17603A, 0);
    fill_rect(layer, o->x1, o->y1 + H2 / 2, o->x2, o->y2, 0x0E4A2C, 0);
    px_circle(layer, o->x1 + W2 / 2, o->y1 + H2 / 2 - 6, 30, 0x1B6B42);
    px_circle(layer, o->x1 + W2 / 2, o->y1 + H2 / 2 - 6, 26, 0x14532F);

    if (un->state == OGUZ_UNO_ST_MENU) {
        px_title_c(layer, o->x1 + W2 / 2, o->y1 + 8, "UNO", 0xFFD93B);
        const char *items[2] = {"1 KISILIK", "2 KISILIK"};
        for (int i = 0; i < 2; ++i) {
            const int iy = o->y1 + 34 + i * 22;
            fill_rect(layer, o->x1 + 58, iy, o->x1 + 182, iy + 17, un->menu_sel == (uint8_t)i ? 0xE3B341 : 0x0B3D24, 3);
            px_str_c(layer, o->x1 + W2 / 2, iy + 5, items[i], un->menu_sel == (uint8_t)i ? 0x26282E : 0xF2EDE3);
        }
        px_str_c(layer, o->x1 + W2 / 2, o->y1 + 82, "YUK/ASA SEC · ENTER BASLA", 0xBFE8C8);
        return;
    }
    if (un->state == OGUZ_UNO_ST_HIDDEN) {
        fill_rect(layer, o->x1, o->y1, o->x2, o->y2, 0x101418, 0);
        px_title_c(layer, o->x1 + W2 / 2, o->y1 + 28, "GIZLI EKRAN", 0xFF9F43);
        px_str_c(layer, o->x1 + W2 / 2, o->y1 + 56, "SIRA DIGER OYUNCUDA", 0xF2EDE3);
        px_str_c(layer, o->x1 + W2 / 2, o->y1 + 68, "ENTER: GORUNTULE", 0x8A939C);
        return;
    }
    if (un->state == OGUZ_UNO_ST_OVER) {
        px_title_c(layer, o->x1 + W2 / 2, o->y1 + 30,
                   un->winner < 4u ? kUnoNames[un->winner] : "?", 0xFFD93B);
        px_str_c(layer, o->x1 + W2 / 2, o->y1 + 52, "KAZANDI!", 0xF2EDE3);
        px_str_c(layer, o->x1 + W2 / 2, o->y1 + 68, "ENTER: YENIDEN", 0x8A939C);
        return;
    }
    /* tur sayaci (insan sirasi) */
    if (oguz_uno_is_human(un, un->current) && s_uno_deadline_ms > 0) {
        const int64_t rem = s_uno_deadline_ms - now_ms();
        const int frac = (int)((rem > 0 ? rem : 0) * 236 / 20000);
        fill_rect(layer, o->x1 + 2, o->y1 + 1, o->x2 - 2, o->y1 + 4, 0x06281A, 1);
        fill_rect(layer, o->x1 + 2, o->y1 + 1, o->x1 + 2 + (frac > 236 ? 236 : frac), o->y1 + 4,
                  rem < 5000 ? 0xE5484D : 0xFFC93B, 1);
    }
    /* rakipler: sol, sag, ust-sag panelleri */
    static const int kPos[3][2] = {{2, 14}, {196, 14}, {150, 30}};
    int slot = 0;
    for (int p2 = 1; p2 < OGUZ_UNO_PLAYERS; ++p2) {
        if (slot >= 3) break;
        const int px = o->x1 + kPos[slot][0], py = o->y1 + kPos[slot][1];
        const bool active = (un->current == (uint8_t)p2);
        fill_rect(layer, px, py, px + 42, py + 25, active ? 0xE3B341 : 0x0B3D24, 2);
        const char *nm = (un->humans >= 2u && p2 == 1) ? "OYUNCU2" : kUnoNames[p2];
        px_str(layer, px + 3, py + 2, nm, active ? 0x26282E : 0xF2EDE3);
        char cb[8];
        snprintf(cb, sizeof(cb), "x%u", (unsigned)un->hand_len[p2]);
        px_str(layer, px + 3, py + 11, cb, active ? 0x26282E : 0x8A939C);
        if ((un->uno_flags & (uint8_t)(1u << p2)) != 0u && (now_ms() / 400) % 2 == 0)
            px_str(layer, px + 3, py + 19, "UNO!", 0xFF5A4E);
        ++slot;
    }
    /* cekme destesi + atilan kart */
    const int pile_x = o->x1 + 62, pile_y = o->y1 + 16;
    draw_uno_card_back(layer, pile_x, pile_y, 28, 40);
    px_str_c(layer, pile_x + 14, pile_y + 43, "CEK", 0xBFE8C8);
    const int disc_x = o->x1 + 100, disc_y = o->y1 + 14;
    draw_uno_card_face(layer, disc_x, disc_y, 34, 48, un->discard_top);
    /* gecerli renk + yon oku */
    fill_rect(layer, disc_x + 38, disc_y + 4, disc_x + 51, disc_y + 17,
              kUnoColor565[un->cur_color < 4u ? un->cur_color : 4u], 2);
    const int ax = disc_x + 40, ay = disc_y + 24;
    if (un->dir > 0) {
        fill_rect(layer, ax, ay, ax + 8, ay + 2, 0xF2EDE3, 0);
        fill_rect(layer, ax + 7, ay - 3, ax + 10, ay + 1, 0xF2EDE3, 0);
        fill_rect(layer, ax + 7, ay + 2, ax + 10, ay + 6, 0xF2EDE3, 0);
    } else {
        fill_rect(layer, ax + 2, ay, ax + 10, ay + 2, 0xF2EDE3, 0);
        fill_rect(layer, ax, ay - 3, ax + 3, ay + 1, 0xF2EDE3, 0);
        fill_rect(layer, ax, ay + 2, ax + 3, ay + 6, 0xF2EDE3, 0);
    }
    if (un->pending_draw > 0u) {
        char pb[16];
        snprintf(pb, sizeof(pb), "+%u CEK!", (unsigned)un->pending_draw);
        px_str_c(layer, disc_x + 17, disc_y + 51, pb, 0xFF5A4E);
    }
    /* renk secimi */
    if (un->state == OGUZ_UNO_ST_PICK_COLOR) {
        const int py = o->y1 + 66;
        fill_rect(layer, o->x1 + 58, py - 3, o->x1 + 182, py + 22, 0x101418, 2);
        px_str_c(layer, o->x1 + W2 / 2, py + 1, "RENK SEC", 0xF2EDE3);
        for (int ci = 0; ci < 4; ++ci) {
            const int cx2 = o->x1 + 86 + ci * 20;
            fill_rect(layer, cx2, py + 10, cx2 + 15, py + 20, kUnoColor565[ci], 2);
            if (un->pick_color == (uint8_t)ci)
                fill_rect(layer, cx2 - 2, py + 8, cx2 + 17, py + 8, 0xFFFFFF, 0);
        }
        return;
    }
    /* alt: siradaki oyuncunun eli (insansa acik) */
    const uint8_t cp = un->current;
    char hb[32];
    snprintf(hb, sizeof(hb), "%s %s", oguz_uno_is_human(un, cp) ? kUnoNames[cp] : "BOTLAR",
             oguz_uno_is_human(un, cp) ? "ELI" : "OYNUYOR");
    px_str(layer, o->x1 + 6, o->y1 + 68, hb, 0xBFE8C8);
    if ((un->uno_flags & (uint8_t)(1u << cp)) != 0u && oguz_uno_is_human(un, cp)) {
        px_str(layer, o->x1 + 110, o->y1 + 68, "UNO!", 0xFF5A4E);
    }
    if (oguz_uno_is_human(un, cp)) {
        const int n = un->hand_len[cp];
        const int cw = 26, ch2 = 36;
        const int total_w = cw + n * 13;
        int hx = o->x1 + (W2 > total_w ? (W2 - total_w) / 2 : 4);
        const int hy = o->y2 - ch2 - 2;
        for (int i = 0; i < n; ++i) {
            const int cy2 = hy - ((int)un->cursor == i ? 5 : 0);
            if ((int)un->cursor == i)
                fill_rect(layer, hx - 2, cy2 - 2, hx + cw + 1, cy2 + ch2 + 1, 0xFFD93B, 2);
            else if (oguz_uno_playable(un, un->hands[cp][i]))
                fill_rect(layer, hx - 1, cy2 - 1, hx + cw, cy2 + ch2, 0xF2EDE3, 2);
            draw_uno_card_face(layer, hx, cy2, cw, ch2, un->hands[cp][i]);
            hx += 13;
        }
        /* cekme yuvasi */
        const int cy3 = hy - ((int)un->cursor == n ? 5 : 0);
        if ((int)un->cursor == n)
            fill_rect(layer, hx - 2, cy3 - 2, hx + cw + 1, cy3 + ch2 + 1, 0xFFD93B, 2);
        draw_uno_card_back(layer, hx, cy3, cw, ch2);
    } else {
        /* bot sirasi: kart arkalarini diz */
        const int cw = 22, ch2 = 32;
        int hx = o->x1 + 60;
        const int hy = o->y2 - ch2 - 2;
        for (int i = 0; i < un->hand_len[cp] && i < 12; ++i) {
            draw_uno_card_back(layer, hx, hy, cw, ch2);
            hx += 12;
        }
    }
}

static uint32_t blok_block_color(uint8_t block, int nx, int ny, int nz) {
    uint32_t col;
    switch (block) {
        case OGUZ_BLOK_GRASS: col = 0x64B04A; break;
        case OGUZ_BLOK_DIRT: col = 0x8A5A33; break;
        case OGUZ_BLOK_STONE: col = 0x8A8A92; break;
        case OGUZ_BLOK_WOOD: col = 0x6B4A26; break;
        case OGUZ_BLOK_PLANKS: col = 0xB78A56; break;
        case OGUZ_BLOK_LEAVES: col = 0x3E7A34; break;
        case OGUZ_BLOK_TORCH: col = 0xFFA83C; break;
        case OGUZ_BLOK_GLASS: col = 0xBFE8FF; break;
        case OGUZ_BLOK_TABLE: col = 0x9A7A4A; break;
        default: col = 0x404040; break;
    }
    int f = 100;
    if (ny > 0) f = 118;
    else if (ny < 0) f = 62;
    else if (nx != 0) f = 82;
    else if (nz != 0) f = 100;
    const uint32_t r = ((col >> 16) & 0xFFu) * (uint32_t)f / 100u;
    const uint32_t g = ((col >> 8) & 0xFFu) * (uint32_t)f / 100u;
    const uint32_t b = (col & 0xFFu) * (uint32_t)f / 100u;
    return ((r > 255u ? 255u : r) << 16) | ((g > 255u ? 255u : g) << 8) | (b > 255u ? 255u : b);
}

static uint32_t mix565(uint32_t a, uint32_t b, int t) { /* t: 0..255 a->b */
    const uint32_t r = (((a >> 16) & 0xFFu) * (uint32_t)(255 - t) + ((b >> 16) & 0xFFu) * (uint32_t)t) / 255u;
    const uint32_t g = (((a >> 8) & 0xFFu) * (uint32_t)(255 - t) + ((b >> 8) & 0xFFu) * (uint32_t)t) / 255u;
    const uint32_t bl = ((a & 0xFFu) * (uint32_t)(255 - t) + (b & 0xFFu) * (uint32_t)t) / 255u;
    return (r << 16) | (g << 8) | bl;
}

static void draw_blok_mob(lv_layer_t *layer, const lv_area_t *o, const oguz_blok_t *bk,
                          const oguz_blok_mob_state_t *m, int horizon_y, int proj_h) {
    const float dx = m->x - bk->px, dz = m->z - bk->pz;
    const float fwd = dx * sinf(bk->yaw) + dz * cosf(bk->yaw);
    const float side = dx * cosf(bk->yaw) - dz * sinf(bk->yaw);
    if (fwd < 0.5f) return;
    const float scale = (float)proj_h / fwd;
    const int cx = (o->x1 + o->x2) / 2 + (int)(side * scale);
    if (cx < o->x1 - 20 || cx > o->x2 + 20) return;
    const float eye_y = bk->py + (bk->sneak ? 1.25f : 1.62f);
    const int feet_y = horizon_y + (int)((eye_y - m->y) * scale);
    int bh = (int)(1.85f * scale);
    int bw = (int)(0.95f * scale);
    if (bh < 4) bh = 4;
    if (bh > 120) bh = 120;
    if (bw < 3) bw = 3;
    if (bw > 60) bw = 60;
    const int x0 = cx - bw / 2, y0 = feet_y - bh;
    if (y0 > o->y2 || feet_y < o->y1) return;
    /* golge */
    fill_rect(layer, x0, feet_y - 1, x0 + bw, feet_y + 1, 0x000000, 1);
    const int head_h = bh / 4;
    if (m->type == OGUZ_BLOK_MOB_CREEPER) {
        uint32_t body = 0x3FBE4A;
        if (m->fuse > 0u && (now_ms() / 110) % 2 == 0) body = 0xF2EDE3; /* yanip sonme */
        fill_rect(layer, x0, y0, x0 + bw - 1, feet_y - 1, body, 1);
        const int ew = bw > 8 ? bw / 6 : 1;
        fill_rect(layer, x0 + bw / 5, y0 + head_h / 3, x0 + bw / 5 + ew, y0 + head_h / 3 + ew, 0x0B0B0B, 0);
        fill_rect(layer, x0 + bw - bw / 5 - ew, y0 + head_h / 3, x0 + bw - bw / 5, y0 + head_h / 3 + ew, 0x0B0B0B, 0);
        fill_rect(layer, x0 + bw / 2 - ew / 2, y0 + head_h / 2, x0 + bw / 2 + ew / 2, y0 + head_h / 2 + ew, 0x0B0B0B, 0);
        fill_rect(layer, x0 + bw / 3, y0 + head_h + ew, x0 + bw - bw / 3, y0 + head_h + 2 * ew, 0x0B0B0B, 0);
    } else if (m->type == OGUZ_BLOK_MOB_SKELETON) {
        fill_rect(layer, x0, y0, x0 + bw - 1, y0 + head_h - 1, 0xE8E8DC, 1);
        fill_rect(layer, x0 + bw / 4, y0 + head_h / 3, x0 + bw / 4 + bw / 8, y0 + head_h / 3 + bw / 8, 0x0B0B0B, 0);
        fill_rect(layer, x0 + bw - bw / 4 - bw / 8, y0 + head_h / 3, x0 + bw - bw / 4, y0 + head_h / 3 + bw / 8, 0x0B0B0B, 0);
        fill_rect(layer, x0, y0 + head_h, x0 + bw - 1, feet_y - 1, 0xC8C8BC, 1);
        for (int i = 1; i < 4; ++i)
            fill_rect(layer, x0, y0 + head_h + i * (bh - head_h) / 4, x0 + bw - 1,
                      y0 + head_h + i * (bh - head_h) / 4, 0x8A8A7A, 0);
        if (m->shoot_cd > 44u) px_circle(layer, cx, (y0 + feet_y) / 2, 3, 0xFFF2B0);
    } else { /* zombi */
        fill_rect(layer, x0, y0, x0 + bw - 1, y0 + head_h - 1, 0x4A9660, 1);
        fill_rect(layer, x0 + bw / 4, y0 + head_h / 2, x0 + bw / 3, y0 + head_h / 2 + 2, 0x0B0B0B, 0);
        fill_rect(layer, x0 + bw - bw / 3, y0 + head_h / 2, x0 + bw - bw / 4, y0 + head_h / 2 + 2, 0x0B0B0B, 0);
        fill_rect(layer, x0, y0 + head_h, x0 + bw - 1, y0 + head_h + (bh - head_h) / 2, 0x2E7E8C, 1);
        fill_rect(layer, x0 - 2, y0 + head_h + 2, x0 + bw / 2, y0 + head_h + 5, 0x4A9660, 0);
        fill_rect(layer, x0 + bw / 2, y0 + head_h + (bh - head_h) / 2, x0 + bw - 1, feet_y - 1, 0x2D3C8C, 1);
    }
}

static void draw_blok_game(lv_layer_t *layer, const lv_area_t *o) {
    const oguz_blok_t *bk = &s_v3_u.blok;
    const int W2 = o->x2 - o->x1 + 1, H2 = o->y2 - o->y1 + 1;
    { /* rc79: yukleme ekrani - Harita yukleniyor / Agaclar ve arazi hazirlaniyor */
        const int64_t lnow = now_ms();
        if (s_blok_load_start_ms != 0 && lnow - s_blok_load_start_ms < 950) {
            int pct = (int)((lnow - s_blok_load_start_ms) * 100 / 950);
            if (s_blok_load_pending != 0u && pct > 18) pct = 18;
            fill_rect(layer, o->x1, o->y1, o->x2, o->y2, 0x0E1420, 0);
            px_title_c(layer, o->x1 + W2 / 2, o->y1 + 16, "BLOK DUNYA", 0xFFD93B);
            px_str_c(layer, o->x1 + W2 / 2, o->y1 + 42,
                     pct < 55 ? "Harita yukleniyor..." : "Agaclar ve arazi hazirlaniyor...", 0xF2EDE3);
            const int bw2 = W2 - 60;
            fill_rect(layer, o->x1 + 30, o->y1 + 60, o->x1 + 30 + bw2, o->y1 + 70, 0x2A3442, 1);
            if (pct > 0)
                fill_rect(layer, o->x1 + 31, o->y1 + 61, o->x1 + 31 + bw2 * pct / 100 - 1, o->y1 + 69, 0xFFD93B, 0);
            char pb[24];
            snprintf(pb, sizeof(pb), "%%%d", pct);
            px_str_c(layer, o->x1 + W2 / 2, o->y1 + 78, pb, 0x8A939C);
            return;
        }
        if (s_blok_load_start_ms != 0 && lnow - s_blok_load_start_ms >= 950) s_blok_load_start_ms = 0;
    }
    if (bk->mode == OGUZ_BLOK_MODE_MENU) {
        /* gunes batimi sahnesi + menu */
        for (int i = 0; i < 8; ++i)
            fill_rect(layer, o->x1, o->y1 + i * H2 / 8, o->x2, o->y1 + (i + 1) * H2 / 8 - 1,
                      mix565(0x2B1B4A, 0xFF9A4A, i * 36), 0);
        fill_rect(layer, o->x1 + 150, o->y1 + 30, o->x1 + 168, o->y1 + 48, 0xFFE6A0, 1);
        for (int gy = o->y2 - 14; gy <= o->y2; gy += 5)
            for (int gx = o->x1; gx <= o->x2; gx += 6)
                fill_rect(layer, gx, gy, gx + 5, gy + 4,
                          ((gx / 6 + gy / 5) & 1) ? 0x3E7A34 : 0x8A5A33, 0);
        px_title_c(layer, o->x1 + 60, o->y1 + 4, "BLOK DUNYA", 0xFFD93B);
        static const char *const kMenu[4] = {"DEVAM ET", "YENI DUNYA", "KAYDET", "CIKIS"};
        for (int i = 0; i < 4; ++i) {
            const int iy = o->y1 + 30 + i * 15;
            const bool dim = (i == 0 && !s_blok_has_save);
            if (bk->menu_sel == (uint8_t)i)
                fill_rect(layer, o->x1 + 12, iy - 2, o->x1 + 104, iy + 11, 0xE3B341, 2);
            px_str(layer, o->x1 + 16, iy + 1, kMenu[i],
                   dim ? 0x6A7078 : (bk->menu_sel == (uint8_t)i ? 0x26282E : 0xF2EDE3));
        }
        px_str(layer, o->x1 + 118, o->y1 + 34, "YUK/ASA SEC", 0xF2EDE3);
        px_str(layer, o->x1 + 118, o->y1 + 44, "ENTER: SEC", 0xF2EDE3);
        px_str(layer, o->x1 + 118, o->y1 + 56, "` : CIKIS", 0x0B0B0B);
        px_str_c(layer, o->x1 + W2 / 2, o->y2 - 9, "WASD HAREKET · E ENVANTER", 0xF2EDE3);
        return;
    }
    if (bk->mode == OGUZ_BLOK_MODE_INV) {
        fill_rect(layer, o->x1, o->y1, o->x2, o->y2, 0x14202E, 0);
        px_title_c(layer, o->x1 + W2 / 2, o->y1 + 3, "ENVANTER", 0xFFD93B);
        char line[56];
        snprintf(line, sizeof(line), "Odun:%u Tas:%u Tahta:%u Mesale:%u %s",
                 (unsigned)bk->inv[OGUZ_BLOK_WOOD], (unsigned)bk->inv[OGUZ_BLOK_STONE],
                 (unsigned)bk->inv[OGUZ_BLOK_PLANKS], (unsigned)bk->inv[OGUZ_BLOK_TORCH],
                 bk->sword ? "KILIC VAR" : "");
        px_str_c(layer, o->x1 + W2 / 2, o->y1 + 20, line, 0xBFE8FF);
        static const char *const kRecipe[4] = {
            "1 Odun -> 4 Tahta", "4 Tahta -> Calisma Masasi",
            "Odun+Tas -> 2 Mesale", "2 Odun+Tas -> KILIC"
        };
        for (int i = 0; i < 4; ++i) {
            const int iy = o->y1 + 32 + i * 12;
            if (bk->inv_sel == (uint8_t)i)
                fill_rect(layer, o->x1 + 24, iy - 2, o->x1 + 216, iy + 9, 0xE3B341, 2);
            px_str(layer, o->x1 + 28, iy, kRecipe[i],
                   bk->inv_sel == (uint8_t)i ? 0x26282E : 0xF2EDE3);
        }
        px_str_c(layer, o->x1 + W2 / 2, o->y2 - 8, "ENTER: URET · E: KAPAT", 0x8A939C);
        return;
    }
    /* PLAY: DDA raycaster */
    const int cx = (o->x1 + o->x2) / 2;
    const int cy = (o->y1 + o->y2) / 2;
    const int horizon = cy + (int)(bk->pitch * 34.0f);
    /* rc79: akici gokyuzu (gunduz aydinligi 24..255) + pixel-art gunes/ay */
    const uint8_t dayness = oguz_blok_dayness(bk);
    const bool night = dayness < 90u;
    uint32_t sky_top = mix565(0x05081C, 0x4A9EE8, dayness);
    uint32_t sky_hor = mix565(0x141E38, 0xBFE3FF, dayness);
    if (dayness > 40u && dayness < 215u) sky_hor = mix565(sky_hor, 0xFF8A4A, 120); /* safak/batim kusagi */
    for (int y = o->y1; y <= o->y2; ++y) {
        const int t = H2 > 1 ? (y - o->y1) * 255 / H2 : 0;
        fill_rect(layer, o->x1, y, o->x2, y, mix565(sky_top, sky_hor, t), 0);
    }
    if (dayness < 80u) {
        for (int i = 0; i < 40; ++i) {
            const int sx = o->x1 + (int)((i * 37) % (W2 > 0 ? W2 : 1));
            const int sy = o->y1 + (int)((i * 23) % (H2 > 0 ? H2 / 2 : 1));
            if (sy < horizon) fill_rect(layer, sx, sy, sx, sy, 0xFFFFFF, 0);
        }
    }
    {
        const bool sun_up = bk->time >= 480u && bk->time <= 1920u;
        const float frac = sun_up ? (float)(bk->time - 480u) / 1440.0f
                                  : (bk->time >= 1920u ? (float)(bk->time - 1920u) / 960.0f
                                                       : (float)(bk->time + 480u) / 960.0f);
        const int bx2 = o->x1 + 8 + (int)(frac * (float)(W2 - 28));
        const int by2 = o->y1 + 6 + (int)((1.0f - sinf(frac * 3.14159265f)) * 22.0f);
        if (by2 < horizon - 14) {
            if (sun_up) {
                fill_rect(layer, bx2 - 2, by2 + 4, bx2 - 1, by2 + 7, 0xFFD93B, 0);
                fill_rect(layer, bx2 + 13, by2 + 4, bx2 + 14, by2 + 7, 0xFFD93B, 0);
                fill_rect(layer, bx2 + 4, by2 - 2, bx2 + 7, by2 - 1, 0xFFD93B, 0);
                fill_rect(layer, bx2 + 4, by2 + 13, bx2 + 7, by2 + 14, 0xFFD93B, 0);
                fill_rect(layer, bx2, by2, bx2 + 11, by2 + 11, 0xFFE6A0, 1);
            } else {
                fill_rect(layer, bx2, by2, bx2 + 10, by2 + 10, 0xE8EEF8, 1);
                fill_rect(layer, bx2 + 2, by2 + 2, bx2 + 3, by2 + 3, 0xB8C0D0, 0);
                fill_rect(layer, bx2 + 6, by2 + 6, bx2 + 7, by2 + 7, 0xB8C0D0, 0);
                fill_rect(layer, bx2 + 7, by2 + 2, bx2 + 8, by2 + 3, 0xC8D0E0, 0);
            }
        }
    }
    const float eye_y = bk->py + (bk->sneak ? 1.25f : 1.62f);
    const int proj_h = (int)((H2 * 0.5f) / 0.62f) + 1;
    const float tan_p = tanf(bk->pitch);
    for (int x = o->x1; x <= o->x2; ++x) {
        const float rel = ((float)(x - cx) / (float)(W2 / 2 > 0 ? W2 / 2 : 1)) * 0.62f;
        const float ry = bk->yaw + rel;
        int bx = 0, by = 0, bz = 0, nx = 0, ny = 0, nz = 0;
        float dist = 0.0f;
        const bool hit = oguz_blok_raycast(bk, bk->px, eye_y, bk->pz,
                                           sinf(ry), tan_p, cosf(ry), 26.0f,
                                           &bx, &by, &bz, &nx, &ny, &nz, &dist);
        if (!hit) continue;
        const float perp = dist * cosf(rel);
        if (perp < 0.08f) continue;
        const uint8_t block = oguz_blok_block_at(bk, bx, by, bz);
        const float hit_y = eye_y + dist * (tan_p / sqrtf(tan_p * tan_p + 1.0f));
        const int wall_h = (int)((float)proj_h / perp) + 1;
        const int mid = horizon + (int)((eye_y - (hit_y + 0.5f)) * (float)proj_h / perp);
        uint32_t col = blok_block_color(block, nx, ny, nz);
        { /* rc79: ortam aydinligi - gece kolonlar kararir */
            const uint32_t amb = 90u + (uint32_t)dayness * 165u / 255u;
            const uint32_t r2 = ((col >> 16) & 0xFFu) * amb / 255u;
            const uint32_t g2 = ((col >> 8) & 0xFFu) * amb / 255u;
            const uint32_t b2 = (col & 0xFFu) * amb / 255u;
            col = (r2 << 16) | (g2 << 8) | b2;
        }
        const int fog_t = (int)((perp - 6.0f) / 14.0f * 190.0f);
        if (fog_t > 0) col = mix565(col, sky_hor, fog_t > 190 ? 190 : fog_t);
        fill_rect(layer, x, mid - wall_h / 2, x, mid + wall_h / 2, col, 0);
        if (block == OGUZ_BLOK_TORCH) {
            if (night) { /* rc79: gece sicak mesale parlamasi (titrek) */
                const uint32_t fl = (int)((now_ms() / 140 + x) & 1) ? 0xD98A30 : 0xC47A2B;
                fill_rect(layer, x - 1, mid - 3, x + 1, mid + 3, fl, 0);
            }
            fill_rect(layer, x, mid - 1, x, mid + 1, 0xFFF2B0, 0);
        }
    }
    for (int i = 0; i < OGUZ_BLOK_MOBS; ++i)
        if (bk->mobs[i].alive)
            draw_blok_mob(layer, o, bk, &bk->mobs[i], horizon, proj_h);
    /* nisangah */
    fill_rect(layer, cx - 4, cy, cx + 4, cy, 0xFFFFFF, 0);
    fill_rect(layer, cx, cy - 4, cx, cy + 4, 0xFFFFFF, 0);
    fill_rect(layer, cx - 1, cy - 1, cx + 1, cy + 1, 0xE5484D, 0);
    /* kalpler */
    for (int i = 0; i < 10; ++i) {
        const int hx = o->x1 + 4 + i * 10, hy = o->y1 + 3;
        const int hpv = (int)bk->hp;
        const uint32_t col = hpv >= (i * 2 + 2) ? 0xE5484D : (hpv == i * 2 + 1 ? 0xB03A44 : 0x3A2020);
        fill_rect(layer, hx, hy + 1, hx + 2, hy + 3, col, 0);
        fill_rect(layer, hx + 4, hy + 1, hx + 6, hy + 3, col, 0);
        fill_rect(layer, hx, hy + 2, hx + 6, hy + 5, col, 0);
        fill_rect(layer, hx + 1, hy + 5, hx + 5, hy + 6, col, 0);
        fill_rect(layer, hx + 2, hy + 6, hx + 4, hy + 7, col, 0);
        if (hpv == i * 2 + 1) fill_rect(layer, hx + 4, hy + 1, hx + 6, hy + 7, 0x3A2020, 0);
    }
    /* gun saati simgesi */
    {
        const uint32_t sc = (bk->time > 500u && bk->time < 1900u) ? 0xFFD93B : 0xD8DEEA;
        fill_rect(layer, o->x2 - 14, o->y1 + 3, o->x2 - 5, o->y1 + 12, sc, 2);
    }
    /* hotbar */
    {
        const int bw = 22, bh = 13;
        int hx = cx - (9 * bw) / 2;
        const int hy = o->y2 - bh - 2;
        for (int i = 0; i < 9; ++i) {
            const uint8_t b = bk->hotbar[i];
            fill_rect(layer, hx, hy, hx + bw - 1, hy + bh - 1, (bk->sel == (uint8_t)i) ? 0xE3B341 : 0x101418, 1);
            fill_rect(layer, hx + 2, hy + 2, hx + bw - 3, hy + bh - 3, blok_block_color(b, 0, 0, 0), 1);
            char nb[6];
            snprintf(nb, sizeof(nb), "%u", (unsigned)bk->inv[b]);
            px_str(layer, hx + bw - 13, hy + bh - 8, nb, 0xFFFFFF);
            hx += bw;
        }
        px_str_c(layer, cx, hy - 9, oguz_blok_block_name(bk->hotbar[bk->sel]), 0xFFFFFF);
    }
    if (bk->dead) {
        fill_rect(layer, o->x1, o->y1, o->x2, o->y2, 0x30060A, 0);
        px_title_c(layer, cx, cy - 16, "OLDUNUZ", 0xFF5A4E);
        px_str_c(layer, cx, cy + 4, "ENTER: YENIDEN DOG", 0xF2EDE3);
    }
}

static void draw_games_v3_cb(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_param(e);
    lv_obj_t *obj = lv_event_get_current_target(e);
    lv_area_t o;
    lv_obj_get_coords(obj, &o);
    const palette_t *c = pal();
    fill_rect(layer, o.x1, o.y1, o.x2, o.y2, c->panel, 2);
    if (s_v3_active_game < 0) {
        /* rc57: tek afis karuseli — komsu kenarlari + neon oklar + baslik + noktalar */
        const int sel = s_app.shell.cursor % OGUZ_V3_GAME_COUNT;
        const int cx = o.x1 + (o.x2 - o.x1) / 2;
        const int card_y = o.y1 + 3;
        const int from_idx = (s_app.game_from >= 0 && s_app.game_from < OGUZ_V3_GAME_COUNT)
                                 ? s_app.game_from : -1;
        const int off = game_slide_offset();
        const bool animating = from_idx >= 0 && off < 240;
        if (!animating) {
            draw_game_poster(layer, &o, cx - 152, card_y, (sel + OGUZ_V3_GAME_COUNT - 1) % OGUZ_V3_GAME_COUNT, false);
            draw_game_poster(layer, &o, cx + 152, card_y, (sel + 1) % OGUZ_V3_GAME_COUNT, false);
            draw_game_poster(layer, &o, cx, card_y, sel, true);
        } else {
            const int dir = s_app.game_dir >= 0 ? 1 : -1;
            draw_game_poster(layer, &o, cx - dir * off, card_y, from_idx, false);
            draw_game_poster(layer, &o, cx + dir * (240 - off), card_y, sel, true);
        }
        poster_chevron(layer, o.x1 + 9, o.y1 + 34, -1, 0xFF9F43);
        poster_chevron(layer, o.x2 - 21, o.y1 + 34, 1, 0xFF9F43);
        const oguz_v3_game_meta_t *gm = oguz_v3_game_meta((oguz_v3_game_id_t)sel);
        px_title_c(layer, cx, o.y1 + 68, gm->title, c->accent);
        const int total_w = OGUZ_V3_GAME_COUNT * 11;
        for (int i = 0; i < OGUZ_V3_GAME_COUNT; ++i) {
            const int dx = cx - total_w / 2 + 5 + i * 11;
            if (i == sel) px_circle(layer, dx, o.y1 + 90, 2, 0xFF9F43);
            else px_circle(layer, dx, o.y1 + 90, 1, 0x4A5266);
        }
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_UNO) {
        draw_uno_game(layer, &o);
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_BLOK) {
        draw_blok_game(layer, &o);
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_DINO) { /* rc84: yerli Dino */
        oguz_dino_t *g = &s_v3_u.dino;
        if (g->over && g->score > s_dino_best) s_dino_best = (uint16_t)g->score;
        const int gy = o.y1 + 80;
        fill_rect(layer, o.x1, o.y1, o.x2, gy, 0x2A4A73, 0);
        fill_rect(layer, o.x1, gy, o.x2, o.y2, 0x6E5636, 0);
        for (int i = 0; i < 3; ++i) { /* bulutlar yavas kayar */
            int cxp = (int)(240.0f - fmodf(g->dist * 0.22f + (float)i * 95.0f, 280.0f)) - 20;
            fill_rect(layer, o.x1 + cxp, o.y1 + 7 + i * 6, o.x1 + cxp + 22, o.y1 + 11 + i * 6, 0x9FB6D8, 2);
        }
        const int goff = (int)g->dist % 24;
        for (int x = -goff; x < 240; x += 24)
            fill_rect(layer, o.x1 + x, gy + 3, o.x1 + x + 9, gy + 4, 0x4E3D26, 0);
        const int dx0 = o.x1 + 26, feet = gy - (int)g->y;
        const uint32_t dcol = 0x7A9B57;
        if (g->ducking) {
            fill_rect(layer, dx0, feet - 8, dx0 + 17, feet - 1, dcol, 2);
            fill_rect(layer, dx0 + 13, feet - 12, dx0 + 19, feet - 6, dcol, 1);
            fill_rect(layer, dx0 + 17, feet - 14, dx0 + 18, feet - 13, 0xFFFFFF, 0);
        } else {
            fill_rect(layer, dx0, feet - 13, dx0 + 10, feet - 3, dcol, 2);
            fill_rect(layer, dx0 + 8, feet - 19, dx0 + 14, feet - 11, dcol, 1);
            fill_rect(layer, dx0 + 12, feet - 17, dx0 + 13, feet - 16, 0xFFFFFF, 0);
            fill_rect(layer, dx0 - 3, feet - 10, dx0, feet - 6, dcol, 0);
            if (!g->jumping) {
                const int lp = (g->anim & 2) ? 1 : 0;
                fill_rect(layer, dx0 + 2, feet - 3, dx0 + 3, feet - lp, dcol, 0);
                fill_rect(layer, dx0 + 8, feet - 3, dx0 + 9, feet - (1 - lp), dcol, 0);
            } else {
                fill_rect(layer, dx0 + 3, feet - 4, dx0 + 4, feet - 1, dcol, 0);
            }
        }
        for (uint8_t i = 0; i < g->nobs; ++i) {
            const int ox = o.x1 + (int)g->obs_x[i];
            if (g->obs_kind[i] == 0u) {
                fill_rect(layer, ox + 3, gy - 15, ox + 6, gy, 0x3FA34D, 1);
                fill_rect(layer, ox, gy - 11, ox + 3, gy - 8, 0x3FA34D, 1);
                fill_rect(layer, ox + 7, gy - 12, ox + 10, gy - 6, 0x3FA34D, 1);
            } else if (g->obs_kind[i] == 1u) {
                fill_rect(layer, ox + 4, gy - 22, ox + 9, gy, 0x2E8B3F, 1);
                fill_rect(layer, ox, gy - 16, ox + 4, gy - 10, 0x2E8B3F, 1);
                fill_rect(layer, ox + 10, gy - 18, ox + 14, gy - 9, 0x2E8B3F, 1);
                fill_rect(layer, ox + 6, gy - 24, ox + 7, gy - 21, 0x2E8B3F, 0);
            } else {
                const int pyv = gy - 21;
                fill_rect(layer, ox + 4, pyv + 3, ox + 13, pyv + 6, 0x8A93A6, 1);
                fill_rect(layer, ox + 13, pyv + 2, ox + 17, pyv + 5, 0x8A93A6, 1);
                if (g->anim & 2) fill_rect(layer, ox + 6, pyv - 3, ox + 11, pyv + 3, 0xB8C2D8, 0);
                else fill_rect(layer, ox + 6, pyv + 4, ox + 11, pyv + 9, 0xB8C2D8, 0);
            }
        }
        char hb[32];
        snprintf(hb, sizeof(hb), "REKOR %u", (unsigned)(s_dino_best > g->score ? s_dino_best : g->score));
        px_str(layer, o.x2 - 4 - px_str_w(hb), o.y1 + 3, hb, c->muted);
        snprintf(hb, sizeof(hb), "%06u", (unsigned)g->score);
        px_str(layer, o.x2 - 4 - px_str_w(hb), o.y1 + 12, hb, c->text);
        if (!g->started && (now_ms() / 500) & 1)
            px_str_c(layer, o.x1 + 120, o.y1 + 34, "ENTER: BASLA", 0xFFFFFF);
        if (g->over) {
            px_title_c(layer, o.x1 + 120, o.y1 + 30, "OYUN BITTI", c->accent);
            px_str_c(layer, o.x1 + 120, o.y1 + 52, "ENTER: TEKRAR", c->text);
        }
        if (g->paused) px_str_c(layer, o.x1 + 120, o.y1 + 44, "DURAKLATILDI (P)", 0xFFC93B);
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_FLAP) { /* rc84: yerli Flap */
        oguz_flap_t *g = &s_v3_u.flap;
        if (g->over && g->score > s_flap_best) s_flap_best = g->score;
        fill_rect(layer, o.x1, o.y1, o.x2, o.y1 + 60, 0x2A4A73, 0);
        fill_rect(layer, o.x1, o.y1 + 61, o.x2, o.y2, 0x3E6B8F, 0);
        for (int i = 0; i < 3; ++i) {
            const int px0 = o.x1 + (int)g->pipe_x[i];
            const int gt = o.y1 + g->pipe_gap[i] - 19, gb = o.y1 + g->pipe_gap[i] + 19;
            fill_rect(layer, px0 + 3, o.y1, px0 + 22, gt - 5, 0x3FA34D, 0);
            fill_rect(layer, px0, gt - 5, px0 + 25, gt, 0x57C46A, 1);
            fill_rect(layer, px0 + 3, gb + 5, px0 + 22, o.y1 + 92, 0x3FA34D, 0);
            fill_rect(layer, px0, gb, px0 + 25, gb + 5, 0x57C46A, 1);
        }
        fill_rect(layer, o.x1, o.y1 + 92, o.x2, o.y2, 0x6E5636, 0);
        const int bx = o.x1 + 52, by = o.y1 + (int)g->by;
        px_circle(layer, bx, by, 6, 0xFFD93B);
        fill_rect(layer, bx - 5, by + (g->vy < 0 ? -3 : 1), bx + 1, by + (g->vy < 0 ? 0 : 4), 0xF28C28, 1);
        fill_rect(layer, bx + 5, by - 1, bx + 9, by + 1, 0xE5484D, 0);
        fill_rect(layer, bx + 2, by - 4, bx + 4, by - 2, 0xFFFFFF, 0);
        fill_rect(layer, bx + 3, by - 3, bx + 3, by - 3, 0x111111, 0);
        char sb[16];
        snprintf(sb, sizeof(sb), "%u", (unsigned)g->score);
        px_title_c(layer, o.x1 + 120, o.y1 + 6, sb, c->accent);
        snprintf(sb, sizeof(sb), "REKOR %u", (unsigned)(s_flap_best > g->score ? s_flap_best : g->score));
        px_str(layer, o.x1 + 4, o.y1 + 3, sb, c->muted);
        if (!g->started && (now_ms() / 500) & 1)
            px_str_c(layer, o.x1 + 120, o.y1 + 40, "ENTER: UC", 0xFFFFFF);
        if (g->over) {
            px_title_c(layer, o.x1 + 120, o.y1 + 34, "OYUN BITTI", c->accent);
            px_str_c(layer, o.x1 + 120, o.y1 + 56, "ENTER: TEKRAR", c->text);
        }
        if (g->paused) px_str_c(layer, o.x1 + 120, o.y1 + 48, "DURAKLATILDI (P)", 0xFFC93B);
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_BREAKOUT) { /* rc84: yerli Breakout */
        oguz_breakout_t *g = &s_v3_u.brk;
        if (g->over && g->score > s_brk_best) s_brk_best = g->score;
        static const uint32_t kRowCol[OGUZ_BRK_ROWS] = {0xE5484D, 0xF28C28, 0xFFC93B, 0x3FA34D, 0x3FA7DC};
        fill_rect(layer, o.x1, o.y1, o.x2, o.y2, 0x0B1026, 0);
        for (int r = 0; r < OGUZ_BRK_ROWS; ++r)
            for (int col = 0; col < OGUZ_BRK_COLS; ++col) {
                if (!g->bricks[r][col]) continue;
                const int bx0 = o.x1 + 8 + (int)(col * 22.4f), by0 = o.y1 + 12 + r * 8;
                fill_rect(layer, bx0, by0, bx0 + 20, by0 + 6, kRowCol[r], 1);
            }
        const int pad_x = o.x1 + (int)g->px;
        fill_rect(layer, pad_x, o.y1 + 84, pad_x + 46, o.y1 + 89, 0xEAF6FF, 2);
        fill_rect(layer, pad_x + 3, o.y1 + 84, pad_x + 43, o.y1 + 86, 0x3FA7DC, 1);
        px_circle(layer, o.x1 + (int)g->bx, o.y1 + (int)g->by, 3, 0xFFFFFF);
        char hb[40];
        snprintf(hb, sizeof(hb), "SKOR %u  CAN %u  BOLUM %u", (unsigned)g->score, (unsigned)g->lives, (unsigned)(g->level + 1u));
        px_str(layer, o.x1 + 4, o.y2 - 8, hb, c->muted);
        if (g->level_flash) px_str_c(layer, o.x1 + 120, o.y1 + 60, "BOLUM TAMAM!", 0x3FA34D);
        if (g->stuck && g->started && (now_ms() / 500) & 1)
            px_str_c(layer, o.x1 + 120, o.y1 + 62, "ENTER: TOP", 0xFFFFFF);
        if (!g->started && (now_ms() / 500) & 1)
            px_str_c(layer, o.x1 + 120, o.y1 + 62, "ENTER: BASLA", 0xFFFFFF);
        if (g->over) {
            px_title_c(layer, o.x1 + 120, o.y1 + 36, "OYUN BITTI", c->accent);
            px_str_c(layer, o.x1 + 120, o.y1 + 58, "ENTER: TEKRAR", c->text);
        }
        if (g->paused) px_str_c(layer, o.x1 + 120, o.y1 + 50, "DURAKLATILDI (P)", 0xFFC93B);
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_MAZE) { /* rc84: yerli Labirent */
        oguz_maze_t *g = &s_v3_u.maze;
        if (g->score > s_maze_best) s_maze_best = g->score;
        fill_rect(layer, o.x1, o.y1, o.x2, o.y2, 0x0B1026, 0);
        for (int ty = 0; ty < OGUZ_MAZE_H; ++ty)
            for (int tx = 0; tx < OGUZ_MAZE_W; ++tx) {
                const int px0 = o.x1 + tx * 12, py0 = o.y1 + ty * 12;
                const float ddx = (float)tx * 12.0f + 6.0f - g->px, ddy = (float)ty * 12.0f + 6.0f - g->py;
                const float dd = sqrtf(ddx * ddx + ddy * ddy);
                uint32_t col;
                if (g->wall[ty][tx]) col = dd < 36.0f ? 0x3A4A6E : (dd < 62.0f ? 0x232F47 : 0x121A2C);
                else col = dd < 36.0f ? 0x1B2C4E : (dd < 62.0f ? 0x142238 : 0x0B1026);
                fill_rect(layer, px0, py0, px0 + 11, py0 + 11, col, 0);
                if (g->wall[ty][tx] && dd < 36.0f)
                    fill_rect(layer, px0, py0, px0 + 11, py0, 0x5A6E96, 0);
                if (g->item[ty][tx] == 1u && dd < 62.0f)
                    px_circle(layer, px0 + 6, py0 + 6, 3, 0xFFC93B);
                if (g->item[ty][tx] == 2u) {
                    const uint32_t pc = ((now_ms() / 200) & 1) ? 0x7C3AED : 0xC4B5FD;
                    fill_rect(layer, px0 + 1, py0 + 1, px0 + 10, py0 + 10, 0x7C3AED, 2);
                    fill_rect(layer, px0 + 4, py0 + 4, px0 + 7, py0 + 7, pc, 1);
                }
            }
        px_circle(layer, o.x1 + (int)g->px, o.y1 + (int)g->py, 4, 0xFFD93B);
        fill_rect(layer, o.x1 + (int)g->px - 1, o.y1 + (int)g->py - 2, o.x1 + (int)g->px, o.y1 + (int)g->py - 1, 0xFFFFFF, 0);
        char hb[48];
        snprintf(hb, sizeof(hb), "SKOR %u  BOLUM %u", (unsigned)g->score, (unsigned)g->level);
        px_str(layer, o.x1 + 4, o.y1 + 2, hb, 0xEAF6FF);
        if (g->level_flash) px_title_c(layer, o.x1 + 120, o.y1 + 38, "BOLUM TAMAM", c->accent);
        if (g->paused) px_str_c(layer, o.x1 + 120, o.y1 + 58, "DURAKLATILDI (P)", 0xFFC93B);
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_STACK) { /* rc84: yerli Stack */
        oguz_stack_t *g = &s_v3_u.stack;
        if (g->over && g->score > s_stack_best) s_stack_best = g->score;
        static const uint32_t kLayCol[6] = {0xE5484D, 0xF28C28, 0xFFC93B, 0x3FA34D, 0x3FA7DC, 0x9B7EDE};
        fill_rect(layer, o.x1, o.y1, o.x2, o.y1 + 50, 0x2A4A73, 0);
        fill_rect(layer, o.x1, o.y1 + 51, o.x2, o.y2, 0x1D3A5F, 0);
        const int base_y = o.y1 + 90;
        fill_rect(layer, o.x1 + 4, base_y, o.x2 - 4, o.y1 + 94, 0x3A4356, 1);
        const int first = g->n > 12u ? (int)g->n - 12 : 0;
        for (int i = first; i < (int)g->n; ++i) {
            const int ly = base_y - (i + 1) * 7;
            const int lx0 = o.x1 + (int)g->lx[i];
            fill_rect(layer, lx0, ly, lx0 + (int)g->lw[i] - 1, ly + 6, kLayCol[i % 6], 1);
            if (i == (int)g->n - 1 && g->perfect_flash)
                fill_rect(layer, lx0, ly, lx0 + (int)g->lw[i] - 1, ly, 0xFFFFFF, 0);
        }
        if (!g->over) {
            const int ly = base_y - ((int)g->n + 1) * 7;
            const int lx0 = o.x1 + (int)g->cur_x;
            const int lw0 = (int)g->lw[g->n - 1u];
            fill_rect(layer, lx0, ly, lx0 + lw0 - 1, ly + 6, kLayCol[g->n % 6], 1);
            fill_rect(layer, lx0, ly, lx0 + lw0 - 1, ly, 0x0B1026, 0);
            fill_rect(layer, lx0, ly + 6, lx0 + lw0 - 1, ly + 6, 0x0B1026, 0);
        }
        char hb[40];
        snprintf(hb, sizeof(hb), "SKOR %u  REKOR %u", (unsigned)g->score,
                 (unsigned)(s_stack_best > g->score ? s_stack_best : g->score));
        px_str(layer, o.x1 + 4, o.y1 + 3, hb, 0xEAF6FF);
        if (!g->started && (now_ms() / 500) & 1)
            px_str_c(layer, o.x1 + 120, o.y1 + 30, "ENTER: BASLA", 0xFFFFFF);
        if (g->over) {
            px_title_c(layer, o.x1 + 120, o.y1 + 34, "OYUN BITTI", c->accent);
            px_str_c(layer, o.x1 + 120, o.y1 + 56, "ENTER: TEKRAR", c->text);
        }
        if (g->paused) px_str_c(layer, o.x1 + 120, o.y1 + 48, "DURAKLATILDI (P)", 0xFFC93B);
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_SNAKE) { /* rc84: yerli Snake */
        oguz_snake_t *g = &s_v3_u.snake;
        if (g->over && g->score > s_snake_best) s_snake_best = g->score;
        for (int cy = 0; cy < OGUZ_SNAKE_H; ++cy)
            for (int cx = 0; cx < OGUZ_SNAKE_W; ++cx)
                fill_rect(layer, o.x1 + cx * 8, o.y1 + cy * 8, o.x1 + cx * 8 + 7, o.y1 + cy * 8 + 7,
                          ((cx + cy) & 1) ? 0x142238 : 0x182A44, 0);
        px_circle(layer, o.x1 + g->food_x * 8 + 4, o.y1 + g->food_y * 8 + 4,
                  ((now_ms() / 300) & 1) ? 3 : 2, 0xE5484D);
        float f = g->step_time > 0.0f ? g->step_acc / g->step_time : 0.0f;
        if (f < 0.0f) f = 0.0f;
        if (f > 1.0f) f = 1.0f;
        if (!g->started || g->over) f = 1.0f;
        for (int i = (int)g->len - 1; i >= 0; --i) {
            const float ix = (float)g->px_[i] + ((float)g->sx[i] - (float)g->px_[i]) * f;
            const float iy = (float)g->py_[i] + ((float)g->sy[i] - (float)g->py_[i]) * f;
            const int cxp = o.x1 + (int)(ix * 8.0f);
            const int cyp = o.y1 + (int)(iy * 8.0f);
            const uint32_t col = i == 0 ? 0x7EE787 : ((i & 1) ? 0x3FA34D : 0x2E7D3B);
            fill_rect(layer, cxp, cyp, cxp + 7, cyp + 7, col, 2);
        }
        { /* gozler */
            const int hx = o.x1 + (int)(((float)g->px_[0] + ((float)g->sx[0] - (float)g->px_[0]) * f) * 8.0f);
            const int hy = o.y1 + (int)(((float)g->py_[0] + ((float)g->sy[0] - (float)g->py_[0]) * f) * 8.0f);
            const int ex = g->dx, ey = g->dy;
            fill_rect(layer, hx + 3 + ex * 2 - ey * 2, hy + 3 + ey * 2 - ex * 2, hx + 4 + ex * 2 - ey * 2, hy + 4 + ey * 2 - ex * 2, 0xFFFFFF, 0);
            fill_rect(layer, hx + 3 + ex * 2 + ey * 2, hy + 3 + ey * 2 + ex * 2, hx + 4 + ex * 2 + ey * 2, hy + 4 + ey * 2 + ex * 2, 0xFFFFFF, 0);
        }
        char hb[40];
        snprintf(hb, sizeof(hb), "SKOR %u  REKOR %u", (unsigned)g->score,
                 (unsigned)(s_snake_best > g->score ? s_snake_best : g->score));
        px_str(layer, o.x1 + 4, o.y1 + 2, hb, 0xEAF6FF);
        if (!g->started && (now_ms() / 500) & 1)
            px_str_c(layer, o.x1 + 120, o.y1 + 42, "OK: BASLA", 0xFFFFFF);
        if (g->over) {
            px_title_c(layer, o.x1 + 120, o.y1 + 36, "OYUN BITTI", c->accent);
            px_str_c(layer, o.x1 + 120, o.y1 + 58, "ENTER: TEKRAR", c->text);
        }
        if (g->paused) px_str_c(layer, o.x1 + 120, o.y1 + 50, "DURAKLATILDI (P)", 0xFFC93B);
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_PACMAN) {
        const int ox = o.x1 + 44, oy = o.y1 + 4;
        for (int r = 0; r < OGUZ_PAC_H; ++r) {
            for (int k = 0; k < OGUZ_PAC_W; ++k) {
                const int cx = ox + k * 8, cy = oy + r * 8;
                const uint8_t cell = s_v3_pac.map[r][k];
                if (cell == 1) {
                    /* rc57: neon kenarli duvar — dis lacivert govde, parlak iz, koyu ic */
                    fill_rect(layer, cx, cy, cx + 7, cy + 7, 0x1D3A75, 1);
                    fill_rect(layer, cx + 1, cy + 1, cx + 6, cy + 1, 0x4C8DFF, 0);
                    fill_rect(layer, cx + 1, cy + 6, cx + 6, cy + 6, 0x4C8DFF, 0);
                    fill_rect(layer, cx + 1, cy + 1, cx + 1, cy + 6, 0x4C8DFF, 0);
                    fill_rect(layer, cx + 6, cy + 1, cx + 6, cy + 6, 0x4C8DFF, 0);
                    fill_rect(layer, cx + 3, cy + 3, cx + 4, cy + 4, c->panel, 0);
                } else if (cell == 2) {
                    fill_rect(layer, cx + 3, cy + 3, cx + 4, cy + 4, 0xF2E9C9, 0);
                } else if (cell == 3) {
                    const int ps = (s_v3_pac.anim & 8) ? 5 : 3;
                    fill_rect(layer, cx + 4 - ps / 2, cy + 4 - ps / 2, cx + 3 + ps / 2, cy + 3 + ps / 2, 0xFFD93B, 2);
                }
            }
        }
        const int pcx = ox + s_v3_pac.px * 8 + 4, pcy = oy + s_v3_pac.py * 8 + 4;
        px_circle(layer, pcx, pcy, 3, 0xFFCC33);
        if (s_v3_pac.anim & 4) {
            if (s_v3_pac.pdx > 0) fill_rect(layer, pcx + 1, pcy - 1, pcx + 3, pcy + 1, c->panel, 0);
            else if (s_v3_pac.pdx < 0) fill_rect(layer, pcx - 3, pcy - 1, pcx - 1, pcy + 1, c->panel, 0);
            else if (s_v3_pac.pdy > 0) fill_rect(layer, pcx - 1, pcy + 1, pcx + 1, pcy + 3, c->panel, 0);
            else if (s_v3_pac.pdy < 0) fill_rect(layer, pcx - 1, pcy - 3, pcx + 1, pcy - 1, c->panel, 0);
        }
        for (int g = 0; g < 2; ++g) {
            const int gx = ox + s_v3_pac.gx[g] * 8 + 4, gy = oy + s_v3_pac.gy[g] * 8 + 4;
            const uint32_t gc = s_v3_pac.power_ticks ? 0x2F6FED : (g == 0 ? 0xE5484D : 0xF778BA);
            px_circle(layer, gx, gy, 3, gc);
            fill_rect(layer, gx - 3, gy + 2, gx + 3, gy + 3, gc, 0);
            const int edx = (s_v3_pac.px > s_v3_pac.gx[g]) ? 1 : (s_v3_pac.px < s_v3_pac.gx[g] ? -1 : 0);
            const int edy = (s_v3_pac.py > s_v3_pac.gy[g]) ? 1 : (s_v3_pac.py < s_v3_pac.gy[g] ? -1 : 0);
            fill_rect(layer, gx - 2 + edx, gy - 2 + edy, gx - 1 + edx, gy - 1 + edy, 0xFFFFFF, 0);
            fill_rect(layer, gx + 1 + edx, gy - 2 + edy, gx + 2 + edx, gy - 1 + edy, 0xFFFFFF, 0);
        }
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_DOOM) {
        const oguz_doom_t *dm = &s_v3_u.doom;
        const int w_px = o.x2 - o.x1, h_px = o.y2 - o.y1;
        const int mid = o.y1 + h_px / 2;
        fill_rect(layer, o.x1, o.y1, o.x2, mid - 1, 0x1B1E28, 0);
        fill_rect(layer, o.x1, mid, o.x2, o.y2, 0x2E241F, 0);
        for (int i = 0; i < 48; ++i) {
            const float rel = ((float)i / 47.0f - 0.5f) * 1.1f;
            uint8_t hit = 0;
            float d = oguz_doom_cast_ray(dm, rel, &hit);
            if (d < 0.2f) d = 0.2f;
            int col_h = (int)((float)h_px / d);
            if (col_h > h_px) col_h = h_px;
            const int x1 = o.x1 + (i * w_px) / 48;
            const int x2 = o.x1 + ((i + 1) * w_px) / 48;
            const int y1 = mid - col_h / 2;
            const int y2 = mid + col_h / 2;
            uint32_t wc;
            if (d > 7.0f) wc = (hit == 2) ? 0x7A3428 : (hit == 3) ? 0x3F5F42 : 0x4A5158;
            else wc = (hit == 2) ? 0xB04A3A : (hit == 3) ? 0x5E8C61 : 0x8A939C;
            if (hit == 0) wc = 0x333A42;
            fill_rect(layer, x1, y1, x2, y2, wc, 0);
            /* rc57: tugla dokusu — yatay derz cizgileri mesafeyle seyrelesir */
            if (col_h > 14) {
                const int step = col_h / 8;
                const uint32_t dc = map_shade(wc, 3, 5);
                for (int yy = y1 + step; yy < y2; yy += step) fill_rect(layer, x1, yy, x2, yy, dc, 0);
            }
        }
        /* rc52: düşen ödüller (cephane sarı kutu, can beyaz+haç) */
        for (int s2 = 0; s2 < OGUZ_DOOM_LOOT; ++s2) {
            if (dm->loot_kind[s2] == 0) continue;
            const float dx = dm->loot_x[s2] - dm->px;
            const float dy = dm->loot_y[s2] - dm->py;
            const float dist = sqrtf(dx * dx + dy * dy);
            float rel = atan2f(dy, dx) - dm->angle;
            while (rel > 3.14159f) rel -= 6.28318f;
            while (rel < -3.14159f) rel += 6.28318f;
            if (fabsf(rel) > 0.55f || dist > oguz_doom_cast_ray(dm, rel, NULL) + 0.25f) continue;
            int sz = (int)((float)h_px * 0.35f / (dist > 0.4f ? dist : 0.4f));
            if (sz > h_px / 2) sz = h_px / 2;
            if (sz < 5) sz = 5;
            const int sx = o.x1 + w_px / 2 + (int)(rel / 0.55f * (float)(w_px / 2));
            const int ly = mid + sz / 2;
            if (dm->loot_kind[s2] == 1) {
                fill_rect(layer, sx - sz / 2, ly - sz / 2, sx + sz / 2, ly + sz / 2, 0xE3B341, 1);
                fill_rect(layer, sx - sz / 2, ly - 1, sx + sz / 2, ly + 1, 0x5A4632, 0);
            } else {
                fill_rect(layer, sx - sz / 2, ly - sz / 2, sx + sz / 2, ly + sz / 2, 0xF2EDE3, 1);
                fill_rect(layer, sx - 1, ly - sz / 3, sx + 1, ly + sz / 3, 0xD64541, 0);
                fill_rect(layer, sx - sz / 3, ly - 1, sx + sz / 3, ly + 1, 0xD64541, 0);
            }
        }
        /* rc52: beş canavar — tipe göre renk/boy (virüs, koşucu, iri brute) */
        for (int pass = 1; pass >= 0; --pass) {
            for (int i = 0; i < OGUZ_DOOM_ENEMIES; ++i) {
                if (!dm->ealive[i]) continue;
                const int want_pass = (dm->etype[i] == OGUZ_EVIL_BRUTE) ? 0 : 1;
                if (want_pass != pass) continue;
                const float dx = dm->ex[i] - dm->px;
                const float dy = dm->ey[i] - dm->py;
                const float dist = sqrtf(dx * dx + dy * dy);
                float rel = atan2f(dy, dx) - dm->angle;
                while (rel > 3.14159f) rel -= 6.28318f;
                while (rel < -3.14159f) rel += 6.28318f;
                if (fabsf(rel) > 0.55f) continue;
                if (dist > oguz_doom_cast_ray(dm, rel, NULL) + 0.2f) continue;
                uint32_t body, head;
                int wf;
                if (dm->etype[i] == OGUZ_EVIL_RUNNER)      { body = 0xF39C3D; head = 0xFFB75E; wf = 3; }
                else if (dm->etype[i] == OGUZ_EVIL_BRUTE)  { body = 0xA93226; head = 0xC0392B; wf = 5; }
                else                                       { body = 0x5F9E46; head = 0x7BC950; wf = 4; }
                if (dm->eflash[i] > 0) { body = 0xFFFFFF; head = 0xFFFFFF; }
                int eh = (int)((float)h_px * 1.15f / (dist > 0.3f ? dist : 0.3f));
                if (eh > h_px) eh = h_px;
                if (eh < 8) eh = 8;
                const int ew = eh * 3 / 4;
                const int sx = o.x1 + w_px / 2 + (int)(rel / 0.55f * (float)(w_px / 2));
                const int ey1 = mid - eh / 2, ey2 = mid + eh / 2;
                fill_rect(layer, sx - ew / 2, ey1 + eh / 4, sx + ew / 2, ey2, body, 2);
                fill_rect(layer, sx - ew / 3, ey1, sx + ew / 3, ey1 + eh / 3, head, 2);
                /* antenler / boynuzlar */
                fill_rect(layer, sx - ew / 2, ey1 - 2, sx - ew / 2 + 2, ey1 + eh / 6, 0xD8D3C3, 0);
                fill_rect(layer, sx + ew / 2 - 2, ey1 - 2, sx + ew / 2, ey1 + eh / 6, 0xD8D3C3, 0);
                /* gözler */
                const int gw = ew / 6 + 1;
                if (dm->eflash[i] == 0) {
                    fill_rect(layer, sx - ew / 6 - gw / 2, ey1 + eh / 6, sx - ew / 6 + gw / 2, ey1 + eh / 6 + gw, 0xFFD93B, 0);
                    fill_rect(layer, sx + ew / 6 - gw / 2, ey1 + eh / 6, sx + ew / 6 + gw / 2, ey1 + eh / 6 + gw, 0xFFD93B, 0);
                }
                /* ayak/pençe şeridi */
                fill_rect(layer, sx - ew / 2, ey2 - eh / (wf + 4), sx + ew / 2, ey2, (uint32_t)(body & 0x9A9A9Au), 0);
            }
        }
        /* rc57: mesale titremesi — iki yandaki glow tick ile nabiz atar */
        {
            const int fl = 4 + (int)((now_ms() / 90) % 3);
            px_circle(layer, o.x1 + 13, mid - 8, fl + 2, 0x7A4A12);
            px_circle(layer, o.x1 + 13, mid - 8, fl, 0xFF8C1A);
            px_circle(layer, o.x2 - 13, mid - 8, fl + 2, 0x7A4A12);
            px_circle(layer, o.x2 - 13, mid - 8, fl, 0xFF8C1A);
        }
        const int cx = o.x1 + w_px / 2;
        const int bob = (dm->tick & 16u) ? 1 : 0;
        const int wy = o.y2 - bob;
        /* rc52: silaha göre alt görüntü + namlu alevi */
        if (dm->weapon == OGUZ_WEP_FLAME) {
            fill_rect(layer, cx - 5, wy - 8, cx + 5, wy, 0x8A5A2B, 1);
            fill_rect(layer, cx - 3, wy - 16, cx + 3, wy - 8, 0x565E68, 0);
            if (dm->muzzle) {
                fill_rect(layer, cx - 4, mid - 4, cx + 4, mid + 4, 0xFF8C1A, 2);
                fill_rect(layer, cx - 2, mid - 2, cx + 2, mid + 2, 0xFFD93B, 2);
            }
        } else if (dm->weapon == OGUZ_WEP_MISSILE) {
            fill_rect(layer, cx - 8, wy - 13, cx + 8, wy, 0x4A5158, 1);
            fill_rect(layer, cx - 8, wy - 13, cx + 8, wy - 9, 0x2B2F36, 1);
            fill_rect(layer, cx - 2, wy - 16, cx + 2, wy - 13, 0x8A939C, 0);
            if (dm->muzzle) px_circle(layer, cx, mid - 1, 5, 0xFFD93B);
        } else if (dm->weapon == OGUZ_WEP_MG) {
            fill_rect(layer, cx - 3, wy - 18, cx + 3, wy, 0x2B2F36, 1);
            fill_rect(layer, cx - 1, wy - 24, cx + 1, wy - 18, 0x565E68, 0);
            fill_rect(layer, cx - 6, wy - 5, cx + 6, wy, 0x3A3F47, 1);
            if (dm->muzzle) px_circle(layer, cx, wy - 26, 4, 0xFFD93B);
        } else {
            fill_rect(layer, cx - 4, wy - 15, cx + 4, wy - 6, 0x3A3F47, 1);
            fill_rect(layer, cx - 2, wy - 21, cx + 2, wy - 14, 0x565E68, 0);
            fill_rect(layer, cx - 6, wy - 5, cx + 6, wy, 0x2B2F36, 1);
            if (dm->muzzle) px_circle(layer, cx, wy - 23, 3, 0xFFD93B);
        }
        fill_rect(layer, cx - 3, mid, cx + 3, mid + 1, c->accent, 0);
        fill_rect(layer, cx, mid - 3, cx + 1, mid + 3, c->accent, 0);
        /* rc54 HUD: CAN barı sol üstte büyük ve net; cephane sağ altta */
        const int hy = o.y2 - 11;
        px_str(layer, o.x1 + 5, o.y1 + 2, "CAN", 0xF2EDE3);
        fill_rect(layer, o.x1 + 5, o.y1 + 10, o.x1 + 105, o.y1 + 17, 0x11151C, 1);
        const int hpw = (int)dm->hp;
        const uint32_t hpc = dm->hp > 50 ? 0x46C26A : (dm->hp > 25 ? 0xE3B341 : 0xE5484D);
        if (hpw > 0) fill_rect(layer, o.x1 + 6, o.y1 + 11, o.x1 + 6 + hpw, o.y1 + 16, hpc, 1);
        char hud[20];
        snprintf(hud, sizeof(hud), "%s %u", oguz_doom_weapon_name(dm->weapon), (unsigned)dm->ammo);
        px_str(layer, o.x2 - 4 - (int)px_str_w(hud), o.y1 + 2, hud, 0xF2EDE3);
        fill_rect(layer, o.x2 - 63, hy, o.x2 - 4, hy + 6, 0x11151C, 1);
        const int has = dm->ammo;
        fill_rect(layer, o.x2 - 62, hy + 1, o.x2 - 62 + (has > 59 ? 59 : has), hy + 5, 0xFFD93B, 1);
        if (dm->over || dm->won) {
            px_str_c(layer, o.x1 + w_px / 2, mid - 22, dm->won ? "TEMIZLENDI" : "OLDUNUZ", 0xFF5A4E);
            px_str_c(layer, o.x1 + w_px / 2, mid - 12, "YENIDEN: ENTER", 0xF2EDE3);
        }
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_SOLITAIRE) {
        const uint32_t kRed = 0xD64541, kBlack = 0x26282E;
        /* rc78: Vista yesili cuha (cam vurgulu bantlar) */
        fill_rect(layer, o.x1, o.y1, o.x2, o.y1 + 22, 0x177A44, 0);
        fill_rect(layer, o.x1, o.y1 + 22, o.x2, o.y2, 0x0E5A30, 0);
        fill_rect(layer, o.x1, o.y1, o.x2, o.y1 + 2, 0x2FA866, 0);
        for (int f = 0; f < 4; ++f) {
            const int fx = o.x1 + 8 + f * 28;
            const uint32_t sc = (f == 1 || f == 2) ? kRed : kBlack;
            fill_rect(layer, fx, o.y1 + 3, fx + 23, o.y1 + 19, 0xF2F2F2, 2);
            fill_rect(layer, fx, o.y1 + 3, fx + 23, o.y1 + 4, sc, 2);
            if (s_v3_u.sol.found[f]) {
                char rb[4]; px_rank_str(rb, sizeof(rb), s_v3_u.sol.found[f]);
                px_str_c(layer, fx + 12, o.y1 + 6, rb, sc);
                draw_suit_shape(layer, fx + 8, o.y1 + 11, (uint8_t)f, sc);
            } else {
                draw_suit_shape(layer, fx + 8, o.y1 + 6, (uint8_t)f, 0x9AA3AD);
            }
        }
        /* rc78: ust bilgi — Skor · Sure · Hamle (sag serit) */
        {
            char hb[24];
            const int sec = (int)((now_ms() - s_sol_start_ms) / 1000);
            snprintf(hb, sizeof(hb), "SKOR %u", (unsigned)s_v3_u.sol.score);
            px_str(layer, o.x2 - 62, o.y1 + 1, hb, 0xFFF2B0);
            snprintf(hb, sizeof(hb), "H%u %d:%02d", (unsigned)s_v3_u.sol.moves, sec / 60, sec % 60);
            px_str(layer, o.x2 - 62, o.y1 + 11, hb, 0xD8F2C8);
            if (s_v3_u.sol.won) px_str(layer, o.x2 - 62, o.y1 + 21, "KAZANDIN!", 0xFFD93B);
        }
        const int stx = o.x1 + 116;
        if (s_v3_u.sol.stock_len > 0) {
            fill_rect(layer, stx, o.y1 + 3, stx + 23, o.y1 + 19, 0x2B3A55, 2);
            fill_rect(layer, stx + 3, o.y1 + 6, stx + 20, o.y1 + 16, 0x3A4E75, 1);
            const uint8_t card = s_v3_u.sol.stock[s_v3_u.sol.stock_pos];
            const uint8_t suit = (uint8_t)((card - 1) / 13);
            const uint8_t rank = (uint8_t)(((card - 1) % 13) + 1);
            const uint32_t sc = (suit == 1 || suit == 2) ? kRed : kBlack;
            const int tx2 = stx + 28;
            char rb[4]; px_rank_str(rb, sizeof(rb), rank);
            fill_rect(layer, tx2, o.y1 + 3, tx2 + 23, o.y1 + 19, 0xF2F2F2, 2);
            px_str_c(layer, tx2 + 12, o.y1 + 6, rb, sc);
            draw_suit_shape(layer, tx2 + 8, o.y1 + 11, suit, sc);
        }
        for (int col = 0; col < 7; ++col) {
            const int cx = o.x1 + 8 + col * 32;
            const bool cur = (col == s_v3_u.sol.cursor_col);
            const bool sel = (col == s_v3_u.sol.selected_col);
            fill_rect(layer, cx, o.y1 + 25, cx + 27, o.y1 + 27, sel ? 0xE3B341 : (cur ? c->text : c->border), 0);
            const uint8_t len = s_v3_u.sol.tab_len[col];
            /* rc52: kayma derinlige gore sikisir; her acik kart rank+suit gosterir */
            const int rstep = (len <= 8) ? 7 : 6;
            for (uint8_t r = 0; r < len && r < 12; ++r) {
                const int ry = o.y1 + 29 + r * rstep;
                if (ry + 12 > o.y2) break;
                const uint8_t card = s_v3_u.sol.tableau[col][r];
                const bool hid = (r < s_v3_u.sol.tab_hidden[col]);
                if (hid) {
                    fill_rect(layer, cx, ry, cx + 27, ry + 12, 0x2B3A55, 1);
                    fill_rect(layer, cx + 2, ry + 3, cx + 25, ry + 10, 0x3A4E75, 1);
                } else {
                    const uint8_t suit = (uint8_t)((card - 1) / 13);
                    const uint32_t sc = (suit == 1 || suit == 2) ? kRed : kBlack;
                    fill_rect(layer, cx + 2, ry + 2, cx + 29, ry + 13, 0x06281A, 1); /* rc78: kart golgesi */
                    fill_rect(layer, cx, ry, cx + 27, ry + 12, 0xFBF6E8, 1);
                    fill_rect(layer, cx, ry, cx + 2, ry + 12, sc, 0);
                    /* rc52: ustte kalan 6-7px'e rank (sol) + suit (sag) sigdirildi */
                    char rb[4]; px_rank_str(rb, sizeof(rb), (uint8_t)(((card - 1) % 13) + 1));
                    px_str(layer, cx + 4, ry + 1, rb, sc);
                    draw_suit_shape(layer, cx + 18, ry + 1, suit, sc);
                    if (sel && r + 1 == len) {
                        fill_rect(layer, cx - 1, ry - 1, cx + 28, ry - 1, 0xE3B341, 0);
                        fill_rect(layer, cx - 1, ry + 12, cx + 28, ry + 12, 0xE3B341, 0);
                    }
                }
            }
            if (len == 0) px_str_c(layer, cx + 14, o.y1 + 33, "K", 0x9AA3AD);
        }
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_OKEY) {
        static const uint32_t kSuitCol[4] = {0x26282E, 0xD64541, 0x2F7DE1, 0x3FA34D};
        static const uint32_t kSkin[4] = {0xE8B88A, 0xF2C9A0, 0xD9A066, 0xE8B88A};
        static const uint32_t kHair[4] = {0x3A2A1A, 0x141414, 0x7A4A12, 0x2A2A3A};
        const oguz_okey_t *ok = &s_v3_u.okey;
        /* koyu zumrut cuha */
        fill_rect(layer, o.x1, o.y1, o.x2, o.y1 + 24, 0x0E4A2C, 0);
        fill_rect(layer, o.x1, o.y1 + 24, o.x2, o.y2, 0x14532D, 0);
        fill_rect(layer, o.x1, o.y1, o.x2, o.y1 + 2, 0x1B6B42, 0);
        /* 3 bot paneli: pixel portre + ad + tas sayisi */
        static const char *const kBotName[3] = {"ECE", "KEREM", "LALE"};
        for (int b = 0; b < 3; ++b) {
            const int px = o.x1 + 3 + b * 79;
            const bool active = (ok->turn_player == (uint8_t)(b + 1));
            fill_rect(layer, px, o.y1 + 3, px + 75, o.y1 + 22, active ? 0x8A6A1F : 0x0B3D24, 2);
            /* portre (14x14) */
            fill_rect(layer, px + 2, o.y1 + 5, px + 13, o.y1 + 18, kSkin[b + 1], 1);
            fill_rect(layer, px + 2, o.y1 + 5, px + 13, o.y1 + 8, kHair[b + 1], 1);
            fill_rect(layer, px + 4, o.y1 + 10, px + 5, o.y1 + 12, 0x141414, 0);
            fill_rect(layer, px + 9, o.y1 + 10, px + 10, o.y1 + 12, 0x141414, 0);
            fill_rect(layer, px + 5, o.y1 + 15, px + 10, o.y1 + 16, 0x8A4A3A, 0);
            fill_rect(layer, px + 2, o.y1 + 18, px + 13, o.y1 + 20, 0x2F6FED, 0);
            px_str(layer, px + 17, o.y1 + 5, kBotName[b], active ? 0xFFF2B0 : 0xF2EDE3);
            char cb2[12];
            snprintf(cb2, sizeof(cb2), "TAS %u", (unsigned)ok->bot_count[b]);
            px_str(layer, px + 17, o.y1 + 14, cb2, active ? 0x26282E : 0x8A939C);
            if (active && (now_ms() / 350) % 2 == 0)
                px_str(layer, px + 62, o.y1 + 5, ">>", 0xFFD93B);
        }
        /* orta sira: gosterge + okey + iskarta + tur bilgisi */
        const int mid_y = o.y1 + 26;
        {
            const uint8_t ind = ok->indicator;
            const int ix = o.x1 + 8;
            fill_rect(layer, ix, mid_y, ix + 19, mid_y + 22, 0xF2EDE3, 2);
            fill_rect(layer, ix, mid_y, ix + 19, mid_y + 3, ind ? kSuitCol[(ind - 1) / 13] : 0x9AA3AD, 2);
            if (ind) {
                char nb[3];
                snprintf(nb, sizeof(nb), "%u", (unsigned)(((ind - 1) % 13) + 1));
                px_str_c(layer, ix + 10, mid_y + 7, nb, kSuitCol[(ind - 1) / 13]);
                px_char(layer, ix + 7, mid_y + 15, "SHDC"[(ind - 1) / 13], kSuitCol[(ind - 1) / 13]);
            }
            px_str(layer, ix, mid_y + 24, "GOSTERGE", 0x8A939C);
        }
        {
            const int ix = o.x1 + 32;
            fill_rect(layer, ix, mid_y, ix + 19, mid_y + 22, 0xE3B341, 2);
            px_str_c(layer, ix + 10, mid_y + 8, "OK", 0x26282E);
            px_str(layer, ix + 1, mid_y + 24, "OKEY TAS", 0x8A939C);
        }
        {
            const int dx2 = o.x1 + 58;
            const uint8_t d = ok->discard_top;
            fill_rect(layer, dx2, mid_y, dx2 + 19, mid_y + 22, d ? 0xF2EDE3 : 0x232830, 2);
            if (d) {
                char nb[3];
                snprintf(nb, sizeof(nb), "%u", (unsigned)(((d - 1) % 13) + 1));
                px_str_c(layer, dx2 + 10, mid_y + 7, nb, kSuitCol[(d - 1) / 13]);
                fill_rect(layer, dx2, mid_y, dx2 + 19, mid_y + 3, kSuitCol[(d - 1) / 13], 2);
            } else {
                px_str_c(layer, dx2 + 10, mid_y + 8, "AT", 0x8A939C);
            }
            px_str(layer, dx2, mid_y + 24, "ISKARTA", 0x8A939C);
        }
        /* tur durumu + sure cubugu */
        {
            const int tx = o.x1 + 92;
            char tb[40];
            if (ok->won) {
                snprintf(tb, sizeof(tb), "ACTIN! KAZANDIN");
                px_str(layer, tx, mid_y + 2, tb, 0xFFD93B);
            } else if (ok->winner > 1u) {
                snprintf(tb, sizeof(tb), "%s KAZANDI", ok->winner == 2u ? "ECE" : (ok->winner == 3u ? "KEREM" : "LALE"));
                px_str(layer, tx, mid_y + 2, tb, 0xFF5A4E);
            } else if (ok->turn_player == 0u) {
                px_str(layer, tx, mid_y + 2, "SENIN SIRAN", 0xFFF2B0);
                const int64_t el = now_ms() - s_okey_turn_start_ms;
                const int frac = (int)(((20000 - (el > 0 ? el : 0)) * 130) / 20000);
                fill_rect(layer, tx, mid_y + 12, tx + 130, mid_y + 17, 0x06281A, 1);
                fill_rect(layer, tx, mid_y + 12, tx + (frac < 0 ? 0 : (frac > 130 ? 130 : frac)), mid_y + 17,
                          el > 15000 ? 0xE5484D : 0xFFC93B, 1);
                int can_open = 0;
                {
                    uint8_t cnt = 0;
                    for (int i = 0; i < OGUZ_OKEY_RACK; ++i) if (ok->rack[i]) ++cnt;
                    can_open = (cnt == 15u && oguz_okey_rack_can_open(ok->rack, ok->okey_tile)) ? 1 : 0;
                }
                if (can_open && (now_ms() / 300) % 2 == 0)
                    px_str(layer, tx + 88, mid_y + 2, "AC!", 0xFF5A4E);
            } else {
                snprintf(tb, sizeof(tb), "%s OYNUYOR", kBotName[ok->turn_player - 1]);
                px_str(layer, tx, mid_y + 2, tb, 0xBFE8FF);
            }
            snprintf(tb, sizeof(tb), "TORBA %u SKOR %u", (unsigned)ok->bag_len, (unsigned)ok->score);
            px_str(layer, tx, mid_y + 24, tb, 0x8A939C);
        }
        /* kendi ahsap istakamiz */
        const int rack_y = o.y1 + 56;
        fill_rect(layer, o.x1 + 4, rack_y, o.x2 - 4, o.y2 - 1, 0x6B4A2A, 2);
        fill_rect(layer, o.x1 + 4, rack_y, o.x2 - 4, rack_y + 2, 0x96633A, 2);
        px_str(layer, o.x1 + 8, rack_y - 9, "ISTAKAN", 0xD8B98A);
        for (int i = 0; i < OGUZ_OKEY_RACK; ++i) {
            const int tx2 = o.x1 + 7 + i * 15;
            const uint8_t tile = ok->rack[i];
            const bool cur = (i == ok->cursor) && ok->turn_player == 0u;
            const int ty = rack_y + (cur ? 3 : 8);
            if (tile == 0) {
                fill_rect(layer, tx2, ty, tx2 + 13, ty + 31, 0x232830, 2);
                continue;
            }
            const bool is_okey = (tile == ok->okey_tile);
            fill_rect(layer, tx2, ty, tx2 + 13, ty + 31, is_okey ? 0xE3B341 : 0xF2EDE3, 2);
            fill_rect(layer, tx2, ty, tx2 + 13, ty + 3, kSuitCol[(tile - 1) / 13], 2);
            if (is_okey) {
                px_str_c(layer, tx2 + 7, ty + 12, "OK", 0x26282E);
            } else {
                char nb[3];
                snprintf(nb, sizeof(nb), "%u", (unsigned)(((tile - 1) % 13) + 1));
                px_str_c(layer, tx2 + 7, ty + 10, nb, kSuitCol[(tile - 1) / 13]);
                px_char(layer, tx2 + 4, ty + 21, "SHDC"[(tile - 1) / 13], kSuitCol[(tile - 1) / 13]);
            }
            if (cur) fill_rect(layer, tx2 - 1, ty - 2, tx2 + 14, ty - 2, 0xFFD93B, 0);
        }
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_MINESWEEPER) {
        static const uint32_t kNumCol[9] = {0, 0x4C8DFF, 0x46A758, 0xE5484D, 0x7C5CD6, 0xC0392B, 0x2AA5A0, 0x222226, 0x8A939C};
        const int ox = o.x1 + 48, oy = o.y1 + 6;
        const bool reveal_all = s_v3_u.mines.over || s_v3_u.mines.won;
        for (int r = 0; r < OGUZ_MINE_H; ++r) {
            for (int k = 0; k < OGUZ_MINE_W; ++k) {
                const int cx = ox + k * 12, cy = oy + r * 12;
                const bool cur = (k == s_v3_u.mines.cx && r == s_v3_u.mines.cy);
                const uint8_t st = s_v3_u.mines.state[r][k];
                if (st == 1) {
                    fill_rect(layer, cx, cy, cx + 10, cy + 10, 0x1B1F28, 1);
                    if (s_v3_u.mines.mines[r][k]) {
                        px_circle(layer, cx + 5, cy + 5, 3, 0x111114);
                        fill_rect(layer, cx + 2, cy + 4, cx + 8, cy + 6, 0x111114, 0);
                        fill_rect(layer, cx + 4, cy + 2, cx + 6, cy + 8, 0x111114, 0);
                    } else {
                        const uint8_t adj = oguz_mines_adjacent(&s_v3_u.mines, k, r);
                        if (adj) px_char(layer, cx + 3, cy + 2, (char)('0' + adj), kNumCol[adj]);
                    }
                } else {
                    fill_rect(layer, cx, cy, cx + 10, cy + 10, 0x39415A, 1);
                    fill_rect(layer, cx, cy, cx + 10, cy + 1, 0x5A6785, 0);
                    fill_rect(layer, cx, cy + 9, cx + 10, cy + 10, 0x232838, 0);
                    fill_rect(layer, cx + 9, cy, cx + 10, cy + 10, 0x232838, 0);
                    if (st == 2) {
                        /* rc57: direk + ucgen kirmizi bayrak */
                        fill_rect(layer, cx + 5, cy + 2, cx + 5, cy + 9, 0xF2EDE3, 0);
                        fill_rect(layer, cx + 5, cy + 2, cx + 9, cy + 3, 0xFF5A4E, 0);
                        fill_rect(layer, cx + 5, cy + 4, cx + 8, cy + 5, 0xFF5A4E, 0);
                        fill_rect(layer, cx + 5, cy + 6, cx + 6, cy + 6, 0xFF5A4E, 0);
                    }
                    else if (reveal_all && s_v3_u.mines.mines[r][k]) {
                        px_circle(layer, cx + 5, cy + 5, 3, 0x111114);
                    }
                }
                if (cur) {
                    fill_rect(layer, cx - 1, cy - 1, cx + 2, cy - 1, 0xE3B341, 0);
                    fill_rect(layer, cx + 8, cy - 1, cx + 11, cy - 1, 0xE3B341, 0);
                    fill_rect(layer, cx - 1, cy + 11, cx + 2, cy + 11, 0xE3B341, 0);
                    fill_rect(layer, cx + 8, cy + 11, cx + 11, cy + 11, 0xE3B341, 0);
                }
                /* rc52: patlama efekti — merkez hucrede alev topu + kivilcimlar */
                if (s_v3_u.mines.over && s_v3_u.mines.boom_x == k && s_v3_u.mines.boom_y == r) {
                    px_circle(layer, cx + 5, cy + 5, 7, 0xFF8C1A);
                    px_circle(layer, cx + 5, cy + 5, 4, 0xFFD93B);
                    fill_rect(layer, cx + 4, cy + 4, cx + 6, cy + 6, 0xFFFFFF, 1);
                    static const int kSpark[8][2] = {{-9,-6},{9,-7},{-10,3},{10,4},{-5,-11},{6,-12},{-7,10},{8,11}};
                    for (int sp = 0; sp < 8; ++sp) {
                        const int sx = cx + 5 + kSpark[sp][0], sy = cy + 5 + kSpark[sp][1];
                        fill_rect(layer, sx - 1, sy - 1, sx + 1, sy + 1, (sp & 1) ? 0xFFD93B : 0xE3541E, 0);
                    }
                }
            }
        }
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_PINBALL) {
        /* rc78: Windows XP Space Cadet tarzi — metalik lacivert/mor masa */
        const oguz_pinball_t *pn = &s_v3_u.pin;
        if (pn->over && pn->score > s_pin_best) s_pin_best = pn->score;
        for (int bx2 = 0; bx2 < 30; ++bx2)
            fill_rect(layer, o.x1 + bx2 * 8, o.y1, o.x1 + bx2 * 8 + 7, o.y2, (bx2 & 1) ? 0x1B2340 : 0x222B52, 0);
        fill_rect(layer, o.x1, o.y1, o.x2, o.y1 + 14, 0x3A2A5E, 0);
        fill_rect(layer, o.x1, o.y1 + 14, o.x2, o.y1 + 16, 0x6A5AC8, 0);
        /* kenar raylari (krom) */
        fill_rect(layer, o.x1 + 2, o.y1, o.x1 + 4, gmap_y(&o, 122), 0xC8D2E0, 0);
        fill_rect(layer, o.x1 + 220, gmap_y(&o, 24), o.x1 + 222, gmap_y(&o, 122), 0xC8D2E0, 0);
        fill_rect(layer, o.x1 + 230, o.y1, o.x1 + 232, gmap_y(&o, 122), 0xC8D2E0, 0);
        fill_rect(layer, o.x1 + 2, o.y1, o.x2 - 2, o.y1 + 2, 0xC8D2E0, 0);
        /* ust koseler: isikli hedefler */
        {
            static const uint32_t kLamp[3] = {0xE5484D, 0x3FA34D, 0x2F6FED};
            for (int i = 0; i < 3; ++i) {
                const int lx = o.x1 + 16 + i * 14;
                const uint32_t lc = ((now_ms() / 500 + (uint32_t)i) % 2 == 0) ? kLamp[i] : 0x39415A;
                px_circle(layer, lx, gmap_y(&o, 14), 4, lc);
            }
        }
        /* rampa seritleri (turuncu sevronlar) */
        for (int i = 0; i < 6; ++i) {
            const int ry2 = gmap_y(&o, 30 + i * 14);
            fill_rect(layer, o.x1 + 6, ry2, o.x1 + 12, ry2 + 2, 0xFF8C1A, 0);
            fill_rect(layer, o.x1 + 208, ry2, o.x1 + 214, ry2 + 2, 0xFF8C1A, 0);
        }
        /* carpıclar 2x/3x/5x */
        {
            static const char *const kMult[3] = {"2x", "3x", "5x"};
            static const uint32_t kMultOn[3] = {0x35C4DC, 0xF778BA, 0xFFD93B};
            const uint16_t thr[3] = {2, 5, 9};
            for (int i = 0; i < 3; ++i) {
                const int mx = o.x1 + 168 + i * 20;
                const bool on = pn->combo >= thr[i];
                px_circle(layer, mx, gmap_y(&o, 12), 8, on ? kMultOn[i] : 0x232838);
                px_circle(layer, mx, gmap_y(&o, 12), 5, on ? 0xF2EDE3 : 0x39415A);
                px_str_c(layer, mx, gmap_y(&o, 12) - 3, kMult[i], on ? 0x26282E : 0x8A939C);
            }
        }
        /* bumperlar: parlak halkali */
        static const float bpos[3][2] = {{80.0f, 40.0f}, {120.0f, 32.0f}, {160.0f, 40.0f}};
        for (int i = 0; i < 3; ++i) {
            const int bx = o.x1 + (int)bpos[i][0], by = gmap_y(&o, (int)bpos[i][1]);
            if (pn->combo > 0) px_circle(layer, bx, by, 13, 0x7A4A12);
            px_circle(layer, bx, by, 11, pn->combo > 0 ? 0xFFD93B : 0xE3B341);
            px_circle(layer, bx, by, 8, 0xFF8C1A);
            px_circle(layer, bx, by, 5, 0xF2EDE3);
            px_circle(layer, bx, by, 2, 0xC0392B);
            px_str_c(layer, bx, by + 13, "50", 0xF2EDE3);
        }
        /* paletler */
        const int ly_tip = pn->left_flip > 0.1f ? 108 : 120;
        const int ry_tip = pn->right_flip > 0.1f ? 108 : 120;
        for (int i = 0; i <= 12; ++i) {
            const int lx = o.x1 + 76 + i * 3;
            const int ly2 = gmap_y(&o, 126 + (ly_tip - 126) * i / 12);
            fill_rect(layer, lx - 2, ly2 - 2, lx + 2, ly2 + 2, 0xF2F2F2, 1);
            const int rx = o.x1 + 164 - i * 3;
            const int ry2 = gmap_y(&o, 126 + (ry_tip - 126) * i / 12);
            fill_rect(layer, rx - 2, ry2 - 2, rx + 2, ry2 + 2, 0xF2F2F2, 1);
        }
        /* firlatici yay seridi (sag kulvar): sarj gosterimi */
        {
            const int lane_x = o.x1 + 224;
            fill_rect(layer, lane_x, gmap_y(&o, 70), lane_x + 6, gmap_y(&o, 120), 0x101418, 1);
            const int coils = 3 + (int)((pn->charging ? pn->charge : 0.0f) * 6.0f);
            for (int ci = 0; ci < coils; ++ci) {
                const int cyy = gmap_y(&o, 118 - ci * 4);
                fill_rect(layer, lane_x + 1, cyy, lane_x + 5, cyy + 1, 0xC8D2E0, 0);
            }
            if (pn->charging) {
                const int fill_h = (int)(pn->charge * 34.0f);
                fill_rect(layer, lane_x - 4, gmap_y(&o, 118) - fill_h, lane_x - 2, gmap_y(&o, 118),
                          pn->charge > 0.8f ? 0xE5484D : 0xFFC93B, 0);
            }
        }
        /* top: golge + parlak + iz */
        {
            const int bx = o.x1 + (int)pn->bx;
            const int by = gmap_y(&o, (int)pn->by);
            if (pn->launched) {
                px_circle(layer, bx - (int)(pn->vx * 0.06f), by - (int)(pn->vy * 0.06f), 2, 0x8A939C);
                px_circle(layer, bx + 1, by + 2, 3, 0x565E68);
                px_circle(layer, bx, by, 3, 0xFFFFFF);
                fill_rect(layer, bx - 1, by - 2, bx, by - 1, 0xBFE3FF, 0);
            } else if (!pn->over) {
                px_str_c(layer, o.x1 + 120, gmap_y(&o, 66),
                         pn->charging ? "BIRAK!" : "ENTER BASILI TUT", 0xFFF2B0);
            }
        }
        /* ust bilgi: skor + BEST + top hakki */
        {
            char hb[24];
            snprintf(hb, sizeof(hb), "SKOR %u", (unsigned)pn->score);
            px_str(layer, o.x1 + 6, o.y1 + 2, hb, 0xF2EDE3);
            snprintf(hb, sizeof(hb), "BEST %u", (unsigned)(s_pin_best > pn->score ? s_pin_best : pn->score));
            px_str(layer, o.x2 - 108, o.y1 + 2, hb, 0xFFD93B);
            for (int bi = 0; bi < pn->balls_left; ++bi)
                px_circle(layer, o.x1 + 8 + bi * 8, gmap_y(&o, 12), 2, 0xE5484D);
            if (pn->over)
                px_str_c(layer, o.x1 + 120, gmap_y(&o, 80), "OYUN BITTI · ENTER TEKRAR", 0xFF5A4E);
            else if (pn->combo > 0) {
                snprintf(hb, sizeof(hb), "KOMBO x%u", (unsigned)pn->combo);
                px_str(layer, o.x1 + 6, gmap_y(&o, 20), hb, 0x35C4DC);
            }
        }
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_ANGRY_BIRDS) {
        static const uint32_t kBirdCol[OGUZ_BIRD_COUNT] = {0xE5484D, 0xFFC93B, 0x2B2B30, 0x3FA7DC};
        const oguz_angry_t *ab = &s_v3_u.angry;
        const int gy = gmap_y(&o, 122);
        /* rc57: katmanli gokyuzu — bantlar + suruklenen bulutlar + gunes */
        fill_rect(layer, o.x1, o.y1, o.x2, o.y1 + (gy - o.y1) / 2, 0x7EC8F7, 0);
        fill_rect(layer, o.x1, o.y1 + (gy - o.y1) / 2, o.x2, gy, 0xBFE8FF, 0);
        px_circle(layer, o.x2 - 16, o.y1 + 10, 5, 0xFFD93B);
        {
            const int cdrift = (int)((now_ms() / 800) % 24) - 12;
            px_circle(layer, o.x1 + 36 + cdrift, o.y1 + 12, 4, 0xFFFFFF);
            px_circle(layer, o.x1 + 42 + cdrift, o.y1 + 10, 3, 0xFFFFFF);
            px_circle(layer, o.x1 + 120 - cdrift, o.y1 + 18, 4, 0xFFFFFF);
            px_circle(layer, o.x1 + 126 - cdrift, o.y1 + 16, 3, 0xFFFFFF);
        }
        fill_rect(layer, o.x1, gy + 2, o.x2, o.y2, 0x4A3A2A, 0);
        fill_rect(layer, o.x1, gy, o.x2, gy + 2, 0x3FA34D, 0);
        /* rc54: siyah kus bomba efekti — genisleyen alev halkasi */
        if (ab->fx_r > 0.0f) {
            const int fx2 = o.x1 + (int)ab->fx_x;
            const int fy2 = gmap_y(&o, (int)ab->fx_y);
            const int fr = (int)(ab->fx_r * 0.7f);
            px_circle(layer, fx2, fy2, fr > 0 ? fr : 1, 0xFF8C1A);
            px_circle(layer, fx2, fy2, fr / 2 > 0 ? fr / 2 : 1, 0xFFD93B);
        }
        /* rc52: domuzlar (thp=2 miğferli) */
        for (int i2 = 0; i2 < OGUZ_AB_MAX_TARGETS; ++i2) {
            if (!ab->talive[i2]) continue;
            int tx = o.x1 + (int)ab->tx[i2];
            /* rc54: kus yaklasinca domuz korkudan titrer */
            if (ab->flying && ab->nfly > 0) {
                const float ddx = ab->bx[0] - ab->tx[i2], ddy = ab->by[0] - ab->ty[i2];
                if (ddx * ddx + ddy * ddy < 3025.0f) tx += ((int)ab->bx[0]) & 2 ? 1 : -1;
            }
            const int ty = gmap_y(&o, (int)ab->ty[i2]);
            const int ty2 = gmap_y(&o, (int)ab->ty[i2] + 8);
            fill_rect(layer, tx - 9, ty2 - 1, tx + 9, ty2 + 4, 0x9A6B3F, 1);
            if (ab->thp[i2] >= 2) {
                /* miğferli domuz: gri yarık kubbe */
                px_circle(layer, tx, ty - 1, 6, 0x8A939C);
                fill_rect(layer, tx - 6, ty - 1, tx + 6, ty + 1, 0x8A939C, 0);
            }
            px_circle(layer, tx, ty, 5, 0x6DBE5A);
            fill_rect(layer, tx - 2, ty - 1, tx + 2, ty + 2, 0xA9D68F, 1);
            fill_rect(layer, tx - 2, ty - 3, tx - 1, ty - 2, 0x111114, 0);
            fill_rect(layer, tx + 1, ty - 3, tx + 2, ty - 2, 0x111114, 0);
            /* burun halkası */
            fill_rect(layer, tx - 1, ty - 1, tx + 1, ty + 1, 0x4E8C3F, 0);
        }
        fill_rect(layer, o.x1 + 22, gmap_y(&o, 96), o.x1 + 26, gy, 0x6B4A2A, 0);
        fill_rect(layer, o.x1 + 18, gmap_y(&o, 94), o.x1 + 21, gmap_y(&o, 100), 0x6B4A2A, 0);
        fill_rect(layer, o.x1 + 27, gmap_y(&o, 94), o.x1 + 30, gmap_y(&o, 100), 0x6B4A2A, 0);
        if (!ab->flying && !ab->over && !ab->won) {
            const float rad = ab->angle_deg * 0.0174533f;
            const float spd = ab->power * 2.2f;
            float px2 = 28.0f, py2 = 104.0f, vx = cosf(rad) * spd, vy = -sinf(rad) * spd;
            for (int i2 = 0; i2 < 14; ++i2) {
                const float dt = 0.11f;
                vy += 120.0f * dt; px2 += vx * dt; py2 += vy * dt;
                if (px2 > 238.0f || py2 > 122.0f) break;
                fill_rect(layer, o.x1 + (int)px2 - 2, gmap_y(&o, (int)py2) - 2,
                          o.x1 + (int)px2 + 2, gmap_y(&o, (int)py2) + 2, 0xE5484D, 0);
                fill_rect(layer, o.x1 + (int)px2, gmap_y(&o, (int)py2),
                          o.x1 + (int)px2, gmap_y(&o, (int)py2), 0xFFFFFF, 0);
            }
        }
        /* rc52: kuşlar — tip rengine göre; bölününce 3 kuş birden */
        const int n_show = ab->flying ? ab->nfly : 1;
        for (int b = 0; b < n_show && b < OGUZ_AB_MAX_FLY; ++b) {
            const int bx = o.x1 + (int)ab->bx[b];
            const int by = gmap_y(&o, (int)ab->by[b]);
            const uint32_t bc = kBirdCol[ab->bird_type];
            px_circle(layer, bx, by, 6, bc);
            fill_rect(layer, bx - 2, by + 3, bx + 3, by + 5, 0xF2D5A0, 1);
            fill_rect(layer, bx + 3, by - 1, bx + 6, by + 1, 0xE3B341, 0);
            fill_rect(layer, bx - 4, by - 5, bx + 1, by - 4, 0x111114, 0);
            fill_rect(layer, bx + 1, by - 5, bx + 5, by - 4, 0x111114, 0);
            if (ab->bird_type == OGUZ_BIRD_BLACK) {
                fill_rect(layer, bx - 1, by - 8, bx, by - 5, 0xFFD93B, 0);
            }
            /* rc54: sari kus hucum izi */
            if (ab->flying && ab->bird_type == OGUZ_BIRD_YELLOW && ab->vx[b] > 170.0f) {
                fill_rect(layer, bx - 22, by - 3, bx - 8, by - 2, 0xFFC93B, 0);
                fill_rect(layer, bx - 18, by, bx - 7, by + 1, 0xFFC93B, 0);
                fill_rect(layer, bx - 22, by + 3, bx - 9, by + 4, 0xFFC93B, 0);
            }
        }
        /* rc52: bölüm + sıradaki kuş kuyruğu (sol üst köşe) */
        {
            char lh[20];
            snprintf(lh, sizeof(lh), "BOLUM %u", (unsigned)ab->level + 1u);
            px_str(layer, o.x1 + 4, o.y1 + 3, lh, 0xF2EDE3);
            int qx = o.x1 + 6;
            for (int q = ab->bird_idx; q < ab->birds_total && q < OGUZ_AB_BIRD_QUEUE; ++q) {
                px_circle(layer, qx + 3, o.y1 + 16, 3, kBirdCol[ab->bird_queue[q]]);
                qx += 10;
            }
        }
        if (ab->won) {
            fill_rect(layer, o.x1 + 40, o.y1 + 34, o.x2 - 40, o.y1 + 62, 0x1B1F28, 2);
            px_str_c(layer, o.x1 + (o.x2 - o.x1) / 2, o.y1 + 40, "GECTIN!", 0x46C26A);
            px_str_c(layer, o.x1 + (o.x2 - o.x1) / 2, o.y1 + 50, "SONRAKI BOLUM: ENTER", 0xF2EDE3);
        } else if (ab->over) {
            fill_rect(layer, o.x1 + 40, o.y1 + 34, o.x2 - 40, o.y1 + 62, 0x1B1F28, 2);
            px_str_c(layer, o.x1 + (o.x2 - o.x1) / 2, o.y1 + 40, "DOMUZLAR KAZANDI", 0xFF5A4E);
            px_str_c(layer, o.x1 + (o.x2 - o.x1) / 2, o.y1 + 50, "TEKRAR DENE: ENTER", 0xF2EDE3);
        }
        return;
    }
    if (s_v3_active_game == OGUZ_V3_GAME_RACE) {
        /* rc52: eski cep NFS tarzı pseudo-3D — gun batimi + perspektif yol */
        static const uint32_t kCarCol[OGUZ_RACE_CARS] = {0x3FA7DC, 0xF39C3D, 0xE5484D, 0x9B7ED9, 0xF2EDE3, 0x46C26A};
        const oguz_race_t *rc = &s_v3_u.race;
        const int w_px = o.x2 - o.x1, h_px = o.y2 - o.y1;
        const int horizon = o.y1 + h_px / 2 - 4;
        const int bottom = o.y2;
        fill_rect(layer, o.x1, o.y1, o.x2, horizon - 10, 0x1E1B4B, 0);
        fill_rect(layer, o.x1, horizon - 10, o.x2, horizon - 3, 0x8C4A6B, 0);
        fill_rect(layer, o.x1, horizon - 3, o.x2, horizon, 0xE8873B, 0);
        px_circle(layer, o.x1 + w_px / 2 + (int)(rc->curve_acc * 0.3f), horizon - 4, 5, 0xFFB75E);
        /* dağ silueti */
        fill_rect(layer, o.x1 + 12, horizon - 10, o.x1 + 44, horizon, 0x2B2757, 0);
        fill_rect(layer, o.x1 + 22, horizon - 14, o.x1 + 34, horizon - 10, 0x2B2757, 0);
        fill_rect(layer, o.x2 - 40, horizon - 8, o.x2 - 12, horizon, 0x2B2757, 0);
        fill_rect(layer, o.x2 - 32, horizon - 12, o.x2 - 22, horizon - 8, 0x2B2757, 0);
        /* zemin */
        fill_rect(layer, o.x1, horizon, o.x2, bottom, 0x2F7A35, 0);
        const float shift = rc->curve_acc * 0.45f;
        const int nseg = 9;
        const unsigned segk = (unsigned)(rc->dist / 10.0f) + (rc->seg_off > 0.5f ? 1u : 0u);
        for (int i2 = 0; i2 < nseg; ++i2) {
            const float t0 = (float)i2 / (float)nseg, t1 = (float)(i2 + 1) / (float)nseg;
            const int ya = horizon + (int)((float)(bottom - horizon) * t0 * t0);
            const int yb = horizon + (int)((float)(bottom - horizon) * t1 * t1);
            if (yb <= ya) continue;
            const float tm = (t0 + t1) * 0.5f;
            const int hw = 14 + (int)(96.0f * tm * tm);
            const int mcx = o.x1 + w_px / 2 + (int)(shift * tm);
            const int shade = ((segk + (unsigned)i2) & 1u) ? 0x3B3F47 : 0x434854;
            fill_rect(layer, mcx - hw, ya, mcx + hw, yb, shade, 0);
            const uint32_t edge = ((segk + (unsigned)i2) & 1u) ? 0xE5484D : 0xF2EDE3;
            const int ew2 = 2 + (int)(tm * 5.0f);
            fill_rect(layer, mcx - hw - ew2, ya, mcx - hw, yb, edge, 0);
            fill_rect(layer, mcx + hw, ya, mcx + hw + ew2, yb, edge, 0);
            if ((i2 & 1) == 0) {
                const int lw2 = 1 + (int)(tm * 3.0f);
                fill_rect(layer, mcx - lw2, ya, mcx + lw2, yb, 0xFFE9A8, 0);
            }
        }
        /* rakipler: uzak önce çizilir */
        for (int pass = 1; pass >= 0; --pass) {
            for (int i2 = OGUZ_RACE_CARS - 1; i2 >= 0; --i2) {
                if (!rc->car_on[i2]) continue;
                float tz = 1.0f - rc->car_z[i2] / 340.0f;
                if (tz < 0.0f || tz > 1.0f) continue;
                const int far_car = rc->car_z[i2] > 170.0f ? 1 : 0;
                if (far_car != pass) continue;
                const int ya = horizon + (int)((float)(bottom - horizon) * tz * tz);
                const int hw = 14 + (int)(96.0f * tz * tz);
                const int mcx = o.x1 + w_px / 2 + (int)(shift * tz);
                const int cx2 = mcx + (int)(rc->car_x[i2] * (float)hw * 0.8f);
                const int cw = 4 + (int)(30.0f * tz);
                const int chh = 3 + (int)(15.0f * tz);
                const uint32_t bc = kCarCol[i2 % OGUZ_RACE_CARS];
                fill_rect(layer, cx2 - cw / 2, ya - chh, cx2 + cw / 2, ya, bc, 1);
                fill_rect(layer, cx2 - cw / 3, ya - chh - chh / 3, cx2 + cw / 3, ya - chh, bc, 1);
                fill_rect(layer, cx2 - cw / 3, ya - chh - chh / 3, cx2 + cw / 3, ya - chh - 1, 0x1B2A3A, 0);
                fill_rect(layer, cx2 - cw / 2, ya - 1 - chh / 4, cx2 - cw / 2 + 2, ya, 0x111114, 0);
                fill_rect(layer, cx2 + cw / 2 - 2, ya - 1 - chh / 4, cx2 + cw / 2, ya, 0x111114, 0);
            }
        }
        /* oyuncu arabası (arka görünüm) */
        {
            const int pcx = o.x1 + w_px / 2 + (int)(rc->player_x * 62.0f) + (int)(shift * 0.4f);
            const int pyb = bottom - 3;
            /* rc57: araba golgesi — govdenin altina koyu serit */
            fill_rect(layer, pcx - 31, pyb - 2, pcx + 31, pyb, 0x1E3320, 1);
            fill_rect(layer, pcx - 29, pyb - 15, pcx + 29, pyb, 0xC0392B, 2);
            fill_rect(layer, pcx - 19, pyb - 23, pcx + 19, pyb - 15, 0x92261F, 1);
            fill_rect(layer, pcx - 16, pyb - 22, pcx + 16, pyb - 17, 0x9FC4D8, 1);
            fill_rect(layer, pcx - 31, pyb - 21, pcx + 31, pyb - 18, 0x2B2F36, 1);
            fill_rect(layer, pcx - 27, pyb - 7, pcx - 19, pyb - 4, 0xFFD93B, 0);
            fill_rect(layer, pcx + 19, pyb - 7, pcx + 27, pyb - 4, 0xFFD93B, 0);
            fill_rect(layer, pcx - 30, pyb - 5, pcx - 24, pyb, 0x111114, 1);
            fill_rect(layer, pcx + 24, pyb - 5, pcx + 30, pyb, 0x111114, 1);
        }
        /* HUD: hız / skor / canlar */
        {
            char hb[24];
            snprintf(hb, sizeof(hb), "%u KM/H", (unsigned)(rc->speed * 180.0f));
            px_str(layer, o.x2 - 6 - px_str_w(hb), o.y1 + 3, hb, 0xF2EDE3);
            snprintf(hb, sizeof(hb), "%u", (unsigned)rc->score);
            px_str(layer, o.x1 + 5, o.y1 + 3, hb, 0xF2EDE3);
            for (int l2 = 0; l2 < 3; ++l2) {
                const int lx = o.x1 + 5 + l2 * 12;
                fill_rect(layer, lx, o.y1 + 12, lx + 8, o.y1 + 19, l2 < rc->lives ? 0xE5484D : 0x565E68, 1);
            }
        }
        if (rc->over) {
            fill_rect(layer, o.x1 + 50, o.y1 + 30, o.x2 - 50, o.y1 + 56, 0x1B1F28, 2);
            px_str_c(layer, o.x1 + w_px / 2, o.y1 + 36, "YARIS BITTI", 0xFF5A4E);
            px_str_c(layer, o.x1 + w_px / 2, o.y1 + 46, "TEKRAR: ENTER", 0xF2EDE3);
        }
        return;
    }
}




/* --------------------------------------------------------------------------
 * Screen builders
 * -------------------------------------------------------------------------- */
/* rc38: detailed 46x22 role bitmaps, drawn directly into the tile layer.
 * One palette lookup per pixel keeps all nine themes working. */
static void draw_home_icon_cb(lv_event_t *e){
    unsigned index=(unsigned)(uintptr_t)lv_event_get_user_data(e);
    if(index>=OGUZ_UI_ICON_COUNT)return;
    lv_area_t o;lv_obj_get_coords(lv_event_get_current_target(e),&o);
    lv_layer_t *layer=lv_event_get_param(e);
    const palette_t *c=pal();
    /* The icon bitmap needs a dark outline on light and olive tiles, but a
     * light one on the near-black high-contrast tile. */
    const unsigned panel_luma=(((c->panel>>16)&0xffu)*30u+((c->panel>>8)&0xffu)*59u+(c->panel&0xffu)*11u)/100u;
    const bool light_tile=panel_luma>150;
    const uint32_t icon_ink=light_tile?0x1a1a1a:0x171d16;
    /* Beige stone body reads as engraved metal on the olive tile. */
    const uint32_t icon_mid=light_tile?0xb3aa94:0xb9b59d;
    const uint32_t icon_shadow=light_tile?0x7c7564:0x6f7562;
    const uint32_t colors[9]={0,icon_ink,icon_shadow,icon_mid,c->border,icon_ink,c->accent,c->text,c->ok};
    const oguz_ui_icon_t *icon=&OGUZ_UI_ICONS[index];
    /* rc53: 6 karolu fit duzen — ikon karo genisligine gore ortalanir */
    const int ox=o.x1+((o.x2-o.x1+1)-OGUZ_UI_ICON_W)/2, oy=o.y1+3;
    for(int y=0;y<OGUZ_UI_ICON_H;y++){
        for(int x=0;x<OGUZ_UI_ICON_W;x++){
            const uint8_t b=icon->rows[y][x>>1];
            const unsigned role=(x&1u)?(b>>4):(b&0x0fu);
            if(role&&role<9)fill_rect(layer,ox+x,oy+y,ox+x,oy+y,colors[role],0);
        }
    }
}

/* Metal plate look: lit top/left edge, shadowed bottom/right edge, dark label
 * strip, corner crosses and an amber bracket frame on the selection. */
/* rc55: 120x48 1bpp dunya haritasi (lon/lat poligonlarindan uretildi) +
 * siyasi sinir katmani. Zoom/pan canvas'ta orneklenir; TAB gezegenlere gecer,
 * FN bilgiyi ekrandan verir (rc61). */
static const uint8_t kWorldMap[48][15] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x3F, 0xF8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x7F, 0xFC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x7F, 0xF8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x3F, 0xF8, 0x00, 0x00, 0x00, 0x1F, 0xFF, 0xFF, 0xE0, 0x00},
    {0x07, 0xFF, 0xFF, 0xF8, 0x00, 0x1F, 0x80, 0x00, 0x7E, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xF8},
    {0x0F, 0xFF, 0xFF, 0xFE, 0x00, 0x0E, 0x00, 0x01, 0xFE, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFE},
    {0x03, 0xFF, 0xFF, 0xFF, 0x80, 0x0C, 0x00, 0x03, 0xFC, 0x00, 0x07, 0xFF, 0xFF, 0xFF, 0xFC},
    {0x01, 0x03, 0xFF, 0xFF, 0xC0, 0x00, 0x00, 0x03, 0xE0, 0x00, 0x1F, 0xFF, 0xFF, 0xFF, 0xE0},
    {0x00, 0x00, 0xFF, 0xFF, 0xF8, 0x00, 0x00, 0x13, 0xC0, 0x00, 0x7F, 0xFF, 0xFF, 0xFF, 0x80},
    {0x00, 0x00, 0x7F, 0xFF, 0xFE, 0x00, 0x00, 0x10, 0x00, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x00},
    {0x00, 0x00, 0x3F, 0xFF, 0xFE, 0x00, 0x00, 0x00, 0x00, 0x03, 0xFF, 0xFF, 0xFF, 0xF0, 0x00},
    {0x00, 0x00, 0x1F, 0xFF, 0xFE, 0x00, 0x00, 0x00, 0x00, 0x07, 0xFF, 0xFF, 0xFF, 0xE0, 0x00},
    {0x00, 0x00, 0x1F, 0xFF, 0xFC, 0x00, 0x00, 0x00, 0x80, 0x07, 0xFF, 0xFF, 0xFF, 0xD0, 0x00},
    {0x00, 0x00, 0x1F, 0xFF, 0xF0, 0x00, 0x00, 0x78, 0x90, 0x3F, 0xFF, 0xFF, 0xFF, 0x80, 0x00},
    {0x00, 0x00, 0x1F, 0xFF, 0xE0, 0x00, 0x00, 0x70, 0x90, 0x7F, 0xFF, 0xFF, 0xFF, 0x80, 0x00},
    {0x00, 0x00, 0x0F, 0xFF, 0xE0, 0x00, 0x00, 0x1E, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00},
    {0x00, 0x00, 0x07, 0xFF, 0xC0, 0x00, 0x00, 0x7F, 0xC0, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00},
    {0x00, 0x00, 0x03, 0xFF, 0x80, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xF8, 0x00, 0x00},
    {0x00, 0x00, 0x01, 0xF0, 0x00, 0x00, 0x01, 0xFF, 0xFE, 0xFF, 0xFF, 0xFF, 0xF0, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0xF0, 0x00, 0x00, 0x01, 0xFF, 0xFF, 0xFE, 0x3F, 0xFF, 0xE0, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x70, 0x00, 0x00, 0x01, 0xFF, 0xFF, 0xFE, 0x0F, 0x9F, 0x80, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x1E, 0x00, 0x00, 0x03, 0xFF, 0xFF, 0xFE, 0x0F, 0x1F, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x03, 0xFF, 0xFF, 0xF8, 0x06, 0x0F, 0x08, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x01, 0x80, 0x00, 0x01, 0xFF, 0xFF, 0xC0, 0x06, 0x0F, 0x08, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x5F, 0x00, 0x01, 0xFF, 0xFF, 0xF8, 0x04, 0x06, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x3F, 0xC0, 0x00, 0x7F, 0xFF, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x3F, 0xE0, 0x00, 0x01, 0xFF, 0xE0, 0x00, 0x00, 0x60, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x3F, 0xF0, 0x00, 0x01, 0xFF, 0xC0, 0x00, 0x0F, 0x78, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x7F, 0xF8, 0x00, 0x01, 0xFF, 0xC0, 0x00, 0x00, 0x78, 0xF0, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x7F, 0xFE, 0x00, 0x00, 0xFF, 0xC0, 0x00, 0x01, 0x80, 0xF0, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x3F, 0xFF, 0x00, 0x00, 0xFF, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x3F, 0xFF, 0x00, 0x00, 0xFF, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x1F, 0xFF, 0x00, 0x00, 0xFF, 0x90, 0x00, 0x00, 0x03, 0x90, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x0F, 0xFF, 0x00, 0x00, 0xFF, 0x98, 0x00, 0x00, 0x07, 0xD0, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x07, 0xFE, 0x00, 0x00, 0xFF, 0x18, 0x00, 0x00, 0x1F, 0xFC, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x07, 0xFC, 0x00, 0x00, 0x7F, 0x10, 0x00, 0x00, 0x3F, 0xFE, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x00, 0x3F, 0xFE, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x0F, 0xE0, 0x00, 0x00, 0x7C, 0x00, 0x00, 0x00, 0x3F, 0xFE, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x0F, 0xE0, 0x00, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x3F, 0xFE, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x0F, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3C, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x0F, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x04},
    {0x00, 0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04},
    {0x00, 0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04},
    {0x00, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x18},
    {0x00, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
};

static const uint8_t kWorldBorders[48][15] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7C, 0x01, 0x00},
    {0x00, 0x00, 0x1F, 0xF8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0xFF, 0xFF, 0x83, 0x80, 0x00},
    {0x00, 0x00, 0x00, 0x07, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x78, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1C, 0x80, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0xFF, 0xE3, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x07, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x1B, 0xB0, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x48, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x20, 0x20, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x08, 0x01, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x08, 0x01, 0x00, 0x00, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x04, 0x02, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x01, 0xA0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
};

/* rc55/rc61: gezegen bilgileri (TAB odak, FN bilgi paneli) */
enum { MB_ROCKY = 0, MB_VENUS, MB_MARS, MB_GAS, MB_SATURN, MB_URANUS, MB_NEPTUNE, MB_MOON };
typedef struct {
    const char *name;
    const char *sub;
    uint8_t kind;
    uint8_t radius;
    const char *s1, *s2, *s3, *s4;
    const char *speak;
} map_body_t;

static const map_body_t kMapBodies[] = {
    {"MERKUR", "Gunes'e en yakin", MB_ROCKY, 16,
     "Cap: 4879 km", "Uzaklik: 58 mn km", "Yil: 88 gun", "Uydu: yok",
     "Merkür. Güneşe en yakın ve en küçük gezegen. Bir yılı 88 günde biter. Gündüzü çok sıcak, gecesi dondurucudur."},
    {"VENUS", "En sicak gezegen", MB_VENUS, 27,
     "Cap: 12104 km", "Uzaklik: 108 mn km", "Yil: 225 gun", "Uydu: yok",
     "Venüs. En sıcak gezegen; kalın atmosferi cehennem sıcağı yapar. Ters yönde döner, bir günü bir yılından uzundur."},
    {"MARS", "Kizil gezegen", MB_MARS, 20,
     "Cap: 6790 km", "Uzaklik: 228 mn km", "Yil: 687 gun", "Uydu: 2",
     "Mars. Kızıl gezegen. Güneş sisteminin en büyük yanardağı Olympus buradadır. Kutuplarında buz bulunur."},
    {"JUPITER", "En buyuk gezegen", MB_GAS, 34,
     "Cap: 139820 km", "Uzaklik: 778 mn km", "Yil: 12 yil", "Uydu: 95+",
     "Jüpiter. En büyük gezegen. Büyük Kırmızı Leke dev bir fırtınadır. Katı yüzeyi yoktur, çoğunlukla gazlardan oluşur."},
    {"SATURN", "Halkali gaz devi", MB_SATURN, 25,
     "Cap: 116460 km", "Uzaklik: 1,4 mlr km", "Yil: 29 yil", "Uydu: 146",
     "Satürn. Buz ve taş parçalarından halkalarıyla ünlü gaz devi. Yoğunluğu sudan düşüktür; yeterince büyük denizde yüzerdi."},
    {"URANUS", "Yan yatmis buz devi", MB_URANUS, 24,
     "Cap: 50724 km", "Uzaklik: 2,9 mlr km", "Yil: 84 yil", "Uydu: 28",
     "Uranüs. Eksenine yatmış gibi dönen buz devi. Metan atmosferi ona turkuaz rengini verir."},
    {"NEPTUN", "En uzak, en ruzgarli", MB_NEPTUNE, 23,
     "Cap: 49244 km", "Uzaklik: 4,5 mlr km", "Yil: 165 yil", "Uydu: 16",
     "Neptün. En uzak gezegen. Rüzgarları saatte iki bin kilometreye ulaşır. Derin mavi rengiyle bilinir."},
    {"AY", "Dunya'nin uydusu", MB_MOON, 15,
     "Cap: 3474 km", "Uzaklik: 384 bin km", "Yil: 27,3 gun", "Roket: Apollo 11",
     "Ay. Dünyanın tek uydusu. Gelgitler Ay'ın çekimiyle oluşur. Her yıl Dünya'dan birkaç santimetre uzaklaşıyor."},
};
#define OGUZ_MAP_FOCUS_COUNT (1u + (sizeof(kMapBodies) / sizeof(kMapBodies[0])))
/* rc61: TTS kaldirildi — FN bilgiyi EKRANDAN verir. Harita bastan tasarlandi:
 * sehir etiketi yok; Ctrl daire imleci + gecici ulke rozeti; Aa (Shift)
 * kategori filtresi (gelisme/nufus/yeryuzu). Bolgeler lon/lat dikdortgeni ile
 * taninir (120x48 bitmap doku ile ayni projeksiyon). */
typedef struct {
    const char *name;
    const char *capital;
    const char *kita;
    int16_t lon1, lon2, lat1, lat2;
    uint8_t dev;    /* 0 gelismis, 1 gelismekte, 2 az gelismis */
    uint8_t nufus;  /* 0 seyrek, 1 orta, 2 cok */
    uint8_t arazi;  /* 0 ova, 1 daglik, 2 corol, 3 orman */
} map_region_t;

static const map_region_t kMapRegions[] = {
    {"ABD", "WASHINGTON", "Kuzey Amerika", -125, -66, 25, 49, 0, 1, 0},
    {"KANADA", "OTTAWA", "Kuzey Amerika", -141, -52, 49, 72, 0, 0, 3},
    {"MEKSIKA", "MEXICO CITY", "Kuzey Amerika", -117, -86, 14, 32, 1, 1, 1},
    {"KUZEY AMERIKA", "", "Amerika", -170, -52, 7, 72, 1, 0, 0},
    {"BREZILYA", "BRASILIA", "Guney Amerika", -74, -35, -33, 5, 1, 1, 3},
    {"ARJANTIN", "BUENOS AIRES", "Guney Amerika", -73, -54, -55, -22, 1, 0, 0},
    {"GUNEY AMERIKA", "", "Amerika", -80, -35, -55, 12, 1, 0, 0},
    {"TURKIYE", "ANKARA", "Asya/Avrupa", 26, 45, 36, 42, 1, 1, 1},
    {"ALMANYA", "BERLIN", "Avrupa", 6, 15, 47, 55, 0, 1, 0},
    {"FRANSA", "PARIS", "Avrupa", -5, 8, 42, 51, 0, 1, 0},
    {"INGILTERE", "LONDRA", "Avrupa", -8, 2, 50, 59, 0, 1, 0},
    {"ISPANYA", "MADRID", "Avrupa", -9, 3, 36, 44, 0, 1, 0},
    {"ITALYA", "ROMA", "Avrupa", 8, 18, 38, 47, 0, 1, 1},
    {"RUSYA", "MOSKOVA", "Asya/Avrupa", 30, 180, 42, 72, 1, 0, 3},
    {"AVRUPA", "", "Avrupa", -10, 40, 36, 58, 0, 1, 0},
    {"MISIR", "KAHIRE", "Afrika", 25, 36, 22, 31, 2, 1, 2},
    {"NIJERYA", "ABUJA", "Afrika", 3, 15, 4, 13, 2, 2, 0},
    {"GUNEY AFRIKA", "PRETORIA", "Afrika", 16, 33, -35, -17, 1, 1, 0},
    {"AFRIKA", "", "Afrika", -18, 52, -35, 35, 2, 1, 2},
    {"IRAN", "TAHERAN", "Asya", 44, 63, 25, 40, 1, 1, 1},
    {"ORTA DOGU", "", "Asya", 36, 52, 29, 42, 1, 1, 2},
    {"KAZAKISTAN", "ASTANA", "Asya", 46, 87, 41, 55, 1, 0, 0},
    {"HINDISTAN", "YENI DELHI", "Asya", 68, 97, 8, 35, 1, 2, 0},
    {"CIN", "PEKIN", "Asya", 75, 135, 18, 54, 1, 2, 1},
    {"JAPONYA", "TOKYO", "Asya", 129, 146, 31, 45, 0, 1, 1},
    {"ENDONEZYA", "CAKARTA", "Asya", 95, 141, -11, 6, 1, 2, 3},
    {"GUNEYDOGU ASYA", "", "Asya", 92, 120, -10, 20, 1, 1, 3},
    {"AVUSTRALYA", "KANBERA", "Okyanusya", 112, 154, -39, -11, 0, 0, 2},
    {"YENI ZELANDA", "WELLINGTON", "Okyanusya", 166, 178, -47, -34, 0, 0, 1},
    {"ASYA", "", "Asya", 40, 180, 5, 72, 1, 1, 0},
};

static bool s_map_cursor_on;
static int16_t s_map_cur_lon, s_map_cur_lat;
static uint8_t s_map_category; /* rc61: 0 yok, 1 gelisme, 2 nufus, 3 yeryuzu */
static uint8_t s_map_prev_mods;
static char s_map_badge[24];
static int16_t s_map_badge_region = -1;
static int64_t s_map_badge_until;
static int64_t s_map_badge_inv_ms;
/* rc80: SD offline tile + yer arama/kayit (PocketPilot deseni) */
typedef struct { char name[24]; float lat, lon; } oguz_saved_t;
static oguz_saved_t s_saved[8];
static uint8_t s_saved_n;
static char s_map_q[24];
static bool s_map_search_open;
static bool s_map_saved_open;
static uint8_t s_map_saved_sel;
static float s_hit_lat, s_hit_lon; /* rc80: arama hedefi (tam ondalik merkez) */
static bool s_hit_ok;
static bool s_map_info_on;
static int64_t s_map_info_until;

static const char *const kMapCatNames[4] = {"", "GELISME", "NUFUS", "YERYUZU"};

static int map_region_at(int lon, int lat) {
    for (size_t i = 0; i < sizeof(kMapRegions) / sizeof(kMapRegions[0]); ++i) {
        const map_region_t *r = &kMapRegions[i];
        if (lon >= r->lon1 && lon <= r->lon2 && lat >= r->lat1 && lat <= r->lat2) return (int)i;
    }
    return -1;
}

/* rc61: imlec bir bolgeye girince yalnizca ismi kisa sure gosterilir. */
static void map_badge_show_at(int lon, int lat) {
    const int idx = map_region_at(lon, lat);
    if (idx == (int)s_map_badge_region) {
        if (idx >= 0) s_map_badge_until = now_ms() + 1500;
        return;
    }
    s_map_badge_region = (int16_t)idx;
    if (idx < 0) { s_map_badge[0] = '\0'; return; }
    snprintf(s_map_badge, sizeof(s_map_badge), "%s", kMapRegions[idx].name);
    s_map_badge_until = now_ms() + 1500;
}

static uint32_t map_category_color(int tx, int ty, uint8_t cat, uint32_t fallback) {
    static const uint32_t kDev[3] = {0x46C26A, 0xE8B33C, 0xC05746};
    static const uint32_t kNuf[3] = {0x3FA7DC, 0xE8B33C, 0xE5484D};
    static const uint32_t kAra[4] = {0x7FB069, 0x8A8F98, 0xD9A441, 0x2E7D52};
    const int lon = tx * 3 - 180;
    const int lat = 90 - (ty * 15) / 4;
    const int idx = map_region_at(lon, lat);
    if (idx < 0) return fallback;
    const map_region_t *r = &kMapRegions[idx];
    if (cat == 1u) return kDev[r->dev < 3u ? r->dev : 1u];
    if (cat == 2u) return kNuf[r->nufus < 3u ? r->nufus : 1u];
    return kAra[r->arazi < 4u ? r->arazi : 0u];
}

/* rc61: FN bilgi paneli — Dunya bolgesi ya da gezegen bilgisi ekrandan. */
static void draw_map_info_panel(lv_layer_t *layer, const lv_area_t *o, const char *title,
                                const char *const *lines, uint8_t nlines) {
    const palette_t *c = pal();
    const int pw = 200;
    const int ph = 18 + (int)nlines * 11 + 5;
    const int px1 = o->x1 + ((o->x2 - o->x1 + 1) - pw) / 2;
    const int py1 = o->y1 + ((o->y2 - o->y1 + 1) - ph) / 2;
    const int px2 = px1 + pw - 1, py2 = py1 + ph - 1;
    fill_rect(layer, px1, py1, px2, py2, 0x10151F, 2);
    fill_rect(layer, px1, py1, px2, py1, c->accent, 0);
    fill_rect(layer, px1, py2, px2, py2, c->accent, 0);
    fill_rect(layer, px1, py1, px1, py2, c->accent, 0);
    fill_rect(layer, px2, py1, px2, py2, c->accent, 0);
    px_str_c(layer, px1 + pw / 2, py1 + 5, title, c->accent);
    for (uint8_t i = 0; i < nlines; ++i)
        px_str_c(layer, px1 + pw / 2, py1 + 18 + (int)i * 11, lines[i], c->text);
}

static int map_isqrt(int v) {
    int r = 0;
    while ((r + 1) * (r + 1) <= v) ++r;
    return r;
}

static uint32_t map_shade(uint32_t c, int num, int den) {
    const uint32_t r = (uint32_t)(((int)((c >> 16) & 0xFFu) * num) / den);
    const uint32_t g = (uint32_t)(((int)((c >> 8) & 0xFFu) * num) / den);
    const uint32_t b = (uint32_t)(((int)(c & 0xFFu) * num) / den);
    return (r << 16) | (g << 8) | b;
}

static uint32_t map_body_color(const map_body_t *b, int dx, int dy, int r) {
    uint32_t c = 0x888888u;
    const float t = (float)(dy + r) / (float)(2 * r > 0 ? 2 * r : 1);
    const unsigned h = (unsigned)((dx * 31) ^ (dy * 57) ^ ((int)b->name[0] * 13)) & 31u;
    switch (b->kind) {
        case MB_ROCKY:
            c = (h < 3u) ? 0x6E6459u : 0x8A7F72u;
            break;
        case MB_VENUS: {
            static const uint32_t pal[4] = {0xC98F4A, 0xD9A45B, 0xE8C078, 0xEFD9A0};
            int idx = (int)(t * 6.0f) + (((dx * 2 + dy) >> 4) & 1);
            if (idx < 0) idx = 0;
            if (idx > 3) idx = 3;
            c = pal[idx];
            break;
        }
        case MB_MARS:
            if (dy < -(r * 4) / 5) c = 0xE8E4DAu;       /* kutup buzulu */
            else c = (h < 4u) ? 0x8F3B28u : 0xB5533Cu;
            break;
        case MB_GAS: {
            static const uint32_t pal[7] = {0xC9B083, 0xE6D7B4, 0xA97C50, 0xEBDFC2, 0xB08256, 0xDCC9A2, 0x9A6F45};
            int idx = (int)(t * 7.0f);
            if (idx < 0) idx = 0;
            if (idx > 6) idx = 6;
            c = pal[idx];
            const int sx = dx - r / 4, sy = dy - (r * 3) / 10;
            if ((sx * sx) / (r * r / 10 + 1) + (sy * sy) / (r * r / 28 + 1) <= 1) c = 0xC2543Au; /* Buyuk kirmizi leke */
            break;
        }
        case MB_SATURN: {
            static const uint32_t pal[4] = {0xD8C49A, 0xE8D9B4, 0xCBB284, 0xF0E4C0};
            int idx = (int)(t * 4.0f);
            if (idx < 0) idx = 0;
            if (idx > 3) idx = 3;
            c = pal[idx];
            break;
        }
        case MB_URANUS:
            c = ((int)(t * 3.0f) == 1) ? 0x8CCBC8u : 0x9FD8D4u;
            break;
        case MB_NEPTUNE: {
            static const uint32_t pal[3] = {0x2440B8, 0x2B4FD8, 0x3E63E8};
            int idx = (int)(t * 3.0f);
            if (idx < 0) idx = 0;
            if (idx > 2) idx = 2;
            c = pal[idx];
            const int sx = dx + r / 5, sy = dy + r / 6;
            if ((sx * sx) / (r * r / 12 + 1) + (sy * sy) / (r * r / 24 + 1) <= 1) c = 0x16286Eu; /* koyu leke */
            break;
        }
        case MB_MOON:
            c = (h < 3u) ? 0x8F8F8Au : 0xB0B0AAu;
            break;
        default:
            break;
    }
    /* Ay/Merkur kraterleri */
    if (b->kind == MB_MOON || b->kind == MB_ROCKY) {
        static const int8_t cr[4][3] = {{-6,-3,5},{7,5,4},{2,-9,3},{10,-6,3}};
        for (int i = 0; i < 4; ++i) {
            const int cx = (int)(((int)cr[i][0]) * r) / 16;
            const int cy = (int)(((int)cr[i][1]) * r) / 16;
            const int crr = (int)(((int)cr[i][2]) * r) / 16 + 1;
            const int ddx = dx - cx, ddy = dy - cy;
            if (ddx * ddx + ddy * ddy <= crr * crr) c = map_shade(c, 3, 5);
        }
    }
    /* Terminator: saga dogru gece */
    if (dx > (r * 2) / 5) c = map_shade(c, 1, 3);
    else if (dx > r / 6) c = map_shade(c, 3, 5);
    return c;
}

static void draw_map_planet(lv_layer_t *layer, const lv_area_t *o, const map_body_t *b) {
    const palette_t *c = pal();
    fill_rect(layer, o->x1, o->y1, o->x2, o->y2, 0x0B1026, 2);
    const int cw = o->x2 - o->x1 + 1, ch = o->y2 - o->y1 + 1;
    /* yildizlar (deterministik) */
    for (int i = 0; i < 70; ++i) {
        const int sx = o->x1 + ((i * 97 + 29) % (cw > 0 ? cw : 1));
        const int sy = o->y1 + ((i * 57 + 7) % (ch > 0 ? ch : 1));
        fill_rect(layer, sx, sy, sx, sy, (i & 3) ? 0x5A6E96u : 0xC9D4ECu, 0);
    }
    const int r = b->radius;
    const int cx = o->x1 + 58, cy = o->y1 + 43;
    if (b->kind == MB_SATURN) {
        const int rx = r + 17, ry = r / 3 + 2;
        for (int dy = -ry; dy <= ry; ++dy) {
            const int hw = map_isqrt((rx * rx * (ry * ry - dy * dy)) / (ry * ry + 1));
            const float er = (float)(dy < 0 ? -dy : dy) / (float)(ry + 1) * 0.4f;
            const uint32_t rc = (er > 0.30f && er < 0.37f) ? 0x6E5F43u : ((dy & 1) ? 0xCBB284u : 0xA98F5Fu);
            fill_rect(layer, cx - hw, cy + dy, cx + hw, cy + dy, rc, 0);
        }
    }
    for (int dy = -r; dy <= r; ++dy) {
        const int hw = map_isqrt(r * r - dy * dy);
        uint32_t prev = 0xFFFFFFFFu;
        int run = cx - hw;
        for (int dx = -hw; dx <= hw; ++dx) {
            const uint32_t col = map_body_color(b, dx, dy, r);
            if (col != prev) {
                if (prev != 0xFFFFFFFFu) fill_rect(layer, run, cy + dy, cx + dx - 1, cy + dy, prev, 0);
                prev = col;
                run = cx + dx;
            }
        }
        if (prev != 0xFFFFFFFFu) fill_rect(layer, run, cy + dy, cx + hw, cy + dy, prev, 0);
    }
    if (b->kind == MB_SATURN) { /* on halka gezegenin altindan gecer */
        const int rx = r + 17, ry = r / 3 + 2;
        for (int dy = 1; dy <= ry; ++dy) {
            const int hw = map_isqrt((rx * rx * (ry * ry - dy * dy)) / (ry * ry + 1));
            const float er = (float)dy / (float)(ry + 1) * 0.4f;
            const uint32_t rc = (er > 0.30f && er < 0.37f) ? 0x6E5F43u : ((dy & 1) ? 0xCBB284u : 0xA98F5Fu);
            fill_rect(layer, cx - hw, cy + dy, cx + hw, cy + dy, rc, 0);
        }
        for (int dy = -r; dy <= r; ++dy) { /* gezegeni halkanin uzerine geri ciz (alt yari haric) */
            if (dy >= 1) continue;
            const int hw = map_isqrt(r * r - dy * dy);
            uint32_t prev = 0xFFFFFFFFu;
            int run = cx - hw;
            for (int dx = -hw; dx <= hw; ++dx) {
                const uint32_t col = map_body_color(b, dx, dy, r);
                if (col != prev) {
                    if (prev != 0xFFFFFFFFu) fill_rect(layer, run, cy + dy, cx + dx - 1, cy + dy, prev, 0);
                    prev = col;
                    run = cx + dx;
                }
            }
            if (prev != 0xFFFFFFFFu) fill_rect(layer, run, cy + dy, cx + hw, cy + dy, prev, 0);
        }
    }
    px_str_c(layer, o->x1 + 168, o->y1 + 4, b->name, c->accent);
    px_str_c(layer, o->x1 + 168, o->y1 + 13, b->sub, c->muted);
    px_str(layer, o->x1 + 112, o->y1 + 27, b->s1, c->text);
    px_str(layer, o->x1 + 112, o->y1 + 38, b->s2, c->text);
    px_str(layer, o->x1 + 112, o->y1 + 49, b->s3, c->text);
    px_str(layer, o->x1 + 112, o->y1 + 60, b->s4, c->text);
    px_str_c(layer, o->x1 + 168, o->y2 - 16, "TAB: diger FN: bilgi", c->muted);
    /* odak gostergesi noktalari */
    const int total = (int)OGUZ_MAP_FOCUS_COUNT;
    const int x0 = o->x1 + 168 - (total - 1) * 6;
    for (int i = 0; i < total; ++i) {
        const int px2 = x0 + i * 12;
        const uint32_t col = ((unsigned)i == s_app.map_focus) ? c->accent : c->border;
        fill_rect(layer, px2 - 1, o->y2 - 4, px2 + 1, o->y2 - 2, col, 1);
    }
    if (s_map_info_on) { /* rc61: FN bilgi paneli */
        const char *const plines[5] = {b->sub, b->s1, b->s2, b->s3, b->s4};
        draw_map_info_panel(layer, o, b->name, plines, 5u);
    }
}


/* rc56: Dunya — Google Earth (eski) tarzi elips kure: 120x48 lon/lat dokusu
 * ortografik projeksiyonla kure diskinin uzerine sarilir. ENTER yakinlastirir
 * (yaricap buyur), ok tuslari kureyi dondurur (merkez lon/lat degisir).
 * Aydinlanma sol-ustten; kenarda atmosfer halesi, okyanusta izgara (30°). */
/* rc57: sinir kalinligi zoom'da artar (3x3 komsuluk taramasi). */
static bool world_border_at(int tx, int ty) {
    if (tx < 0 || tx > 119 || ty < 0 || ty > 47) return false;
    return (kWorldBorders[ty][tx >> 3] & (uint8_t)(0x80u >> (tx & 7))) != 0;
}
/* rc84: KURE geri dondu — rc60 duz harita yerine rc55-59 ortografik kure.
 * Ok tuslari kureyi dondurur (merkez lon/lat), ENTER yaricapi ease-out ile
 * buyutur. Zoom tick'i yalniz yaricap animasyonunu surer (merkez anlik). */
static bool world_border_near(int tx, int ty, int R) {
    if (world_border_at(tx, ty)) return true;
    if (R <= 44) return false;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (world_border_at(tx + dx, ty + dy)) return true;
    return false;
}
static const int kMapRadii[3] = {36, 54, 80};
static int64_t s_map_zoom_start_ms;
static int16_t s_map_r_from, s_map_r_to;
static uint32_t s_map_zoom_dur;
static void map_zoom_anim_to(int target) { /* rc84: target = yaricap */
    s_map_r_from = s_app.map_r;
    s_map_r_to = (int16_t)target;
    s_map_zoom_start_ms = now_ms();
    s_map_zoom_dur = (uint32_t)(target > s_map_r_from ? 750u : 520u);
}
/* Gorev dongusunden cagrilir; animasyon suruyorsa true doner (invalidate icin). */
static bool map_zoom_tick(void) {
    if (s_safe_boot) { /* rc59 guvenli acilis: animasyonsuz, hedefe aninda */
        s_map_zoom_dur = 0u;
        s_app.map_r = (int16_t)kMapRadii[s_app.map_zoom <= 2u ? s_app.map_zoom : 0u];
        return false;
    }
    if (s_map_zoom_dur == 0u) return false;
    const int64_t el = now_ms() - s_map_zoom_start_ms;
    if (el >= (int64_t)s_map_zoom_dur) {
        s_app.map_r = s_map_r_to;
        s_map_zoom_dur = 0u;
        return true;
    }
    if (el <= 0) return true;
    const float t = (float)el / (float)s_map_zoom_dur;
    const float u = 1.0f - t;
    const float e = 1.0f - u * u * u;
    s_app.map_r = (int16_t)(s_map_r_from + (int16_t)((float)(s_map_r_to - s_map_r_from) * e));
    return true;
}


/* rc84: SD tile yolu kaldirildi (kure texel dokusuyla cizilir);
 * PocketPilot arama/kayit desenleri asagida korunur. */

/* rc84: map_tile_render kaldirildi (SD tile yolu yok) */

/* rc84: map_tile_prepare kaldirildi */

/* rc84: map_tile_blit kaldirildi */

/* --- rc80: PocketPilot yer arama (PIX1 places.idx/.dat) + kayitli yerler --- */

static void map_normalize_q(const char *in, char *out, size_t cap) {
    size_t j = 0;
    bool sp = true;
    for (size_t i = 0; in[i] && j + 1u < cap; ++i) {
        unsigned char ch = (unsigned char)in[i];
        if (ch >= 'A' && ch <= 'Z') ch = (unsigned char)(ch - 'A' + 'a');
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) { out[j++] = (char)ch; sp = false; }
        else if (!sp) { out[j++] = ' '; sp = true; }
    }
    while (j && out[j - 1] == ' ') --j;
    out[j] = '\0';
}

static double map_haversine_km(double la1, double lo1, double la2, double lo2) {
    const double r = 0.017453292519943295;
    const double s1 = sin((la2 - la1) * r / 2.0), s2 = sin((lo2 - lo1) * r / 2.0);
    double h = s1 * s1 + cos(la1 * r) * cos(la2 * r) * s2 * s2;
    if (h > 1.0) h = 1.0;
    return 2.0 * 6371.0 * asin(sqrt(h));
}

static void map_go_to(float lat, float lon, const char *name) {
    s_hit_lat = lat; s_hit_lon = lon; s_hit_ok = true;
    s_app.map_lat = (int16_t)lroundf(lat);
    s_app.map_lon = (int16_t)lroundf(lon);
    if (s_app.map_lat > 70) s_app.map_lat = 70;
    else if (s_app.map_lat < -70) s_app.map_lat = -70;
    if (name && name[0]) {
        snprintf(s_map_badge, sizeof(s_map_badge), "%s", name);
        s_map_badge_region = -1;
        s_map_badge_until = now_ms() + 4000;
    }
    /* rc84: tile invalide kalkti (kure anlik cizilir) */
}

static void map_saved_load(void) {
    s_saved_n = 0;
    static const char *const kPaths[3] = {"/sdcard/map/home.txt", "/sdcard/map/work.txt", "/sdcard/map/saved.txt"};
    static const char *const kLabels[3] = {"Ev", "Is", ""};
    for (int pi = 0; pi < 3 && s_saved_n < 8u; ++pi) {
        FILE *f = fopen(kPaths[pi], "rb");
        if (!f) continue;
        char line[128];
        while (s_saved_n < 8u && fgets(line, sizeof(line), f)) {
            const char *p = line;
            while (*p == ' ' || *p == '\t') ++p;
            if (!*p || *p == '#') continue;
            char *e1 = NULL, *e2 = NULL;
            const float la = strtof(p, &e1);
            if (e1 == p) continue;
            const float lo = strtof(e1, &e2);
            if (e2 == e1) continue;
            p = e2;
            while (*p == ' ' || *p == '\t') ++p;
            oguz_saved_t *sv = &s_saved[s_saved_n];
            memset(sv, 0, sizeof(*sv));
            sv->lat = la; sv->lon = lo;
            if (kLabels[pi][0]) {
                snprintf(sv->name, sizeof(sv->name), "%s", kLabels[pi]);
            } else {
                size_t nl = strcspn(p, "\r\n");
                while (nl && (p[nl - 1] == ' ' || p[nl - 1] == '\t')) --nl;
                if (nl) {
                    if (nl >= sizeof(sv->name)) nl = sizeof(sv->name) - 1;
                    memcpy(sv->name, p, nl);
                    sv->name[nl] = '\0';
                } else {
                    snprintf(sv->name, sizeof(sv->name), "Yer %u", (unsigned)s_saved_n + 1u);
                }
            }
            ++s_saved_n;
            if (pi < 2) break; /* home/work tek satir */
        }
        fclose(f);
    }
}

static void map_save_current(void) {
    map_saved_load();
    if (s_saved_n >= sizeof(s_saved) / sizeof(s_saved[0])) {
        show_toast("Kayitli yer listesi dolu (8)");
        return;
    }
    const float la = s_hit_ok ? s_hit_lat : (float)s_app.map_lat;
    const float lo = s_hit_ok ? s_hit_lon : (float)s_app.map_lon;
    char nm[24];
    snprintf(nm, sizeof(nm), "Isaret %u", (unsigned)s_saved_n + 1u);
    FILE *f = fopen("/sdcard/map/saved.txt", "ab");
    if (f) { fprintf(f, "%.5f %.5f %s\n", (double)la, (double)lo, nm); fclose(f); }
    map_saved_load();
    show_toast("Yer kaydedildi");
}

/* .dat kaydi: 15B baslik (lat f32, lon f32, rank u16, zoom u8, 4 uzunluk)
 * ardindan en/zh/det/srch dizeleri. zh atlanir, srch sinirli okunur. */
static bool map_read_rec(FILE *dat, uint32_t off, float *lat, float *lon, uint8_t *zoom,
                         char *en, size_t encap, char *det, size_t detcap,
                         char *srch, size_t srchcap) {
    if (fseek(dat, (long)off, SEEK_SET) != 0) return false;
    uint8_t h[15];
    if (fread(h, 1, sizeof(h), dat) != sizeof(h)) return false;
    memcpy(lat, h, 4);
    memcpy(lon, h + 4, 4);
    *zoom = h[10];
    char *dsts[4] = {en, NULL, det, srch};
    size_t caps[4] = {encap, 0, detcap, srchcap};
    for (int i = 0; i < 4; ++i) {
        const size_t want = h[11 + i];
        size_t take = 0;
        if (dsts[i] && caps[i] > 1u) {
            take = want < caps[i] - 1u ? want : caps[i] - 1u;
            if (take && fread(dsts[i], 1, take, dat) != take) return false;
            dsts[i][take] = '\0';
        }
        if (want > take && fseek(dat, (long)(want - take), SEEK_CUR) != 0) return false;
    }
    return true;
}

/* PocketPilot search: en uzun token ile PIX1 idx'te binary search,
 * prefix adaylari rank + mesafe ile puanlanir. Bulursa merkeze gider. */
static bool map_search_places(const char *query) {
    char nq[24];
    map_normalize_q(query, nq, sizeof(nq));
    if (!nq[0]) return false;
    char tok[24] = "";
    {
        const char *p = nq;
        while (*p) {
            const char *st = p;
            while (*p && *p != ' ') ++p;
            if ((size_t)(p - st) > strlen(tok)) {
                memcpy(tok, st, (size_t)(p - st));
                tok[p - st] = '\0';
            }
            if (*p == ' ') ++p;
        }
    }
    size_t plen = strlen(tok);
    if (plen > 22u) plen = 22u;
    if (!plen) return false;
    FILE *idx = fopen("/sdcard/map/places.idx", "rb");
    FILE *dat = fopen("/sdcard/map/places.dat", "rb");
    if (!idx || !dat) { if (idx) fclose(idx); if (dat) fclose(dat); return false; }
    uint8_t hdr[8];
    uint32_t count = 0;
    bool ok = fread(hdr, 1, sizeof(hdr), idx) == sizeof(hdr) && memcmp(hdr, "PIX1", 4) == 0;
    struct stat st;
    if (ok) {
        memcpy(&count, hdr + 4, 4);
        ok = count > 0 && fstat(fileno(idx), &st) == 0 &&
             8u + (uint64_t)count * 36ull <= (uint64_t)st.st_size;
    }
    if (!ok) { fclose(idx); fclose(dat); return false; }
    /* lowerBound: anahtarlar 22 bayta sifir dolgulu, onekle eslesir */
    char kp[22];
    memset(kp, 0, sizeof(kp));
    memcpy(kp, tok, plen);
    uint32_t lo = 0, hi = count;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2u;
        char kb[22];
        if (fseek(idx, (long)(8u + mid * 36u), SEEK_SET) != 0 || fread(kb, 1, sizeof(kb), idx) != sizeof(kb)) break;
        if (memcmp(kb, kp, sizeof(kp)) < 0) lo = mid + 1u; else hi = mid;
    }
    const double clat = s_hit_ok ? (double)s_hit_lat : (double)s_app.map_lat;
    const double clon = s_hit_ok ? (double)s_hit_lon : (double)s_app.map_lon;
    float best = -1e30f;
    float blat = 0.0f, blon = 0.0f;
    uint8_t bzoom = 0;
    char bname[24] = "";
    uint32_t scanned = 0;
    for (uint32_t i = lo; i < count && scanned < 48u; ++i, ++scanned) {
        uint8_t ent[36];
        if (fseek(idx, (long)(8u + i * 36u), SEEK_SET) != 0 || fread(ent, 1, sizeof(ent), idx) != sizeof(ent)) break;
        if (memcmp(ent, kp, plen) != 0) break; /* prefix grubu bitti */
        uint32_t off; uint16_t rank;
        memcpy(&off, ent + 22, 4);
        memcpy(&rank, ent + 26, 2);
        float elat, elon;
        uint8_t rz = 0;
        char en[24], det[24], srch[96];
        if (!map_read_rec(dat, off, &elat, &elon, &rz, en, sizeof(en), det, sizeof(det), srch, sizeof(srch))) continue;
        if (elat < -90.0f || elat > 90.0f || elon < -180.0f || elon > 180.0f) continue;
        /* sorgudaki tum kelimeler srch icinde olmali */
        bool words_ok = true;
        {
            const char *w = nq;
            while (*w && words_ok) {
                char word[24];
                size_t wi = 0;
                while (*w && *w != ' ' && wi < sizeof(word) - 1u) word[wi++] = *w++;
                while (*w && *w != ' ') ++w;
                while (*w == ' ') ++w;
                word[wi] = '\0';
                if (wi && !strstr(srch, word)) words_ok = false;
            }
        }
        if (!words_ok) continue;
        const double dist = map_haversine_km(clat, clon, (double)elat, (double)elon);
        float score = (float)rank * 4.0f - (float)dist * 0.25f;
        if (strstr(srch, nq)) score += 40.0f; /* tam ifade bonusu */
        if (score > best) {
            best = score; blat = elat; blon = elon; bzoom = rz;
            snprintf(bname, sizeof(bname), "%s", en[0] ? en : det);
        }
    }
    fclose(idx);
    fclose(dat);
    if (best < -1e29f) return false;
    map_go_to(blat, blon, bname);
    const uint8_t zl = bzoom >= 13u ? 2u : bzoom >= 10u ? 1u : 0u;
    if (zl != s_app.map_zoom) { s_app.map_zoom = zl; map_zoom_anim_to(kMapRadii[zl]); } /* rc84: yaricap */
    show_toast(bname[0] ? bname : "Yer bulundu");
    return true;
}

/* rc61: harita bastan tasarlandi — bkz. draw_map_globe govdesi.
 * Gezegen odaklari draw_map_planet'te; FN paneli ikisinde de ortak. */
static void draw_map_globe(lv_layer_t *layer, const lv_area_t *o) {
    /* rc61: yeni harita — duz ekurekto + kosu kosu cizim, texel ara bellekli
     * (satir ici memo) sinir/kategori rengi; sehir etiketi YOK. 3 bant okyanus,
     * yalnizca zoom=0'da izgara. Ctrl daire imleci + gecici ulke rozeti. */
    const palette_t *c = pal();
    fill_rect(layer, o->x1, o->y1, o->x2, o->y2, 0x0B1026, 2);
    const int cw = o->x2 - o->x1 + 1, ch = o->y2 - o->y1 + 1;
    const int cx = o->x1 + cw / 2, cy = o->y1 + ch / 2;
    const uint8_t cat = s_map_category;
    /* rc84: ORTOGRAFIK KURE geri dondu (rc59 draw_map_globe): yildiz alani,
     * golgeli kara/okyanus, 30 derece izgara, atmosfer halesi, zoomda ulke
     * etiketleri. rc61 duz ekurekto + rc80 SD tile yolu kalkti. Kategori
     * rengi (Aa) kara piksellerine uygulanir; Ctrl imleci asagida izdusurulur. */
    for (int i = 0; i < 46; ++i) {
        const int sx = o->x1 + ((i * 97 + 29) % (cw > 0 ? cw : 1));
        const int sy = o->y1 + ((i * 57 + 7) % (ch > 0 ? ch : 1));
        fill_rect(layer, sx, sy, sx, sy, (i & 3) ? 0x3D4E6E : 0xAEBBDB, 0);
    }
    const int R = s_app.map_r > 8 ? s_app.map_r : kMapRadii[s_app.map_zoom <= 2u ? s_app.map_zoom : 0u];
    const float d2r = 0.0174532925f;
    const float clon = (float)s_app.map_lon * d2r, clat = (float)s_app.map_lat * d2r;
    const float sp1 = sinf(clat), cp1 = cosf(clat), sl1 = sinf(clon), cl1 = cosf(clon);
    /* gorunur yarimkurenin dikey (Z) ve saga/yukari eksenleri (earth frame) */
    const float Cx = cp1 * cl1, Cy = cp1 * sl1, Cz = sp1;
    const float Rx = -sl1, Ry = cl1;
    const float Ux = -sp1 * cl1, Uy = -sp1 * sl1, Uz = cp1;
    const float invR = 1.0f / (float)R;
    const int dy0 = (-R < o->y1 - cy) ? (o->y1 - cy) : -R;
    const int dy1 = (R > o->y2 - cy) ? (o->y2 - cy) : R;
    const int dx0 = (-R < o->x1 - cx) ? (o->x1 - cx) : -R;
    const int dx1 = (R > o->x2 - cx) ? (o->x2 - cx) : R;
    for (int dy = dy0; dy <= dy1; ++dy) {
        const float ys = -(float)dy * invR;
        uint32_t prev = 0xFFFFFFFFu;
        int run = cx + dx0;
        const int yrow = cy + dy;
        for (int dx = dx0; dx <= dx1; ++dx) {
            const float xs = (float)dx * invR;
            const float rr = xs * xs + ys * ys;
            const int px2 = cx + dx;
            if (rr > 1.14f) { /* canvas diski: acik kosuyu kapat */
                if (prev != 0xFFFFFFFFu) { fill_rect(layer, run, yrow, px2 - 1, yrow, prev, 0); prev = 0xFFFFFFFFu; }
                continue;
            }
            uint32_t col;
            if (rr > 1.0f) {
                col = 0x14384Au; /* atmosfer halesi */
            } else {
                const float zs = sqrtf(1.0f - rr);
                const float pxv = xs * Rx + ys * Ux + zs * Cx;
                const float pyv = xs * Ry + ys * Uy + zs * Cy;
                const float pzv = ys * Uz + zs * Cz;
                const float lat_r = asinf(pzv < -1.0f ? -1.0f : (pzv > 1.0f ? 1.0f : pzv));
                const float lon_r = atan2f(pyv, pxv);
                const int lat_d = (int)(lat_r / d2r + (lat_r >= 0 ? 0.5f : -0.5f));
                const int lon_d = (int)(lon_r / d2r + (lon_r >= 0 ? 0.5f : -0.5f));
                int tx_ = (int)((lon_d + 180) * (120.0f / 360.0f));
                int ty_ = (int)((90 - lat_d) * (48.0f / 180.0f));
                if (tx_ < 0) tx_ = 0;
                if (tx_ > 119) tx_ = 119;
                if (ty_ < 0) ty_ = 0;
                if (ty_ > 47) ty_ = 47;
                const bool land = (kWorldMap[ty_][tx_ >> 3] & (uint8_t)(0x80u >> (tx_ & 7))) != 0;
                const bool bord = world_border_near(tx_, ty_, R);
                float li = -0.50f * xs + 0.35f * ys + 0.80f * zs;
                if (li < 0.0f) li = 0.0f;
                if (li > 1.0f) li = 1.0f;
                const int shade = 38 + (int)(li * 8.0f) * 8;
                uint32_t base;
                if (land && cat) base = map_category_color(tx_, ty_, cat, c->ok);
                else if (bord) base = 0x243512u;
                else if (land) base = c->ok;
                else if ((lon_d % 30) == 0 || (lat_d % 30) == 0) base = 0x27627Fu;
                else base = 0x1D5373u;
                col = map_shade(base, shade, 100);
                if (rr > 0.94f) col = map_shade(0xDBF2FFu, shade, 100);
            }
            if (col != prev) {
                if (prev != 0xFFFFFFFFu) fill_rect(layer, run, yrow, px2 - 1, yrow, prev, 0);
                prev = col; run = px2;
            }
        }
        if (prev != 0xFFFFFFFFu) fill_rect(layer, run, yrow, cx + dx1, yrow, prev, 0);
    }
    /* rc59: ulke etiketleri — zoom'lu gorunumde gercek konumlara izdusurulur,
     * gorunur yarikurede (zs>0.30) kalanlar golgeli beyaz yaziyla cizilir. */
    if (R > 44) {
        static const struct { int lon, lat; const char *name; } kLabels[] = {
            {35, 39, "TURKIYE"}, {22, 39, "YUNANISTAN"}, {13, 42, "ITALYA"},
            {2, 47, "FRANSA"}, {10, 51, "ALMANYA"}, {-4, 40, "ISPANYA"},
            {-2, 54, "INGILTERE"}, {32, 49, "UKRAYNA"}, {30, 27, "MISIR"},
            {54, 32, "IRAN"}, {44, 33, "IRAK"}, {38, 35, "SURIYE"},
            {47, 40, "AZERBAYCAN"}, {43, 42, "GURCISTAN"}, {25, 43, "BULGARISTAN"},
            {105, 35, "CIN"}, {78, 21, "HINDISTAN"}, {138, 37, "JAPONYA"},
            {-55, -10, "BREZILYA"}, {-98, 39, "ABD"}, {134, -25, "AVUSTRALYA"},
            {90, 62, "RUSYA"}, {60, 55, "KAZAKISTAN"}, {15, 44, "HURVATISTAN"},
        };
        for (size_t li = 0u; li < sizeof(kLabels) / sizeof(kLabels[0]); ++li) {
            const float la2 = (float)kLabels[li].lat * d2r, lo2 = (float)kLabels[li].lon * d2r;
            const float pxv = cosf(la2) * cosf(lo2), pyv = cosf(la2) * sinf(lo2), pzv = sinf(la2);
            const float xs2 = pxv * Rx + pyv * Ry;
            const float ys2 = pxv * Ux + pyv * Uy + pzv * Uz;
            const float zs2 = pxv * Cx + pyv * Cy + pzv * Cz;
            if (zs2 < 0.30f) continue;
            const int sx = cx + (int)(xs2 * (float)R);
            const int sy = cy - (int)(ys2 * (float)R);
            if (sx < o->x1 + 3 || sx > o->x2 - 3 || sy < o->y1 + 3 || sy > o->y2 - 3) continue;
            const int tw = px_str_w(kLabels[li].name);
            px_str(layer, sx - tw / 2 + 1, sy + 1, kLabels[li].name, 0x000000);
            px_str(layer, sx - tw / 2, sy, kLabels[li].name, 0xEAF6FF);
        }
    }
    px_str(layer, o->x1 + 4, o->y1 + 3, "DUNYA", c->accent);
    /* rc84: SD tile rozeti kalkti (kure texel dokusu) */
    char zh[20];
    snprintf(zh, sizeof(zh), "x%u", 1u << s_app.map_zoom);
    px_str(layer, o->x2 - 4 - px_str_w(zh), o->y1 + 3, zh, c->accent);
    if (cat) px_str_c(layer, cx, o->y1 + 3, kMapCatNames[cat], c->accent);
    { /* koordinat: imlec aciksa imlecin, degilse merkez hedefinin */
        const int cl_o = s_map_cursor_on ? s_map_cur_lon : s_app.map_lon;
        const int cl_a = s_map_cursor_on ? s_map_cur_lat : s_app.map_lat;
        snprintf(zh, sizeof(zh), "%d,%d", cl_o, cl_a);
        px_str(layer, o->x2 - 4 - px_str_w(zh), o->y1 + 12, zh, c->muted);
    }
    /* rc61: gecici ulke rozeti (~1,5 sn gorunur, sonra kaybolur) */
    if (s_map_badge[0] && now_ms() < s_map_badge_until) {
        const int tw = px_str_w(s_map_badge);
        const int bx1 = cx - tw / 2 - 5, bx2 = cx + tw / 2 + 4;
        const int by1 = o->y1 + 13, by2 = o->y1 + 23;
        fill_rect(layer, bx1, by1, bx2, by2, 0x10151F, 2);
        fill_rect(layer, bx1, by1, bx2, by1, c->accent, 0);
        fill_rect(layer, bx1, by2, bx2, by2, c->accent, 0);
        fill_rect(layer, bx1, by1, bx1, by2, c->accent, 0);
        fill_rect(layer, bx2, by1, bx2, by2, c->accent, 0);
        px_str(layer, cx - tw / 2, by1 + 2, s_map_badge, 0xFFFFFF);
    }
    /* rc84: Ctrl daire imleci — kureye ortografik izdusum (gorunur yarikurede) */
    if (s_map_cursor_on) {
        const float la2 = (float)s_map_cur_lat * d2r, lo2 = (float)s_map_cur_lon * d2r;
        const float pxv = cosf(la2) * cosf(lo2), pyv = cosf(la2) * sinf(lo2), pzv = sinf(la2);
        const float xs2 = pxv * Rx + pyv * Ry;
        const float ys2 = pxv * Ux + pyv * Uy + pzv * Uz;
        const float zs2 = pxv * Cx + pyv * Cy + pzv * Cz;
        const int sx = cx + (int)(xs2 * (float)R);
        const int sy = cy - (int)(ys2 * (float)R);
        if (zs2 > 0.30f && sx >= o->x1 - 8 && sx <= o->x2 + 8 && sy >= o->y1 - 8 && sy <= o->y2 + 8) {
            static const int8_t kRing[][2] = {
                {6,0},{6,1},{5,2},{5,3},{4,4},{3,5},{2,5},{1,6},{0,6},{-1,6},{-2,5},{-3,5},
                {-4,4},{-5,3},{-5,2},{-6,1},{-6,0},{-6,-1},{-5,-2},{-5,-3},{-4,-4},{-3,-5},
                {-2,-5},{-1,-6},{0,-6},{1,-6},{2,-5},{3,-5},{4,-4},{5,-3},{5,-2},{6,-1}
            };
            for (size_t ri = 0; ri < sizeof(kRing) / sizeof(kRing[0]); ++ri) {
                const int gx = sx + kRing[ri][0], gy2 = sy + kRing[ri][1];
                fill_rect(layer, gx, gy2, gx + 1, gy2 + 1, 0xFFD93B, 0);
            }
            fill_rect(layer, sx, sy, sx, sy, 0xFFFFFF, 0);
            fill_rect(layer, sx, sy - 11, sx, sy - 9, 0xFFD93B, 0);
            fill_rect(layer, sx, sy + 9, sx, sy + 11, 0xFFD93B, 0);
            fill_rect(layer, sx - 11, sy, sx - 9, sy, 0xFFD93B, 0);
            fill_rect(layer, sx + 9, sy, sx + 11, sy, 0xFFD93B, 0);
        }
    }
    if (cat) { /* rc61: kategori lejanti */
        static const char *const kDevL[3] = {"GELISMIS", "GELISMEKTE", "AZ GELISMIS"};
        static const uint32_t kDevC[3] = {0x46C26A, 0xE8B33C, 0xC05746};
        static const char *const kNufL[3] = {"SEYREK", "ORTA", "COK"};
        static const uint32_t kNufC[3] = {0x3FA7DC, 0xE8B33C, 0xE5484D};
        static const char *const kAraL[4] = {"OVA", "DAGLIK", "COROL", "ORMAN"};
        static const uint32_t kAraC[4] = {0x7FB069, 0x8A8F98, 0xD9A441, 0x2E7D52};
        const char *const *labels = (cat == 1u) ? kDevL : (cat == 2u ? kNufL : kAraL);
        const uint32_t *cols = (cat == 1u) ? kDevC : (cat == 2u ? kNufC : kAraC);
        const int n = (cat == 3u) ? 4 : 3;
        int lx = o->x1 + 4;
        const int ly = o->y2 - 29;
        for (int li = 0; li < n; ++li) {
            fill_rect(layer, lx, ly + 1, lx + 5, ly + 6, cols[li], 0);
            px_str(layer, lx + 8, ly, labels[li], c->muted);
            lx += 8 + px_str_w(labels[li]) + 8;
        }
    }
    px_str(layer, o->x1 + 4, o->y2 - 18, "TAB: gezegen CTRL: imlec", c->muted);
    px_str(layer, o->x1 + 4, o->y2 - 9, "AA: kategori FN: bilgi /:ara", c->muted); /* rc80 */
    if (s_map_info_on) { /* rc61: FN bilgi paneli (secili kategoriye gore) */
        char il[4][48];
        const int flon = s_map_cursor_on ? s_map_cur_lon : s_app.map_lon;
        const int flat = s_map_cursor_on ? s_map_cur_lat : s_app.map_lat;
        const int ridx = map_region_at(flon, flat);
        if (ridx >= 0) {
            const map_region_t *r = &kMapRegions[ridx];
            snprintf(il[0], sizeof(il[0]), "%s", r->name);
            if (cat == 1u) {
                static const char *const kDevT[3] = {"GELISMIS", "GELISMEKTE", "AZ GELISMIS"};
                snprintf(il[1], sizeof(il[1]), "Gelismislik: %s", kDevT[r->dev < 3u ? r->dev : 1u]);
            } else if (cat == 2u) {
                static const char *const kNufT[3] = {"SEYREK NUFUSLU", "ORTA NUFUSLU", "COK NUFUSLU"};
                snprintf(il[1], sizeof(il[1]), "Nufus: %s", kNufT[r->nufus < 3u ? r->nufus : 1u]);
            } else if (cat == 3u) {
                static const char *const kAraT[4] = {"OVA / DUZ ARAZI", "DAGLIK ARAZI", "COROL ARAZI", "ORMAN ARAZISI"};
                snprintf(il[1], sizeof(il[1]), "Arazi: %s", kAraT[r->arazi < 4u ? r->arazi : 0u]);
            } else if (r->capital[0]) {
                snprintf(il[1], sizeof(il[1]), "Baskent: %s", r->capital);
            } else {
                snprintf(il[1], sizeof(il[1]), "%s", r->kita);
            }
        } else {
            snprintf(il[0], sizeof(il[0]), "OKYANUS");
            snprintf(il[1], sizeof(il[1]), "Buyuk su kutlesi");
        }
        snprintf(il[2], sizeof(il[2]), "Konum: %d,%d", flon, flat);
        snprintf(il[3], sizeof(il[3]), "FN: kapat · AA: kategori");
        const char *const lp[4] = {il[0], il[1], il[2], il[3]};
        draw_map_info_panel(layer, o, (cat && ridx >= 0) ? kMapCatNames[cat] : "DUNYA", lp, 4u);
    }
    /* rc80: arama kutusu + kayitli yerler listesi kaplamalari */
    if (s_map_search_open) {
        const int bw = 196, bx1 = o->x1 + (234 - bw) / 2, by1 = o->y2 - 36;
        char qline[32];
        snprintf(qline, sizeof(qline), "Ara: %s_", s_map_q);
        fill_rect(layer, bx1, by1, bx1 + bw, by1 + 26, 0x10151F, 2);
        fill_rect(layer, bx1, by1, bx1 + bw, by1, c->accent, 0);
        fill_rect(layer, bx1, by1 + 26, bx1 + bw, by1 + 26, c->accent, 0);
        fill_rect(layer, bx1, by1, bx1, by1 + 26, c->accent, 0);
        fill_rect(layer, bx1 + bw, by1, bx1 + bw, by1 + 26, c->accent, 0);
        px_str(layer, bx1 + 6, by1 + 4, qline, 0xFFFFFF);
        px_str(layer, bx1 + 6, by1 + 15, "; ara · . vazgec · BS sil", c->muted);
    }
    if (s_map_saved_open) {
        const int rows = s_saved_n ? s_saved_n : 1;
        const int bh = 14 + rows * 8 + 2;
        const int bw = 206, bx1 = o->x1 + (234 - bw) / 2, by1 = o->y1 + (86 - bh) / 2;
        fill_rect(layer, bx1, by1, bx1 + bw, by1 + bh, 0x10151F, 2);
        fill_rect(layer, bx1, by1, bx1 + bw, by1, c->accent, 0);
        fill_rect(layer, bx1, by1 + bh, bx1 + bw, by1 + bh, c->accent, 0);
        fill_rect(layer, bx1, by1, bx1, by1 + bh, c->accent, 0);
        fill_rect(layer, bx1 + bw, by1, bx1 + bw, by1 + bh, c->accent, 0);
        px_str(layer, bx1 + 6, by1 + 3, "KAYITLI YERLER (ENTER git)", c->accent);
        if (!s_saved_n) {
            px_str(layer, bx1 + 6, by1 + 13, "(bos) - once 's' ile kaydet", c->muted);
        }
        for (uint8_t i = 0; i < s_saved_n; ++i) {
            char line[36];
            snprintf(line, sizeof(line), "%d,%d %s", (int)lroundf(s_saved[i].lon), (int)lroundf(s_saved[i].lat), s_saved[i].name);
            if (i == s_map_saved_sel) fill_rect(layer, bx1 + 2, by1 + 11 + i * 8, bx1 + bw - 2, by1 + 19 + i * 8, c->accent, 0);
            px_str(layer, bx1 + 6, by1 + 12 + i * 8, line, i == s_map_saved_sel ? 0x10151F : 0xFFFFFF);
        }
    }
}

static void draw_map_cb(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_param(e);
    lv_obj_t *obj = lv_event_get_current_target(e);
    lv_area_t o;
    lv_obj_get_coords(obj, &o);
    if (s_app.map_focus > 0u && s_app.map_focus <= (uint8_t)(OGUZ_MAP_FOCUS_COUNT - 1u)) {
        draw_map_planet(layer, &o, &kMapBodies[s_app.map_focus - 1u]);
        return;
    }
    draw_map_globe(layer, &o);
}


static void draw_tile_bevel_cb(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_param(e);
    lv_obj_t *obj = lv_event_get_current_target(e);
    lv_area_t o;
    lv_obj_get_coords(obj, &o);
    const palette_t *c = pal();
    const unsigned index = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    const bool sel = index == s_app.shell.home_selection;
    const uint32_t dark = shade(c->metal, 2, 3);
    /* rc41 hafif tema: her karo yeniden çiziminde onlarca fill_rect yapan
     * ince hatch ve köşe artıları kaldırıldı. Etiket plakası, iç gölge ve
     * seçim köşebentleri korunur; menü geçişi belirgin şekilde akıcı. */
    /* Label plate at the bottom of the tile. */
    fill_rect(layer, o.x1 + 1, o.y2 - 12, o.x2 - 1, o.y2 - 1, c->ink, 0);
    fill_rect(layer, o.x1 + 1, o.y2 - 12, o.x2 - 1, o.y2 - 12, sel ? c->accent : c->border, 0);
    /* Inner shadow under the top bevel. */
    fill_rect(layer, o.x1 + 1, o.y1 + 1, o.x2 - 1, o.y1 + 1, dark, 0);
    if (!sel) return;
    /* Amber corner brackets, as in the reference screen. */
    const int L = 5;
    fill_rect(layer, o.x1 + 2, o.y1 + 2, o.x1 + 2 + L, o.y1 + 2, c->accent, 0);
    fill_rect(layer, o.x1 + 2, o.y1 + 2, o.x1 + 2, o.y1 + 2 + L, c->accent, 0);
    fill_rect(layer, o.x2 - 2 - L, o.y1 + 2, o.x2 - 2, o.y1 + 2, c->accent, 0);
    fill_rect(layer, o.x2 - 2, o.y1 + 2, o.x2 - 2, o.y1 + 2 + L, c->accent, 0);
    fill_rect(layer, o.x1 + 2, o.y2 - 14, o.x1 + 2 + L, o.y2 - 14, c->accent, 0);
    fill_rect(layer, o.x1 + 2, o.y2 - 14 - L, o.x1 + 2, o.y2 - 14, c->accent, 0);
    fill_rect(layer, o.x2 - 2 - L, o.y2 - 14, o.x2 - 2, o.y2 - 14, c->accent, 0);
    fill_rect(layer, o.x2 - 2, o.y2 - 14 - L, o.x2 - 2, o.y2 - 14, c->accent, 0);
}

static void build_home(void) {
    const palette_t *c = pal();
    /* rc53: 6 karo duzeni (3x2) buyuk karolar + bagli ikonlar; eski 70x25
     * karolarda ikon callback hic baglanmiyordu ve gorunum bos kaliyordu. */
    for (uint8_t i = 0; i < OGUZ_SHELL_HOME_ITEM_COUNT; ++i) {
        const int x = 3 + (i % 3u) * 77;
        const int y = 2 + (i / 3u) * 42;
        w.tiles[i] = box(w.body, x, y, 74, 40, c->panel, c->border, 2, 1);
        lv_obj_add_event_cb(w.tiles[i],draw_home_icon_cb,LV_EVENT_DRAW_MAIN,(void *)(uintptr_t)i);
        lv_obj_add_event_cb(w.tiles[i],draw_tile_bevel_cb,LV_EVENT_DRAW_MAIN_END,(void *)(uintptr_t)i);
        w.tile_lbl[i] = small_label(w.tiles[i], 0, 27, 74, oguz_shell_home_item(i), c->text);
        lv_obj_set_style_text_align(w.tile_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
    }
    w.detail = NULL;
    set_footer(oguz_shell_home_detail(s_app.shell.home_selection));
}

static void refresh_home(void) {
    const palette_t *c = pal();
    const uint8_t sel = s_app.shell.home_selection;
    for (uint8_t i = 0; i < OGUZ_SHELL_HOME_ITEM_COUNT; ++i) {
        lv_obj_set_style_border_width(w.tiles[i], 2, 0);
        lv_obj_set_style_border_color(w.tiles[i], lv_color_hex(i == sel ? c->accent : c->border), 0);
        lv_obj_set_style_bg_color(w.tiles[i], lv_color_hex(i == sel ? shade(c->panel, 4, 5) : c->panel), 0);
        lv_obj_set_style_text_color(w.tile_lbl[i], lv_color_hex(i == sel ? c->accent : c->text), 0);
        /* Stil değişimi LVGL tarafından zaten invalidate edilir. */
    }
    set_footer(oguz_shell_home_detail(sel));
}

static void build_list(const char *footer_hint) {
    const palette_t *c = pal();
    w.heading = small_label(w.body, 4, 0, 190, oguz_shell_page_title(&s_app.shell), c->accent);
    w.count = small_label(w.body, 198, 0, 34, "", c->muted);
    lv_obj_set_style_text_align(w.count, LV_TEXT_ALIGN_RIGHT, 0);
    for (int i = 0; i < VISIBLE_ROWS; ++i) {
        w.row_bg[i] = box(w.body, 2, 13 + i * 15, 230, 14, c->panel, c->panel, 0, 2);
        w.row_lbl[i] = small_label(w.row_bg[i], 4, 1, 222, "", c->text);
    }
    w.detail = small_label(w.body, 4, 74, 226, "", c->muted);
    set_footer(footer_hint);
}

/* rc78: radyo TV sag paneli — durum/codec/tampon+ekolayzer tazeleme (10 Hz) */
static void refresh_radio_tv(void) { /* rc84: FM alici */
    const oguz_shell_state_t *s = &s_app.shell;
    fm_ensure_tuned();
    const int idx = fm_index_at_freq(s_fm_freq10);
    char heading[24];
    snprintf(heading, sizeof(heading), "%u KANAL", (unsigned)fm_total());
    set_label(w.heading, heading);
    oguz_audio_status_t au;
    oguz_audio_get_status(&au);
    oguz_net_status_t net;
    oguz_net_get_status(&net);
    const bool playing = (au.mode == OGUZ_AUDIO_STREAMING && au.sample_rate > 0);
    const oguz_m3u_entry_t *st = idx >= 0 ? radio_station_at((unsigned)idx) : NULL;
    const oguz_radio_preset_t *pr = idx >= 0 ? oguz_radio_entry((unsigned)idx) : NULL;
    set_label(w.big, st ? st->name : "BOS FREKANS");
    char line[120];
    const char *codec = au.stream_codec == 2u ? "AAC-LC" : (au.stream_codec == 1u ? "MP3" : "Ses");
    if (s_fm_scan) {
        snprintf(line, sizeof(line), "Tarama: Yuk/As istasyon, ENTER cal");
    } else if (s_pending_station >= 0 || net.job == OGUZ_NET_JOB_RADIO) {
        snprintf(line, sizeof(line), "Baglaniyor...");
    } else if (playing && fm_is_playing_idx(idx, &au)) {
        if (net.icytitle[0]) snprintf(line, sizeof(line), "> %.*s", 112, net.icytitle); /* rc80: ICY StreamTitle */
        else snprintf(line, sizeof(line), "Caliyor · %s", codec);
    } else if (net.message[0] && au.mode == OGUZ_AUDIO_IDLE) {
        snprintf(line, sizeof(line), "Hata: %.*s", 44, net.message);
    } else if (idx < 0) {
        snprintf(line, sizeof(line), "Bos frekans: TAB tara veya Yuk/As ile istasyon sec");
    } else if (playing) {
        snprintf(line, sizeof(line), "Baska kanal caliyor: ENTER ile bu kanala gec");
    } else {
        snprintf(line, sizeof(line), "ENTER: cal · %s", pr && pr->genre ? pr->genre : "istasyon");
    }
    set_label(w.sub, line);
    if (au.sample_rate > 0 && playing)
        snprintf(line, sizeof(line), "%s · %lu Hz · %s", codec, (unsigned long)au.sample_rate,
                 au.channels == 1u ? "mono" : "stereo");
    else
        snprintf(line, sizeof(line), "%s", pr && pr->genre ? pr->genre : "FM 87.5-108.0");
    set_label(w.lines[0], line);
    snprintf(line, sizeof(line), "Tampon %%%u · Ses %%%u · FN kaydet 1-6 hafiza",
             (au.queue_known && playing) ? (unsigned)au.queue_percent : 0u, (unsigned)s->volume);
    set_label(w.lines[1], line);
    if (w.canvas) lv_obj_invalidate(w.canvas);
}

static void refresh_list(void) {
    /* rc78: radyo sayfasi TV duzeniyle tazelenir */
    if (s_app.shell.page == OGUZ_SHELL_RADIO && s_app.shell.view == OGUZ_VIEW_ROOT) {
        refresh_radio_tv();
        return;
    }
    /* Modal screens do not own list row widgets. Never style NULL/stale rows. */
    if(!w.count || !w.detail)return;
    for(unsigned i=0;i<VISIBLE_ROWS;i++)if(!w.row_bg[i] || !w.row_lbl[i])return;
    const palette_t *c = pal();
    const oguz_shell_state_t *s = &s_app.shell;
    const uint8_t total = current_list_total();
    char cnt[16];
    if (total) snprintf(cnt, sizeof(cnt), "%s%u/%u", s->scroll ? "^" : "", (unsigned)s->cursor + 1u, total);
    else cnt[0] = '\0';
    set_label(w.count, cnt);
    for (uint8_t i = 0; i < VISIBLE_ROWS; ++i) {
        const uint8_t idx = (uint8_t)(s->scroll + i);
        char row[160];
        if (idx < total) {
            list_row_text(idx, row, sizeof(row));
            const bool sel = idx == s->cursor;
            lv_obj_set_style_bg_opa(w.row_bg[i], sel ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
            lv_obj_set_style_bg_color(w.row_bg[i], lv_color_hex(sel ? c->accent : c->panel), 0);
            lv_obj_set_style_text_color(w.row_lbl[i], lv_color_hex(sel ? 0x1a1a1a : c->text), 0);
        } else {
            row[0] = '\0';
            lv_obj_set_style_bg_opa(w.row_bg[i], LV_OPA_TRANSP, 0);
        }
        set_label(w.row_lbl[i], row);
    }
    char det[160];
    list_detail_text(s->cursor, det, sizeof(det));
    set_label(w.detail, det);
}

/* rc84: klasik FM alici — istasyonlar 87.5'ten 0.2'ser MHz arayla/bantta.
 * Sol/Sag 0.1 MHz ince ayar, Yuk/Aş istasyon arama (seek), TAB otomatik
 * tarama, ENTER cal/dur, FN hafizaya kaydet, 1-6 hafiza geri cagir. */
static int fm_total(void) {
    return s_app.radio_count ? (int)s_app.radio_count : (int)oguz_radio_total_count();
}
static int fm_freq_of_index(int idx) { return 875 + idx * 2; }
static int fm_index_at_freq(int f10) {
    if (f10 < 875 || f10 > 1080) return -1;
    const int d = f10 - 875;
    if (d & 1) return -1;
    const int idx = d / 2;
    return idx < fm_total() ? idx : -1;
}
static void fm_ensure_tuned(void) {
    if (s_fm_freq10 >= 875) return;
    int idx = s_app.prefs.last_radio_station;
    const int tot = fm_total();
    if (idx < 0 || idx >= tot) idx = 0;
    s_fm_freq10 = (int16_t)fm_freq_of_index(idx);
}
static void fm_play_station(int idx) {
    if (idx < 0) { s_pending_station = -1; oguz_net_stop_radio(); return; }
    if (!session_gate(OGUZ_SESSION_RADIO)) return;
    oguz_net_status_t net;
    oguz_net_get_status(&net);
    if (net.wifi != OGUZ_WIFI_CONNECTED && !oguz_net_wifi_configured()) {
        show_toast("Önce Ayarlar > Wi-Fi ile bir ağa bağlanın");
        return;
    }
    s_pending_station = idx;
    s_station_deadline = now_ms() + 60000;
    oguz_net_stop_radio();
    refresh_live();
}
static bool fm_is_playing_idx(int idx, const oguz_audio_status_t *au) {
    return idx >= 0 && au->mode == OGUZ_AUDIO_STREAMING && au->sample_rate > 0
        && s_app.prefs.last_radio_station == idx;
}
static void fm_toggle_play(void) {
    fm_ensure_tuned();
    const int idx = fm_index_at_freq(s_fm_freq10);
    if (idx < 0) { show_toast("Bos frekans: TAB ile tarayin"); return; }
    oguz_audio_status_t au;
    oguz_audio_get_status(&au);
    if (s_pending_station == idx || fm_is_playing_idx(idx, &au)) {
        s_pending_station = -1;
        oguz_net_stop_radio();
        show_toast("Radyo durduruldu");
    } else {
        fm_play_station(idx);
    }
}
static int fm_seek_freq(int dir) {
    fm_ensure_tuned();
    const int tot = fm_total();
    if (tot <= 0) return s_fm_freq10;
    int idx = fm_index_at_freq(s_fm_freq10);
    if (idx < 0) { /* iki istasyon arasi: yonundeki ilk istasyona git */
        const int d = (int)s_fm_freq10 - 875;
        idx = dir > 0 ? d / 2 + 1 : (d - 1) / 2;
        if (idx < 0) idx = tot - 1;
        if (idx >= tot) idx = dir > 0 ? 0 : tot - 1; /* bant sonunda basa sar (tarama da doner) */
        return fm_freq_of_index(idx);
    }
    idx = (idx + dir + tot) % tot;
    return fm_freq_of_index(idx);
}
static void fm_save_mem(void) {
    fm_ensure_tuned();
    static uint8_t next_slot;
    int slot = -1;
    for (int i = 0; i < 6; ++i) {
        const int s = (next_slot + i) % 6;
        if (s_app.prefs.fm_mem[s] < 0) { slot = s; break; }
    }
    if (slot < 0) slot = next_slot;
    s_app.prefs.fm_mem[slot] = s_fm_freq10;
    next_slot = (uint8_t)((slot + 1) % 6);
    mark_prefs_dirty();
    char msg[40];
    snprintf(msg, sizeof(msg), "M%u hafizaya %.1f kaydedildi", (unsigned)(slot + 1),
             s_fm_freq10 / 10.0);
    show_toast(msg);
}
static void fm_recall_mem(int slot) {
    if (slot < 0 || slot > 5) return;
    const int16_t f = s_app.prefs.fm_mem[slot];
    if (f < 875) { show_toast("Hafiza bos: FN ile kaydedin"); return; }
    s_fm_scan = false;
    s_fm_freq10 = f;
    const int idx = fm_index_at_freq(f);
    if (idx >= 0) fm_play_station(idx);
    if (w.canvas) lv_obj_invalidate(w.canvas);
}
/* buyuk rakamlar (2x olcekli 5x7 glif) — FM gostergesi icin */
static void fm_big_text(lv_layer_t *layer, int x, int y, const char *s, uint32_t col) {
    for (int i = 0; s[i]; ++i) {
        const unsigned char ch = (unsigned char)s[i];
        if (ch >= '0' && ch <= '9') {
            const uint8_t *g = kPxFont[ch - '0'];
            for (int gx = 0; gx < 5; ++gx)
                for (int gy = 0; gy < 7; ++gy)
                    if (g[gx] & (uint8_t)(1u << gy))
                        fill_rect(layer, x + gx * 2, y + gy * 2, x + gx * 2 + 1, y + gy * 2 + 1, col, 0);
            x += 12;
        } else if (ch == '.') {
            fill_rect(layer, x + 1, y + 12, x + 2, y + 13, col, 0);
            x += 6;
        } else if (ch == ' ') {
            x += 6;
        }
    }
}
static int fm_big_text_w(const char *s) {
    int w = 0;
    for (int i = 0; s[i]; ++i) w += (s[i] >= '0' && s[i] <= '9') ? 12 : 6;
    return w > 0 ? w - 2 : 0;
}
static void draw_fm_cb(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_param(e);
    lv_obj_t *obj = lv_event_get_current_target(e);
    lv_area_t o;
    lv_obj_get_coords(obj, &o);
    const palette_t *c = pal();
    fill_rect(layer, o.x1, o.y1, o.x2, o.y2, 0x0B1026, 2);
    fm_ensure_tuned();
    const int f10 = s_fm_freq10;
    const int idx = fm_index_at_freq(f10);
    oguz_audio_status_t au;
    oguz_audio_get_status(&au);
    const bool playing_this = fm_is_playing_idx(idx, &au) || (idx >= 0 && s_pending_station == idx);
    char fbuf[16];
    snprintf(fbuf, sizeof(fbuf), "%u.%u", (unsigned)(f10 / 10), (unsigned)(f10 % 10));
    const int fw = fm_big_text_w(fbuf);
    const int fx = o.x1 + 12;
    fm_big_text(layer, fx, o.y1 + 4, fbuf, playing_this ? 0x7EE787 : 0xFFC93B);
    px_str(layer, fx + fw + 4, o.y1 + 11, "MHz", c->muted);
    if (s_fm_scan) {
        if ((now_ms() / 400) & 1)
            px_str(layer, o.x2 - 4 - px_str_w("TARAMA"), o.y1 + 4, "TARAMA", 0xFF9F43);
    } else if (playing_this) {
        px_circle(layer, o.x2 - 4 - px_str_w("CALIYOR") - 7, o.y1 + 7, 2, 0x3FA34D);
        px_str(layer, o.x2 - 4 - px_str_w("CALIYOR"), o.y1 + 4, "CALIYOR", 0x3FA34D);
    }
    /* kadran seridi: 87.5 .. 108.0 */
    const int dx1 = o.x1 + 8, dx2 = o.x2 - 8;
    const int dy = o.y2 - 7;
    fill_rect(layer, dx1, dy, dx2, dy, 0x4A5266, 0);
    for (int f = 880; f <= 1080; f += 10) {
        const int tx = dx1 + (f - 875) * (dx2 - dx1) / 205;
        const int th = (f % 50 == 30) ? 5 : 3; /* 1 MHz'de bir (880,890..) */
        fill_rect(layer, tx, dy - th, tx, dy - 1, 0x4A5266, 0);
    }
    px_str(layer, dx1, dy - 12, "87.5", 0x4A5266);
    px_str(layer, dx2 - px_str_w("108"), dy - 12, "108", 0x4A5266);
    const int tot = fm_total();
    for (int i = 0; i < tot; ++i) {
        const int f = fm_freq_of_index(i);
        const int tx = dx1 + (f - 875) * (dx2 - dx1) / 205;
        if (i == idx) fill_rect(layer, tx - 1, dy - 4, tx + 1, dy - 2, 0xFFFFFF, 0);
        else fill_rect(layer, tx, dy - 3, tx, dy - 1, 0xFF9F43, 0);
    }
    const int mx = dx1 + (f10 - 875) * (dx2 - dx1) / 205;
    fill_rect(layer, mx, dy - 8, mx, dy + 1, 0xFFFFFF, 0);
    /* hafiza gostergeleri (M1..M6) */
    for (int i = 0; i < 6; ++i) {
        const int sx = o.x2 - 48 + i * 7;
        const int sy = o.y1 + 3;
        const bool has = s_app.prefs.fm_mem[i] >= 875;
        const bool cur = has && s_app.prefs.fm_mem[i] == f10;
        if (cur) fill_rect(layer, sx - 1, sy - 1, sx + 5, sy + 5, 0xFFFFFF, 0);
        fill_rect(layer, sx, sy, sx + 4, sy + 4, has ? 0xFF9F43 : 0x39415A, 1);
    }
}

/* rc84: klasik FM alici duzeni (rc78 TV listesi kaldirildi) */
static void build_radio_tv(void) {
    const palette_t *c = pal();
    fm_ensure_tuned();
    w.canvas = box(w.body, 2, 2, 230, 38, c->panel, c->border, 1, 2);
    lv_obj_add_event_cb(w.canvas, draw_fm_cb, LV_EVENT_DRAW_MAIN, NULL);
    w.heading = small_label(w.body, 168, 42, 62, "", c->muted);
    lv_obj_set_style_text_align(w.heading, LV_TEXT_ALIGN_RIGHT, 0);
    w.big = label(w.body, 6, 41, 160, "", c->text);
    lv_label_set_long_mode(w.big, LV_LABEL_LONG_SCROLL_CIRCULAR);
    w.sub = small_label(w.body, 6, 56, 222, "", c->ok);
    w.lines[0] = small_label(w.body, 6, 68, 222, "", c->text);
    w.lines[1] = small_label(w.body, 6, 79, 222, "", c->muted);
    set_footer("Sol/Sag: ayar Yuk/As: istasyon ENTER: cal TAB: tara");
}

static void build_news_list(void) {
    const palette_t *c=pal();
    w.heading=small_label(w.body,10,0,185,"",c->accent);
    w.count=small_label(w.body,196,0,36,"",c->muted);
    lv_obj_set_style_text_align(w.count,LV_TEXT_ALIGN_RIGHT,0);
    for(int i=0;i<3;++i){
        w.row_bg[i]=box(w.body,5,13+i*20,230,18,c->panel,c->border,0,2);
        w.row_lbl[i]=small_label(w.row_bg[i],6,3,218,"",c->text);
    }
    w.detail=small_label(w.body,6,74,226,"",c->muted);
    set_footer("A/D kategori  W/S seç  ENTER aç");
}
static void refresh_news_list(void) {
    const palette_t *c=pal();const oguz_shell_state_t *sh=&s_app.shell;
    char text[180];
    snprintf(text,sizeof(text),"%s %s",sh->cursor==0?"↔":"",oguz_net_news_source_name(s_app.prefs.last_news_feed));
    set_label(w.heading,text);
    lv_obj_set_style_text_color(w.heading,lv_color_hex(sh->cursor==0?c->accent:c->muted),0);
    snprintf(text,sizeof(text),"%u/%u",sh->cursor,s_app.news.count);set_label(w.count,text);
    unsigned start=sh->cursor>3?sh->cursor-2:1;
    for(unsigned i=0;i<3;++i){
        unsigned index=start+i;
        if(index<=s_app.news.count){
            snprintf(text,sizeof(text),"%02u  %s",index,s_app.news.items[index-1].title);
            set_label(w.row_lbl[i],text);
            lv_obj_set_style_bg_color(w.row_bg[i],lv_color_hex(index==sh->cursor?c->accent:c->panel),0);
            lv_obj_set_style_text_color(w.row_lbl[i],lv_color_hex(index==sh->cursor?0x1a1a1a:c->text),0);
        }else{set_label(w.row_lbl[i],"");lv_obj_set_style_bg_color(w.row_bg[i],lv_color_hex(c->bg),0);}
    }
    if(!s_app.news.count) {
        set_label(w.row_lbl[0],s_app.news_loading?"Haberler yükleniyor...":
                  s_app.news_from_cache?"Önbellekteki son haberler":"Henüz haber yok");
        set_label(w.row_lbl[1],s_app.news_loading?"Lütfen bekleyin":"ENTER: yenile · Wi-Fi yoksa önbellek");
    }
    set_label(w.detail,s_app.toast[0] && now_ms()<s_app.toast_until_ms?s_app.toast:s_app.news_loading?"RSS alınıyor...":sh->cursor?"ENTER: kaynak, tarih ve özet":"ENTER: yenile · A/D: kategori");
}

static void build_lines_view(uint8_t count, const char *hint) {
    const palette_t *c = pal();
    for (uint8_t i = 0; i < count && i < 6; ++i) {
        w.lines[i] = small_label(w.body, 4, i * 14, 226, "", i == 0 ? c->accent : c->text);
    }
    set_footer(hint);
}

static void build_player(void) {
    const palette_t *c = pal();
    if(s_app.shell.page==OGUZ_SHELL_RADIO){
        lv_obj_t *art=box(w.body,4,2,36,36,c->panel,c->border,1,4);
        box(art,7,12,23,16,c->muted,c->muted,0,2);
        box(art,10,15,10,10,c->bg,c->bg,0,2);
        box(art,24,16,3,3,c->bg,c->bg,0,1);
        box(art,17,5,1,8,c->muted,c->muted,0,0);
        w.heading=small_label(w.body,46,3,182,"CANLI RADYO",c->ok);
        w.big=label(w.body,46,16,182,"",c->text);
        lv_label_set_long_mode(w.big,LV_LABEL_LONG_SCROLL_CIRCULAR);
        w.sub=small_label(w.body,4,42,228,"",c->muted);
        box(w.body,4,56,228,1,c->border,c->border,0,0);
        w.lines[0]=small_label(w.body,4,60,150,"",c->ok);
        w.lines[1]=small_label(w.body,158,60,74,"",c->accent);
        lv_obj_set_style_text_align(w.lines[1],LV_TEXT_ALIGN_RIGHT,0);
        w.lines[2]=small_label(w.body,4,72,228,"",c->muted);
        w.bar_prog=lv_bar_create(w.body);
        lv_obj_set_pos(w.bar_prog,4,84);lv_obj_set_size(w.bar_prog,228,4);
        lv_bar_set_range(w.bar_prog,0,100);
        lv_obj_set_style_bg_color(w.bar_prog,lv_color_hex(c->panel),0);
        lv_obj_set_style_bg_color(w.bar_prog,lv_color_hex(c->accent),LV_PART_INDICATOR);
        set_footer("A/D istasyon  W/S ses  ENTER liste");
        return;
    }

    w.heading = small_label(w.body, 2, 0, 228, "", c->accent);
    w.big = label(w.body, 2, 14, 228, "", c->text);
    w.bar_prog = lv_bar_create(w.body);
    lv_obj_set_pos(w.bar_prog, 2, 34);
    lv_obj_set_size(w.bar_prog, 228, 8);
    lv_bar_set_range(w.bar_prog, 0, 1000);
    lv_obj_set_style_bg_color(w.bar_prog, lv_color_hex(c->panel), 0);
    lv_obj_set_style_bg_color(w.bar_prog, lv_color_hex(c->accent), LV_PART_INDICATOR);
    w.sub = small_label(w.body, 2, 46, 228, "", c->muted);
    w.lines[0] = small_label(w.body, 2, 62, 228, "", c->muted);
    set_footer("A/D parça · W/S ses · ENTER duraklat/sür · ` çık");
}

static void build_recorder(void) {
    const palette_t *c = pal();
    w.heading = small_label(w.body, 2, 0, 228, "MİKROFON KAYDI (AÇIK ONAY)", c->accent);
    w.lines[0] = small_label(w.body, 2, 16, 228, "Mikrofon kapalı. Enter'a basana kadar", c->text);
    w.lines[1] = small_label(w.body, 2, 30, 228, "hiçbir ses alınmaz veya diske yazılmaz.", c->text);
    w.big = label(w.body, 2, 46, 228, "Hazır · en çok 60 sn", c->muted);
    w.sub = small_label(w.body, 2, 66, 228, "/sdcard/oguz/kayit/kayit_NNN.wav", c->muted);
    set_footer("ENTER kaydı başlat/durdur · ` geri");
}

/* rc57: hangi haberin metni cekiliyor + FN uzun okuma tamponu */
static int16_t s_article_for_idx = -1;
static uint8_t s_article_for_feed;
/* rc61: s_speak_buf kaldirildi (TTS yok) — 3,4 KB BSS heap'e doner. */

static void build_news_item(void) {
    /* rc80: haberler eski KISA okuma formu — baslik/tarih/kaynak/ozet.
     * Tam metin indirme (zaman + kaynak kaybi) kaldirildi; FN kisa bilgi verir. */
    const palette_t *c=pal();
    const uint8_t idx=s_app.shell.cursor?(uint8_t)(s_app.shell.cursor-1):0;
    if(idx>=s_app.news.count)return;
    const oguz_rss_item_t *item=&s_app.news.items[idx];
    const uint8_t feed=s_app.prefs.last_news_feed;
    w.heading=small_label(w.body,6,0,228,oguz_net_news_source_name(feed),c->accent);
    w.article=box(w.body,4,14,228,73,c->panel,c->border,1,3);
    lv_obj_add_flag(w.article,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(w.article,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(w.article,LV_SCROLLBAR_MODE_AUTO);
    lv_obj_t *title=label(w.article,6,4,210,item->title,c->text);
    lv_label_set_long_mode(title,LV_LABEL_LONG_WRAP);lv_obj_set_height(title,LV_SIZE_CONTENT);
    lv_obj_update_layout(title);
    char date_line[80];
    snprintf(date_line, sizeof(date_line), "%s · %s", item->date[0]?item->date:"Tarih belirtilmedi", oguz_net_news_source_name(feed));
    lv_obj_t *date=small_label(w.article,6,0,210,date_line,c->ok);
    lv_obj_align_to(date,title,LV_ALIGN_OUT_BOTTOM_LEFT,0,5);
    lv_obj_t *summary=small_label(w.article,6,0,210,item->summary[0]?item->summary:"Kaynak özet sağlamıyor.",c->text);
    lv_label_set_long_mode(summary,LV_LABEL_LONG_WRAP);lv_obj_set_height(summary,LV_SIZE_CONTENT);
    lv_obj_align_to(summary,date,LV_ALIGN_OUT_BOTTOM_LEFT,0,7);lv_obj_update_layout(summary);
    /* rc80: govde/fetch yok — kisa form burada biter. */
    set_footer("W/S satir · Sag/Sol sayfa · ` haber listesi"); /* rc84: gazete sayfalama */
}

static void build_wifi_pass(void) {
    const palette_t *c = pal();
    char ssid_line[48];
    const uint8_t idx = s_app.shell.cursor ? (uint8_t)(s_app.shell.cursor - 1u) : 0;
    if (idx < s_app.ap_count) {
        snprintf(ssid_line, sizeof(ssid_line), "Ağ: %.28s", s_app.aps[idx].ssid[0] ? s_app.aps[idx].ssid : "<Gizli Ağ>"); /* rc77 */
    } else copy_str(ssid_line, sizeof(ssid_line), "Ağ seçilmedi");
    w.heading = small_label(w.body, 2, 0, 228, ssid_line, c->accent);
    box(w.body, 2, 14, 230, 22, c->panel, c->border, 1, 3);
    w.big = label(w.body, 6, 17, 222, "", c->text);
    w.lines[0] = small_label(w.body, 2, 40, 228, "WPA parolası en az 8 karakter olmalı.", c->muted);
    w.sub = small_label(w.body, 2, 56, 228, "Parola flash/NVS'ye YAZILMAZ (yalnız RAM).", c->muted);
    set_footer("Yaz · ENTER/Ctrl+S bağlan · ` iptal");
}

static void build_note_edit(void) {
    const palette_t *c = pal();
    char hdr[72];
    snprintf(hdr,sizeof(hdr),"%.*s · %s",24,s_app.note_name,s_app.shell.sd_mounted?"Ctrl+S: SD":"RAM taslak");
    w.heading = small_label(w.body, 2, 0, 228, hdr, c->accent);
    for (uint8_t i = 0; i < 5; ++i) {
        w.lines[i] = small_label(w.body, 2, 14 + i * 14, 228, "", c->text);
    }
    set_footer("Ctrl+ok imleç · Ctrl+S SD · Ctrl+Q çık");
}

static void build_stopwatch(void) {
    const palette_t *c = pal();
    w.heading = small_label(w.body, 2, 0, 228, "KRONOMETRE", c->accent);
    w.big = label(w.body, 2, 16, 228, "00:00.0", c->text);
    lv_obj_set_style_text_align(w.big, LV_TEXT_ALIGN_CENTER, 0);
    for (uint8_t i = 0; i < 3; ++i) {
        w.lines[i] = small_label(w.body, 2, 40 + i * 14, 228, "", c->muted);
    }
    set_footer("ENTER başlat/dur · Sağ tur / sıfırla");
}

static void build_map(void) {
    const palette_t *c = pal();
    /* rc54: tam genislik canvas + zoom/pan bilgisi */
    s_app.map_r = kMapRadii[s_app.map_zoom <= 2u ? s_app.map_zoom : 0u];
    s_map_zoom_dur = 0u;
    w.canvas = box(w.body, 0, 0, 234, 86, c->panel, c->border, 1, 4);
    lv_obj_add_event_cb(w.canvas, draw_map_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_invalidate(w.canvas);
    set_footer("ENTER yakin · BS uzak · / ara · s kaydet · l yerlerim");
}


/* rc51: eski Yılan/Arcade menü ekranı kaldırıldı (erişilemezdi). */

/* Help / Diagnostics line tables */
static void fill_help_lines(void) {
    static const char HELP[HELP_MAX_LINES][48] = {
        "KLAVYE KILAVUZU (1/3)",
        "Fn ve Fn kombinasyonları kapalı.",
        "Ctrl+I/J/K/L = Yuk/Sol/Aş/Sağ",
        "Ctrl+U/O = Sayfa Yukarı / Aşağı",
        "Alt veya Opt + c g i o s u =",
        "  ç ğ ı ö ş ü  (Shift ile büyük)",
        "Ctrl+H/E = Home/End · Shift+Tab geri",
        "KLAVYE KILAVUZU (2/3)",
        "Del = geri sil · Ctrl+Q = geri/çık",
        "Ctrl + S = Kaydet / Bağlan · G0 = Geri",
        "G0 uzun bas = Ana ekrana dön",
        "Notlar SD'ye yazılır; parola RAM'de kalır.",
    };
    memcpy(s_app.diag, HELP, sizeof(HELP));
    s_app.diag_count = HELP_MAX_LINES;
}

/* Alt çubuktaki tek tuşun içeriği: bulunulan ekranı, üst/alt paneli ve
 * tek-görev kuralını anlatır. Ayrı widget veya heap istemez. */
static void fill_context_help_lines(void) {
    const oguz_shell_state_t *s = &s_app.shell;
    uint8_t n = 0;
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), "NEDİR?  ·  %.28s",
             oguz_shell_page_title(s));
    copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "Üst panel: sol = OĞUZDOWS logosu,");
    copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "orta = tarih ve saat, sağ = SD / Wi-Fi / pil.");
    copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "Alt panel: tek tuş ? Nedir? = bu ekran.");
    switch (s->page) {
        case OGUZ_SHELL_HOME:
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "6 karo: Medya, Radyo, Haber, Araçlar, Oyun, Ayarlar.");
            break;
        case OGUZ_SHELL_MEDIA:
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "SD karttaki MP3/WAV dosyaları çalar.");
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "Kart yoksa ilk satır yeniden dener.");
            break;
        case OGUZ_SHELL_RADIO:
            snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), "%u kanal: HTTPS MP3 veya AAC-LC.",
                     (unsigned)OGUZ_RADIO_PRESET_COUNT);
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "Çalmak için önce Wi-Fi bağlanmalı.");
            break;
        case OGUZ_SHELL_NEWS:
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "TRT Haber başlıkları; ENTER yeniler.");
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "Wi-Fi yoksa SD'deki son kopya okunur.");
            break;
        case OGUZ_SHELL_TOOLS:
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "Dosya yöneticisi SD'nin içini gösterir.");
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "Köprü yalnız bu ekranda açılır.");
            break;
        case OGUZ_SHELL_GAMES:
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "7 pixel-art oyun (V3); ROM gerekmez.");
            break;
        case OGUZ_SHELL_SETTINGS:
            copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "Tema, ses, Wi-Fi, saat, öz-test.");
            break;
        default: break;
    }
    copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "TEK GÖREV: yeni iş başlarken radyo, MP3,");
    copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "haber, kayıt ve Köprü otomatik kapanır.");
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), "Oturum: %.9s · blok %luK",
             oguz_session_name(oguz_session_current()),
             (unsigned long)(oguz_session_min_block(oguz_session_current()) / 1024u));
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), "Kapı: %luK toplam + %luK rezerv",
             (unsigned long)(oguz_session_required(oguz_session_current()) / 1024u),
             (unsigned long)(oguz_session_reserve() / 1024u));
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), "%.40s", oguz_storage_last_error_text());
    copy_str(s_app.diag[n++], sizeof(s_app.diag[0]), "` / Geri: bu ekrandan çık.");
    s_app.diag_count = n;
}

static void run_diagnostics(void) {
    uint8_t n = 0;
    const oguz_board_profile_t *bp = oguz_board_profile();
    /* rc52: son reset nedeni (PANIC/WDT/BROWNOUT ayırımı için). */
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Reset nedeni: %d", (int)esp_reset_reason());
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Kart: %.24s", bp->name);
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Flash: %lu MiB · PSRAM: yok", (unsigned long)(bp->flash_size_bytes >> 20));
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Heap boş: %lu B (min %lu B)",
             (unsigned long)esp_get_free_heap_size(), (unsigned long)esp_get_minimum_free_heap_size());
    const esp_partition_t *run = esp_ota_get_running_partition();
    esp_ota_img_states_t ostate = ESP_OTA_IMG_UNDEFINED;
    if (run) (void)esp_ota_get_state_partition(run, &ostate);
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Bölüm: %.10s · OTA durum: %u", run ? run->label : "?", (unsigned)ostate);
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " LCD ST7789: 240x135 SPI3 OK");
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " TCA8418 (0x34): %s", oguz_input_keyboard_present() ? "OK (56 tuş)" : "YOK");
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " ES8311 (0x18): %s", oguz_audio_present() ? "OK (I2S hazır)" : "YOK");
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " BMI270 (0x68): %s", oguz_imu_available() ? "OK (100 Hz)" : "YOK");

    oguz_storage_info_t sd;
    oguz_storage_get_info(&sd);
    if (sd.mounted) {
        snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " microSD: %.10s boş %lu MB", sd.label,
                 (unsigned long)(sd.free_bytes >> 20));
    } else {
        snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " microSD: takılı/bağlı değil");
    }
    oguz_power_status_t pwr;
    if (oguz_power_read(&pwr) == ESP_OK) {
        if (pwr.plausible) snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Pil: %u mV (~%u%%) kal:%d", pwr.millivolts, pwr.percent, pwr.calibrated);
        else snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Pil ADC: %u mV (USB/hücre yok)", pwr.millivolts);
    }
    oguz_net_status_t net;
    oguz_net_get_status(&net);
    if (net.wifi == OGUZ_WIFI_CONNECTED) {
        snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Wi-Fi: %.15s %s", net.connected_ssid, net.ip);
        snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " RSSI: %d dBm · NTP: %s", net.rssi, net.clock_synced ? "eşit" : "bekliyor");
    } else {
        snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Wi-Fi: kapalı/bağlı değil (%d)", (int)net.wifi);
    }
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " En büyük blok: %lu B",
             (unsigned long)oguz_session_largest_free_block());
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Kapı: blok >= %lu B, rezerv %lu B",
             (unsigned long)oguz_session_min_block(oguz_session_current()),
             (unsigned long)oguz_session_reserve());
    oguz_audio_status_t au;
    oguz_audio_get_status(&au);
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Ses modu: %d · %.26s", (int)au.mode, au.detail);
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Ağ işi: %d · %.26s", (int)net.job, net.message);
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Çalışma süresi: %lu sn", (unsigned long)(esp_timer_get_time() / 1000000LL));
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " SD: %.34s", oguz_storage_last_error_text());
    snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Oturum: %.12s · kapatılan %lu",
             oguz_session_name(oguz_session_current()),
             (unsigned long)oguz_session_last_conflicts());
    if (s_app.audio_count) {
        oguz_media_probe_t probe;
        if (oguz_storage_probe_media(s_app.audio[0].path, &probe) == ESP_OK) {
            snprintf(s_app.diag[n++], sizeof(s_app.diag[0]), " Ses başlığı: %.28s", probe.note);
        }
    }
    s_app.diag_count = n;
}

static lv_obj_t *s_kopru_card = NULL, *s_kopru_bar = NULL; static void build_kopru(void) {
    const palette_t *c=pal(); small_label(w.body,4,0,228,"OĞUZKÖPRÜ · YEREL AKTARIM",c->accent); s_kopru_card=box(w.body,4,12,230,28,c->panel,c->border,1,4); w.lines[0]=label(s_kopru_card,6,3,218,"Boşta",c->accent); s_kopru_bar=lv_bar_create(s_kopru_card); lv_obj_set_pos(s_kopru_bar,6,18); lv_obj_set_size(s_kopru_bar,218,5); lv_bar_set_range(s_kopru_bar,0,100); lv_bar_set_value(s_kopru_bar,0,LV_ANIM_OFF); lv_obj_set_style_bg_color(s_kopru_bar,lv_color_hex(c->border),LV_PART_MAIN); lv_obj_set_style_bg_color(s_kopru_bar,lv_color_hex(c->accent),LV_PART_INDICATOR); for(uint8_t i=0;i<5;++i){w.lines[i+1]=small_label(w.body,8,44+(int)i*12,224,"",c->text);} set_footer("↑↓: seç · Enter: kabul/gönder · `: geri");
}

static void refresh_kopru(void) {
    const palette_t *c = pal();
    oguz_kopru_status_t k;
    oguz_kopru_get_status(&k);
    s_app.shell.list_count = (uint8_t)(1u + k.peer_count);
    if (s_app.shell.cursor > s_app.shell.list_count) s_app.shell.cursor = s_app.shell.list_count;
    char line[112];
    /* Row 0 is the consent gate; peers start at row 1. */
    if (k.request_pending) {
        snprintf(line, sizeof(line), "KABUL ET? %s · %.32s", k.request_from, k.request_file);
    } else if (k.sending) {
        snprintf(line, sizeof(line), "Gönderiliyor %%%u · %.24s", (unsigned)k.progress, k.status);
    } else {
        snprintf(line, sizeof(line), "Boşta · %.32s", k.status);
    }
    set_label(w.lines[0], line);
    lv_obj_set_style_text_color(w.lines[0], lv_color_hex(k.request_pending ? c->danger : c->accent), 0); if(s_kopru_card) lv_obj_set_style_border_color(s_kopru_card,lv_color_hex(k.request_pending?c->danger:c->border),0); if(s_kopru_bar) lv_bar_set_value(s_kopru_bar,k.progress,LV_ANIM_OFF);
    for (uint8_t i = 0; i < 5; ++i) {
        if (i < k.peer_count) {
            const oguz_kopru_peer_t *peer = &k.peers[i];
            const char *kind = peer->kind == OGUZ_KOPRU_KIND_PI ? "Pi"
                               : peer->kind == OGUZ_KOPRU_KIND_ANDROID ? "Cep"
                               : peer->kind == OGUZ_KOPRU_KIND_CARDPUTER ? "Kart" : "PC";
            snprintf(line, sizeof(line), "%s %s · %s", s_app.shell.cursor == i + 1u ? ">" : " ", peer->name, kind);
        } else if (i == 0 && !k.peer_count) {
            snprintf(line, sizeof(line), "Yakında cihaz yok; aynı Wi-Fi ve Köprü açık olsun");
        } else {
            line[0] = 0;
        }
        set_label(w.lines[i + 1], line);
    }
    if (k.request_pending) {
        set_footer( "Enter: kabul · `: reddet");
    } else if (s_app.media_path[0]) {
        set_footer( "Enter: seçili şarkıyı gönder · `: geri");
    } else {
        set_footer( "Enter: gönder (önce Medya'da şarkı seç) · `: geri");
    }
}

static void build_calculator(void){
            small_label(w.body,4,0,228,"HESAP MAKİNESİ · + - * / ( )",pal()->accent);
            box(w.body,4,14,230,52,pal()->panel,pal()->border,1,4);
            w.heading=label(w.body,10,18,218,s_app.calc_text,pal()->text);
            w.big=label(w.body,10,42,218,s_app.calc_result,pal()->accent);
            small_label(w.body,4,70,228,"Klavye: işlem · ENTER veya = sonuç",pal()->muted);
            set_footer("Del sil · Ctrl+Back temizle · Ctrl+Q çık");
}







/* rc63: ceviri ekrani — iki dil yuvasi (1. dil / 2. dil), TAB odak
 * degistirir, FN odaktaki yuvanin dilini cevirir, Aa+ENTER coklu ceviri
 * yapar, Ctrl+ENTER TDK sozluge bakar; uzun sonuc Ctrl+oklarla kayar. */
typedef struct { const char *code; const char *name; } tr_lang_t;
static const tr_lang_t kLanguages[] = {
    {"tr", "Türkçe"}, {"en", "İngilizce"}, {"de", "Almanca"}, {"fr", "Fransızca"},
    {"es", "İspanyolca"}, {"it", "İtalyanca"}, {"pt", "Portekizce"}, {"ru", "Rusça"},
    {"ar", "Arapça"}, {"fa", "Farsça"}, {"ur", "Urduca"}, {"hi", "Hintçe"},
    {"bn", "Bengalce"}, {"zh-CN", "Çince"}, {"zh-TW", "Çince (T)"}, {"ja", "Japonca"},
    {"ko", "Korece"}, {"id", "Endonezce"}, {"ms", "Malayca"}, {"vi", "Vietnamca"},
    {"th", "Tayca"}, {"fil", "Filipince"}, {"az", "Azerice"}, {"kk", "Kazakça"},
    {"uz", "Özbekçe"}, {"ky", "Kırgızca"}, {"tg", "Tacikçe"}, {"tt", "Tatarca"},
    {"uk", "Ukraynaca"}, {"pl", "Lehçe"}, {"nl", "Hollandaca"}, {"sv", "İsveççe"},
    {"no", "Norveççe"}, {"da", "Danca"}, {"fi", "Fince"}, {"cs", "Çekçe"},
    {"sk", "Slovakça"}, {"hu", "Macarca"}, {"ro", "Rumence"}, {"bg", "Bulgarca"},
    {"hr", "Hırvatça"}, {"sr", "Sırpça"}, {"sq", "Arnavutça"}, {"mk", "Makedonca"},
    {"lt", "Litvanca"}, {"lv", "Letonca"}, {"et", "Estonca"}, {"el", "Yunanca"},
    {"ka", "Gürcüce"}, {"hy", "Ermenice"}, {"he", "İbranice"}, {"ku", "Kürtçe"},
    {"sw", "Svahili"}, {"ha", "Hausa"}, {"yo", "Yoruba"}, {"ig", "Igbo"},
    {"zu", "Zulu"}, {"so", "Somali"}, {"am", "Amharca"}, {"mg", "Malgaşça"},
    {"ne", "Nepalce"}, {"si", "Sinhala"}, {"km", "Kmerçe"}, {"my", "Birmanca"},
    {"lo", "Laoca"}, {"mn", "Moğolca"}, {"mi", "Maori"}, {"jv", "Cava dili"},
    {"su", "Sunda dili"}, {"ceb", "Cebuano"}, {"eo", "Esperanto"}, {"la", "Latince"},
    {"cy", "Galce"}, {"ga", "İrlandaca"}, {"eu", "Baskça"}, {"ca", "Katalanca"},
    {"gl", "Galiçyaca"}, {"lb", "Lüksemburgca"}, {"mt", "Malta dili"}, {"ps", "Peştuca"},
    {"pa", "Pencapça"}, {"gu", "Guceratça"}, {"kn", "Kannada"}, {"ml", "Malayalam"},
    {"mr", "Marathi"}, {"ta", "Tamilce"}, {"te", "Teluguca"}, {"sd", "Sindhi"},
    {"sn", "Şona dili"}, {"st", "Sesoto"}, {"xh", "Xhosa dili"}, {"yi", "Yidiş"},
    {"ny", "Nyanja dili"}, {"gd", "İskoç Galcesi"}, {"hmn", "Hmong dili"},
    {"haw", "Hawaii dili"},
};
#define OGUZ_TR_LANG_COUNT (sizeof(kLanguages) / sizeof(kLanguages[0]))

static uint16_t tr_lang_index(const char *code) {
    for (size_t i = 0u; i < OGUZ_TR_LANG_COUNT; ++i) {
        if (strcmp(kLanguages[i].code, code) == 0) return (uint16_t)i;
    }
    return 0u;
}

static const tr_lang_t *tr_lang_at(uint16_t idx) {
    return &kLanguages[idx % OGUZ_TR_LANG_COUNT];
}

/* FN henuz odaktaki yuvayi bir sonraki dile alir; Shift+TAB geriye sarar. */
static void tr_cycle_focused(int delta) {
    const int count = (int)OGUZ_TR_LANG_COUNT;
    uint16_t *slot = s_app.tr_focus_dst ? &s_app.tr_dst_idx : &s_app.tr_src_idx;
    int v = ((int)*slot + delta) % count;
    if (v < 0) v += count;
    *slot = (uint16_t)v;
}

static void refresh_translate(void) {
    char prompt[224];
    snprintf(prompt, sizeof(prompt), "> %s", (s_app.tr_buf.data && s_app.tr_buf.data[0]) ? s_app.tr_buf.data : "Metin yaz...");
    set_label(w.heading, prompt);
    const tr_lang_t *sl = tr_lang_at(s_app.tr_src_idx);
    const tr_lang_t *dl = tr_lang_at(s_app.tr_dst_idx);
    char bar[192];
    snprintf(bar, sizeof(bar), "%s1 %s (%s)  %s2 %s (%s)",
             s_app.tr_focus_dst ? " " : ">", sl->name, sl->code,
             s_app.tr_focus_dst ? ">" : " ", dl->name, dl->code);
    set_label(w.sub, bar);
    set_label(w.detail, s_app.tr_busy ? "Çevriliyor..." :
              (s_app.tr_result[0] ? s_app.tr_result :
               "ENTER: çevir · Aa+ENTER: çoklu dil · Ctrl+ENTER: TDK sözlük\nCtrl+oklar: kaydır"));
}

static void build_translate(void) {
    const palette_t *c = pal();
    w.sub = small_label(w.body, 4, 0, 232, "", c->accent);
    lv_label_set_long_mode(w.sub, LV_LABEL_LONG_WRAP);
    lv_obj_set_height(w.sub, 23);
    box(w.body, 4, 24, 230, 24, c->panel, c->accent, 1, 3);
    w.heading = small_label(w.body, 8, 27, 222, "> Metin yaz...", c->text);
    lv_label_set_long_mode(w.heading, LV_LABEL_LONG_WRAP);
    lv_obj_set_height(w.heading, 18);
    w.article = lv_obj_create(w.body);
    lv_obj_set_pos(w.article, 4, 50);
    lv_obj_set_size(w.article, 230, 36);
    lv_obj_add_flag(w.article, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(w.article, LV_DIR_VER);
    lv_obj_set_style_bg_color(w.article, lv_color_hex(c->panel), 0);
    lv_obj_set_style_bg_opa(w.article, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(w.article, lv_color_hex(c->border), 0);
    lv_obj_set_style_border_width(w.article, 1, 0);
    lv_obj_set_style_radius(w.article, 3, 0);
    lv_obj_set_style_pad_all(w.article, 4, 0);
    lv_obj_set_scrollbar_mode(w.article, LV_SCROLLBAR_MODE_AUTO);
    w.detail = lv_label_create(w.article);
    lv_obj_set_width(w.detail, 218);
    lv_label_set_long_mode(w.detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(w.detail, &oguz_font_tr_10, 0);
    lv_obj_set_style_text_color(w.detail, lv_color_hex(c->text), 0);
    lv_label_set_text(w.detail, s_app.tr_result);
    refresh_translate();
    set_footer("TAB odak · FN dil · Aa+ENTER çoklu · Ctrl+ENTER sözlük");
}

/* rc54: hava durumu ekrani — ceviri deseni: sehir yukarida, sonuc asagida */
/* rc57: hava durumu animasyonlu simgesi — gunese gore gunes/bulut/yagmur/
 * kar/firtina/sis; faz lvgl gorevinin periyodik invalidate'inden gelir. */
static void wx_cloud_shape(lv_layer_t *layer, int cx, int cy, uint32_t col, int drift) {
    px_circle(layer, cx - 12 + drift, cy, 8, col);
    px_circle(layer, cx + drift, cy - 5, 11, col);
    px_circle(layer, cx + 12 + drift, cy, 8, col);
    fill_rect(layer, cx - 19 + drift, cy, cx + 19 + drift, cy + 7, col, 0);
}
static void draw_weather_cb(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_param(e);
    lv_obj_t *obj = lv_event_get_current_target(e);
    lv_area_t o;
    lv_obj_get_coords(obj, &o);
    fill_rect(layer, o.x1, o.y1, o.x2, o.y1 + 30, 0x101B36, 2);
    fill_rect(layer, o.x1, o.y1 + 31, o.x2, o.y2, 0x2B4A73, 0);
    for (int i = 0; i < 14; ++i) {
        const int sx = o.x1 + ((i * 37 + 11) % (o.x2 - o.x1 + 1));
        const int sy = o.y1 + ((i * 23 + 5) % 26);
        fill_rect(layer, sx, sy, sx, sy, (i & 3) ? 0x3D4E6E : 0xAEBBDB, 0);
    }
    const int cx = o.x1 + (o.x2 - o.x1) / 2;
    const int cy = o.y1 + 26;
    const uint32_t phase = (uint32_t)(now_ms() / 140);
    const uint8_t kind = s_app.wx_has ? s_app.wx_kind : OGUZ_WX_UNKNOWN;
    if (s_app.wx_busy) {
        const int n = (int)(phase % 3u) + 1;
        for (int i = 0; i < n; ++i) px_circle(layer, cx - 8 + i * 8, cy, 2, 0xFFD93B);
        return;
    }
    switch (kind) {
        case OGUZ_WX_SUN: {
            px_circle(layer, cx, cy, 14, 0x8A6D1F);
            px_circle(layer, cx, cy, 11, 0xFFD93B);
            px_circle(layer, cx - 2, cy - 2, 6, 0xFFE98A);
            const float rot = (float)(phase % 24u) * 0.2618f;
            for (int k = 0; k < 8; ++k) {
                const float a = rot + (float)k * 0.7854f;
                const int rx = cx + (int)(cosf(a) * 17.0f);
                const int ry = cy + (int)(sinf(a) * 17.0f);
                fill_rect(layer, rx - 1, ry - 1, rx + 1, ry + 1, 0xFFD93B, 0);
            }
            break;
        }
        case OGUZ_WX_PARTLY: {
            px_circle(layer, cx - 10, cy - 6, 9, 0xFFD93B);
            px_circle(layer, cx - 12, cy - 8, 5, 0xFFE98A);
            wx_cloud_shape(layer, cx + 6, cy + 8, 0xC7D2E4, (int)(phase % 8u) - 4);
            break;
        }
        case OGUZ_WX_CLOUD:
            wx_cloud_shape(layer, cx, cy, 0xB9C4D6, (int)(phase % 16u) - 8);
            wx_cloud_shape(layer, cx - 6, cy + 12, 0x8FA1BC, 8 - (int)(phase % 16u));
            break;
        case OGUZ_WX_RAIN: {
            wx_cloud_shape(layer, cx, cy - 8, 0x9FB2CC, 0);
            for (int i = 0; i < 9; ++i) {
                const int dx = -26 + i * 7;
                const int dy = (int)((phase * 3u + (uint32_t)i * 11u) % 30u);
                fill_rect(layer, cx + dx, cy + 4 + dy, cx + dx + 1, cy + 9 + dy, 0x7FD4FF, 0);
            }
            break;
        }
        case OGUZ_WX_SNOW: {
            wx_cloud_shape(layer, cx, cy - 8, 0xC7D2E4, 0);
            for (int i = 0; i < 12; ++i) {
                const int fx = cx - 28 + ((i * 13) % 56) + (int)((phase + (uint32_t)i) % 3u) - 1;
                const int fy = cy + 2 + (int)((phase * 2u + (uint32_t)i * 9u) % 36u);
                px_circle(layer, fx, fy, (i & 1) ? 2 : 1, 0xF4FAFF);
            }
            break;
        }
        case OGUZ_WX_STORM: {
            wx_cloud_shape(layer, cx, cy - 8, 0x5A6474, 0);
            if (phase % 18u < 7u) {
                fill_rect(layer, cx - 2, cy + 4, cx + 1, cy + 16, 0xFFE74C, 0);
                fill_rect(layer, cx - 7, cy + 13, cx + 2, cy + 16, 0xFFE74C, 0);
                fill_rect(layer, cx - 4, cy + 17, cx - 1, cy + 28, 0xFFE74C, 0);
            }
            for (int i = 0; i < 6; ++i) {
                const int dx = -22 + i * 9;
                const int dy = (int)((phase * 4u + (uint32_t)i * 13u) % 22u);
                fill_rect(layer, cx + dx, cy + 6 + dy, cx + dx + 1, cy + 10 + dy, 0x7FD4FF, 0);
            }
            break;
        }
        case OGUZ_WX_FOG: {
            wx_cloud_shape(layer, cx, cy - 10, 0xC7D2E4, 0);
            for (int i = 0; i < 3; ++i) {
                const int off = (int)((phase * 2u + (uint32_t)i * 7u) % 24u) - 12;
                fill_rect(layer, cx - 18 + off, cy + 6 + i * 7, cx + 18 + off, cy + 8 + i * 7, 0x9FB2CC, 0);
            }
            break;
        }
        default:
            px_char(layer, cx - 2, cy - 3, '?', 0x8A939C);
            px_str_c(layer, cx, cy + 10, "HAVA YOK", 0x8A939C);
            break;
    }
}

static void wx_copy_trim(char *dst, size_t cap, const char *start, const char *end) {
    while (start < end && (*start == ' ' || *start == '\t')) ++start;
    while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\n' || end[-1] == '\r')) --end;
    size_t n = (size_t)(end - start);
    if (n >= cap) n = cap - 1u;
    memcpy(dst, start, n);
    dst[n] = '\0';
}

static const char *wx_source_name(uint8_t tag) {
    switch (tag) {
        case 0: return "Open-Meteo";
        case 1: return "MET Norway";
        case 2: return "7Timer";
        case 3: return "wttr.in";
        default: return "Hava durumu";
    }
}

/* rc63: wx_result icindeki "@@ETIKET|..." bolumlerinden secili kaynagi
 * alanlara doker: kosul -> wx_cond, derece -> wx_temp, kalanlar (nem,
 * ruzgar, basinc) alt alta wx_detail'e. Isaret yoksa eski tek kaynak
 * bicimi aynen kabul edilir. */
static void wx_select_source(void) {
    static const char *const tags[4] = {"@@OM|", "@@MET|", "@@7T|", "@@WT|"};
    s_app.wx_cond[0] = '\0';
    s_app.wx_temp[0] = '\0';
    s_app.wx_detail[0] = '\0';
    s_app.wx_has = false;
    s_app.wx_source_count = 0u;
    s_app.wx_source_tag = 255u;
    if (!s_app.wx_result[0]) return;
    uint8_t avail[4];
    uint8_t navail = 0u;
    for (uint8_t i = 0u; i < 4u; ++i) {
        if (strstr(s_app.wx_result, tags[i])) avail[navail++] = i;
    }
    char sec[256];
    sec[0] = '\0';
    if (navail == 0u) {
        s_app.wx_source_count = 1u;
        s_app.wx_source_idx = 0u;
        snprintf(sec, sizeof(sec), "%.255s", s_app.wx_result);
    } else {
        if (s_app.wx_source_idx >= navail) s_app.wx_source_idx = (uint8_t)(navail - 1u);
        const uint8_t ti = avail[s_app.wx_source_idx];
        s_app.wx_source_tag = ti;
        s_app.wx_source_count = navail;
        const char *start = strstr(s_app.wx_result, tags[ti]) + strlen(tags[ti]);
        const char *end = strchr(start, '\n');
        size_t n = end ? (size_t)(end - start) : strlen(start);
        if (n >= sizeof(sec)) n = sizeof(sec) - 1u;
        memcpy(sec, start, n);
        sec[n] = '\0';
    }
    static const char sep[] = " · ";
    const size_t sl = strlen(sep);
    const char *e0 = strstr(sec, sep);
    if (e0) {
        wx_copy_trim(s_app.wx_cond, sizeof(s_app.wx_cond), sec, e0);
        const char *s1 = e0 + sl;
        const char *e1 = strstr(s1, sep);
        wx_copy_trim(s_app.wx_temp, sizeof(s_app.wx_temp), s1, e1 ? e1 : sec + strlen(sec));
        if (e1) {
            const char *p = e1 + sl;
            size_t o = 0u;
            while (*p && o + 1u < sizeof(s_app.wx_detail)) {
                if (!strncmp(p, sep, sl)) {
                    s_app.wx_detail[o++] = '\n';
                    p += sl;
                } else {
                    s_app.wx_detail[o++] = *p++;
                }
            }
            while (o > 0u && (s_app.wx_detail[o - 1u] == '\n' || s_app.wx_detail[o - 1u] == ' ')) {
                s_app.wx_detail[--o] = '\0';
            }
        }
    } else {
        wx_copy_trim(s_app.wx_cond, sizeof(s_app.wx_cond), sec, sec + strlen(sec));
        snprintf(s_app.wx_temp, sizeof(s_app.wx_temp), "%.15s", s_app.wx_cond);
        s_app.wx_cond[0] = '\0';
    }
    s_app.wx_kind = (uint8_t)oguz_ai_weather_kind(sec);
    s_app.wx_has = s_app.wx_cond[0] != '\0' || s_app.wx_temp[0] != '\0';
}

static void refresh_weather(void) {
    char prompt[96];
    snprintf(prompt, sizeof(prompt), "> %s", (s_app.wx_buf.data && s_app.wx_buf.data[0]) ? s_app.wx_buf.data : "Il yaz (or: Ankara)...");
    set_label(w.heading, prompt);
    if (s_app.wx_busy) {
        set_label(w.big, "sorgulaniyor");
        set_label(w.sub, "Dort kaynak deneniyor...");
        set_label(w.detail, "");
    } else if (s_app.wx_has) {
        wx_select_source();
        const char *city = s_app.wx_city[0] ? s_app.wx_city : prompt;
        char head[128];
        if (s_app.wx_source_count > 0u) {
            snprintf(head, sizeof(head), "%s · %s %u/%u", city,
                     wx_source_name(s_app.wx_source_tag),
                     (unsigned)s_app.wx_source_idx + 1u, (unsigned)s_app.wx_source_count);
        } else {
            snprintf(head, sizeof(head), "%s", city);
        }
        set_label(w.heading, head);
        set_label(w.big, s_app.wx_temp);
        set_label(w.sub, s_app.wx_cond);
        set_label(w.detail, s_app.wx_detail);
    } else {
        set_label(w.big, "--");
        set_label(w.sub, s_app.wx_result[0] ? s_app.wx_result : "Enter: sorgula");
        set_label(w.detail, "Il adi yazip ENTER'a basin");
    }
}

static void build_weather(void) {
    /* rc63: derece buyuk, kosul altinda; nem/ruzgar/basinc detaylari
     * alt alta tam genislikte; animasyonlu simge sagda kucuk kartta. */
    const palette_t *c = pal();
    box(w.body, 4, 2, 230, 17, c->panel, c->accent, 1, 3);
    w.heading = small_label(w.body, 8, 5, 222, "> Il yaz...", c->text);
    w.big = label(w.body, 8, 21, 132, "--", c->accent);
    w.sub = small_label(w.body, 8, 39, 132, "", c->text);
    w.detail = small_label(w.body, 8, 54, 228, "", c->muted);
    lv_label_set_long_mode(w.detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_height(w.detail, 32);
    w.canvas = box(w.body, 154, 16, 80, 36, c->panel, c->border, 1, 3);
    lv_obj_add_event_cb(w.canvas, draw_weather_cb, LV_EVENT_DRAW_MAIN, NULL);
    set_footer("TAB yeni sorgu · FN kaynak · ENTER sorgula");
    refresh_weather();
}


static bool session_gate(oguz_session_kind_t kind); /* rc53: haber auto-fetch rebuild icinden cagirir */

/* rc55: uygulamadan cikista bellek tazeleme. rebuild_screen tek gecis noktasi:
 * onceki ekran/parca degistiyse o uygulamanin oturumunu kapatir (Wi-Fi ve
 * dosya sunucusu gibi kalici servisler haric — onlarin stop'u yoktur). */
static oguz_shell_view_t s_built_view = OGUZ_VIEW_ROOT;
static int64_t s_news_retry_at_ms; /* rc56: mesgulken ertelenen haber cekmesi */
static oguz_shell_page_t s_built_page = OGUZ_SHELL_HOME;
/* rc62: heap toparlama probu — en buyuk bloga yakin gecici tahsis/birakma,
 * bos bloklarin komsularla birlesmesini tetikler. Uygulama cikislarinda,
 * bellek kapisi kurtarma denemesinde ve SD mount NO_MEM durumunda cagrilir. */
static void heap_settle_probe(void) {
    for (int i = 0; i < 4; ++i) {
        const size_t large = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
        if (large < 8192u) break;
        void *probe = heap_caps_malloc(large - 1024u, MALLOC_CAP_INTERNAL);
        if (!probe) break;
        heap_caps_free(probe);
    }
}

static void app_exit_reclaim(void) {
    const oguz_shell_view_t pv = s_built_view;
    const oguz_shell_page_t pp = s_built_page;
    const oguz_shell_state_t *s = &s_app.shell;
    if (s->view == pv && s->page == pp) return;
    /* rc56: radyo oyuncusundan (pp==RADIO) listeye donunce radyo cep
     * radyosu gibi arka planda calmaya devam eder — rc55 bunu kesiyordu.
     * Yalnizca medya oyuncusu (pp==MEDIA) cikista durdurulur. */
    if (pv == OGUZ_VIEW_PLAYER && pp == OGUZ_SHELL_MEDIA) oguz_audio_stop();
    if (pv == OGUZ_VIEW_RECORDER) oguz_audio_record_stop();
    if (pv == OGUZ_VIEW_KOPRU) oguz_kopru_stop();
    if (pv == OGUZ_VIEW_GAMES_V3) {
        s_app.game_active = false;
        s_v3_active_game = -1;
    }
    if (pv == OGUZ_VIEW_MAP) oguz_audio_stop();
    const bool radio_exited = (pp == OGUZ_SHELL_RADIO && s->page != OGUZ_SHELL_RADIO);
    if (radio_exited) oguz_net_stop_radio();
    oguz_session_kind_t k = OGUZ_SESSION_NONE;
    if (pv == OGUZ_VIEW_PLAYER && pp == OGUZ_SHELL_MEDIA) k = OGUZ_SESSION_MEDIA;
    else if (pv == OGUZ_VIEW_RECORDER) k = OGUZ_SESSION_RECORDER;
    else if (pv == OGUZ_VIEW_KOPRU) k = OGUZ_SESSION_KOPRU;
    else if (pv == OGUZ_VIEW_GAMES_V3) k = OGUZ_SESSION_GAME;
    else if (pp == OGUZ_SHELL_NEWS) k = OGUZ_SESSION_NEWS;
    else if (pv == OGUZ_VIEW_WIFI_LIST || pv == OGUZ_VIEW_WIFI_PASS) k = OGUZ_SESSION_WIFI;
    else if (pv == OGUZ_VIEW_FILES) k = OGUZ_SESSION_FILES;
    else if (pv == OGUZ_VIEW_DIAG) k = OGUZ_SESSION_DIAG;
    else if (radio_exited) k = OGUZ_SESSION_RADIO;
    if (k != OGUZ_SESSION_NONE) oguz_session_end(k);
    heap_settle_probe(); /* rc62: HER cikista bellek sifirlanir/toparlanir */
    ESP_LOGI(TAG, "exit reclaim+reset: view %u->%u free=%u largest=%u",
             (unsigned)pv, (unsigned)s->view,
             (unsigned)esp_get_free_heap_size(),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}

static void rebuild_screen(void) {
    app_exit_reclaim();
    /* rc72: SD mount boot'tan cikarildi (olculdu: mount kalintisi 37 KiB,
     * liste/oncebellek sifir ek tutuyor). SD isteyen gorunum ilk acilisinda
     * baglar; radyo katalog BSS'inden calisir, mount gerekmez. Boylece boot
     * heap'i radio/news oturmuna dolgun kalir (rc41 gecikmeli mount deseni). */
    {
        const oguz_shell_view_t v = s_app.shell.view;
        const bool sd_view = (v == OGUZ_VIEW_FILES || v == OGUZ_VIEW_NOTE_LIST
            || (v == OGUZ_VIEW_ROOT && (s_app.shell.page == OGUZ_SHELL_MEDIA
                                     || s_app.shell.page == OGUZ_SHELL_NEWS)));
        if (sd_view && !oguz_storage_is_mounted()) {
            refresh_sd_lists();
            if (oguz_storage_is_mounted()) show_toast("SD kart algılandı");
        }
        if (v == OGUZ_VIEW_ROOT && s_app.shell.page == OGUZ_SHELL_RADIO && !s_app.radio_count) {
            s_app.radio_count = (uint8_t)(oguz_radio_total_count() + s_app.radio_custom_count);
        }
    }
    s_built_view = s_app.shell.view;
    s_built_page = s_app.shell.page;
    const palette_t *c = pal();
    lv_obj_scroll_to_y(w.body,0,LV_ANIM_OFF);
    lv_obj_remove_flag(w.body,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clean(w.body);
    w.heading = NULL; w.count = NULL; w.detail = NULL; w.big = NULL; w.sub = NULL;
    w.bar_prog = NULL; w.canvas = NULL; w.article=NULL;
    memset(w.row_bg, 0, sizeof(w.row_bg));
    memset(w.row_lbl, 0, sizeof(w.row_lbl));
    memset(w.lines, 0, sizeof(w.lines));
    sync_list_count();
    const oguz_shell_state_t *s = &s_app.shell;

    if (s->page == OGUZ_SHELL_HOME && s->view == OGUZ_VIEW_ROOT) {
        build_home();
        refresh_home();
        return;
    }

    switch (s->view) {
        case OGUZ_VIEW_PLAYER:
            build_player();
            return;
        case OGUZ_VIEW_RECORDER:
            build_recorder();
            return;
        case OGUZ_VIEW_NEWS_ITEM:
            build_news_item();
            return;
        case OGUZ_VIEW_WIFI_PASS:
            build_wifi_pass();
            return;
        case OGUZ_VIEW_NOTE_EDIT:
            build_note_edit();
            return;
        case OGUZ_VIEW_STOPWATCH:
            build_stopwatch();
            return;
        case OGUZ_VIEW_MAP:
            build_map();
            return;
        case OGUZ_VIEW_DIAG:
            run_diagnostics();
            s_app.text_scroll = 0;
            build_lines_view(6, "Yuk/Aş: kaydır · Enter: yenile · `: geri");
            return;
        case OGUZ_VIEW_HELP:
            fill_help_lines();
            s_app.text_scroll = 0;
            build_lines_view(6, "Yuk/Aş: kaydır · `: geri");
            return;
        case OGUZ_VIEW_CALC:
            build_calculator();
            return;
        case OGUZ_VIEW_TRANSLATE:
            build_translate();
            return;
        case OGUZ_VIEW_GAMES_V3: {
            const palette_t *c = pal();
            w.canvas = box(w.body, 0, 2, 240, 96, c->panel, c->border, 1, 2);
            lv_obj_add_event_cb(w.canvas, draw_games_v3_cb, LV_EVENT_DRAW_MAIN, NULL);
            set_footer("Sol/Sag: degistir · ENTER: oyna · ` geri");
            /* rc53: ilk karede invalidate — yoksa ekran bos kalip ilk
             * tus tiklamasina kadar cizilmiyordu */
            lv_obj_invalidate(w.canvas);
            return;
        }
        case OGUZ_VIEW_WEATHER:
            build_weather();
            return;
        case OGUZ_VIEW_FILESRV:
            build_lines_view(6, "Enter: aç/kapa · Sağ: AP/STA · Yuk: token");
            return;
        case OGUZ_VIEW_KOPRU: {
            oguz_kopru_status_t kopru;
            oguz_kopru_get_status(&kopru);
            if (!kopru.running) {
                oguz_net_status_t net; oguz_net_get_status(&net);
                if (net.wifi != OGUZ_WIFI_CONNECTED) show_toast("Köprü için önce Wi-Fi bağlayın");
                else if (!oguz_session_begin(OGUZ_SESSION_KOPRU)) show_toast("Köprü için bellek yok");
                else if (oguz_kopru_start() != ESP_OK) show_toast("Köprü açılamadı");
            }
            build_kopru();
            refresh_kopru();
            return;
        }
        case OGUZ_VIEW_FILES:
            build_list("");
            break;
        case OGUZ_VIEW_CONTEXT_HELP:
            fill_context_help_lines();
            s_app.text_scroll = 0;
            build_lines_view(6, "");
            return;
        case OGUZ_VIEW_WIFI_LIST:
            build_list("Yuk/Aş: seç · Enter: bağlan · `: geri");
            break;
        case OGUZ_VIEW_NOTE_LIST:
            build_list("Yuk/Aş: seç · Enter: aç · `: geri");
            break;
        case OGUZ_VIEW_ROOT:
            if(s->page==OGUZ_SHELL_NEWS){
                /* rc53: Wi-Fi bagliyken haber yoksa otomatik cek (eskiden
                 * yalniz ENTER ile geliyordu; onbellegisiz bos gorunuyordu).
                 * rc56: "bir kez/boot" yerine 30 sn geri cekilme — ilk deneme
                 * NTP/TLS'e takilirsa sayfaya yeniden girince tekrar denenir,
                 * ayni giriste sonsuz dongu olmaz. */
                static int64_t s_news_auto_last_ms;
                build_news_list();refresh_news_list();
                if (s_app.news.count == 0 && !s_app.news_loading
                    && now_ms() - s_news_auto_last_ms > 30000) {
                    oguz_net_status_t nst; oguz_net_get_status(&nst);
                    if (nst.wifi == OGUZ_WIFI_CONNECTED) {
                        s_news_auto_last_ms = now_ms();
                        if (session_gate(OGUZ_SESSION_NEWS) &&
                            oguz_net_fetch_news_source(s_app.prefs.last_news_feed) == ESP_OK) {
                            s_app.news_loading = true;
                            refresh_news_list();
                        }
                    }
                }
                return;
            }
            if(s->page==OGUZ_SHELL_RADIO){build_radio_tv();refresh_radio_tv();return;} /* rc78 TV duzeni */
            if (s->page == OGUZ_SHELL_SETTINGS) build_list("Sol/Sağ: değiştir · Enter: uygula · `: ana");
            else build_list("Yuk/Aş: seç · Enter: aç · `: geri");
            break;
        default:
            build_list("Yuk/Aş: seç · `: geri");
            break;
    }
    (void)c;
    refresh_list();
}

static void full_repaint(void) {
    build_chrome();
    rebuild_screen();
    refresh_chrome();
}

/* rc41: "? Nedir?" tek tuşu. Köprü oturumu bu kısa yardım katmanı açıkken
 * kapatılmaz; rebuild_screen() zaten çalışıyorsa TLS sunucusu yeniden kurulmaz. */
static void open_context_help(void) {
    oguz_shell_open_context_help(&s_app.shell);
    sync_list_count();
    rebuild_screen();
    refresh_chrome();
}

/* --------------------------------------------------------------------------
 * Live (non-structural) updates
 * -------------------------------------------------------------------------- */
static void fmt_mmss(uint32_t ms, char *out, size_t cap) {
    const uint32_t sec = ms / 1000u;
    snprintf(out, cap, "%02lu:%02lu", (unsigned long)((sec / 60u) % 100u), (unsigned long)(sec % 60u));
}

static void refresh_player(void) {
    oguz_audio_status_t au;
    oguz_audio_get_status(&au);
    if(s_app.shell.page==OGUZ_SHELL_RADIO){
        oguz_net_status_t net;oguz_net_get_status(&net);
        char line[120],elapsed[16];fmt_mmss(au.elapsed_ms,elapsed,sizeof(elapsed));
        bool playing=au.mode==OGUZ_AUDIO_STREAMING && au.sample_rate>0;
        set_label(w.heading,s_pending_station>=0?"İSTASYON DEĞİŞİYOR":playing?"CANLI YAYIN":"BAĞLANTI / DURUM");
        set_label(w.big,s_app.media_path[0]?s_app.media_path:"İstasyon seçin");
        if(playing)snprintf(line,sizeof(line),"Çalıyor · %s · %s",elapsed,au.channels==1?"mono":"stereo");
        else snprintf(line,sizeof(line),"%s",net.message[0]?net.message:au.detail);
        set_label(w.sub,line);
        if(au.sample_rate)snprintf(line,sizeof(line),"%s · %lu Hz",au.stream_codec==2?"AAC-LC":au.stream_codec==1?"MP3":"Ses",(unsigned long)au.sample_rate);
        else snprintf(line,sizeof(line),"Codec bekleniyor");
        set_label(w.lines[0],line);
        snprintf(line,sizeof(line),"Ses %%%u",s_app.shell.volume);set_label(w.lines[1],line);
        if(au.queue_known && playing)snprintf(line,sizeof(line),"Ses kuyruğu %%%u",au.queue_percent);
        else snprintf(line,sizeof(line),"%s",s_app.toast[0] && now_ms()<s_app.toast_until_ms?s_app.toast:!oguz_audio_present()?"Ses donanımı hazır değil":"` geri: yayını durdur");
        set_label(w.lines[2],line);
        lv_bar_set_value(w.bar_prog,au.queue_known && playing?au.queue_percent:0,LV_ANIM_OFF);
        return;
    }
    char base[96], line[96], t1[16], t2[16];
    oguz_path_basename(s_app.media_path, base, sizeof(base));
    set_label(w.heading, base);
    const char *state = au.mode == OGUZ_AUDIO_PAUSED ? "Duraklatıldı"
                        : (au.mode == OGUZ_AUDIO_PLAYING || au.mode == OGUZ_AUDIO_STREAMING) ? "Çalıyor"
                        : "Durduruldu";
    fmt_mmss(au.elapsed_ms, t1, sizeof(t1));
    if (au.duration_ms) {
        fmt_mmss(au.duration_ms, t2, sizeof(t2));
        snprintf(line, sizeof(line), "%s · %s / %s", state, t1, t2);
        lv_bar_set_value(w.bar_prog, (int32_t)((uint64_t)au.elapsed_ms * 1000u / au.duration_ms), LV_ANIM_OFF);
    } else {
        snprintf(line, sizeof(line), "%s · %s", state, t1);
        lv_bar_set_value(w.bar_prog, au.mode == OGUZ_AUDIO_PLAYING || au.mode == OGUZ_AUDIO_STREAMING ? 1000 : 0, LV_ANIM_OFF);
    }
    set_label(w.big, line);
    char sub[64];
    if (au.sample_rate) {
        snprintf(sub, sizeof(sub), "%lu Hz · %s · Ses %%%u", (unsigned long)au.sample_rate,
                 au.channels == 1 ? "mono" : "stereo", s_app.shell.volume);
    } else {
        snprintf(sub, sizeof(sub), "Ses %%%u · %.*s", s_app.shell.volume, 32, au.detail);
    }
    set_label(w.sub, sub);
    set_label(w.lines[0], oguz_audio_present() ? "ES8311 -> NS4150B hoparlör / 3.5mm jak" : "ES8311 algılanmadı");
}

static void refresh_recorder(void) {
    oguz_audio_status_t au;
    oguz_audio_get_status(&au);
    char big[48];
    if (au.mode == OGUZ_AUDIO_RECORDING) {
        char t[16];
        fmt_mmss(au.elapsed_ms, t, sizeof(t));
        snprintf(big, sizeof(big), "KAYIT %s / 01:00 (%lu KB)", t, (unsigned long)(au.recorded_bytes >> 10));
        set_label(w.lines[0], "Mikrofon AÇIK — kayıt sürüyor.");
        set_label(w.lines[1], "Enter veya `: durdur ve WAV'i kapat.");
    } else {
        snprintf(big, sizeof(big), "Hazır · %.*s", 28, au.detail[0] ? au.detail : "en çok 60 sn");
    }
    set_label(w.big, big);
}

static void refresh_editor(void) {
    /* Find logical line index and byte start of cursor line. */
    const oguz_textbuf_t *b = &s_app.note_buf;
    size_t cursor_line = 0;
    for (size_t i = 0; i < b->cursor; ++i) {
        if (b->data[i] == '\n') ++cursor_line;
    }
    if (cursor_line < s_app.note_top_line) s_app.note_top_line = (uint8_t)cursor_line;
    if (cursor_line >= (size_t)s_app.note_top_line + 5u) s_app.note_top_line = (uint8_t)(cursor_line - 4u);
    const uint8_t top_line = s_app.note_top_line;

    size_t pos = 0;
    uint8_t line_idx = 0;
    while (line_idx < top_line && pos < b->length) {
        if (b->data[pos++] == '\n') ++line_idx;
    }
    const palette_t *c = pal();
    for (uint8_t row = 0; row < 5; ++row) {
        char rendered[96];
        rendered[0] = '\0';
        if (line_idx == cursor_line || pos < b->length) {
            if (line_idx == cursor_line) {
                bool end_vis = false;
                oguz_textbuf_render_line(&s_app.note_buf, EDITOR_COLS, false, rendered, sizeof(rendered), &end_vis);
                (void)end_vis;
            } else {
                size_t out = 0, cols = 0;
                while (pos < b->length && b->data[pos] != '\n' && cols < EDITOR_COLS - 1u && out + 4u < sizeof(rendered)) {
                    const unsigned char ch = (unsigned char)b->data[pos];
                    const size_t n = (ch & 0xe0u) == 0xc0u ? 2u : ((ch & 0xf0u) == 0xe0u ? 3u : 1u);
                    for (size_t k = 0; k < n && pos + k < b->length; ++k) rendered[out++] = b->data[pos + k];
                    pos += n;
                    ++cols;
                }
                if (cols == EDITOR_COLS - 1u && pos < b->length && b->data[pos] != '\n' && out) rendered[out - 1] = '>';
                rendered[out] = '\0';
                while (pos < b->length && b->data[pos] != '\n') ++pos;
            }
            /* Advance pos to the start of next logical line (unless cursor line kept pos). */
            if (line_idx == cursor_line) {
                while (pos < b->length && b->data[pos] != '\n') ++pos;
            }
            if (pos < b->length && b->data[pos] == '\n') ++pos;
            ++line_idx;
        }
        set_label(w.lines[row], rendered);
        lv_obj_set_style_text_color(w.lines[row], lv_color_hex(line_idx - 1u == cursor_line ? c->accent : c->text), 0);
    }
}

static void refresh_pass(void) {
    char rendered[96];
    bool end_vis = false;
    oguz_textbuf_render_line(&s_app.pass_buf, EDITOR_COLS, true, rendered, sizeof(rendered), &end_vis);
    (void)end_vis;
    set_label(w.big, rendered);
}

static int64_t stopwatch_elapsed_us(void) {
    return s_app.sw_accum_us + (s_app.sw_running ? esp_timer_get_time() - s_app.sw_start_us : 0);
}

static void fmt_sw(int64_t us, char *out, size_t cap) {
    const uint64_t tenths = (uint64_t)(us < 0 ? 0 : us) / 100000ull;
    snprintf(out, cap, "%02llu:%02llu.%llu",
             (unsigned long long)((tenths / 600ull) % 100ull),
             (unsigned long long)((tenths / 10ull) % 60ull),
             (unsigned long long)(tenths % 10ull));
}

static void refresh_stopwatch(void) {
    char t[24];
    fmt_sw(stopwatch_elapsed_us(), t, sizeof(t));
    set_label(w.big, t);
    for (uint8_t i = 0; i < 3; ++i) {
        char line[48] = "";
        if (i < s_app.sw_lap_count) {
            char lt[24];
            fmt_sw(s_app.sw_laps[i], lt, sizeof(lt));
            snprintf(line, sizeof(line), "Tur %u: %s", i + 1u, lt);
        } else if (i == 0 && s_app.sw_lap_count == 0) {
            copy_str(line, sizeof(line), s_app.sw_running ? "Çalışıyor · Sağ: tur al" : "Enter: başlat");
        }
        set_label(w.lines[i], line);
    }
}





static void refresh_scroll_text(void) {
    for (uint8_t i = 0; i < 6; ++i) {
        const uint8_t idx = (uint8_t)(s_app.text_scroll + i);
        set_label(w.lines[i], idx < s_app.diag_count ? s_app.diag[idx] : "");
    }
}

static void refresh_live(void) {
    const oguz_shell_state_t *s = &s_app.shell;
    if (s->page == OGUZ_SHELL_HOME && s->view == OGUZ_VIEW_ROOT) { refresh_home(); return; }
    if (s->page == OGUZ_SHELL_RADIO && s->view == OGUZ_VIEW_ROOT) {
        oguz_net_status_t nst2; oguz_net_get_status(&nst2);
        if (nst2.charts_seq != s_charts_seen) { s_charts_seen = nst2.charts_seq; build_radio_tv(); } /* rc80 */
        refresh_radio_tv(); return;
    } /* rc78/rc80 */
    switch (s->view) {
        case OGUZ_VIEW_CALC:
            set_label(w.heading, s_app.calc_text); set_label(w.big, s_app.calc_result); break;
        case OGUZ_VIEW_TRANSLATE:
            refresh_translate(); break;
        case OGUZ_VIEW_GAMES_V3:
            if (w.canvas) lv_obj_invalidate(w.canvas);
            break;
        case OGUZ_VIEW_WEATHER:
            refresh_weather(); break;
        case OGUZ_VIEW_FILESRV: {
            char line[96];
            oguz_net_status_t net;
            oguz_net_get_status(&net);
            snprintf(line, sizeof(line), "Durum: %s (%s)", oguz_filesrv_is_running() ? "Açık" : "Kapalı", s_filesrv_ap_mode ? "AP" : "STA");
            set_label(w.lines[0], line);
            if (s_filesrv_ap_mode) {
                snprintf(line, sizeof(line), "AP: OguzDows-Cep · 192.168.4.1");
            } else if (net.wifi == OGUZ_WIFI_CONNECTED && net.ip[0]) {
                snprintf(line, sizeof(line), "URL: http://%s", net.ip);
            } else {
                snprintf(line, sizeof(line), "Wi-Fi bağlı değil (Sağ ile AP aç)");
            }
            set_label(w.lines[1], line);
            if (s_filesrv_ap_mode) {
                snprintf(line, sizeof(line), "AP parola: %s",
                         s_filesrv_ap_pass[0] ? s_filesrv_ap_pass : "(ENTER: üretin)");
            } else {
                snprintf(line, sizeof(line), "Token: %s", s_filesrv_token[0] ? s_filesrv_token : "kapalı (açık LAN)");
            }
            set_label(w.lines[2], line);
            set_label(w.lines[3], oguz_filesrv_ap_active()
                ? "Captive portal: DNS 192.168.4.1e yönlendiriyor"
                : "Captive: AP açılınca DNS yönlendirme aktif");
            set_label(w.lines[4], "Korumalar: path-traversal + isteğe bağlı token");
            set_label(w.lines[5], "Enter: aç/kapa · Sağ: AP/STA · Yuk: token");
            break;
        }
        case OGUZ_VIEW_PLAYER: refresh_player(); break;
        case OGUZ_VIEW_RECORDER: refresh_recorder(); break;
        case OGUZ_VIEW_WIFI_PASS: refresh_pass(); break;
        case OGUZ_VIEW_NOTE_EDIT: refresh_editor(); break;
        case OGUZ_VIEW_STOPWATCH: refresh_stopwatch(); break;

        case OGUZ_VIEW_KOPRU: refresh_kopru(); break;
        case OGUZ_VIEW_FILES: refresh_list(); break;
        case OGUZ_VIEW_DIAG:
        case OGUZ_VIEW_HELP:
        case OGUZ_VIEW_CONTEXT_HELP: refresh_scroll_text(); break;
        case OGUZ_VIEW_ROOT:
            if (s->page == OGUZ_SHELL_GAMES) { if (w.canvas) lv_obj_invalidate(w.canvas); }
            else if(s->page==OGUZ_SHELL_NEWS)refresh_news_list();
            else refresh_list();
            break;
        default: refresh_list(); break;
    }
}

/* --------------------------------------------------------------------------
 * Storage + actions
 * -------------------------------------------------------------------------- */
static void mark_prefs_dirty(void) {
    s_app.prefs.theme = s_app.shell.theme;
    s_app.prefs.idle_timeout_seconds = s_app.shell.idle_timeout_seconds;
    oguz_power_set_idle_timeout(s_app.shell.idle_timeout_seconds);
    s_app.prefs.brightness = s_app.shell.brightness;
    s_app.prefs.volume = s_app.shell.volume;
    s_app.prefs.key_sound = s_app.shell.key_sound;
    /* rc51: snake/arcade yuksek skor senkronu kaldirildi (oyunlar silindi);
     * prefs alanlari NVS blob formati icin korunuyor. */
    s_app.prefs_dirty = true;
    s_app.prefs_dirty_since_ms = now_ms();
}

static void flush_prefs_now(void) {
    if (!s_app.prefs_dirty) return;
    mark_prefs_dirty();
    if (oguz_preferences_save(&s_app.prefs) == ESP_OK) s_app.prefs_dirty = false;
}

static bool media_dir_has_parent(void) {
    return strcmp(s_app.media_dir, OGUZ_SD_MOUNT_POINT) != 0;
}

static void media_parent_path(char *out, size_t cap) {
    /* out çoğu çağrıda s_app.media_dir'in kendisidir: snprintf kaynak/hedef
     * çakışması -Werror=restrict üretir. Önce yerel kopyada kırp. */
    char current[OGUZ_STORAGE_PATH_BYTES];
    snprintf(current, sizeof(current), "%s", s_app.media_dir);
    char *slash = strrchr(current, '/');
    if (slash && slash > current + strlen(OGUZ_SD_MOUNT_POINT)) *slash = '\0';
    else snprintf(current, sizeof(current), "%s", OGUZ_SD_MOUNT_POINT);
    snprintf(out, cap, "%s", current);
}

static bool play_media_index(unsigned index) {
    if (index >= s_app.audio_count) return false;
    const oguz_file_entry_t *e = &s_app.audio[index];
    if (e->is_dir) {
        if (strcmp(e->name, "..") == 0) media_parent_path(s_app.media_dir, sizeof(s_app.media_dir));
        else snprintf(s_app.media_dir, sizeof(s_app.media_dir), "%s", e->path);
        s_app.media_index = -1;
        s_app.shell.cursor = 2;
        s_app.shell.scroll = 0;
        refresh_sd_lists();
        rebuild_screen();
        return true;
    }
    struct stat st;
    if (stat(e->path, &st) != 0 || !S_ISREG(st.st_mode)) {
        /* rc65: tek stat hatasinda kart sokulup takilmaz; mount korunur
         * (eski akis unmount->remount dongusunde SD'yi kalici dusuruyordu). */
        refresh_sd_lists();
        rebuild_screen();
        {
            char msg[128];
            snprintf(msg, sizeof(msg), "Dosya yok; SD: %s", oguz_storage_last_error_text());
            show_toast(msg);
        }
        return false;
    }
    snprintf(s_app.media_path, sizeof(s_app.media_path), "%s", e->path);
    s_app.media_index = (int8_t)index;
    oguz_net_stop_radio();
    if (oguz_audio_play_file(s_app.media_path) != ESP_OK) {
        show_toast("Oynatma başlatılamadı");
        return false;
    }
    s_app.shell.view = OGUZ_VIEW_PLAYER;
    return true;
}

static void play_media_relative(int direction) {
    if (!s_app.audio_count) return;
    int start = s_app.media_index;
    if (start < 0 || start >= s_app.audio_count || strcmp(s_app.audio[start].path, s_app.media_path) != 0) {
        start = -1;
        for (unsigned i = 0; i < s_app.audio_count; ++i)
            if (!s_app.audio[i].is_dir && strcmp(s_app.audio[i].path, s_app.media_path) == 0) { start = (int)i; break; }
    }
    for (unsigned step = 1; step <= s_app.audio_count; ++step) {
        int index = start < 0 ? (direction > 0 ? (int)step - 1 : (int)s_app.audio_count - (int)step)
                              : (start + direction * (int)step) % (int)s_app.audio_count;
        if (index < 0) index += s_app.audio_count;
        if (index >= s_app.audio_count) continue;
        if (!s_app.audio[index].is_dir) {
            (void)play_media_index((unsigned)index);
            return;
        }
    }
}

static void refresh_sd_lists(void) {
    if (!s_app.media_dir[0]) snprintf(s_app.media_dir, sizeof(s_app.media_dir), "%s", OGUZ_SD_MOUNT_POINT);
    if (!oguz_storage_is_mounted() && oguz_storage_mount() != ESP_OK) {
        /* rc62: parcali heap'te SDSPI mount ESP_ERR_NO_MEM ("SD: bellek yetersiz") verebiliyor */
        heap_settle_probe();
        vTaskDelay(pdMS_TO_TICKS(150));
        (void)oguz_storage_mount();
    }
    s_app.shell.sd_mounted = oguz_storage_is_mounted();

    const bool in_media = (s_app.shell.page == OGUZ_SHELL_MEDIA && s_app.shell.view == OGUZ_VIEW_ROOT);
    const bool in_files = (s_app.shell.view == OGUZ_VIEW_FILES);
    const bool in_notes = (s_app.shell.view == OGUZ_VIEW_NOTE_LIST);
    const bool scan_all = (!in_media && !in_files && !in_notes);

    size_t audio_count = s_app.audio_count;
    if (scan_all || in_media) {
        audio_count = 0;
        if (s_app.shell.sd_mounted) {
            audio_count = oguz_storage_list_dir(s_app.media_dir, s_app.audio,
                                                OGUZ_STORAGE_MAX_ITEMS - 2u);
            if (media_dir_has_parent() && audio_count < OGUZ_STORAGE_MAX_ITEMS) {
                memmove(&s_app.audio[1], &s_app.audio[0], audio_count * sizeof(s_app.audio[0]));
                memset(&s_app.audio[0], 0, sizeof(s_app.audio[0]));
                snprintf(s_app.audio[0].name, sizeof(s_app.audio[0].name), "..");
                media_parent_path(s_app.audio[0].path, sizeof(s_app.audio[0].path));
                s_app.audio[0].is_dir = true;
                ++audio_count;
            }
        }
        s_app.audio_count = (uint8_t)audio_count;
    }
    if (scan_all || in_notes) {
        s_app.note_count = (uint8_t)oguz_storage_list_notes(s_app.notes, OGUZ_STORAGE_MAX_ITEMS - 1u);
    }

    /* rc41: dosya yöneticisi bütün dosya türlerini, tek klasör seviyesinde
     * listeler; 12 satırlık sabit dizi karttaki dosya sayısından bağımsızdır. */
    if (!s_app.files_dir[0]) snprintf(s_app.files_dir, sizeof(s_app.files_dir), "%s", OGUZ_SD_MOUNT_POINT);
    if (scan_all || in_files) {
        if (s_app.shell.sd_mounted) {
            size_t total = 0;
            const size_t page_cap = OGUZ_STORAGE_MAX_ITEMS - 2u;
            size_t got = oguz_storage_list_all_page(s_app.files_dir, s_app.files, page_cap,
                                                    (size_t)s_app.files_offset, &total);
            if (s_app.files_offset > 0 && got == 0 && total > 0) {
                s_app.files_offset = 0;
                got = oguz_storage_list_all_page(s_app.files_dir, s_app.files, page_cap, 0, &total);
            }
            s_app.files_count = (uint8_t)got;
            s_app.files_total = total > UINT16_MAX ? UINT16_MAX : (uint16_t)total;
        } else {
            s_app.files_count = 0;
            s_app.files_offset = 0;
            s_app.files_total = 0;
        }
    }

    /* Wi-Fi kapalıyken bile son başarılı RSS başlıkları görünsün. */
    static bool cache_loaded;
    if (!cache_loaded && s_app.shell.sd_mounted) {
        cache_loaded = true;
        /* rc67: parser (~5.6K) stack'te olamaz. Bu cercevedeki kopya +
         * cache_load'daki ikinci kopya, acilista mount/liste derinligiyle
         * lvgl stack'ini tasiyordu (log: "microSD mounted" sonrasi
         * stack overflow panic -> surekli reset). Gecici heap kopyasi. */
        oguz_rss_parser_t *cached = malloc(sizeof(*cached));
        if (cached) {
            uint8_t source = 0;
            if (oguz_storage_news_cache_load(cached, &source) == ESP_OK && cached->count) {
                s_app.news = *cached;
                s_app.prefs.last_news_feed = source;
                s_app.news_from_cache = true;
            }
            free(cached);
        }
    }

    s_app.media_index = -1;
    if (s_app.media_path[0]) {
        for (unsigned i = 0; i < s_app.audio_count; ++i)
            if (!s_app.audio[i].is_dir && strcmp(s_app.audio[i].path, s_app.media_path) == 0) {
                s_app.media_index = (int8_t)i;
                break;
            }
    }

    size_t m3u_len=0;s_app.radio_custom_count=0;
    if (s_app.shell.sd_mounted) {
        oguz_radio_load_custom_json("/sdcard/oguz/radyo.json");
        char *m3u_buf = malloc(4096);
        if (m3u_buf) {
            if (oguz_storage_read_m3u(m3u_buf, 4096, &m3u_len) == ESP_OK)
                s_app.radio_custom_count = (uint8_t)oguz_m3u_parse(m3u_buf, m3u_len, s_app.radios, OGUZ_M3U_MAX_ENTRIES);
            free(m3u_buf);
        }
    }
    s_app.radio_count = (uint8_t)oguz_radio_total_count() + s_app.radio_custom_count;
    s_app.radio_from_m3u = true;

    oguz_net_status_t net;
    oguz_net_get_status(&net);
    s_app.ap_count = (uint8_t)oguz_net_get_aps(s_app.aps, OGUZ_NET_MAX_APS);
    (void)net;
    sync_list_count();
    if (s_app.shell.list_count && s_app.shell.cursor >= s_app.shell.list_count)
        s_app.shell.cursor = (uint8_t)(s_app.shell.list_count - 1u);
}

static void choose_new_note_name(void) {
    for (unsigned i = 1; i <= 999; ++i) {
        char candidate[24];
        snprintf(candidate, sizeof(candidate), "not_%03u.txt", i);
        bool used = false;
        for (uint8_t k = 0; k < s_app.note_count; ++k) {
            if (strcmp(s_app.notes[k].name, candidate) == 0) { used = true; break; }
        }
        if (!used) { copy_str(s_app.note_name, sizeof(s_app.note_name), candidate); return; }
    }
    copy_str(s_app.note_name, sizeof(s_app.note_name), "not_yedek.txt");
}

static esp_err_t save_current_note(void) {
    if (!s_app.shell.sd_mounted) {
        show_toast("SD kart yok: not kaydedilemedi!");
        return ESP_ERR_INVALID_STATE;
    }
    char saved[OGUZ_STORAGE_PATH_BYTES];
    const esp_err_t err = oguz_storage_save_note(s_app.note_name, s_app.note_buf.data, s_app.note_buf.length,
                                                 saved, sizeof(saved));
    if (err == ESP_OK) {
        s_app.note_modified = false;
        show_toast("Not SD karta kaydedildi");
    } else {
        show_toast("Not kaydedilemedi!");
    }
    return err;
}

static void start_recording(void) {
    if (!s_app.shell.sd_mounted) { show_toast("Kayıt için microSD kart gerekli"); return; }
    struct stat st;
    if (stat(OGUZ_SD_MOUNT_POINT "/oguz", &st) != 0) (void)mkdir(OGUZ_SD_MOUNT_POINT "/oguz", 0775);
    if (stat(OGUZ_SD_MOUNT_POINT "/oguz/kayit", &st) != 0) (void)mkdir(OGUZ_SD_MOUNT_POINT "/oguz/kayit", 0775);

    char path[OGUZ_STORAGE_PATH_BYTES];
    bool found = false;
    for (unsigned i = 1; i <= 999; ++i) {
        snprintf(path, sizeof(path), OGUZ_SD_MOUNT_POINT "/oguz/kayit/kayit_%03u.wav", i);
        if (stat(path, &st) != 0) { found = true; break; }
    }
    if (!found) { show_toast("kayit_999 sınırına ulaşıldı"); return; }
    if (oguz_audio_record_start(path, 60) == ESP_OK) {
        show_toast("Mikrofon açık — kayıt başladı");
    } else {
        show_toast("Kayıt başlatılamadı (ES8311/SD)");
    }
}

/* rc41 · tek-görev oturum kapatma geri çağrıları */
static void stop_radio_session(void) { oguz_net_stop_radio(); oguz_audio_stop(); }
static void stop_media_session(void) { oguz_audio_stop(); }
static void stop_record_session(void) { oguz_audio_record_stop(); }
static void stop_kopru_session(void) { oguz_kopru_stop(); }
static void stop_game_session(void) {
    s_v3_active_game = -1; /* rc84: yerli oyunlar heap kullanmaz, kapatilacak bir sey yok */
    /* rc51: arcade[3] running bayraklari kaldirildi; games_v3 oturumlari
     * kendi durumlarini reset ile kapatir. */
}
static bool session_gate(oguz_session_kind_t kind) {
    if (oguz_session_begin(kind)) {
        s_session_since_ms = now_ms();
        return true;
    }
    /* rc55: bellek tazele (diger oturumlar kapanir, buyuk tamponlar ayrilir),
     * kisa beklemeyle bir kez daha dene — heap parcaliyken ilk deneme sanala baglanabilir. */
    oguz_session_reclaim(kind);
    heap_settle_probe(); /* rc62: parcalanmis heap'te ikinci deneme oncesi toparla */
    vTaskDelay(pdMS_TO_TICKS(80));
    if (oguz_session_begin(kind)) {
        s_session_since_ms = now_ms();
        ESP_LOGI(TAG, "session_gate: reclaim sonrasi acildi (free=%u largest=%u)",
                 (unsigned)esp_get_free_heap_size(),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        return true;
    }
    ESP_LOGW(TAG, "session_gate reddi kind=%d free=%u required=%u largest=%u",
             (int)kind, (unsigned)oguz_session_last_available(),
             (unsigned)oguz_session_last_required(), (unsigned)oguz_session_last_largest());
    char msg[OGUZ_SHELL_STATUS_BYTES];
    snprintf(msg, sizeof(msg), "Bellek yetersiz %lu/%luK blok %luK",
             (unsigned long)(oguz_session_last_available() / 1024u),
             (unsigned long)(oguz_session_last_required() / 1024u),
             (unsigned long)(oguz_session_last_largest() / 1024u));
    show_toast(msg);
    return false;
}

/* rc63: SD yenileme gibi hafif islerde bellek kapisi toast'i akisi
 * kesmesin — oturum kapatma/toparlama ayni, yalnizca sonuc sessiz. */
static bool session_gate_soft(oguz_session_kind_t kind) {
    if (oguz_session_begin(kind)) {
        s_session_since_ms = now_ms();
        return true;
    }
    oguz_session_reclaim(kind);
    heap_settle_probe();
    vTaskDelay(pdMS_TO_TICKS(80));
    if (oguz_session_begin(kind)) {
        s_session_since_ms = now_ms();
        return true;
    }
    return false;
}

/* Tamamlanan tek seferlik oturumları bırak: aksi hâlde alt çubukta sonsuza
 * dek "Haber" yazar ve SD sıcak takma denemesi hiç yapılamaz. Radyo, medya,
 * kayıt ve Köprü kendi ekranları açıkken kasıtlı olarak korunur. */
static void reap_sessions(void) {
    const oguz_session_kind_t active = oguz_session_current();
    if (active == OGUZ_SESSION_NONE) return;
    const int64_t age = now_ms() - s_session_since_ms;
    switch (active) {
        case OGUZ_SESSION_NEWS:
        case OGUZ_SESSION_WIFI: {
            oguz_net_status_t net;
            oguz_net_get_status(&net);
            if (age > 2000 && net.job == OGUZ_NET_JOB_NONE && !s_app.news_loading)
                oguz_session_end(active);
            break;
        }
        case OGUZ_SESSION_MEDIA:
        case OGUZ_SESSION_RECORDER: {
            oguz_audio_status_t au;
            oguz_audio_get_status(&au);
            if ((active == OGUZ_SESSION_MEDIA && au.mode == OGUZ_AUDIO_IDLE)
                || (active == OGUZ_SESSION_RECORDER && au.mode != OGUZ_AUDIO_RECORDING))
                oguz_session_end(active);
            break;
        }
        case OGUZ_SESSION_RADIO: {
            oguz_net_status_t net;
            oguz_audio_status_t au;
            oguz_net_get_status(&net);
            oguz_audio_get_status(&au);
            if (s_pending_station < 0 && net.job != OGUZ_NET_JOB_RADIO
                && au.mode == OGUZ_AUDIO_IDLE) oguz_session_end(active);
            break;
        }
        case OGUZ_SESSION_GAME:
            if (!s_app.game_active) oguz_session_end(active);
            break;
        case OGUZ_SESSION_FILES:
        case OGUZ_SESSION_DIAG:
            if (age > 1000) oguz_session_end(active);
            break;
        default:
            break; /* KOPRU ekrandan çıkınca navigate() kapatır */
    }
}
static void files_parent_path(char *out, size_t cap) {
    char current[OGUZ_STORAGE_PATH_BYTES];
    snprintf(current, sizeof(current), "%s", s_app.files_dir);
    char *slash = strrchr(current, '/');
    if (slash && slash > current + strlen(OGUZ_SD_MOUNT_POINT)) *slash = '\0';
    else snprintf(current, sizeof(current), "%s", OGUZ_SD_MOUNT_POINT);
    snprintf(out, cap, "%s", current);
}

static void execute_actions(void) {
    oguz_shell_action_t act;
    while ((act = oguz_shell_take_action(&s_app.shell)) != OGUZ_ACTION_NONE) {
        switch (act) {
            case OGUZ_ACTION_SAVE_PREFS:
                mark_prefs_dirty();
                break;
            case OGUZ_ACTION_BACKLIGHT:
                oguz_power_set_brightness(s_app.shell.brightness);
                mark_prefs_dirty();
                break;
            case OGUZ_ACTION_VOLUME:
                oguz_audio_set_volume(s_app.shell.volume);
                mark_prefs_dirty();
                break;
            case OGUZ_ACTION_BEEP:
                (void)oguz_audio_beep(1500, 18);
                break;
            case OGUZ_ACTION_SD_REFRESH:
                (void)session_gate_soft(OGUZ_SESSION_FILES);
                refresh_sd_lists();
                if (s_app.shell.sd_mounted) show_toast("SD kart listelendi");
                else {
                    char msg[96];
                    snprintf(msg, sizeof(msg), "%s · yeniden takıp Enter", oguz_storage_last_error_text());
                    show_toast(msg);
                }
                break;
            case OGUZ_ACTION_MEDIA_PLAY:
                if (!session_gate(OGUZ_SESSION_MEDIA)) break;
                /* A row in the SD list always wins: Enter there selects the file
                 * or opens a folder. Enter inside the player pauses or resumes. */
                if (s_app.shell.page == OGUZ_SHELL_MEDIA && s_app.shell.view != OGUZ_VIEW_PLAYER
                    && s_app.shell.cursor >= 2 && s_app.shell.cursor - 2u < s_app.audio_count) {
                    (void)play_media_index((unsigned)(s_app.shell.cursor - 2u));
                } else if (s_app.shell.view == OGUZ_VIEW_PLAYER) {
                    oguz_audio_status_t au; oguz_audio_get_status(&au);
                    if (au.mode == OGUZ_AUDIO_PLAYING || au.mode == OGUZ_AUDIO_STREAMING || au.mode == OGUZ_AUDIO_PAUSED) oguz_audio_pause_toggle();
                    else if (s_app.media_path[0]) (void)oguz_audio_play_file(s_app.media_path);
                }
                break;
            case OGUZ_ACTION_MEDIA_PREV:
                if (session_gate(OGUZ_SESSION_MEDIA)) play_media_relative(-1);
                break;
            case OGUZ_ACTION_MEDIA_NEXT:
                if (session_gate(OGUZ_SESSION_MEDIA)) play_media_relative(1);
                break;
            case OGUZ_ACTION_MEDIA_STOP:
                oguz_audio_stop();
                oguz_session_end(OGUZ_SESSION_MEDIA);
                break;
            case OGUZ_ACTION_KOPRU_ACCEPT:
                if (!session_gate(OGUZ_SESSION_KOPRU)) break;
                show_toast(oguz_kopru_accept() == ESP_OK ? "Aktarım kabul edildi" : "Bekleyen istek yok");
                break;
            case OGUZ_ACTION_KOPRU_REJECT:
                oguz_kopru_reject();
                break;
            case OGUZ_ACTION_KOPRU_SEND: {
                if (!session_gate(OGUZ_SESSION_KOPRU)) break;
                const uint8_t peer = s_app.shell.cursor ? (uint8_t)(s_app.shell.cursor - 1u) : 0u;
                if (!s_app.media_path[0]) show_toast("Önce Medya'da bir şarkı seç");
                else show_toast(oguz_kopru_send(peer, s_app.media_path) == ESP_OK ? "Gönderim başladı"
                                                                                  : "Gönderim başlatılamadı");
                break;
            }
            case OGUZ_ACTION_RECORD_TOGGLE:
                {
                    if (!session_gate(OGUZ_SESSION_RECORDER)) break;
                    oguz_audio_status_t au; oguz_audio_get_status(&au);
                    if (au.mode == OGUZ_AUDIO_RECORDING) {
                        oguz_audio_record_stop();
                        show_toast("Kayıt durduruldu — WAV kapatılıyor");
                    } else if (s_app.shell.view == OGUZ_VIEW_RECORDER) {
                        start_recording();
                    }
                }
                break;
            case OGUZ_ACTION_RADIO_PLAY:
                if (s_app.shell.page == OGUZ_SHELL_RADIO) { fm_toggle_play(); break; } /* rc84: FM */
                if (!session_gate(OGUZ_SESSION_RADIO)) break;
                s_pending_station=-1;
                if (s_app.shell.cursor == 1) {
                    oguz_net_stop_radio();
                    show_toast("Radyo durduruldu");
                } else if (s_app.shell.cursor >= 2 && s_app.shell.cursor - 2u < radio_filtered_count()) {
                    oguz_net_status_t net; oguz_net_get_status(&net);
                    if (net.wifi != OGUZ_WIFI_CONNECTED && !oguz_net_wifi_configured()) { show_toast("Önce Ayarlar > Wi-Fi ile bir ağa bağlanın"); break; } /* rc82: kayitli ag varsa is baglantiyi arka planda kurar */
                    /* rc78: TV yerinde kalir; ayni kanal seciliyse ENTER durdurur */
                    const int target = radio_filtered_global_index(s_app.shell.cursor - 2u);
                    oguz_audio_status_t au; oguz_audio_get_status(&au);
                    if (s_pending_station == target ||
                        (au.mode == OGUZ_AUDIO_STREAMING && s_app.prefs.last_radio_station == target)) {
                        s_pending_station = -1;
                        oguz_net_stop_radio();
                        show_toast("Radyo durduruldu");
                    } else {
                        s_pending_station = target;
                        s_station_deadline = now_ms() + 60000;
                        oguz_net_stop_radio();
                        refresh_live();
                    }
                } else {
                    show_toast("Önce bir istasyon seçin");
                }
                break;
            case OGUZ_ACTION_RADIO_STOP:
                s_pending_station=-1;
                oguz_net_stop_radio();
                oguz_session_end(OGUZ_SESSION_RADIO);
                break;
            case OGUZ_ACTION_NEWS_FETCH: {
                if (!session_gate(OGUZ_SESSION_NEWS)) break;
                oguz_net_status_t net; oguz_net_get_status(&net);
                if (net.wifi != OGUZ_WIFI_CONNECTED && !oguz_net_wifi_configured()) { /* rc82 */
                    show_toast(s_app.news.count ? "Wi-Fi yok · SD önbelleğindeki haberler"
                                                : "Wi-Fi yok · Ayarlar > Wi-Fi ile bağlanın");
                    break;
                }
                if (net.wifi != OGUZ_WIFI_CONNECTED) show_toast("Wi-Fi bağlanıyor; haberler çekilecek..."); /* rc82 */
                if (oguz_net_fetch_news_source(s_app.prefs.last_news_feed) != ESP_OK) {
                    show_toast("Ağ meşgul; birkac saniye sonra otomatik denenecek");
                    s_news_retry_at_ms = now_ms() + 4000; /* rc56 */
                }
                else { s_app.news_loading=true; show_toast("Seçili haber kaynağı yenileniyor..."); }
                break;
            }
            case OGUZ_ACTION_WIFI_SCAN:
                if (!session_gate(OGUZ_SESSION_WIFI)) break;
                s_app.ap_count = (uint8_t)oguz_net_get_aps(s_app.aps, OGUZ_NET_MAX_APS);
                if (oguz_net_wifi_scan() != ESP_OK) show_toast("Wi-Fi taraması başlatılamadı");
                break;
            case OGUZ_ACTION_WIFI_CONNECT:
                if (!session_gate(OGUZ_SESSION_WIFI)) break;
                if (s_app.shell.cursor >= 1 && s_app.shell.cursor - 1u < s_app.ap_count) {
                    const oguz_ap_info_t *ap = &s_app.aps[s_app.shell.cursor - 1u];
                    const char *pw = s_app.pass_buf.data;
                    const esp_err_t err = oguz_net_wifi_connect_ap(ap, ap->secure ? pw : "");
                    if (err == ESP_OK) {
                        memset(s_pass_storage,0,sizeof(s_pass_storage));
                        oguz_textbuf_init(&s_app.pass_buf,s_pass_storage,sizeof(s_pass_storage));
                        s_app.shell.view = OGUZ_VIEW_ROOT;
                        s_app.shell.page = OGUZ_SHELL_SETTINGS;
                        show_toast("Wi-Fi bağlantısı kuruluyor...");
                    } else if (err == ESP_ERR_INVALID_SIZE) {
                        show_toast("WPA parolası en az 8 karakter olmalı");
                    } else {
                        show_toast(err==ESP_ERR_NOT_SUPPORTED?"WEP/Enterprise desteklenmiyor; WPA2 ağı seçin":"Ağ meşgul; bağlantıyı tekrar deneyin");
                    }
                }
                break;
            case OGUZ_ACTION_WIFI_DISCONNECT:
                oguz_net_wifi_disconnect();
                s_app.shell.wifi_connected = false;
                break;
            case OGUZ_ACTION_NTP_SYNC:
                if (!session_gate(OGUZ_SESSION_WIFI)) break;
                if (oguz_net_sync_time() != ESP_OK) show_toast("Ağ meşgul; sonra deneyin");
                break;
            case OGUZ_ACTION_NOTE_LIST:
                s_app.note_count = (uint8_t)oguz_storage_list_notes(s_app.notes, OGUZ_STORAGE_MAX_ITEMS - 1u);
                break;
            case OGUZ_ACTION_NOTE_NEW:
                if(s_app.note_modified && s_app.note_buf.length){
                    show_toast("Kaydedilmemiş taslak devam ediyor");
                }else{
                    oguz_textbuf_init(&s_app.note_buf,s_note_storage,sizeof(s_note_storage));
                    choose_new_note_name();s_app.note_modified=false;s_app.note_top_line=0;
                }
                if(!s_app.shell.sd_mounted)show_toast("RAM taslak: yazabilirsiniz; kalıcı kayıt için SD gerekir");
                break;
            case OGUZ_ACTION_NOTE_OPEN:
                if (s_app.shell.cursor >= 1 && s_app.shell.cursor - 1u < s_app.note_count) {
                    const oguz_file_entry_t *nf = &s_app.notes[s_app.shell.cursor - 1u];
                    size_t got = 0;
                    oguz_textbuf_init(&s_app.note_buf, s_note_storage, sizeof(s_note_storage));
                    if (oguz_storage_read_note(nf->path, s_note_storage, sizeof(s_note_storage), &got) == ESP_OK) {
                        s_app.note_buf.length = got;
                        s_app.note_buf.cursor = got;
                        copy_str(s_app.note_name, sizeof(s_app.note_name), nf->name);
                        s_app.note_modified = false;
                        s_app.note_top_line = 0;
                    } else {
                        show_toast("Not açılamadı");
                        s_app.shell.view = OGUZ_VIEW_NOTE_LIST;
                    }
                }
                break;
            case OGUZ_ACTION_NOTE_SAVE:
                (void)save_current_note();
                break;
            case OGUZ_ACTION_DIAG_RUN:
                if (!session_gate(OGUZ_SESSION_DIAG)) break;
                run_diagnostics();
                s_app.text_scroll = 0;
                oguz_session_end(OGUZ_SESSION_DIAG);
                break;
            case OGUZ_ACTION_SNAKE_SAVE:
                mark_prefs_dirty();
                flush_prefs_now();
                break;
            case OGUZ_ACTION_FILES_UP: {
                (void)session_gate_soft(OGUZ_SESSION_FILES);
                files_parent_path(s_app.files_dir, sizeof(s_app.files_dir));
                s_app.files_offset = 0;
                s_app.shell.cursor = 2;
                s_app.shell.scroll = 0;
                refresh_sd_lists();
                break;
            }
            case OGUZ_ACTION_FILES_OPEN: {
                (void)session_gate_soft(OGUZ_SESSION_FILES);
                const size_t prev_row = s_app.files_offset > 0 ? 1u : 0u;
                const size_t next_row = ((size_t)s_app.files_offset + s_app.files_count < (size_t)s_app.files_total) ? 1u : 0u;
                const size_t page_cap = OGUZ_STORAGE_MAX_ITEMS - 2u;
                if (s_app.shell.cursor == 0) {
                    refresh_sd_lists();
                    show_toast(s_app.shell.sd_mounted ? "SD kart listelendi" : oguz_storage_last_error_text());
                } else if (s_app.shell.cursor == 1) {
                    files_parent_path(s_app.files_dir, sizeof(s_app.files_dir));
                    s_app.files_offset = 0;
                    s_app.shell.cursor = 2;
                    s_app.shell.scroll = 0;
                    refresh_sd_lists();
                } else if (prev_row && s_app.shell.cursor == 2u + s_app.files_count) {
                    s_app.files_offset = s_app.files_offset > page_cap
                        ? (uint16_t)(s_app.files_offset - page_cap) : 0u;
                    s_app.shell.cursor = 2;
                    s_app.shell.scroll = 0;
                    refresh_sd_lists();
                } else if (next_row && s_app.shell.cursor == 2u + s_app.files_count + prev_row) {
                    s_app.files_offset = (uint16_t)((size_t)s_app.files_offset + page_cap);
                    s_app.shell.cursor = 2;
                    s_app.shell.scroll = 0;
                    refresh_sd_lists();
                } else if (s_app.shell.cursor - 2u < s_app.files_count) {
                    const oguz_file_entry_t *e = &s_app.files[s_app.shell.cursor - 2u];
                    if (e->is_dir) {
                        snprintf(s_app.files_dir, sizeof(s_app.files_dir), "%s", e->path);
                        s_app.files_offset = 0;
                        s_app.shell.cursor = 2;
                        s_app.shell.scroll = 0;
                        refresh_sd_lists();
                    } else {
                        oguz_media_probe_t probe;
                        const bool ok = oguz_storage_probe_media(e->path, &probe) == ESP_OK;
                        if (ok && probe.playable
                            && (probe.kind == OGUZ_MEDIA_MP3 || probe.kind == OGUZ_MEDIA_WAV)) {
                            if (!session_gate(OGUZ_SESSION_MEDIA)) break;
                            snprintf(s_app.media_path, sizeof(s_app.media_path), "%s", e->path);
                            if (oguz_audio_play_file(s_app.media_path) == ESP_OK) {
                                s_app.shell.view = OGUZ_VIEW_PLAYER;
                                show_toast("Çalıyor · ` ile dur");
                            } else show_toast("Oynatma başlatılamadı");
                        } else {
                            show_toast(ok ? probe.note : "Dosya okunamadı; SD'yi yenileyin");
                        }
                    }
                }
                break;
            }
            default:
                break;
        }
    }
}

/* --------------------------------------------------------------------------
 * Key routing
 * -------------------------------------------------------------------------- */
static void navigate(oguz_shell_key_t key) {
    oguz_shell_theme_t prev_theme = s_app.shell.theme;
    oguz_shell_page_t prev_page = s_app.shell.page;
    oguz_shell_view_t prev_view = s_app.shell.view;
    uint8_t prev_cursor = s_app.shell.cursor;

    if (s_app.shell.view == OGUZ_VIEW_NOTE_EDIT && key == OGUZ_SHELL_KEY_BACK) {
        if(s_app.note_modified){
            if(s_app.shell.sd_mounted && save_current_note()!=ESP_OK)return;
            if(!s_app.shell.sd_mounted)show_toast("Taslak RAM'de; güç kapanırsa silinir");
        }
    }
    if (prev_page == OGUZ_SHELL_SETTINGS && s_app.prefs_dirty && key == OGUZ_SHELL_KEY_BACK) {
        flush_prefs_now();
    }
    (void)oguz_shell_handle_key(&s_app.shell, key);
    execute_actions();
    /* Köprü yalnızca kendi ekranında yaşar; çıkınca TLS uç noktası kapanır. */
    if (prev_view == OGUZ_VIEW_KOPRU && s_app.shell.view != OGUZ_VIEW_KOPRU) {
        oguz_kopru_stop();
        oguz_session_end(OGUZ_SESSION_KOPRU);
    }
    if (prev_page == OGUZ_SHELL_RADIO && s_app.shell.page != OGUZ_SHELL_RADIO) {
        oguz_net_stop_radio();
        oguz_session_end(OGUZ_SESSION_RADIO);
    }
    sync_list_count();
    if (prev_page != OGUZ_SHELL_RADIO && s_app.shell.page == OGUZ_SHELL_RADIO
        && s_app.radio_from_m3u && s_app.prefs.last_radio_station < s_app.radio_count) {
        s_app.shell.cursor = (uint8_t)(s_app.prefs.last_radio_station + 2u);
        s_app.shell.scroll = s_app.shell.cursor >= VISIBLE_ROWS
            ? (uint8_t)(s_app.shell.cursor - VISIBLE_ROWS + 1u) : 0;
        /* rc78: kanal listesi dogrudan acilir — son kanal Wi-Fi varsa baslar */
        {
            oguz_net_status_t nst; oguz_net_get_status(&nst);
            if (nst.wifi == OGUZ_WIFI_CONNECTED && session_gate_soft(OGUZ_SESSION_RADIO)) {
                s_pending_station = s_app.prefs.last_radio_station;
                s_station_deadline = now_ms() + 60000;
                oguz_net_stop_radio();
            }
        }
    }
    /* rc84: TV retune kaldirildi — FM tuslari handle_nav_key'de (seek calarken
     * istasyon degistirir) */

    if (prev_theme != s_app.shell.theme) {
        full_repaint();
    } else if (prev_page != s_app.shell.page) {
        /* The status bar and footer do not depend on the page; rebuilding only
         * the body avoids a full-screen clean/create on every menu transition. */
        if (prev_page == OGUZ_SHELL_GAMES || s_app.shell.page == OGUZ_SHELL_GAMES) full_repaint();
        else rebuild_screen();
    } else if (prev_view != s_app.shell.view) {
        rebuild_screen();
    } else if (prev_cursor != s_app.shell.cursor || key == OGUZ_SHELL_KEY_LEFT || key == OGUZ_SHELL_KEY_RIGHT
               || key == OGUZ_SHELL_KEY_ENTER) {
        refresh_live();
    }
    refresh_chrome();
}

/* rc78: Blok Dunya SD kaydi (/sdcard/oguz/worlds/dunya.bin) */
#define BLOK_WORLD_DIR (OGUZ_SD_MOUNT_POINT "/oguz/worlds")
#define BLOK_SAVE_PATH (OGUZ_SD_MOUNT_POINT "/oguz/worlds/dunya.bin")
static bool blok_has_save_file(void) {
    FILE *f = fopen(BLOK_SAVE_PATH, "rb");
    if (f) { fclose(f); return true; }
    return false;
}
static void blok_load_perform(void) {
    oguz_blok_t *bk = &s_v3_u.blok;
    const uint32_t seed = s_blok_load_seed;
    if (s_blok_load_pending == 2u) { /* YENI DUNYA */
        oguz_blok_new_world(bk, seed);
        show_toast("Yeni Blok Dunyasi kuruldu");
        return;
    }
    if (!oguz_storage_is_mounted()) {
        show_toast("SD kart yok: gecici RAM dunyasi acildi");
        oguz_blok_new_world(bk, seed);
        return;
    }
    FILE *f = fopen(BLOK_SAVE_PATH, "rb");
    if (!f) {
        show_toast("Kayit bulunamadi: yeni dunya acildi");
        oguz_blok_new_world(bk, seed);
        return;
    }
    uint8_t *buf = (uint8_t *)heap_caps_malloc(OGUZ_BLOK_SAVE_BYTES, MALLOC_CAP_INTERNAL);
    if (!buf) {
        fclose(f);
        show_toast("Kayit icin bellek yok");
        return;
    }
    const size_t n = fread(buf, 1, OGUZ_BLOK_SAVE_BYTES, f);
    fclose(f);
    const bool ok = oguz_blok_load_image(bk, buf, n);
    heap_caps_free(buf);
    if (ok) {
        show_toast("Dunya kaydedildigi yerden yuklendi");
    } else {
        show_toast("Kayit bozuk: yeni dunya acildi");
        oguz_blok_new_world(bk, seed);
    }
}

static void blok_menu_action(uint8_t act) {
    if (act == 1u || act == 2u) { /* rc79: yukleme ekrani; asil kurulum sonraki tick'te */
        s_blok_load_pending = act;
        s_blok_load_seed = (uint32_t)(now_ms() | 1);
        s_blok_load_start_ms = now_ms();
        return;
    }
    if (act == 3u) { /* KAYDET */
        oguz_blok_t *bk = &s_v3_u.blok;
        if (!oguz_storage_is_mounted()) {
            show_toast("SD kart yok: kayit yapilamadi");
            return;
        }
        (void)mkdir(BLOK_WORLD_DIR, 0777);
        uint8_t *buf = (uint8_t *)heap_caps_malloc(OGUZ_BLOK_SAVE_BYTES, MALLOC_CAP_INTERNAL);
        if (!buf) {
            show_toast("Kayit icin bellek yok");
            return;
        }
        const size_t n = oguz_blok_save_image(bk, buf, OGUZ_BLOK_SAVE_BYTES);
        FILE *f = fopen(BLOK_SAVE_PATH, "wb");
        if (!f) {
            heap_caps_free(buf);
            show_toast("Kayit dosyasi acilamadi");
            return;
        }
        const size_t wr = fwrite(buf, 1, n, f);
        fclose(f);
        heap_caps_free(buf);
        s_blok_has_save = (wr == n);
        show_toast(wr == n ? "Dunya kaydedildi" : "KAYIT YARIM KALDI");
    }
    /* act==4 (CIKIS): want_exit bayragi handle_nav_key dalinda islenir */
}

static void handle_nav_key(oguz_shell_key_t key) {
    oguz_shell_state_t *s = &s_app.shell;
    if(key==OGUZ_SHELL_KEY_BACK)s_pending_station=-1;
    if (s->page == OGUZ_SHELL_NEWS && s->view == OGUZ_VIEW_ROOT
        && (key == OGUZ_SHELL_KEY_LEFT || key == OGUZ_SHELL_KEY_RIGHT)) {
        oguz_net_status_t status; oguz_net_get_status(&status);
        if (s_app.news_loading || status.job != OGUZ_NET_JOB_NONE) { show_toast("Önce ağ işleminin bitmesini bekleyin"); return; }
        s_app.prefs.last_news_feed=(uint8_t)((s_app.prefs.last_news_feed + (key==OGUZ_SHELL_KEY_RIGHT?1:OGUZ_NEWS_SOURCES-1))%OGUZ_NEWS_SOURCES);
        memset(&s_app.news,0,sizeof(s_app.news)); s->cursor=0;s->scroll=0;mark_prefs_dirty();
        sync_list_count(); rebuild_screen(); show_toast("Enter: seçili haber kaynağını yenile"); return;
    }
    /* rc84: FM alici tuslari (klasik radyo): Sol/Sag 0.1 MHz, Yuk/As istasyon
     * arama, ENTER cal/dur. TAB tarama, FN kaydet, 1-6 hafiza process_key'de. */
    if (s->page == OGUZ_SHELL_RADIO && s->view == OGUZ_VIEW_ROOT
        && (key == OGUZ_SHELL_KEY_LEFT || key == OGUZ_SHELL_KEY_RIGHT
            || key == OGUZ_SHELL_KEY_UP || key == OGUZ_SHELL_KEY_DOWN
            || key == OGUZ_SHELL_KEY_ENTER)) {
        fm_ensure_tuned();
        s_fm_scan = false;
        if (key == OGUZ_SHELL_KEY_LEFT) {
            if (s_fm_freq10 > 875) --s_fm_freq10;
        } else if (key == OGUZ_SHELL_KEY_RIGHT) {
            if (s_fm_freq10 < 1080) ++s_fm_freq10;
        } else if (key == OGUZ_SHELL_KEY_UP || key == OGUZ_SHELL_KEY_DOWN) {
            const int was = s_pending_station;
            oguz_audio_status_t au0;
            oguz_audio_get_status(&au0);
            const bool was_playing = was >= 0 || au0.mode == OGUZ_AUDIO_STREAMING;
            s_fm_freq10 = (int16_t)fm_seek_freq(key == OGUZ_SHELL_KEY_UP ? 1 : -1);
            if (was_playing) fm_play_station(fm_index_at_freq(s_fm_freq10));
        } else { /* ENTER */
            fm_toggle_play();
        }
        if (w.canvas) lv_obj_invalidate(w.canvas);
        refresh_live();
        return;
    }
    /* Stop the file player on the spot. The queued MEDIA_STOP action stays as a
     * second path, but the speaker must go quiet even if that action is lost. */
    if (s->page == OGUZ_SHELL_MEDIA && s->view == OGUZ_VIEW_PLAYER && key == OGUZ_SHELL_KEY_BACK) {
        oguz_audio_stop();
        show_toast("Durduruldu");
    }
    if(s->page==OGUZ_SHELL_RADIO && s->view==OGUZ_VIEW_PLAYER){
        if(key==OGUZ_SHELL_KEY_ENTER){s->view=OGUZ_VIEW_ROOT;rebuild_screen();return;}
        if(key==OGUZ_SHELL_KEY_UP || key==OGUZ_SHELL_KEY_DOWN){
            int volume=s->volume+(key==OGUZ_SHELL_KEY_UP?5:-5);
            s->volume=(uint8_t)(volume<0?0:volume>100?100:volume);
            oguz_audio_set_volume(s->volume);s_app.prefs.volume=s->volume;mark_prefs_dirty();refresh_live();return;
        }
        if((key==OGUZ_SHELL_KEY_LEFT || key==OGUZ_SHELL_KEY_RIGHT) && s_app.radio_count){
            int base=s_pending_station>=0?s_pending_station:s_app.prefs.last_radio_station;
            int index=(base+s_app.radio_count+(key==OGUZ_SHELL_KEY_RIGHT?1:-1))%s_app.radio_count;
            s_pending_station=index;s_station_deadline=now_ms()+60000;
            oguz_net_stop_radio();
            refresh_live();return;
        }
    }
    if (s->view == OGUZ_VIEW_FILESRV) {
        if (key == OGUZ_SHELL_KEY_ENTER) {
            if (oguz_filesrv_is_running()) {
                oguz_filesrv_stop();
                show_toast("Dosya sunucusu durduruldu");
            } else {
                if (s_filesrv_ap_mode && !s_filesrv_ap_pass[0]) {
                    snprintf(s_filesrv_ap_pass, sizeof(s_filesrv_ap_pass),
                             "OGZ-%06u", (unsigned)(now_ms() % 1000000u));
                }
                oguz_filesrv_cfg_t cfg = { .running = false, .ap_mode = s_filesrv_ap_mode, .port = OGUZ_FILESRV_DEFAULT_PORT };
                copy_str(cfg.ssid, sizeof(cfg.ssid), OGUZ_FILESRV_DEFAULT_SSID);
                copy_str(cfg.token, sizeof(cfg.token), s_filesrv_token);
                copy_str(cfg.ap_password, sizeof(cfg.ap_password), s_filesrv_ap_pass);
                if (oguz_filesrv_start(&cfg)) {
                    if (s_filesrv_ap_mode) {
                        show_toast(oguz_filesrv_ap_active()
                            ? "AP açık: OguzDows-Cep 192.168.4.1"
                            : "AP açılamadı; STA sunucu açık");
                    } else {
                        show_toast("Dosya sunucusu açık (192.168.4.1)");
                    }
                } else show_toast("Sunucu başlatılamadı");
            }
            refresh_live();
            return;
        }
        if (key == OGUZ_SHELL_KEY_RIGHT) {
            s_filesrv_ap_mode = !s_filesrv_ap_mode;
            show_toast(s_filesrv_ap_mode ? "Mod: AP (192.168.4.1)" : "Mod: STA (mevcut Wi-Fi)");
            refresh_live();
            return;
        }
        if (key == OGUZ_SHELL_KEY_UP) {
            if (s_filesrv_token[0]) {
                s_filesrv_token[0] = '\0';
                s_filesrv_ap_pass[0] = '\0';
                show_toast("Token kapatıldı");
            } else {
                snprintf(s_filesrv_token, sizeof(s_filesrv_token), "OGZ-%06u", (unsigned)(now_ms() % 1000000u));
                if (s_filesrv_ap_mode) {
                    copy_str(s_filesrv_ap_pass, sizeof(s_filesrv_ap_pass), s_filesrv_token);
                }
                show_toast("Token üretildi");
            }
            refresh_live();
            return;
        }
        if (key == OGUZ_SHELL_KEY_BACK) {
            oguz_shell_handle_key(s, key);
            rebuild_screen();
            return;
        }
        return;
    }

    if (s->view == OGUZ_VIEW_GAMES_V3) {
        if (s_v3_active_game >= 0) {
            if (key == OGUZ_SHELL_KEY_BACK && s_v3_active_game == OGUZ_V3_GAME_BLOK &&
                s_v3_u.blok.mode == OGUZ_BLOK_MODE_INV) {
                s_v3_u.blok.mode = OGUZ_BLOK_MODE_PLAY;
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
            if (key == OGUZ_SHELL_KEY_BACK) {
                s_v3_active_game = -1;
                s_app.game_active = false; /* rc84: normal govdeye don */
                oguz_session_end(OGUZ_SESSION_GAME);
                build_chrome();
                rebuild_screen();
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
            const uint32_t seed = (uint32_t)(now_ms() | 1u);
            if (s_v3_active_game == OGUZ_V3_GAME_PACMAN) {
                if (key == OGUZ_SHELL_KEY_ENTER && (s_v3_pac.over || s_v3_pac.won)) oguz_pacman_init(&s_v3_pac, seed);
                else oguz_pacman_input(&s_v3_pac, key);
            } else if (s_v3_active_game == OGUZ_V3_GAME_DOOM) {
                if (key == OGUZ_SHELL_KEY_ENTER && (s_v3_u.doom.over || s_v3_u.doom.won)) oguz_doom_init(&s_v3_u.doom);
                else oguz_doom_input(&s_v3_u.doom, key);
            } else if (s_v3_active_game == OGUZ_V3_GAME_SOLITAIRE) {
                if (key == OGUZ_SHELL_KEY_ENTER && s_v3_u.sol.won) oguz_solitaire_init(&s_v3_u.sol, seed);
                else oguz_solitaire_input(&s_v3_u.sol, key);
            } else if (s_v3_active_game == OGUZ_V3_GAME_OKEY) {
                if (key == OGUZ_SHELL_KEY_ENTER && s_v3_u.okey.won) oguz_okey_init(&s_v3_u.okey, seed);
                else oguz_okey_input(&s_v3_u.okey, key);
            } else if (s_v3_active_game == OGUZ_V3_GAME_MINESWEEPER) {
                if (key == OGUZ_SHELL_KEY_ENTER && (s_v3_u.mines.over || s_v3_u.mines.won)) oguz_mines_init(&s_v3_u.mines, seed);
                else oguz_mines_input(&s_v3_u.mines, key, key == OGUZ_SHELL_KEY_END);
            } else if (s_v3_active_game == OGUZ_V3_GAME_PINBALL) {
                if (key == OGUZ_SHELL_KEY_ENTER && s_v3_u.pin.over) oguz_pinball_init(&s_v3_u.pin);
                else {
                    if (key == OGUZ_SHELL_KEY_ENTER) s_pin_enter_ms = now_ms();
                    oguz_pinball_input(&s_v3_u.pin, key);
                }
            } else if (s_v3_active_game == OGUZ_V3_GAME_ANGRY_BIRDS) {
                /* rc52: gecicnte ENTER sonraki bolume, kalinca ayni bolumden tekrar */
                if (key == OGUZ_SHELL_KEY_ENTER && s_v3_u.angry.won) {
                    const uint8_t next = (uint8_t)(s_v3_u.angry.level + 1u);
                    oguz_angry_load_level(&s_v3_u.angry, next < OGUZ_AB_LEVELS ? next : 0);
                } else if (key == OGUZ_SHELL_KEY_ENTER && s_v3_u.angry.over) {
                    oguz_angry_load_level(&s_v3_u.angry, s_v3_u.angry.level);
                } else oguz_angry_input(&s_v3_u.angry, key);
            } else if (s_v3_active_game == OGUZ_V3_GAME_RACE) {
                if (key == OGUZ_SHELL_KEY_ENTER && s_v3_u.race.over) oguz_race_init(&s_v3_u.race, seed);
                else oguz_race_input(&s_v3_u.race, key);
            } else if (s_v3_active_game == OGUZ_V3_GAME_UNO) {
                if (key == OGUZ_SHELL_KEY_ENTER && s_v3_u.uno.state == OGUZ_UNO_ST_OVER) oguz_uno_init(&s_v3_u.uno, seed);
                else oguz_uno_input(&s_v3_u.uno, key);
            } else if (s_v3_active_game == OGUZ_V3_GAME_DINO) {
                oguz_dino_input(&s_v3_u.dino, key); /* rc84: yerli */
            } else if (s_v3_active_game == OGUZ_V3_GAME_FLAP) {
                oguz_flap_input(&s_v3_u.flap, key); /* rc84: yerli */
            } else if (s_v3_active_game == OGUZ_V3_GAME_BREAKOUT) {
                oguz_breakout_input(&s_v3_u.brk, key); /* rc84: yerli */
            } else if (s_v3_active_game == OGUZ_V3_GAME_MAZE) {
                oguz_maze_input(&s_v3_u.maze, key); /* rc84: yerli (hareket basili-tustan) */
            } else if (s_v3_active_game == OGUZ_V3_GAME_STACK) {
                if (key != OGUZ_SHELL_KEY_ENTER) oguz_stack_input(&s_v3_u.stack, key); /* ENTER tick kenarindan */
            } else if (s_v3_active_game == OGUZ_V3_GAME_SNAKE) {
                if (key != OGUZ_SHELL_KEY_ENTER) oguz_snake_input(&s_v3_u.snake, key); /* ENTER tick kenarindan */
            } else if (s_v3_active_game == OGUZ_V3_GAME_BLOK) {
                oguz_blok_t *bk = &s_v3_u.blok;
                if (bk->dead) {
                    if (key == OGUZ_SHELL_KEY_ENTER) oguz_blok_respawn(bk);
                } else if (bk->mode == OGUZ_BLOK_MODE_PLAY) {
                    const int64_t now = now_ms();
                    if (key == OGUZ_SHELL_KEY_ENTER) oguz_blok_break_block(bk);
                    else if (key == OGUZ_SHELL_KEY_LEFT) s_blok_key_ms[7] = now;
                    else if (key == OGUZ_SHELL_KEY_RIGHT) s_blok_key_ms[8] = now;
                    else if (key == OGUZ_SHELL_KEY_UP) s_blok_key_ms[9] = now;
                    else if (key == OGUZ_SHELL_KEY_DOWN) s_blok_key_ms[10] = now;
                    else oguz_blok_input(bk, key); /* PgUp/PgDn: hotbar */
                } else if (s_blok_load_pending == 0u) {
                    const uint8_t act = oguz_blok_input(bk, key);
                    if (act != 0u) blok_menu_action(act);
                    if (bk->want_exit) { bk->want_exit = false; s_v3_active_game = -1; }
                }
            }
            v3_sfx_drain();
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (key == OGUZ_SHELL_KEY_RIGHT) {
            s_app.game_from = (int16_t)(s->cursor % OGUZ_V3_GAME_COUNT);
            s_app.game_dir = 1;
            s->cursor = (uint8_t)((s->cursor + 1u) % OGUZ_V3_GAME_COUNT);
            game_slide_start();
        }
        else if (key == OGUZ_SHELL_KEY_LEFT) {
            s_app.game_from = (int16_t)(s->cursor % OGUZ_V3_GAME_COUNT);
            s_app.game_dir = -1;
            s->cursor = (uint8_t)((s->cursor + OGUZ_V3_GAME_COUNT - 1u) % OGUZ_V3_GAME_COUNT);
            game_slide_start();
        }
        else if (key == OGUZ_SHELL_KEY_DOWN) { s_app.game_from = -1; s->cursor = (uint8_t)((s->cursor + 5u) % OGUZ_V3_GAME_COUNT); }
        else if (key == OGUZ_SHELL_KEY_UP) { s_app.game_from = -1; s->cursor = (uint8_t)((s->cursor + OGUZ_V3_GAME_COUNT - 5u) % OGUZ_V3_GAME_COUNT); }
        else if (key == OGUZ_SHELL_KEY_ENTER) {
            const uint32_t seed = (uint32_t)(now_ms() | 1u);
            s_v3_active_game = (int8_t)(s->cursor % OGUZ_V3_GAME_COUNT);
            s_v3_last_tick = now_ms();
            switch (s_v3_active_game) {
                case OGUZ_V3_GAME_PACMAN: oguz_pacman_init(&s_v3_pac, seed); break;
                case OGUZ_V3_GAME_DOOM: oguz_doom_init(&s_v3_u.doom); break;
                case OGUZ_V3_GAME_SOLITAIRE: oguz_solitaire_init(&s_v3_u.sol, seed); s_sol_start_ms = now_ms(); break;
                case OGUZ_V3_GAME_OKEY: oguz_okey_init(&s_v3_u.okey, seed); s_okey_prev_turn = 0; s_okey_turn_start_ms = now_ms(); s_okey_last_bot_ms = 0; break;
                case OGUZ_V3_GAME_MINESWEEPER: oguz_mines_init(&s_v3_u.mines, seed); break;
                case OGUZ_V3_GAME_PINBALL: oguz_pinball_init(&s_v3_u.pin); break;
                case OGUZ_V3_GAME_ANGRY_BIRDS: oguz_angry_init(&s_v3_u.angry); break;
                case OGUZ_V3_GAME_RACE: oguz_race_init(&s_v3_u.race, seed); break;
                case OGUZ_V3_GAME_UNO: oguz_uno_init(&s_v3_u.uno, seed); s_uno_last_current = 255; s_uno_last_state = 255; s_uno_deadline_ms = 0; s_uno_last_bot_ms = 0; break;
                case OGUZ_V3_GAME_BLOK: oguz_blok_init(&s_v3_u.blok, seed); s_blok_has_save = blok_has_save_file(); memset(s_blok_key_ms, 0, sizeof(s_blok_key_ms)); break;
                case OGUZ_V3_GAME_DINO: oguz_dino_init(&s_v3_u.dino, seed); break; /* rc84: yerli */
                case OGUZ_V3_GAME_FLAP: oguz_flap_init(&s_v3_u.flap, seed); break; /* rc84: yerli */
                case OGUZ_V3_GAME_BREAKOUT: oguz_breakout_init(&s_v3_u.brk, seed); break; /* rc84: yerli */
                case OGUZ_V3_GAME_MAZE: oguz_maze_init(&s_v3_u.maze, seed); break; /* rc84: yerli */
                case OGUZ_V3_GAME_STACK: oguz_stack_init(&s_v3_u.stack, seed); break; /* rc84: yerli */
                case OGUZ_V3_GAME_SNAKE: oguz_snake_init(&s_v3_u.snake, seed); break; /* rc84: yerli */
                default: s_v3_active_game = -1; break;
            }
            if (s_v3_active_game >= 0) {
                /* rc84: tam ekran govde (240x108) — canvas 240x96 sigsin diye */
                s_app.game_active = true;
                build_chrome();
                rebuild_screen();
                const oguz_v3_game_meta_t *gm = oguz_v3_game_meta((oguz_v3_game_id_t)s_v3_active_game);
                if (gm) show_toast(gm->controls);
            }
        } else if (key == OGUZ_SHELL_KEY_BACK) {
            s_v3_active_game = -1;
            oguz_shell_handle_key(s, key);
            rebuild_screen();
            return;
        }
        if (w.canvas) lv_obj_invalidate(w.canvas);
        return;
    }
    /* rc84: gazete sayfalama — Asagi/Yukari satir, Sag sonraki sayfa, Sol onceki */
    if (s->view == OGUZ_VIEW_NEWS_ITEM && key != OGUZ_SHELL_KEY_BACK) {
        if (key==OGUZ_SHELL_KEY_DOWN || key==OGUZ_SHELL_KEY_UP)
            lv_obj_scroll_by(w.article,0,key==OGUZ_SHELL_KEY_DOWN?-24:24,LV_ANIM_OFF);
        else if (key==OGUZ_SHELL_KEY_RIGHT || key==OGUZ_SHELL_KEY_PAGE_DOWN)
            lv_obj_scroll_by(w.article,0,-64,LV_ANIM_OFF);
        else if (key==OGUZ_SHELL_KEY_LEFT || key==OGUZ_SHELL_KEY_PAGE_UP)
            lv_obj_scroll_by(w.article,0,64,LV_ANIM_OFF);
        return;
    }
    if (s->view == OGUZ_VIEW_NOTE_EDIT && key != OGUZ_SHELL_KEY_BACK) {
        oguz_textbuf_t *b = &s_app.note_buf;
        switch (key) {
            case OGUZ_SHELL_KEY_LEFT: oguz_textbuf_left(b); break;
            case OGUZ_SHELL_KEY_RIGHT: oguz_textbuf_right(b); break;
            case OGUZ_SHELL_KEY_UP: oguz_textbuf_up(b); break;
            case OGUZ_SHELL_KEY_DOWN: oguz_textbuf_down(b); break;
            case OGUZ_SHELL_KEY_HOME: oguz_textbuf_home(b); break;
            case OGUZ_SHELL_KEY_END: oguz_textbuf_end(b); break;
            case OGUZ_SHELL_KEY_PAGE_UP: for (int i = 0; i < 4; ++i) oguz_textbuf_up(b); break;
            case OGUZ_SHELL_KEY_PAGE_DOWN: for (int i = 0; i < 4; ++i) oguz_textbuf_down(b); break;
            default: break;
        }
        refresh_editor();
        return;
    }
    if (s->view == OGUZ_VIEW_WIFI_PASS && key != OGUZ_SHELL_KEY_BACK && key != OGUZ_SHELL_KEY_ENTER) {
        oguz_textbuf_t *b = &s_app.pass_buf;
        if (key == OGUZ_SHELL_KEY_LEFT) oguz_textbuf_left(b);
        else if (key == OGUZ_SHELL_KEY_RIGHT) oguz_textbuf_right(b);
        else if (key == OGUZ_SHELL_KEY_HOME) b->cursor = 0;
        else if (key == OGUZ_SHELL_KEY_END) b->cursor = b->length;
        refresh_pass();
        return;
    }
    if (s->view == OGUZ_VIEW_STOPWATCH && key != OGUZ_SHELL_KEY_BACK) {
        if (key == OGUZ_SHELL_KEY_ENTER) {
            if (s_app.sw_running) {
                s_app.sw_accum_us = stopwatch_elapsed_us();
                s_app.sw_running = false;
            } else {
                s_app.sw_start_us = esp_timer_get_time();
                s_app.sw_running = true;
            }
        } else if (key == OGUZ_SHELL_KEY_RIGHT) {
            if (s_app.sw_running) {
                if (s_app.sw_lap_count == 3) {
                    s_app.sw_laps[0] = s_app.sw_laps[1];
                    s_app.sw_laps[1] = s_app.sw_laps[2];
                    s_app.sw_lap_count = 2;
                }
                s_app.sw_laps[s_app.sw_lap_count++] = stopwatch_elapsed_us();
            } else {
                s_app.sw_accum_us = 0;
                s_app.sw_lap_count = 0;
            }
        }
        refresh_stopwatch();
        return;
    }
    if ((s->view == OGUZ_VIEW_HELP || s->view == OGUZ_VIEW_DIAG
         || s->view == OGUZ_VIEW_CONTEXT_HELP) && key != OGUZ_SHELL_KEY_BACK) {
        if (key == OGUZ_SHELL_KEY_DOWN && s_app.text_scroll + 6u < s_app.diag_count) ++s_app.text_scroll;
        else if (key == OGUZ_SHELL_KEY_UP && s_app.text_scroll > 0) --s_app.text_scroll;
        else if (key == OGUZ_SHELL_KEY_PAGE_DOWN && s_app.text_scroll + 6u < s_app.diag_count) {
            s_app.text_scroll = (uint8_t)((s_app.text_scroll + 4u <= s_app.diag_count - 6u)
                                          ? s_app.text_scroll + 4u : s_app.diag_count - 6u);
        } else if (key == OGUZ_SHELL_KEY_PAGE_UP) {
            s_app.text_scroll = s_app.text_scroll >= 4u ? (uint8_t)(s_app.text_scroll - 4u) : 0;
        } else if (key == OGUZ_SHELL_KEY_ENTER
                   && (s->view == OGUZ_VIEW_DIAG || s->view == OGUZ_VIEW_CONTEXT_HELP)) {
            navigate(key);
            return;
        }
        refresh_scroll_text();
        return;
    }
    navigate(key);
}

static void process_key(const oguz_key_output_t *ev) {
    if (ev->action != OGUZ_KEY_ACTION_NONE && ev->action != OGUZ_KEY_ACTION_MODIFIER) {
        s_last_input_ms = now_ms();
        if (s_idle_overlay) {
            lv_obj_delete(s_idle_overlay); s_idle_overlay = NULL; s_idle_clock = NULL;
            oguz_power_notify_activity(); return; /* first key wakes, never activates */
        }
    }
    oguz_shell_state_t *s = &s_app.shell;
    /* rc84: FM alici ozel tuslari — TAB tarama, FN hafizaya kaydet, 1-6 cagir */
    if (s->page == OGUZ_SHELL_RADIO && s->view == OGUZ_VIEW_ROOT) {
        if (ev->action == OGUZ_KEY_ACTION_TAB) {
            fm_ensure_tuned();
            s_fm_scan = !s_fm_scan;
            s_fm_scan_from = s_fm_freq10;
            s_fm_scan_last_ms = now_ms();
            show_toast(s_fm_scan ? "Tarama basladi: istasyonlar geziliyor" : "Tarama durdu");
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_FN_PRESS) { fm_save_mem(); return; }
        if (ev->action == OGUZ_KEY_ACTION_TEXT && ev->text[0] >= '1' && ev->text[0] <= '6' && !ev->text[1]) {
            fm_recall_mem(ev->text[0] - '1');
            return;
        }
    }
    /* rc54: Doom'da Q/E ile onceki/sonraki silah (PgUp/PgDn ile ayni) */
    if (ev->action == OGUZ_KEY_ACTION_TEXT && s->view == OGUZ_VIEW_GAMES_V3 &&
        s_v3_active_game == OGUZ_V3_GAME_DOOM &&
        (ev->text[0] == 'q' || ev->text[0] == 'Q' || ev->text[0] == 'e' || ev->text[0] == 'E') &&
        ev->text[1] == '\0') {
        oguz_doom_input(&s_v3_u.doom,
            (ev->text[0] == 'q' || ev->text[0] == 'Q') ? OGUZ_SHELL_KEY_PAGE_UP : OGUZ_SHELL_KEY_PAGE_DOWN);
        v3_sfx_drain();
        if (w.canvas) lv_obj_invalidate(w.canvas);
        return;
    }
    /* rc78: Blok Dunya — W/A/S/D hareket, SPACE zipla, E envanter, rakam hotbar, DEL koy */
    if (s->view == OGUZ_VIEW_GAMES_V3 && s_v3_active_game == OGUZ_V3_GAME_BLOK) {
        oguz_blok_t *bk = &s_v3_u.blok;
        if (ev->action == OGUZ_KEY_ACTION_DELETE && bk->mode == OGUZ_BLOK_MODE_PLAY) {
            oguz_blok_place_block(bk);
            v3_sfx_drain();
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_TEXT && ev->text[0] != '\0' && ev->text[1] == '\0') {
            const char c = ev->text[0];
            const int64_t now = now_ms();
            switch (c) {
                case 'w': case 'W': s_blok_key_ms[0] = now; return;
                case 's': case 'S': s_blok_key_ms[1] = now; return;
                case 'a': case 'A': s_blok_key_ms[2] = now; return;
                case 'd': case 'D': s_blok_key_ms[3] = now; return;
                case ' ': s_blok_key_ms[4] = now; return;
                case 'j': case 'J': case 'q': case 'Q': s_blok_key_ms[7] = now; return;
                case 'l': case 'L': case 'r': case 'R': s_blok_key_ms[8] = now; return;
                case 'e': case 'E':
                    if (bk->mode == OGUZ_BLOK_MODE_PLAY) bk->mode = OGUZ_BLOK_MODE_INV;
                    else if (bk->mode == OGUZ_BLOK_MODE_INV) bk->mode = OGUZ_BLOK_MODE_PLAY;
                    if (w.canvas) lv_obj_invalidate(w.canvas);
                    return;
                default:
                    if (c >= '1' && c <= '9' && bk->mode == OGUZ_BLOK_MODE_PLAY) {
                        bk->sel = (uint8_t)(c - '1');
                        if (w.canvas) lv_obj_invalidate(w.canvas);
                        return;
                    }
                    break;
            }
        }
    }
    /* rc78: Okey SPACE = tas yer degistir */
    if (ev->action == OGUZ_KEY_ACTION_TEXT && s->view == OGUZ_VIEW_GAMES_V3 &&
        s_v3_active_game == OGUZ_V3_GAME_OKEY && ev->text[0] == ' ' && ev->text[1] == '\0') {
        oguz_okey_swap(&s_v3_u.okey);
        v3_sfx_drain();
        if (w.canvas) lv_obj_invalidate(w.canvas);
        return;
    }
    if (ev->action == OGUZ_KEY_ACTION_TEXT && !strcmp(ev->text, "?")
        && s->view != OGUZ_VIEW_NOTE_EDIT && s->view != OGUZ_VIEW_WIFI_PASS
        && s->view != OGUZ_VIEW_CONTEXT_HELP && s->view != OGUZ_VIEW_TRANSLATE && s->view != OGUZ_VIEW_WEATHER) {
        open_context_help();
        return;
    }
    if (s->view == OGUZ_VIEW_TRANSLATE) {
        if (ev->action == OGUZ_KEY_ACTION_NAV && ev->nav == OGUZ_SHELL_KEY_BACK) { handle_nav_key(ev->nav); return; }
        /* rc63: TAB 1./2. dil odagini gecirir (Shift+TAB geriye dil cevirir). */
        if (ev->action == OGUZ_KEY_ACTION_TAB) {
            if (ev->modifiers & OGUZ_MOD_SHIFT) tr_cycle_focused(-1);
            else s_app.tr_focus_dst = !s_app.tr_focus_dst;
            refresh_translate();
            return;
        }
        /* rc63: FN odaktaki yuvanin dilini bir sonraki dile cevirir. */
        if (ev->action == OGUZ_KEY_ACTION_FN_PRESS) {
            tr_cycle_focused(1);
            refresh_translate();
            return;
        }
        /* rc63: uzun sonuc (sozluk/coklu ceviri) Ctrl+oklarla kaydirilir. */
        if (ev->action == OGUZ_KEY_ACTION_NAV &&
            (ev->nav == OGUZ_SHELL_KEY_UP || ev->nav == OGUZ_SHELL_KEY_DOWN ||
             ev->nav == OGUZ_SHELL_KEY_PAGE_UP || ev->nav == OGUZ_SHELL_KEY_PAGE_DOWN)) {
            if (w.article) {
                const int dy = ev->nav == OGUZ_SHELL_KEY_DOWN ? -24
                    : ev->nav == OGUZ_SHELL_KEY_PAGE_DOWN ? -64
                    : ev->nav == OGUZ_SHELL_KEY_PAGE_UP ? 64 : 24;
                lv_obj_scroll_by(w.article, 0, dy, LV_ANIM_OFF);
            }
            return;
        }
        /* rc55: metin modunda ENTER = SUBMIT (NAV ENTER degil!)
         * rc63: Ctrl+ENTER TDK sozlugu, Aa(Shift)+ENTER coklu ceviriyi acar. */
        if (ev->action == OGUZ_KEY_ACTION_SUBMIT ||
            (ev->action == OGUZ_KEY_ACTION_NAV && ev->nav == OGUZ_SHELL_KEY_ENTER)) {
            const bool dict = (ev->modifiers & OGUZ_MOD_CTRL) != 0;
            const bool multi = !dict && (ev->modifiers & OGUZ_MOD_SHIFT) != 0;
            if (w.article) lv_obj_scroll_to_y(w.article, 0, LV_ANIM_OFF);
            if (!s_app.tr_buf.data || !s_app.tr_buf.data[0]) {
                snprintf(s_app.tr_result, sizeof(s_app.tr_result), "Önce metin yazın.");
                refresh_translate();
                return;
            }
            if (!session_gate(OGUZ_SESSION_NEWS)) { refresh_translate(); return; }
            s_app.tr_result[0] = '\0';
            s_app.tr_busy = true;
            const tr_lang_t *sl = tr_lang_at(s_app.tr_src_idx);
            const tr_lang_t *dl = tr_lang_at(s_app.tr_dst_idx);
            const esp_err_t qe = dict ? oguz_net_translate(s_app.tr_buf.data, "tdk", "tr")
                : multi ? oguz_net_translate(s_app.tr_buf.data, sl->code, "all")
                        : oguz_net_translate(s_app.tr_buf.data, sl->code, dl->code);
            if (qe != ESP_OK) {
                s_app.tr_busy = false;
                oguz_net_status_t nst;
                oguz_net_get_status(&nst);
                snprintf(s_app.tr_result, sizeof(s_app.tr_result), "%s",
                         qe == ESP_ERR_INVALID_STATE
                             ? (nst.wifi == OGUZ_WIFI_CONNECTED ? "Ag mesgul; birazdan tekrar ENTER."
                                                                : "Wi-Fi bagli degil: once Wi-Fi menusu.")
                             : dict ? "Sözlük başlatılamadı."
                                    : multi ? "Çoklu çeviri başlatılamadı."
                                            : "Çeviri baslatilamadi.");
            }
            refresh_translate();
            return;
        }
        if ((ev->action == OGUZ_KEY_ACTION_BACKSPACE || ev->action == OGUZ_KEY_ACTION_DELETE)) {
            if (ev->modifiers & OGUZ_MOD_CTRL) { oguz_textbuf_init(&s_app.tr_buf, s_app.tr_buf.data, s_app.tr_buf.capacity); s_app.tr_result[0] = '\0'; }
            else (void)oguz_textbuf_backspace(&s_app.tr_buf);
            refresh_translate();
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_TEXT && ev->text[0]) {
            (void)oguz_textbuf_insert(&s_app.tr_buf, ev->text);
            refresh_translate();
            return;
        }
        return;
    }

    if (s->view == OGUZ_VIEW_WEATHER) {
        if (ev->action == OGUZ_KEY_ACTION_NAV && ev->nav == OGUZ_SHELL_KEY_BACK) { handle_nav_key(ev->nav); return; }
        /* rc63: TAB yeni sorgu — metin ve ekran sifirlanir. Suren isin
         * eski sonucu wx_stale bayragiyla yoksayilir. */
        if (ev->action == OGUZ_KEY_ACTION_TAB) {
            const bool was_busy = s_app.wx_busy;
            oguz_textbuf_init(&s_app.wx_buf, s_app.wx_buf.data, s_app.wx_buf.capacity);
            s_app.wx_result[0] = '\0';
            s_app.wx_city[0] = '\0';
            s_app.wx_temp[0] = '\0';
            s_app.wx_cond[0] = '\0';
            s_app.wx_detail[0] = '\0';
            s_app.wx_kind = OGUZ_WX_UNKNOWN;
            s_app.wx_has = false;
            s_app.wx_source_idx = 0u;
            s_app.wx_source_count = 0u;
            s_app.wx_source_tag = 255u;
            s_app.wx_busy = false;
            s_app.wx_dirty = false;
            s_app.wx_stale = was_busy;
            refresh_weather();
            return;
        }
        /* rc63: FN kaynaklar arasinda dolasir (PgUp/PgDn ayni is). */
        if (ev->action == OGUZ_KEY_ACTION_FN_PRESS ||
            (ev->action == OGUZ_KEY_ACTION_NAV &&
             (ev->nav == OGUZ_SHELL_KEY_PAGE_UP || ev->nav == OGUZ_SHELL_KEY_PAGE_DOWN))) {
            if (s_app.wx_source_count > 1u) {
                const int delta = (ev->action == OGUZ_KEY_ACTION_FN_PRESS ||
                                   ev->nav == OGUZ_SHELL_KEY_PAGE_DOWN) ? 1 : -1;
                const int count = (int)s_app.wx_source_count;
                int v = ((int)s_app.wx_source_idx + delta) % count;
                if (v < 0) v += count;
                s_app.wx_source_idx = (uint8_t)v;
            }
            refresh_weather();
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_SUBMIT ||
            (ev->action == OGUZ_KEY_ACTION_NAV && ev->nav == OGUZ_SHELL_KEY_ENTER)) {
            if (!s_app.wx_buf.data || !s_app.wx_buf.data[0]) {
                snprintf(s_app.wx_result, sizeof(s_app.wx_result), "Once il/sehir adi yazin.");
                refresh_weather();
                return;
            }
            if (!session_gate(OGUZ_SESSION_NEWS)) { refresh_weather(); return; }
            s_app.wx_result[0] = '\0';
            s_app.wx_busy = true;
            const esp_err_t qe = oguz_net_weather(s_app.wx_buf.data);
            if (qe != ESP_OK) {
                s_app.wx_busy = false;
                oguz_net_status_t nst;
                oguz_net_get_status(&nst);
                snprintf(s_app.wx_result, sizeof(s_app.wx_result), "%s",
                         qe == ESP_ERR_INVALID_STATE
                             ? (nst.wifi == OGUZ_WIFI_CONNECTED ? "Ag mesgul; birazdan tekrar ENTER."
                                                                : "Wi-Fi bagli degil: once Wi-Fi menusu.")
                             : "Hava durumu baslatilamadi.");
            } else {
                s_app.wx_stale = false;
                s_app.wx_has = false;
                s_app.wx_source_idx = 0u;
            }
            refresh_weather();
            return;
        }
        if ((ev->action == OGUZ_KEY_ACTION_BACKSPACE || ev->action == OGUZ_KEY_ACTION_DELETE)) {
            if (ev->modifiers & OGUZ_MOD_CTRL) { oguz_textbuf_init(&s_app.wx_buf, s_app.wx_buf.data, s_app.wx_buf.capacity); s_app.wx_result[0] = '\0'; }
            else (void)oguz_textbuf_backspace(&s_app.wx_buf);
            refresh_weather();
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_TEXT && ev->text[0]) {
            (void)oguz_textbuf_insert(&s_app.wx_buf, ev->text);
            refresh_weather();
            return;
        }
        return;
    }

    if (ev->action == OGUZ_KEY_ACTION_FN_PRESS && s->view == OGUZ_VIEW_NEWS_ITEM) {
        /* rc80: kisa haber modu — ozet/tarih/kaynak ekranda. */
        show_toast("Kisa haber: ozet, tarih, kaynak");
        return;
    }
    if (ev->action == OGUZ_KEY_ACTION_FN_PRESS && s->view == OGUZ_VIEW_WEATHER) {
        show_toast("Seslendirme kaldirildi"); /* rc61: TTS yok */
        return;
    }
    if (s->view == OGUZ_VIEW_MAP) {
        /* rc61: FN bilgi paneli (ekrandan); Ctrl daire imleci acar/kapatir;
         * Aa (Shift kenari) kategori filtresini cevirir. TAB odak gezdirir;
         * ENTER/SUBMIT yakinlasir; BACKSPACE/DELETE zoomdan cikar. */
        if ((ev->action == OGUZ_KEY_ACTION_BACKSPACE || ev->action == OGUZ_KEY_ACTION_DELETE)) {
            /* rc80: arama aciksa karakter sil; liste aciksa kapat */
            if (s_map_search_open) {
                const size_t ql = strlen(s_map_q);
                if (ql) s_map_q[ql - 1] = '\0';
                else s_map_search_open = false;
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
            if (s_map_saved_open) {
                s_map_saved_open = false;
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
        }
        if (ev->action == OGUZ_KEY_ACTION_MODIFIER) {
            const uint8_t m = ev->modifiers;
            if ((m & OGUZ_MOD_CTRL) && !(s_map_prev_mods & OGUZ_MOD_CTRL)) {
                s_map_cursor_on = !s_map_cursor_on;
                if (s_map_cursor_on) {
                    s_map_cur_lon = s_app.map_lon;
                    s_map_cur_lat = s_app.map_lat;
                    map_badge_show_at(s_map_cur_lon, s_map_cur_lat);
                }
            }
            if ((m & OGUZ_MOD_SHIFT) && !(s_map_prev_mods & OGUZ_MOD_SHIFT)) {
                s_map_category = (uint8_t)((s_map_category + 1u) & 3u);
                s_map_info_on = false;
            }
            s_map_prev_mods = m;
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_FN_PRESS) {
            s_map_info_on = !s_map_info_on;
            if (s_map_info_on) s_map_info_until = now_ms() + 10000;
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_TAB) {
            s_app.map_focus = (uint8_t)((s_app.map_focus + 1u) % OGUZ_MAP_FOCUS_COUNT);
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_SUBMIT ||
            (ev->action == OGUZ_KEY_ACTION_NAV && ev->nav == OGUZ_SHELL_KEY_ENTER)) {
            if (s_map_saved_open && s_app.map_focus == 0u) { /* rc80 */
                s_map_saved_open = false;
                if (s_saved_n && s_map_saved_sel < s_saved_n) {
                    const oguz_saved_t *sv = &s_saved[s_map_saved_sel];
                    map_go_to(sv->lat, sv->lon, sv->name);
                }
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
            if (s_map_search_open) { /* rc80 */
                s_map_search_open = false;
                if (!map_search_places(s_map_q)) show_toast("Yer bulunamadi (places.idx yok?)");
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
            if (s_app.map_focus == 0u) {
                if (s_app.map_zoom < 2u) { ++s_app.map_zoom; map_zoom_anim_to(kMapRadii[s_app.map_zoom]); } /* rc84: yaricap */
            } else { /* rc61: gezegende ENTER da FN gibi bilgi paneli acar */
                s_map_info_on = !s_map_info_on;
                if (s_map_info_on) s_map_info_until = now_ms() + 10000;
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_BACKSPACE || ev->action == OGUZ_KEY_ACTION_DELETE) {
            if (s_app.map_focus > 0u) s_app.map_focus = 0u;
            else if (s_app.map_zoom > 0u) { --s_app.map_zoom; map_zoom_anim_to(kMapRadii[s_app.map_zoom]); } /* rc84: yaricap */
            else { handle_nav_key(OGUZ_SHELL_KEY_BACK); return; }
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_NAV && s_map_saved_open) { /* rc80 */
            if (ev->nav == OGUZ_SHELL_KEY_UP && s_saved_n)
                s_map_saved_sel = (uint8_t)(((unsigned)s_map_saved_sel + s_saved_n - 1u) % s_saved_n);
            else if (ev->nav == OGUZ_SHELL_KEY_DOWN && s_saved_n)
                s_map_saved_sel = (uint8_t)(((unsigned)s_map_saved_sel + 1u) % s_saved_n);
            else if (ev->nav == OGUZ_SHELL_KEY_BACK)
                s_map_saved_open = false;
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_NAV && s_map_search_open && ev->nav == OGUZ_SHELL_KEY_BACK) { /* rc80 */
            s_map_search_open = false;
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_NAV) {
            /* rc56: ok tuslari duz haritayi kaydirmaz, kureyi dondurur */
            const int16_t step = (int16_t)(s_app.map_zoom == 0u ? 12 : (s_app.map_zoom == 1u ? 8 : 4));
            if (s_app.map_focus == 0u) {
                int16_t *mv_lon = s_map_cursor_on ? &s_map_cur_lon : &s_app.map_lon;
                int16_t *mv_lat = s_map_cursor_on ? &s_map_cur_lat : &s_app.map_lat;
                if (ev->nav == OGUZ_SHELL_KEY_LEFT) *mv_lon -= step;
                else if (ev->nav == OGUZ_SHELL_KEY_RIGHT) *mv_lon += step;
                else if (ev->nav == OGUZ_SHELL_KEY_UP) *mv_lat += step / 2;
                else if (ev->nav == OGUZ_SHELL_KEY_DOWN) *mv_lat -= step / 2;
                else if (ev->nav == OGUZ_SHELL_KEY_PAGE_UP && s_app.map_zoom < 2u) { ++s_app.map_zoom; map_zoom_anim_to(kMapRadii[s_app.map_zoom]); } /* rc84: yaricap */
                else if (ev->nav == OGUZ_SHELL_KEY_PAGE_DOWN && s_app.map_zoom > 0u) { --s_app.map_zoom; map_zoom_anim_to(kMapRadii[s_app.map_zoom]); } /* rc84: yaricap */
                if (s_app.map_lon > 180) s_app.map_lon -= 360;
                if (s_app.map_lon < -180) s_app.map_lon += 360;
                if (s_app.map_lat > 70) s_app.map_lat = 70;
                if (s_app.map_lat < -70) s_app.map_lat = -70;
                if (s_map_cur_lon > 180) s_map_cur_lon -= 360;
                if (s_map_cur_lon < -180) s_map_cur_lon += 360;
                if (s_map_cur_lat > 80) s_map_cur_lat = 80;
                if (s_map_cur_lat < -80) s_map_cur_lat = -80;
                if (!s_map_cursor_on && (ev->nav == OGUZ_SHELL_KEY_LEFT || ev->nav == OGUZ_SHELL_KEY_RIGHT
                                         || ev->nav == OGUZ_SHELL_KEY_UP || ev->nav == OGUZ_SHELL_KEY_DOWN))
                    s_hit_ok = false; /* rc80: merkez elle kaydi */
                if (s_map_cursor_on && (ev->nav == OGUZ_SHELL_KEY_LEFT || ev->nav == OGUZ_SHELL_KEY_RIGHT
                                        || ev->nav == OGUZ_SHELL_KEY_UP || ev->nav == OGUZ_SHELL_KEY_DOWN))
                    map_badge_show_at(s_map_cur_lon, s_map_cur_lat);
            }
            if (ev->nav == OGUZ_SHELL_KEY_BACK) { handle_nav_key(ev->nav); return; }
            if (w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        if (ev->action == OGUZ_KEY_ACTION_TEXT && ev->text[0] && s_app.map_focus == 0u) {
            /* rc80: liste aciksa harfler yoksayilir; arama aciksa sorguya
             * yazilir (';' ara, '.' vazgec). Kapaliyken: '/' arama ac,
             * 's' kaydet, 'l' kayitlar; oklar , . ; isaretleriyle kayar. */
            if (s_map_saved_open) return;
            if (s_map_search_open) {
                if (ev->text[0] == ';' && !ev->text[1]) {
                    s_map_search_open = false;
                    if (!map_search_places(s_map_q)) show_toast("Yer bulunamadi (places.idx yok?)");
                } else if (ev->text[0] == '.' && !ev->text[1]) {
                    s_map_search_open = false;
                } else {
                    for (size_t i = 0; ev->text[i]; ++i) {
                        const unsigned char ch = (unsigned char)ev->text[i];
                        const size_t ql = strlen(s_map_q);
                        if (ch >= 0x20 && ch != ',' && ch != '/' && ch != ';' && ch != '.' && ql + 1u < sizeof(s_map_q)) {
                            s_map_q[ql] = (char)ch;
                            s_map_q[ql + 1u] = '\0';
                        }
                    }
                }
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
            if (!strcmp(ev->text, "/")) {
                s_map_q[0] = '\0';
                s_map_search_open = true;
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
            if (!strcmp(ev->text, "s")) { map_save_current(); if (w.canvas) lv_obj_invalidate(w.canvas); return; }
            if (!strcmp(ev->text, "l")) {
                map_saved_load();
                s_map_saved_open = true;
                s_map_saved_sel = 0;
                if (w.canvas) lv_obj_invalidate(w.canvas);
                return;
            }
            /* metin modunda ok tuslari isaret olarak gelir: , . ; */
            const int16_t step = (int16_t)(s_app.map_zoom == 0u ? 12 : (s_app.map_zoom == 1u ? 8 : 4));
            bool moved = true;
            int16_t *mv_lon = s_map_cursor_on ? &s_map_cur_lon : &s_app.map_lon;
            int16_t *mv_lat = s_map_cursor_on ? &s_map_cur_lat : &s_app.map_lat;
            if (ev->text[0] == ',') *mv_lon -= step;
            else if (ev->text[0] == ';') *mv_lat += step / 2;
            else if (ev->text[0] == '.') *mv_lat -= step / 2;
            else moved = false;
            if (s_app.map_lon > 180) s_app.map_lon -= 360;
            if (s_app.map_lon < -180) s_app.map_lon += 360;
            if (s_app.map_lat > 70) s_app.map_lat = 70;
            if (s_app.map_lat < -70) s_app.map_lat = -70;
            if (s_map_cur_lon > 180) s_map_cur_lon -= 360;
            if (s_map_cur_lon < -180) s_map_cur_lon += 360;
            if (s_map_cur_lat > 80) s_map_cur_lat = 80;
            if (s_map_cur_lat < -80) s_map_cur_lat = -80;
            if (moved && !s_map_cursor_on) s_hit_ok = false; /* rc80 */
            if (moved && s_map_cursor_on) map_badge_show_at(s_map_cur_lon, s_map_cur_lat);
            if (moved && w.canvas) lv_obj_invalidate(w.canvas);
            return;
        }
        return;
    }

    if (s->view == OGUZ_VIEW_CALC) {
        size_t len = strlen(s_app.calc_text);
        if ((ev->action == OGUZ_KEY_ACTION_NAV && ev->nav == OGUZ_SHELL_KEY_BACK)) {
            handle_nav_key(ev->nav); return;
        }
        if(ev->action==OGUZ_KEY_ACTION_BACKSPACE && (ev->modifiers&OGUZ_MOD_CTRL)){s_app.calc_text[0]=s_app.calc_result[0]=0;set_label(w.heading,"");set_label(w.big,"");return;}
        if (ev->action == OGUZ_KEY_ACTION_TEXT && strcmp(ev->text,"=")) {
            for (size_t i = 0; ev->text[i] && len + 1 < sizeof(s_app.calc_text); ++i) {
                char ch = ev->text[i]==','?'.':ev->text[i];
                if ((ch >= '0' && ch <= '9') || strchr(".+-*/() ", ch)) s_app.calc_text[len++] = ch;
            }
            s_app.calc_text[len] = 0;
        } else if (ev->action == OGUZ_KEY_ACTION_BACKSPACE || ev->action == OGUZ_KEY_ACTION_DELETE) {
            if (len) s_app.calc_text[len-1] = 0;
        } else if (ev->action == OGUZ_KEY_ACTION_NAV && ev->nav == OGUZ_SHELL_KEY_LEFT) {
            s_app.calc_text[0] = s_app.calc_result[0] = 0;
        } else if ((ev->action==OGUZ_KEY_ACTION_TEXT && !strcmp(ev->text,"=")) || ev->action == OGUZ_KEY_ACTION_SUBMIT
            || (ev->action == OGUZ_KEY_ACTION_NAV && ev->nav == OGUZ_SHELL_KEY_ENTER)) {
            double result;
            if (oguz_calc_eval(s_app.calc_text, &result))
                snprintf(s_app.calc_result, sizeof(s_app.calc_result), "= %.10g", result);
            else copy_str(s_app.calc_result, sizeof(s_app.calc_result), "Geçersiz işlem / sıfıra bölme");
        }
        set_label(w.heading, s_app.calc_text); set_label(w.big, s_app.calc_result); return;
    }
    const bool editing_note = s->view == OGUZ_VIEW_NOTE_EDIT;
    const bool editing_pass = s->view == OGUZ_VIEW_WIFI_PASS;

    switch (ev->action) {
        case OGUZ_KEY_ACTION_NONE:
            return;
        case OGUZ_KEY_ACTION_MODIFIER:
            refresh_chrome();
            return;
        case OGUZ_KEY_ACTION_FN_PRESS: /* rc55: yalnizca harita ekrani (yukarida) dinler */
            return;
        case OGUZ_KEY_ACTION_NAV:
            handle_nav_key(ev->nav);
            return;
        case OGUZ_KEY_ACTION_TEXT:
            if (s->view == OGUZ_VIEW_ROOT && s->page == OGUZ_SHELL_RADIO && ev->text[0] == 't' && !ev->text[1]) {
                /* rc80: radio-browser top liste (Archy Radio chartlari) */
                show_toast(oguz_net_fetch_top_charts() ? "Top listeler indiriliyor..." : "Top liste: Wi-Fi yok veya baska is suruyor");
                return;
            }
            if (editing_note && oguz_textbuf_insert(&s_app.note_buf, ev->text)) {
                s_app.note_modified = true;
                refresh_editor();
            } else if (editing_pass && oguz_textbuf_insert(&s_app.pass_buf, ev->text)) {
                refresh_pass();
            }
            return;
        case OGUZ_KEY_ACTION_BACKSPACE:
        case OGUZ_KEY_ACTION_DELETE: {
            oguz_textbuf_t *b = editing_note ? &s_app.note_buf : (editing_pass ? &s_app.pass_buf : NULL);
            if (!b) return;
            const bool changed = ev->action == OGUZ_KEY_ACTION_BACKSPACE
                                 ? oguz_textbuf_backspace(b) : oguz_textbuf_delete(b);
            if (changed && editing_note) s_app.note_modified = true;
            if (changed) { if (editing_note) refresh_editor(); else refresh_pass(); }
            return;
        }
        case OGUZ_KEY_ACTION_TAB:
            if (editing_note && oguz_textbuf_insert(&s_app.note_buf, " ")) {
                s_app.note_modified = true;
                refresh_editor();
            }
            return;
        case OGUZ_KEY_ACTION_SUBMIT:
            if (editing_pass) {
                handle_nav_key(OGUZ_SHELL_KEY_ENTER);
            } else if (editing_note) {
                if (ev->modifiers & OGUZ_MOD_CTRL) (void)save_current_note();
                else if (oguz_textbuf_insert(&s_app.note_buf, "\n")) {
                    s_app.note_modified = true;
                    refresh_editor();
                }
            }
            return;
    }
}

/* --------------------------------------------------------------------------
 * Async callbacks from oguz_net (never touch LVGL outside the UI task)
 * -------------------------------------------------------------------------- */
/* rc54: ceviri/hava net callback'leri (net task'tan; s_news_mutex ile korunur) */
static void on_translate_done(const char *text, esp_err_t result, void *ctx) {
    (void)ctx;
    xSemaphoreTake(s_news_mutex, portMAX_DELAY);
    s_app.tr_busy = false;
    s_app.tr_dirty = true;
    if (result == ESP_OK && text && text[0]) {
        snprintf(s_app.tr_result, sizeof(s_app.tr_result), "%s", text);
    } else if (result == ESP_ERR_INVALID_STATE) {
        snprintf(s_app.tr_result, sizeof(s_app.tr_result), "Wi-Fi bagli degil: once Wi-Fi menusu.");
    } else if (result == ESP_ERR_NO_MEM) {
        snprintf(s_app.tr_result, sizeof(s_app.tr_result), "Bellek yetersiz, tekrar deneyin.");
    } else {
        oguz_net_status_t nst; oguz_net_get_status(&nst);
        if (nst.message[0] && strncmp(nst.message, "HAZIR", 5) != 0)
            snprintf(s_app.tr_result, sizeof(s_app.tr_result), "Ceviri alinamadi: %s", nst.message);
        else
            snprintf(s_app.tr_result, sizeof(s_app.tr_result), "Ceviri alinamadi (%s).", esp_err_to_name(result));
    }
    xSemaphoreGive(s_news_mutex);
}

static void on_weather_done(const char *text, esp_err_t result, void *ctx) {
    (void)ctx;
    xSemaphoreTake(s_news_mutex, portMAX_DELAY);
    s_app.wx_busy = false;
    s_app.wx_dirty = true;
    if (s_app.wx_stale) {
        /* rc63: TAB ile sifirlanan eski sorgunun sonucu ekrana yazilmaz. */
        s_app.wx_stale = false;
        s_app.wx_has = false;
        s_app.wx_result[0] = '\0';
        s_app.wx_city[0] = '\0';
        s_app.wx_temp[0] = '\0';
        s_app.wx_cond[0] = '\0';
        s_app.wx_detail[0] = '\0';
        s_app.wx_kind = OGUZ_WX_UNKNOWN;
        s_app.wx_source_idx = 0u;
        s_app.wx_source_count = 0u;
        s_app.wx_source_tag = 255u;
    } else if (result == ESP_OK && text && text[0]) {
        snprintf(s_app.wx_result, sizeof(s_app.wx_result), "%s", text);
        if (s_app.wx_buf.data && s_app.wx_buf.data[0]) {
            snprintf(s_app.wx_city, sizeof(s_app.wx_city), "%s", s_app.wx_buf.data);
        } else {
            snprintf(s_app.wx_city, sizeof(s_app.wx_city), "Hava durumu");
        }
        s_app.wx_source_idx = 0u;
        wx_select_source(); /* rc63: @@bolumlerini alanlara dok */
    } else if (result == ESP_ERR_INVALID_STATE) {
        s_app.wx_has = false;
        snprintf(s_app.wx_result, sizeof(s_app.wx_result), "Wi-Fi bagli degil: once Wi-Fi menusu.");
    } else if (result == ESP_ERR_NO_MEM) {
        s_app.wx_has = false;
        snprintf(s_app.wx_result, sizeof(s_app.wx_result), "Bellek yetersiz, tekrar deneyin.");
    } else {
        s_app.wx_has = false;
        oguz_net_status_t nst; oguz_net_get_status(&nst);
        if (nst.message[0] && strncmp(nst.message, "HAZIR", 5) != 0)
            snprintf(s_app.wx_result, sizeof(s_app.wx_result), "Hava alinamadi: %s", nst.message);
        else
            snprintf(s_app.wx_result, sizeof(s_app.wx_result), "Hava durumu alinamadi (%s).", esp_err_to_name(result));
    }
    xSemaphoreGive(s_news_mutex);
}

/* rc57: makale govdesi callback'i — metni kopyalar, dirty ile isaretler. */
static void on_article_done(const char *text, esp_err_t result, void *ctx) {
    (void)ctx;
    xSemaphoreTake(s_news_mutex, portMAX_DELAY);
    s_app.news_body_loading = false;
    if (result == ESP_OK && text && text[0]) {
        snprintf(s_app.news_body, sizeof(s_app.news_body), "%s", text);
        s_app.news_body_idx = s_article_for_idx;
        s_app.news_body_feed = s_article_for_feed;
    }
    s_app.news_dirty = true;
    xSemaphoreGive(s_news_mutex);
}

static void on_news_done(const oguz_rss_parser_t *feed, esp_err_t result, void *ctx) {
    (void)ctx;
    /* Network jobs are exclusive, so only one pending feed exists at a time.
     * The mutex, not a critical section, covers the 5 KiB copy. */
    if (!s_news_mutex) return;
    xSemaphoreTake(s_news_mutex, portMAX_DELAY);
    if (feed && result == ESP_OK) {
        s_pending_news_storage = *feed;
        s_pending_news_valid = true;
    } else {
        s_pending_news_valid = false;
    }
    s_news_result = result;
    s_news_ready = true;
    xSemaphoreGive(s_news_mutex);
}

static void on_net_message(const char *message, void *ctx) {
    (void)ctx;
    if (!s_events || !message) return;
    ui_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = EV_STATUS;
    copy_str(ev.status, sizeof(ev.status), message);
    (void)xQueueSend(s_events, &ev, 0);
}

static void process_event(const ui_event_t *ev) {
    switch (ev->type) {
        case EV_KEY:
            process_key(&ev->key);
            break;
        case EV_STATUS: {
            show_toast(ev->status);
            s_app.ap_count = (uint8_t)oguz_net_get_aps(s_app.aps, OGUZ_NET_MAX_APS);
            sync_list_count();
            refresh_chrome();
            refresh_live();
            break;
        }
        case EV_NEWS_DONE:
            s_app.news_loading=false;
            if (ev->result == ESP_OK) {
                bool valid=false;
                xSemaphoreTake(s_news_mutex, portMAX_DELAY);
                valid=s_pending_news_valid;
                if (valid) memcpy(&s_app.news,&s_pending_news_storage,sizeof(s_app.news));
                s_pending_news_valid=false;
                xSemaphoreGive(s_news_mutex);
                show_toast("Haber başlıkları güncellendi");
                s_app.news_from_cache = false;
                (void)oguz_storage_news_cache_save(&s_app.news, s_app.prefs.last_news_feed);
            } else {
                char failure[128];
                oguz_net_status_t nst; oguz_net_get_status(&nst);
                if (nst.message[0] && strncmp(nst.message, "RSS", 3) == 0)
                    snprintf(failure,sizeof(failure),"RSS alinamadi: %s", nst.message);
                else
                    snprintf(failure,sizeof(failure),"RSS alınamadı: %s",esp_err_to_name(ev->result));
                show_toast(failure);
            }
            oguz_session_end(OGUZ_SESSION_NEWS);
            sync_list_count();
            if (s_app.shell.page==OGUZ_SHELL_NEWS) {
                s_app.shell.cursor=0; s_app.shell.scroll=0;
                s_app.shell.view=OGUZ_VIEW_ROOT; rebuild_screen();
            }
            refresh_live();
            refresh_chrome();
            break;
        case EV_REFRESH_LISTS:
            refresh_sd_lists();
            refresh_live();
            break;
    }
}

/* --------------------------------------------------------------------------
 * UI task
 * -------------------------------------------------------------------------- */
/* rc59: boot-loop korumasi. Her acilista NVS sayaci artar; UI 20 sn saglam
 * kalirsa sifirlanir. Uc ust uste erken cokmede guvenli acilis devreye girer:
 * animasyonlar ve agir periyodik isler kapanir, cihaz kullanilabilir kalir. */
static void boot_guard_begin(void) {
    nvs_handle_t h;
    if (nvs_open("oguzboot", NVS_READWRITE, &h) != ESP_OK) return;
    uint8_t n = 0;
    (void)nvs_get_u8(h, "n", &n);
    if (n >= 3u) {
        s_safe_boot = true;
        ESP_LOGW(TAG, "rc59: guvenli acilis (boot sayaci=%u)", (unsigned)n);
    } else {
        (void)nvs_set_u8(h, "n", (uint8_t)(n + 1u));
        (void)nvs_commit(h);
    }
    nvs_close(h);
    s_ui_start_ms = now_ms();
}
static void boot_guard_clear(void) {
    nvs_handle_t h;
    if (nvs_open("oguzboot", NVS_READWRITE, &h) != ESP_OK) return;
    (void)nvs_set_u8(h, "n", 0u);
    (void)nvs_commit(h);
    nvs_close(h);
}

static void lvgl_task(void *arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1800)); /* retain PC splash during codec init + startup melody */
    int64_t last_chrome = 0, last_live = 0;
    ESP_LOGI(TAG,"BOOT before home heap=%u largest=%u",(unsigned)esp_get_free_heap_size(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    full_repaint();
    lv_refr_now(s_disp);
    ESP_LOGI(TAG,"BOOT after home heap=%u largest=%u",(unsigned)esp_get_free_heap_size(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    ESP_LOGI(TAG,"BOOT: first UI frame sent, stack margin=%u",(unsigned)uxTaskGetStackHighWaterMark(NULL));
    /* rc72: SD mount ertelendi; refresh_sd_lists ilk SD'li gorunumde cagrilir. */
    const esp_err_t net_err=net_init_hook();
    ESP_LOGI(TAG,"BOOT after net init heap=%u largest=%u",(unsigned)esp_get_free_heap_size(),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    if (net_err!=ESP_OK) {
        ESP_LOGE(TAG,"Network init failed without killing display: %s",esp_err_to_name(net_err));
        show_toast("Ağ hazırlanamadı; yerel menü açık");
    }

    for (;;) {
        ui_event_t ev;
        bool structural = false;
        if (s_help_clicked) {
            s_help_clicked = false;
            if (s_app.shell.view != OGUZ_VIEW_CONTEXT_HELP
                && s_app.shell.view != OGUZ_VIEW_NOTE_EDIT
                && s_app.shell.view != OGUZ_VIEW_WIFI_PASS) {
                open_context_help();
                structural = true;
            }
        }
        xSemaphoreTake(s_news_mutex, portMAX_DELAY);
        bool ready=s_news_ready; esp_err_t news_result=s_news_result; s_news_ready=false;
        /* rc55: ceviri/hava callback'i dirty isaretler; burada tuketilir */
        if (s_app.tr_dirty) {
            s_app.tr_dirty = false;
            if (s_app.shell.view == OGUZ_VIEW_TRANSLATE) {
                xSemaphoreGive(s_news_mutex);
                if (w.article) lv_obj_scroll_to_y(w.article, 0, LV_ANIM_OFF);
                refresh_translate();
                structural = true;
                xSemaphoreTake(s_news_mutex, portMAX_DELAY);
            }
        }
        if (s_app.wx_dirty) {
            s_app.wx_dirty = false;
            if (s_app.shell.view == OGUZ_VIEW_WEATHER) {
                xSemaphoreGive(s_news_mutex);
                refresh_weather();
                structural = true;
                xSemaphoreTake(s_news_mutex, portMAX_DELAY);
            }
        }
        if (s_app.news_dirty) {
            s_app.news_dirty = false;
            if (s_app.shell.view == OGUZ_VIEW_NEWS_ITEM) {
                xSemaphoreGive(s_news_mutex);
                rebuild_screen();
                structural = true;
                xSemaphoreTake(s_news_mutex, portMAX_DELAY);
            }
        }
        xSemaphoreGive(s_news_mutex);
        if (ready) {
            memset(&ev,0,sizeof(ev)); ev.type=EV_NEWS_DONE; ev.result=news_result;
            process_event(&ev); structural=true;
        }
        for (unsigned i = 0; i < 8 && xQueueReceive(s_events, &ev, 0) == pdTRUE; ++i) {
            process_event(&ev);
            structural = true;
        }

        const int64_t ms = now_ms();
        /* rc59: 20 sn saglam UI sonrasi boot sayacini sifirla; guvenli acilis bir kez bildirilir */
        if (!s_boot_cleared && ms - s_ui_start_ms > 20000) { s_boot_cleared = true; boot_guard_clear(); }
        if (s_safe_boot && !s_boot_cleared && ms - s_ui_start_ms > 2000) {
            static bool safe_noted = false;
            if (!safe_noted) { safe_noted = true; show_toast("Guvenli acilis: animasyonlar kapali"); }
        }
        /* rc56: ag mesgulken (orn. saat senkronu) baslatilamayan haber
         * cekmesini sessizce dusurme; 4 sn arayla kendiliginden dene. */
        if (!s_safe_boot && s_news_retry_at_ms && ms >= s_news_retry_at_ms) { /* rc59: guvenli acilista otomatik cekme yok */
            s_news_retry_at_ms = 0;
            if (s_app.shell.page == OGUZ_SHELL_NEWS && !s_app.news_loading) {
                oguz_net_status_t nst; oguz_net_get_status(&nst);
                if (nst.wifi == OGUZ_WIFI_CONNECTED && nst.job == OGUZ_NET_JOB_NONE
                    && session_gate(OGUZ_SESSION_NEWS)
                    && oguz_net_fetch_news_source(s_app.prefs.last_news_feed) == ESP_OK) {
                    s_app.news_loading = true;
                    show_toast("Haber yenileniyor...");
                } else if (nst.wifi == OGUZ_WIFI_CONNECTED) {
                    s_news_retry_at_ms = ms + 4000;
                }
            }
        }
        /* rc84: FM tarama — 800 ms'de bir sonraki istasyona atla */
        if (s_fm_scan && s_app.shell.page == OGUZ_SHELL_RADIO && s_app.shell.view == OGUZ_VIEW_ROOT
            && ms - s_fm_scan_last_ms >= 800) {
            s_fm_scan_last_ms = ms;
            const int nf = fm_seek_freq(1);
            s_fm_freq10 = (int16_t)nf;
            if (nf == s_fm_scan_from) {
                s_fm_scan = false;
                show_toast("Tarama bitti");
            }
            if (w.canvas) lv_obj_invalidate(w.canvas);
        }
        if(s_pending_station>=0){
            if(s_app.shell.page!=OGUZ_SHELL_RADIO || s_pending_station>=s_app.radio_count || ms>s_station_deadline){
                s_pending_station=-1;show_toast("İstasyon geçişi iptal edildi");
            }else{
                oguz_net_status_t net;oguz_net_get_status(&net);
                if(net.job==OGUZ_NET_JOB_NONE){
                    const int index=s_pending_station;
                    const oguz_m3u_entry_t *st=radio_station_at((unsigned)index);
                    const oguz_radio_preset_t *pr=oguz_radio_entry((unsigned)index);
                    esp_err_t result=oguz_net_play_radio_ex(st->url,st->name, pr ? pr->codec : 0);
                    if(result==ESP_OK){
                        s_pending_station=-1;s_app.shell.cursor=index+2;
                        copy_str(s_app.media_path,sizeof(s_app.media_path),st->name);
                        s_app.prefs.last_radio_station=index;mark_prefs_dirty();
                    }
                }
            }
        }

        if (s_app.prefs_dirty && ms - s_app.prefs_dirty_since_ms >= PREF_FLUSH_MS) flush_prefs_now();
        oguz_power_idle_tick();
        reap_sessions();

        /* rc72: SD otomatik/bosta baglanmaz (37 KiB kalinti boot heap'ini
         * yiyor); kart ilk SD'li gorunum acilisinda rebuild_screen kancasindan
         * baglanir. */

        /* Stopwatch / player / recorder live text updates (10 Hz). */
        if (ms - last_live >= 100) {
            last_live = ms;
            const oguz_shell_view_t v = s_app.shell.view;
            if (v == OGUZ_VIEW_PLAYER || v == OGUZ_VIEW_RECORDER || v == OGUZ_VIEW_STOPWATCH
                || v == OGUZ_VIEW_NOTE_EDIT || v == OGUZ_VIEW_WIFI_PASS
                || (v == OGUZ_VIEW_ROOT && s_app.shell.page == OGUZ_SHELL_RADIO)) { /* rc78 TV 10 Hz */
                refresh_live();
            }
            if (!s_safe_boot && v == OGUZ_VIEW_WEATHER && w.canvas) lv_obj_invalidate(w.canvas); /* rc57/rc59: simge animasyonu */
        }

        /* rc58: karusel kaymasi surerken akista tazele (lv_anim yok) */
        if (s_app.shell.view == OGUZ_VIEW_GAMES_V3 && s_v3_active_game < 0
            && s_app.game_from >= 0 && w.canvas) {
            lv_obj_invalidate(w.canvas);
        }
        /* rc58/rc61: harita zoom interpolasyonu + rozet/panel sure dolumu */
        if (s_app.shell.view == OGUZ_VIEW_MAP) {
            bool map_inv = map_zoom_tick();
            const int64_t mnow = now_ms();
            if (s_map_info_on && mnow >= s_map_info_until) { s_map_info_on = false; map_inv = true; }
            if (s_map_badge[0] && mnow >= s_map_badge_until) {
                s_map_badge[0] = '\0'; s_map_badge_region = -1; map_inv = true;
            } else if (s_map_badge[0] && mnow - s_map_badge_inv_ms >= 120) {
                s_map_badge_inv_ms = mnow; map_inv = true;
            }
            if (map_inv && w.canvas) lv_obj_invalidate(w.canvas);
        }
        if (s_app.shell.view == OGUZ_VIEW_GAMES_V3 && s_v3_active_game >= 0) {
            if (s_v3_active_game == OGUZ_V3_GAME_DINO && ms - s_v3_last_tick >= 33) { /* rc84 */
                s_v3_last_tick = ms;
                oguz_dino_t *g = &s_v3_u.dino;
                const uint8_t hm = arcade_held_mask();
                if (arcade_edge(oguz_input_char_down('p') || oguz_input_char_down('P'), &s_arc_prev_p)) g->paused = !g->paused;
                if (arcade_edge((hm & OGUZ_ARC_IN_ACT) != 0u, &s_arc_prev_act)) oguz_dino_input(g, OGUZ_SHELL_KEY_ENTER);
                oguz_dino_step(g, 0.033f, hm);
                v3_sfx_drain();
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_FLAP && ms - s_v3_last_tick >= 33) { /* rc84 */
                s_v3_last_tick = ms;
                oguz_flap_t *g = &s_v3_u.flap;
                const uint8_t hm = arcade_held_mask();
                if (arcade_edge(oguz_input_char_down('p') || oguz_input_char_down('P'), &s_arc_prev_p)) g->paused = !g->paused;
                if (arcade_edge((hm & OGUZ_ARC_IN_ACT) != 0u, &s_arc_prev_act)) oguz_flap_input(g, OGUZ_SHELL_KEY_ENTER);
                oguz_flap_step(g, 0.033f, hm);
                v3_sfx_drain();
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_BREAKOUT && ms - s_v3_last_tick >= 33) { /* rc84 */
                s_v3_last_tick = ms;
                oguz_breakout_t *g = &s_v3_u.brk;
                const uint8_t hm = arcade_held_mask();
                if (arcade_edge(oguz_input_char_down('p') || oguz_input_char_down('P'), &s_arc_prev_p)) g->paused = !g->paused;
                if (arcade_edge((hm & OGUZ_ARC_IN_ACT) != 0u, &s_arc_prev_act)) oguz_breakout_input(g, OGUZ_SHELL_KEY_ENTER);
                oguz_breakout_step(g, 0.033f, hm);
                v3_sfx_drain();
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_MAZE && ms - s_v3_last_tick >= 33) { /* rc84 */
                s_v3_last_tick = ms;
                oguz_maze_t *g = &s_v3_u.maze;
                const uint8_t hm = arcade_held_mask();
                if (arcade_edge(oguz_input_char_down('p') || oguz_input_char_down('P'), &s_arc_prev_p)) g->paused = !g->paused;
                oguz_maze_step(g, 0.033f, hm);
                v3_sfx_drain();
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_STACK && ms - s_v3_last_tick >= 33) { /* rc84 */
                s_v3_last_tick = ms;
                oguz_stack_t *g = &s_v3_u.stack;
                const uint8_t hm = arcade_held_mask();
                if (arcade_edge(oguz_input_char_down('p') || oguz_input_char_down('P'), &s_arc_prev_p)) g->paused = !g->paused;
                const bool drop = arcade_edge((hm & OGUZ_ARC_IN_ACT) != 0u, &s_arc_prev_act)
                                 || arcade_edge((hm & OGUZ_ARC_IN_ALT) != 0u, &s_arc_prev_alt);
                if (drop) oguz_stack_input(g, OGUZ_SHELL_KEY_ENTER);
                oguz_stack_step(g, 0.033f, hm);
                v3_sfx_drain();
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_SNAKE && ms - s_v3_last_tick >= 33) { /* rc84 */
                s_v3_last_tick = ms;
                oguz_snake_t *g = &s_v3_u.snake;
                const uint8_t hm = arcade_held_mask();
                if (arcade_edge(oguz_input_char_down('p') || oguz_input_char_down('P'), &s_arc_prev_p)) g->paused = !g->paused;
                if (arcade_edge((hm & OGUZ_ARC_IN_ACT) != 0u, &s_arc_prev_act)) oguz_snake_input(g, OGUZ_SHELL_KEY_ENTER);
                if (hm & OGUZ_ARC_IN_LEFT) oguz_snake_input(g, OGUZ_SHELL_KEY_LEFT);
                else if (hm & OGUZ_ARC_IN_RIGHT) oguz_snake_input(g, OGUZ_SHELL_KEY_RIGHT);
                else if (hm & OGUZ_ARC_IN_UP) oguz_snake_input(g, OGUZ_SHELL_KEY_UP);
                else if (hm & OGUZ_ARC_IN_DOWN) oguz_snake_input(g, OGUZ_SHELL_KEY_DOWN);
                oguz_snake_step(g, 0.033f, hm);
                v3_sfx_drain();
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_PACMAN && !s_v3_pac.over && !s_v3_pac.won && ms - s_v3_last_tick >= 240) {
                s_v3_last_tick = ms;
                oguz_pacman_step(&s_v3_pac);
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_DOOM && ms - s_v3_last_tick >= 33) {
                s_v3_last_tick = ms;
                oguz_doom_step(&s_v3_u.doom);
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_PINBALL && !s_v3_u.pin.over && ms - s_v3_last_tick >= 33) {
                s_v3_last_tick = ms;
                if (s_v3_u.pin.charging && ms - s_pin_enter_ms > 200) oguz_pinball_release(&s_v3_u.pin);
                oguz_pinball_step(&s_v3_u.pin, 0.033f);
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_ANGRY_BIRDS && !s_v3_u.angry.over && !s_v3_u.angry.won && ms - s_v3_last_tick >= 33) {
                s_v3_last_tick = ms;
                oguz_angry_step(&s_v3_u.angry, 0.033f);
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_RACE && !s_v3_u.race.over && ms - s_v3_last_tick >= 33) {
                s_v3_last_tick = ms;
                oguz_race_step(&s_v3_u.race, 0.033f);
                if (w.canvas) lv_obj_invalidate(w.canvas);
            } else if (s_v3_active_game == OGUZ_V3_GAME_OKEY) {
                /* rc78: 3 bot sirayla oynar + oyuncuya 20 sn tur sayaci */
                oguz_okey_t *ok = &s_v3_u.okey;
                if (ok->turn_player == 0u && s_okey_prev_turn != 0u) s_okey_turn_start_ms = ms;
                if (ok->turn_player != 0u && ok->winner == 0u && !ok->won && ms - s_okey_last_bot_ms >= 750) {
                    s_okey_last_bot_ms = ms;
                    oguz_okey_bot_turn(ok);
                    v3_sfx_drain();
                    if (w.canvas) lv_obj_invalidate(w.canvas);
                }
                if (ok->turn_player == 0u && ok->winner == 0u && !ok->won && ms - s_okey_turn_start_ms >= 20000) {
                    oguz_okey_auto_play(ok);
                    s_okey_turn_start_ms = ms;
                    v3_sfx_drain();
                    if (w.canvas) lv_obj_invalidate(w.canvas);
                }
                s_okey_prev_turn = ok->turn_player;
            } else if (s_v3_active_game == OGUZ_V3_GAME_UNO) {
                /* rc78: botlar sirayla + insana 20 sn tur sayaci */
                oguz_uno_t *un = &s_v3_u.uno;
                if (un->state == OGUZ_UNO_ST_PLAY || un->state == OGUZ_UNO_ST_PICK_COLOR) {
                    if (un->current != s_uno_last_current || un->state != s_uno_last_state) {
                        s_uno_last_current = un->current;
                        s_uno_last_state = un->state;
                        s_uno_deadline_ms = ms + 20000;
                    }
                    if (!oguz_uno_is_human(un, un->current)) {
                        if (ms - s_uno_last_bot_ms >= 750) {
                            s_uno_last_bot_ms = ms;
                            oguz_uno_bot_turn(un);
                            v3_sfx_drain();
                            if (w.canvas) lv_obj_invalidate(w.canvas);
                        }
                    } else if (un->state == OGUZ_UNO_ST_PLAY && ms >= s_uno_deadline_ms && s_uno_deadline_ms > 0) {
                        oguz_uno_auto_play(un);
                        s_uno_deadline_ms = ms + 20000;
                        v3_sfx_drain();
                        if (w.canvas) lv_obj_invalidate(w.canvas);
                    }
                }
            } else if (s_v3_active_game == OGUZ_V3_GAME_BLOK) {
                /* rc78: basili tus zamanlari + FN kos / CTRL comel (modifiers) */
                oguz_blok_t *bk = &s_v3_u.blok;
                if (s_blok_load_pending != 0u) { /* rc79: bekleyen dunya kurulumu */
                    blok_load_perform();
                    s_blok_load_pending = 0u;
                    if (w.canvas) lv_obj_invalidate(w.canvas);
                }
                if (bk->mode == OGUZ_BLOK_MODE_PLAY && !bk->dead && ms - s_blok_last_tick >= 50) {
                    s_blok_last_tick = ms;
                    uint32_t mask = 0;
                    for (int b = 0; b < 11; ++b)
                        if (s_blok_key_ms[b] != 0 && ms - s_blok_key_ms[b] < 220) mask |= (1u << (unsigned)b);
                    const uint8_t mods = oguz_input_modifiers();
                    if ((mods & OGUZ_MOD_FN) != 0u) mask |= OGUZ_BLOK_IN_RUN;
                    if ((mods & OGUZ_MOD_CTRL) != 0u) mask |= OGUZ_BLOK_IN_SNEAK;
                    oguz_blok_step(bk, 0.05f, mask);
                    v3_sfx_drain();
                    if (w.canvas) lv_obj_invalidate(w.canvas);
                }
            }
            v3_sfx_drain();
            if ((s_v3_active_game == OGUZ_V3_GAME_OKEY || s_v3_active_game == OGUZ_V3_GAME_UNO ||
                 s_v3_active_game == OGUZ_V3_GAME_SOLITAIRE) && ms - s_timer_inv_ms >= 200) {
                s_timer_inv_ms = ms;
                if (w.canvas) lv_obj_invalidate(w.canvas);
            }
        }

        if (s_app.shell.page == OGUZ_SHELL_HOME
            && ms - s_last_input_ms >= (int64_t)s_app.prefs.idle_timeout_seconds * 1000) {
            if (!s_idle_overlay) {
                s_idle_overlay = box(lv_layer_top(), 0, 0, 240, 135, pal()->bg, pal()->bg, 0, 0);
                s_idle_clock = label(s_idle_overlay, 15, 42, 210, "", pal()->accent);
                label(s_idle_overlay, 15, 90, 210, "Devam etmek için bir tuş", pal()->muted);
            }
            time_t t = time(NULL); struct tm tmv; localtime_r(&t, &tmv);
            char clock_text[48];
            if (tmv.tm_year >= 124) strftime(clock_text, sizeof(clock_text), "%d.%m.%Y   %H:%M:%S", &tmv);
            else copy_str(clock_text, sizeof(clock_text), "Saat için NTP ile eşitleyin");
            set_label(s_idle_clock, clock_text);
        }
        if (ms - last_chrome >= 1000 || structural) {
            last_chrome = ms;
            if (!s_safe_boot && (s_app.shell.view == OGUZ_VIEW_WIFI_LIST || (s_app.shell.page == OGUZ_SHELL_SETTINGS && s_app.shell.view == OGUZ_VIEW_ROOT))) { /* rc59 */
                s_app.ap_count = (uint8_t)oguz_net_get_aps(s_app.aps, OGUZ_NET_MAX_APS);
                refresh_list();
            }
            refresh_chrome();
        }

        lv_timer_handler();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

/* --------------------------------------------------------------------------
 * Public API
 * -------------------------------------------------------------------------- */
static esp_err_t net_init_hook(void) {
    oguz_net_set_translate_cb(on_translate_done);
    oguz_net_set_weather_cb(on_weather_done);
    oguz_net_set_article_cb(on_article_done); /* rc57 */
    return oguz_net_init(on_news_done, on_net_message, NULL);
}

esp_err_t oguz_lvgl_init(const oguz_preferences_t *preferences) {
    memset(&s_app, 0, sizeof(s_app));
    boot_guard_begin(); /* rc59: NVS boot sayaci + guvenli acilis karari */
    /* rc54: ceviri/hava metin tamponlari */
    static char s_tr_storage[192];
    static char s_wx_storage[64];
    oguz_textbuf_init(&s_app.tr_buf, s_tr_storage, sizeof(s_tr_storage));
    oguz_textbuf_init(&s_app.wx_buf, s_wx_storage, sizeof(s_wx_storage));
    oguz_preferences_defaults(&s_app.prefs);
    if (preferences) s_app.prefs = *preferences;
    if (s_app.prefs.last_news_feed >= OGUZ_NEWS_SOURCES) s_app.prefs.last_news_feed=0;
    oguz_shell_init(&s_app.shell, s_app.prefs.theme);
    s_app.map_lon = 28; s_app.map_lat = 34; /* rc56: kure Turkiye merkezli acilsin */
    s_app.tr_src_idx = tr_lang_index("tr"); /* rc63: ceviri varsayilanlari */
    s_app.tr_dst_idx = tr_lang_index("en");
    s_app.tr_focus_dst = false;
    s_app.wx_source_tag = 255u;
    /* rc84: gorev anlik merkez kullanir (s_app.map_lon/lat) */
    s_app.map_r = 36; s_app.news_body_idx = -1; s_app.game_from = -1; s_app.game_dir = 1;
    snprintf(s_app.files_dir, sizeof(s_app.files_dir), "%s", OGUZ_SD_MOUNT_POINT);
    oguz_session_register_stop(OGUZ_SESSION_MEDIA, stop_media_session);
    oguz_session_register_stop(OGUZ_SESSION_RADIO, stop_radio_session);
    oguz_session_register_stop(OGUZ_SESSION_RECORDER, stop_record_session);
    oguz_session_register_stop(OGUZ_SESSION_KOPRU, stop_kopru_session);
    oguz_session_register_stop(OGUZ_SESSION_GAME, stop_game_session);
    s_app.shell.idle_timeout_seconds = s_app.prefs.idle_timeout_seconds;
    oguz_power_set_idle_timeout(s_app.prefs.idle_timeout_seconds);
    s_last_input_ms = now_ms();
    s_app.shell.brightness = s_app.prefs.brightness;
    s_app.shell.volume = s_app.prefs.volume;
    s_app.shell.key_sound = true;
    s_app.prefs.key_sound = true;
    oguz_textbuf_init(&s_app.pass_buf, s_pass_storage, sizeof(s_pass_storage));
    oguz_textbuf_init(&s_app.note_buf, s_note_storage, sizeof(s_note_storage));
    oguz_bt_notify_init(bt_notify_tone_cb, NULL);

    esp_err_t err=oguz_lcd_init();
    if(err!=ESP_OK)return err;

    lv_init();
    s_disp = lv_display_create(OGUZ_LCD_WIDTH, OGUZ_LCD_HEIGHT);
    if (!s_disp) return ESP_ERR_NO_MEM;
    /* Flush is synchronous polling, so one partial buffer is enough; the
     * second 3.8 KiB buffer only took heap away from TLS on the no-PSRAM board. */
    uint16_t *b1 = heap_caps_malloc(DRAW_PIXELS * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!b1) return ESP_ERR_NO_MEM;
    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(s_disp, b1, NULL, DRAW_PIXELS * sizeof(uint16_t), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_disp, flush_cb);

    s_events = xQueueCreate(UI_QUEUE_LEN, sizeof(ui_event_t));
    if (!s_events) return ESP_ERR_NO_MEM;
    s_news_mutex = xSemaphoreCreateMutex();
    if (!s_news_mutex) return ESP_ERR_NO_MEM;
    /* Raw color bars prove LCD/backlight setup before any SD/network/audio work.
     * They are replaced by the first home frame once the UI task starts. */
    for (int y=0;y<OGUZ_LCD_HEIGHT;y+=DRAW_LINES) {

        int lines=OGUZ_LCD_HEIGHT-y<DRAW_LINES?OGUZ_LCD_HEIGHT-y:DRAW_LINES;
        for(int i=0;i<OGUZ_LCD_WIDTH*lines;++i){uint32_t c=oguz_boot_pixel(i%240,y+i/240);
            uint16_t v=(uint16_t)(((c>>19)&31)<<11|((c>>10)&63)<<5|((c>>3)&31));b1[i]=(uint16_t)((v>>8)|(v<<8));}
        if ((err=lcd_draw_sync(0,y,OGUZ_LCD_WIDTH,y+lines,b1))!=ESP_OK) return err;
    }
    if ((err=oguz_lcd_enable())!=ESP_OK) return err;
    ESP_LOGI(TAG,"BOOT: pixel-art PC branding sent; SPI3 20MHz mode3 MADCTL 0x60 gap40/53");

    const esp_timer_create_args_t timer_cfg = {.callback = tick_cb, .name = "oguz_lvgl_tick"};
    esp_timer_handle_t timer = NULL;
    if ((err = esp_timer_create(&timer_cfg, &timer)) != ESP_OK
        || (err = esp_timer_start_periodic(timer, 2000)) != ESP_OK) return err;
    oguz_power_set_brightness(s_app.prefs.brightness);

    if (xTaskCreatePinnedToCore(lvgl_task, "oguz_lvgl", 12288, NULL, 5, NULL, 1) != pdPASS) return ESP_ERR_NO_MEM; /* rc60: 12K (heap dengesi; 8K orijinalin ustunde) */
    ESP_LOGI(TAG, "LVGL shell: reconstructed rc19 Bruce SPI HAL, polling flush, 12KiB UI stack");
    return ESP_OK;
}

void oguz_lvgl_show_boot_status(const char *status) {
    if (!s_events) return;
    ui_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = EV_STATUS;
    copy_str(ev.status, sizeof(ev.status), status);
    (void)xQueueSend(s_events, &ev, 0);
}

void oguz_lvgl_handle_input(const oguz_key_output_t *event, void *context) {
    (void)context;
    if (!s_events || !event) return;
    ui_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = EV_KEY;
    ev.key = *event;
    if (xQueueSend(s_events, &ev, 0) != pdTRUE) {
        ESP_LOGW(TAG, "UI event queue full; key dropped safely");
    }
}

bool oguz_lvgl_text_mode_query(void *context) {
    (void)context;
    return s_app.shell.view == OGUZ_VIEW_CALC || s_app.shell.view == OGUZ_VIEW_WIFI_PASS || s_app.shell.view == OGUZ_VIEW_NOTE_EDIT || s_app.shell.view == OGUZ_VIEW_TRANSLATE || s_app.shell.view == OGUZ_VIEW_WEATHER || s_app.shell.view == OGUZ_VIEW_MAP;
}

