#include "oguz_board.h"
#include "oguz_cardputer_adv.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_flash.h"
#include "esp_log.h"
#include "esp_ota_ops.h"

static const char *TAG = "oguz_board";
static bool backlight_ready;
static oguz_board_profile_t s_profile = {
    .name = OGUZ_BOARD_NAME,
    .id = OGUZ_BOARD_ID,
    .screen_width = OGUZ_LCD_WIDTH,
    .screen_height = OGUZ_LCD_HEIGHT,
    .expected_psram = false,
    .flash_size_bytes = 8u * 1024u * 1024u,
};

const oguz_board_profile_t *oguz_board_profile(void) {
    return &s_profile;
}

esp_err_t oguz_board_set_backlight(unsigned int percent) {
    if (percent > 100 || !backlight_ready) return ESP_ERR_INVALID_STATE;
    /* GPIO38 also powers the Stamp-S3A RGB rail; 0 turns both off cleanly. */
    const uint32_t duty = percent ? 128u + ((8191u - 128u) * percent) / 100u : 0u;
    esp_err_t result = ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_7, duty);
    if (result == ESP_OK) {
        result = ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_7);
    }
    return result;
}

bool oguz_board_g0_pressed(void) {
    return gpio_get_level(OGUZ_BUTTON_PIN_G0) == 0;
}

void oguz_board_confirm_ota(void) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (running && esp_ota_get_state_partition(running, &state) == ESP_OK
        && state == ESP_OTA_IMG_PENDING_VERIFY) {
        if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
            ESP_LOGI(TAG, "OTA image confirmed after successful shell bring-up");
        }
    }
}

esp_err_t oguz_board_init(void) {
    uint32_t flash_size = 0;
    if (esp_flash_get_size(NULL, &flash_size) == ESP_OK && flash_size) {
        s_profile.flash_size_bytes = flash_size;
    }

    const gpio_config_t inputs = {
        .pin_bit_mask = (1ULL << OGUZ_KEYBOARD_PIN_INTERRUPT) | (1ULL << OGUZ_BUTTON_PIN_G0),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t result = gpio_config(&inputs);
    if (result != ESP_OK) return result;

    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_13_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 20000, /* above audible range so ES8311 output stays clean */
        .clk_cfg = LEDC_AUTO_CLK,
    };
    if ((result = ledc_timer_config(&timer)) != ESP_OK) return result;
    const ledc_channel_config_t channel = {
        .gpio_num = OGUZ_LCD_PIN_BACKLIGHT,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_7,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    if ((result = ledc_channel_config(&channel)) != ESP_OK) return result;
    backlight_ready = true;
    (void)oguz_board_set_backlight(40);
    ESP_LOGI(TAG, "%s profile: %dx%d, flash=%lu bytes, PSRAM: no",
             s_profile.name, s_profile.screen_width, s_profile.screen_height,
             (unsigned long)s_profile.flash_size_bytes);
    return ESP_OK;
}
