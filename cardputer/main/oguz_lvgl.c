#include "oguz_lvgl.h"
#include "oguz_board.h"
#include "oguz_cardputer_adv.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lvgl.h"

#define OGUZ_DRAW_LINES 30
#define OGUZ_DRAW_PIXELS (OGUZ_LCD_WIDTH * OGUZ_DRAW_LINES)
#define OGUZ_UI_EVENT_QUEUE_LENGTH 8
#define OGUZ_STATUS_TEXT_LENGTH 40

static const char *TAG = "oguz_lvgl";
static lv_display_t *display;
static esp_lcd_panel_handle_t panel;
static QueueHandle_t ui_events;
static oguz_shell_state_t shell_state;
static oguz_preferences_t shell_preferences;
static char status_text[OGUZ_STATUS_TEXT_LENGTH] = "HAZIRLANIYOR";

typedef enum {
    OGUZ_UI_EVENT_KEY = 0,
    OGUZ_UI_EVENT_STATUS,
} oguz_ui_event_type_t;

typedef struct {
    oguz_ui_event_type_t type;
    oguz_shell_key_t key;
    char status[OGUZ_STATUS_TEXT_LENGTH];
} oguz_ui_event_t;

typedef struct {
    uint32_t background;
    uint32_t panel;
    uint32_t border;
    uint32_t accent;
    uint32_t text;
    uint32_t muted;
} oguz_palette_t;

static const oguz_palette_t NIGHT = {
    .background = 0x102235, .panel = 0x203850, .border = 0xd8b45d,
    .accent = 0xffe5a2, .text = 0xeef4f5, .muted = 0x9cc6d8,
};
static const oguz_palette_t PARCHMENT = {
    .background = 0xf3e9ce, .panel = 0xe2d0a5, .border = 0x72522e,
    .accent = 0x613d1f, .text = 0x263744, .muted = 0x536675,
};

static const oguz_palette_t *palette(void) {
    return shell_state.theme == OGUZ_THEME_PARCHMENT ? &PARCHMENT : &NIGHT;
}

static bool on_color_trans_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *data, void *context) {
    (void)io;
    (void)data;
    lv_display_flush_ready((lv_display_t *)context);
    return false;
}

static void flush_display(lv_display_t *lv_display, const lv_area_t *area, uint8_t *pixels) {
    esp_err_t result = esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1,
                                                   area->x2 + 1, area->y2 + 1, pixels);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "LCD flush failed: %s", esp_err_to_name(result));
        lv_display_flush_ready(lv_display);
    }
}

static void lvgl_tick(void *context) {
    (void)context;
    lv_tick_inc(2);
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, uint32_t color) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, LV_PART_MAIN);
    return label;
}

static void make_top_bar(lv_obj_t *screen, const oguz_palette_t *colors) {
    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_set_size(bar, OGUZ_LCD_WIDTH, 16);
    lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(colors->panel), LV_PART_MAIN);
    lv_obj_set_style_pad_hor(bar, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(bar, 1, LV_PART_MAIN);
    char line[OGUZ_STATUS_TEXT_LENGTH + 16];
    snprintf(line, sizeof(line), "OĞUZ CEP · %s", status_text);
    lv_obj_t *status = make_label(bar, line, colors->accent);
    lv_obj_align(status, LV_ALIGN_LEFT_MID, 0, 0);
}

static void make_home(lv_obj_t *screen, const oguz_palette_t *colors) {
    const uint8_t selected = shell_state.home_selection;
    lv_obj_t *heading = make_label(screen, oguz_shell_page_title(&shell_state), colors->accent);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 8, 21);
    char position[24];
    snprintf(position, sizeof(position), "ANA EKRAN  %u/%u", (unsigned int)selected + 1U,
             (unsigned int)OGUZ_SHELL_HOME_ITEM_COUNT);
    lv_obj_t *count = make_label(screen, position, colors->muted);
    lv_obj_align(count, LV_ALIGN_TOP_RIGHT, -8, 23);

    lv_obj_t *card = lv_obj_create(screen);
    lv_obj_set_size(card, 220, 61);
    lv_obj_set_style_radius(card, 5, LV_PART_MAIN);
    lv_obj_set_style_bg_color(card, lv_color_hex(colors->panel), LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(colors->border), LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 6, LV_PART_MAIN);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 45);
    lv_obj_t *item = make_label(card, oguz_shell_home_item(selected), colors->accent);
    lv_obj_align(item, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *detail = make_label(card, oguz_shell_home_detail(selected), colors->text);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(detail, 202);
    lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    const uint8_t previous = (selected + OGUZ_SHELL_HOME_ITEM_COUNT - 1U) % OGUZ_SHELL_HOME_ITEM_COUNT;
    const uint8_t next = (selected + 1U) % OGUZ_SHELL_HOME_ITEM_COUNT;
    char navigation[60];
    snprintf(navigation, sizeof(navigation), "< %s     %s >", oguz_shell_home_item(previous),
             oguz_shell_home_item(next));
    lv_obj_t *nearby = make_label(screen, navigation, colors->muted);
    lv_obj_align(nearby, LV_ALIGN_TOP_MID, 0, 110);
}

static void make_page(lv_obj_t *screen, const oguz_palette_t *colors) {
    lv_obj_t *heading = make_label(screen, oguz_shell_page_title(&shell_state), colors->accent);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 8, 22);
    lv_obj_t *panel_object = lv_obj_create(screen);
    lv_obj_set_size(panel_object, 220, 68);
    lv_obj_set_style_radius(panel_object, 5, LV_PART_MAIN);
    lv_obj_set_style_bg_color(panel_object, lv_color_hex(colors->panel), LV_PART_MAIN);
    lv_obj_set_style_border_color(panel_object, lv_color_hex(colors->border), LV_PART_MAIN);
    lv_obj_set_style_border_width(panel_object, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(panel_object, 7, LV_PART_MAIN);
    lv_obj_align(panel_object, LV_ALIGN_TOP_MID, 0, 45);
    lv_obj_t *detail = make_label(panel_object, oguz_shell_page_detail(&shell_state), colors->text);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(detail, 203);
    lv_obj_align(detail, LV_ALIGN_TOP_LEFT, 0, 0);
}

static void create_retro_shell(void) {
    const oguz_palette_t *colors = palette();
    lv_obj_t *screen = lv_screen_active();
    lv_obj_clean(screen);
    lv_obj_set_style_bg_color(screen, lv_color_hex(colors->background), LV_PART_MAIN);
    lv_obj_set_style_text_color(screen, lv_color_hex(colors->text), LV_PART_MAIN);
    make_top_bar(screen, colors);
    if (shell_state.page == OGUZ_SHELL_HOME) make_home(screen, colors);
    else make_page(screen, colors);

    const char *hint = shell_state.page == OGUZ_SHELL_HOME
                       ? "FN+oklar: gez · ENTER: ac"
                       : "FN+ESC: geri · AYAR: tema";
    lv_obj_t *footer = make_label(screen, hint, colors->muted);
    lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, -2);
}

static void copy_status(char *destination, const char *source) {
    if (!destination) return;
    if (!source || !source[0]) source = "DURUM BİLİNMİYOR";
    snprintf(destination, OGUZ_STATUS_TEXT_LENGTH, "%s", source);
}

static void process_event(const oguz_ui_event_t *event) {
    if (!event) return;
    if (event->type == OGUZ_UI_EVENT_STATUS) {
        copy_status(status_text, event->status);
        create_retro_shell();
        return;
    }
    const oguz_shell_theme_t before = shell_state.theme;
    if (!oguz_shell_handle_key(&shell_state, event->key)) return;
    if (shell_state.theme != before) {
        shell_preferences.theme = shell_state.theme;
        const esp_err_t result = oguz_preferences_save(&shell_preferences);
        copy_status(status_text, result == ESP_OK ? "TEMA KAYDEDİLDİ" : "TEMA NVS YAZILAMADI");
    }
    create_retro_shell();
}

static void lvgl_task(void *context) {
    (void)context;
    while (true) {
        oguz_ui_event_t event;
        while (xQueueReceive(ui_events, &event, 0) == pdTRUE) process_event(&event);
        lv_timer_handler();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

esp_err_t oguz_lvgl_init(const oguz_preferences_t *preferences) {
    esp_err_t result;
    spi_bus_config_t bus_config = {
        .sclk_io_num = OGUZ_LCD_PIN_SCLK,
        .mosi_io_num = OGUZ_LCD_PIN_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = OGUZ_DRAW_PIXELS * sizeof(uint16_t),
    };
    if ((result = spi_bus_initialize(OGUZ_LCD_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO)) != ESP_OK) return result;
    lv_init();
    display = lv_display_create(OGUZ_LCD_WIDTH, OGUZ_LCD_HEIGHT);
    if (!display) return ESP_ERR_NO_MEM;
    uint16_t *first = heap_caps_malloc(OGUZ_DRAW_PIXELS * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    uint16_t *second = heap_caps_malloc(OGUZ_DRAW_PIXELS * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!first || !second) {
        heap_caps_free(first);
        heap_caps_free(second);
        return ESP_ERR_NO_MEM;
    }
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, first, second, OGUZ_DRAW_PIXELS * sizeof(uint16_t), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush_display);
    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = OGUZ_LCD_PIN_DC,
        .cs_gpio_num = OGUZ_LCD_PIN_CS,
        .pclk_hz = 40 * 1000 * 1000,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 10,
        .on_color_trans_done = on_color_trans_done,
        .user_ctx = display,
    };
    esp_lcd_panel_io_handle_t io = NULL;
    if ((result = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)OGUZ_LCD_SPI_HOST, &io_config, &io)) != ESP_OK) return result;
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = OGUZ_LCD_PIN_RESET,
        .color_space = ESP_LCD_COLOR_SPACE_RGB,
        .bits_per_pixel = 16,
    };
    if ((result = esp_lcd_new_panel_st7789(io, &panel_config, &panel)) != ESP_OK) return result;
    if ((result = esp_lcd_panel_reset(panel)) != ESP_OK || (result = esp_lcd_panel_init(panel)) != ESP_OK
        || (result = esp_lcd_panel_set_gap(panel, OGUZ_LCD_OFFSET_X, OGUZ_LCD_OFFSET_Y)) != ESP_OK
        || (result = esp_lcd_panel_invert_color(panel, true)) != ESP_OK || (result = esp_lcd_panel_swap_xy(panel, true)) != ESP_OK
        || (result = esp_lcd_panel_mirror(panel, true, false)) != ESP_OK || (result = esp_lcd_panel_disp_on_off(panel, true)) != ESP_OK) return result;

    oguz_preferences_defaults(&shell_preferences);
    if (preferences) shell_preferences = *preferences;
    oguz_shell_init(&shell_state, shell_preferences.theme);
    ui_events = xQueueCreate(OGUZ_UI_EVENT_QUEUE_LENGTH, sizeof(oguz_ui_event_t));
    if (!ui_events) return ESP_ERR_NO_MEM;
    copy_status(status_text, "YEREL KABUK");
    create_retro_shell();

    const esp_timer_create_args_t timer = {.callback = lvgl_tick, .name = "oguz_lvgl_tick"};
    esp_timer_handle_t tick_timer = NULL;
    if ((result = esp_timer_create(&timer, &tick_timer)) != ESP_OK || (result = esp_timer_start_periodic(tick_timer, 2000)) != ESP_OK) return result;
    if ((result = oguz_board_set_backlight(55)) != ESP_OK) return result;
    if (xTaskCreate(lvgl_task, "oguz_lvgl", 4096, NULL, 4, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "LVGL 9 keyboard-first shell started with %d-line DMA buffers", OGUZ_DRAW_LINES);
    return ESP_OK;
}

void oguz_lvgl_show_boot_status(const char *status) {
    if (!ui_events) return;
    oguz_ui_event_t event = {.type = OGUZ_UI_EVENT_STATUS};
    copy_status(event.status, status);
    (void)xQueueSend(ui_events, &event, 0);
}

void oguz_lvgl_handle_key(oguz_shell_key_t key, void *context) {
    (void)context;
    if (!ui_events) return;
    const oguz_ui_event_t event = {.type = OGUZ_UI_EVENT_KEY, .key = key};
    if (xQueueSend(ui_events, &event, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Keyboard event queue full; event ignored safely");
    }
}
