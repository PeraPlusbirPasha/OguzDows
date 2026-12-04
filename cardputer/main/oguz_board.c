#include "oguz_board.h"
#include "oguz_cardputer_adv.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"

static const char *TAG = "oguz_board";
static bool backlight_ready;
static const oguz_board_profile_t PROFILE = {
    .name = OGUZ_BOARD_NAME,
    .screen_width = OGUZ_LCD_WIDTH,
    .screen_height = OGUZ_LCD_HEIGHT,
    .expected_psram = false,
};

const oguz_board_profile_t *oguz_board_profile(void) {
    return &PROFILE;
}

esp_err_t oguz_board_set_backlight(unsigned int percent) {
    if (percent > 100 || !backlight_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    const uint32_t duty = percent ? 16U + ((8191U - 16U) * percent) / 100U : 0U;
    esp_err_t result = ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_7, duty);
    if (result == ESP_OK) {
        result = ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_7);
    }
    return result;
}

esp_err_t oguz_board_init(void) {
    gpio_config_t keyboard_irq = {
        .pin_bit_mask = 1ULL << OGUZ_KEYBOARD_PIN_INTERRUPT,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    esp_err_t result = gpio_config(&keyboard_irq);
    if (result != ESP_OK) return result;
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_13_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 256,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    if ((result = ledc_timer_config(&timer)) != ESP_OK) return result;
    ledc_channel_config_t channel = {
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
    ESP_LOGI(TAG, "%s profile: %dx%d, PSRAM expected: no", PROFILE.name,
             PROFILE.screen_width, PROFILE.screen_height);
    return ESP_OK;
}
