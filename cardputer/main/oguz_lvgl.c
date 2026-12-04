#include "oguz_lvgl.h"
#include "oguz_board.h"
#include "oguz_cardputer_adv.h"

#include <stdint.h>
#include <stdlib.h>

#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#define OGUZ_DRAW_LINES 30
#define OGUZ_DRAW_PIXELS (OGUZ_LCD_WIDTH * OGUZ_DRAW_LINES)

static const char *TAG = "oguz_lvgl";
static lv_display_t *display;
static esp_lcd_panel_handle_t panel;
static lv_obj_t *status_label;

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

static void lvgl_task(void *context) {
    (void)context;
    while (true) {
        lv_timer_handler();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static void menu_card(lv_obj_t *parent, const char *title, const char *subtitle) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_size(card, 70, 68);
    lv_obj_set_style_radius(card, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x203850), LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(0xd8b45d), LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 4, LV_PART_MAIN);
    lv_obj_t *heading = lv_label_create(card);
    lv_label_set_text(heading, title);
    lv_obj_set_style_text_color(heading, lv_color_hex(0xffe5a2), LV_PART_MAIN);
    lv_obj_set_style_text_font(heading, LV_FONT_DEFAULT, LV_PART_MAIN);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *detail = lv_label_create(card);
    lv_label_set_text(detail, subtitle);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(detail, 60);
    lv_obj_set_style_text_color(detail, lv_color_hex(0xd6e7f5), LV_PART_MAIN);
    lv_obj_set_style_text_font(detail, LV_FONT_DEFAULT, LV_PART_MAIN);
    lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

static void create_retro_shell(void) {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x102235), LV_PART_MAIN);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xeef4f5), LV_PART_MAIN);
    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_set_size(bar, OGUZ_LCD_WIDTH, 16);
    lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x173f4f), LV_PART_MAIN);
    lv_obj_set_style_pad_hor(bar, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(bar, 1, LV_PART_MAIN);
    status_label = lv_label_create(bar);
    lv_label_set_text(status_label, "OĞUZ CEP   •   BAŞLATILIYOR");
    lv_obj_set_style_text_color(status_label, lv_color_hex(0xffe5a2), LV_PART_MAIN);
    lv_obj_set_style_text_font(status_label, LV_FONT_DEFAULT, LV_PART_MAIN);
    lv_obj_align(status_label, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "OğuzDows Cep");
    lv_obj_set_style_text_color(title, lv_color_hex(0xffe5a2), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, LV_FONT_DEFAULT, LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 7, 21);
    lv_obj_t *hint = lv_label_create(screen);
    lv_label_set_text(hint, "Kart profili · Cardputer ADV");
    lv_obj_set_style_text_color(hint, lv_color_hex(0x9cc6d8), LV_PART_MAIN);
    lv_obj_set_style_text_font(hint, LV_FONT_DEFAULT, LV_PART_MAIN);
    lv_obj_align(hint, LV_ALIGN_TOP_LEFT, 8, 40);

    lv_obj_t *cards = lv_obj_create(screen);
    lv_obj_set_size(cards, 224, 70);
    lv_obj_set_style_bg_opa(cards, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(cards, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(cards, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(cards, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(cards, LV_FLEX_FLOW_ROW);
    lv_obj_align(cards, LV_ALIGN_TOP_MID, 0, 56);
    menu_card(cards, "MÜZİK", "SD medya\nkabul bekliyor");
    menu_card(cards, "RADYO", "Türkiye girişleri\nkabul bekliyor");
    menu_card(cards, "AYAR", "Wi‑Fi · tema\nklavye bekliyor");

    lv_obj_t *footer = lv_label_create(screen);
    lv_label_set_text(footer, "Fiziksel kabul olmadan özellik açılmaz.");
    lv_obj_set_style_text_color(footer, lv_color_hex(0x9cc6d8), LV_PART_MAIN);
    lv_obj_set_style_text_font(footer, LV_FONT_DEFAULT, LV_PART_MAIN);
    lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, -2);
}

esp_err_t oguz_lvgl_init(void) {
    esp_err_t result;
    spi_bus_config_t bus_config = {
        .sclk_io_num = OGUZ_LCD_PIN_SCLK,
        .mosi_io_num = OGUZ_LCD_PIN_MOSI,
        .miso_io_num = GPIO_NUM_NC,
        .quadwp_io_num = GPIO_NUM_NC,
        .quadhd_io_num = GPIO_NUM_NC,
        .max_transfer_sz = OGUZ_DRAW_PIXELS * sizeof(uint16_t),
    };
    if ((result = spi_bus_initialize(OGUZ_LCD_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO)) != ESP_OK) return result;
    lv_init();
    display = lv_display_create(OGUZ_LCD_WIDTH, OGUZ_LCD_HEIGHT);
    if (!display) return ESP_ERR_NO_MEM;
    uint16_t *first = heap_caps_malloc(OGUZ_DRAW_PIXELS * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    uint16_t *second = heap_caps_malloc(OGUZ_DRAW_PIXELS * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!first || !second) return ESP_ERR_NO_MEM;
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
    create_retro_shell();
    const esp_timer_create_args_t timer = {.callback = lvgl_tick, .name = "oguz_lvgl_tick"};
    esp_timer_handle_t tick_timer = NULL;
    if ((result = esp_timer_create(&timer, &tick_timer)) != ESP_OK || (result = esp_timer_start_periodic(tick_timer, 2000)) != ESP_OK) return result;
    result = oguz_board_set_backlight(55);
    if (result != ESP_OK) return result;
    if (xTaskCreate(lvgl_task, "oguz_lvgl", 4096, NULL, 4, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "LVGL 9 retro shell started with %d-line DMA buffers", OGUZ_DRAW_LINES);
    return ESP_OK;
}

void oguz_lvgl_show_boot_status(const char *status) {
    if (status_label) {
        lv_label_set_text_fmt(status_label, "OĞUZ CEP   •   %s", status ? status : "DURUM BİLİNMİYOR");
    }
}
