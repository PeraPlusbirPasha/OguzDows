#include "oguz_power.h"
#include "oguz_battery.h"
#include "oguz_board.h"
#include "oguz_cardputer_adv.h"

#include <string.h>

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "oguz_power";
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static bool s_calibrated;
static bool s_ready;
static uint8_t s_brightness = 60;
static bool s_dimmed;
static int64_t s_last_activity_us;

static int64_t s_idle_timeout_us = 90LL * 1000000LL;
void oguz_power_set_idle_timeout(uint16_t seconds) {
    if (seconds >= 15 && seconds <= 3600) s_idle_timeout_us = (int64_t)seconds * 1000000LL;
}

esp_err_t oguz_power_init(void) {
    const adc_oneshot_unit_init_cfg_t unit_cfg = {.unit_id = OGUZ_BATTERY_ADC_UNIT};
    esp_err_t err = adc_oneshot_new_unit(&unit_cfg, &s_adc);
    if (err != ESP_OK) return err;
    const adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if ((err = adc_oneshot_config_channel(s_adc, OGUZ_BATTERY_ADC_CHANNEL, &chan_cfg)) != ESP_OK) return err;

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = OGUZ_BATTERY_ADC_UNIT,
        .chan = OGUZ_BATTERY_ADC_CHANNEL,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    s_calibrated = adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali) == ESP_OK;
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    const adc_cali_line_fitting_config_t cali_cfg = {
        .unit_id = OGUZ_BATTERY_ADC_UNIT,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    s_calibrated = adc_cali_create_scheme_line_fitting(&cali_cfg, &s_cali) == ESP_OK;
#endif
    s_ready = true;
    s_last_activity_us = esp_timer_get_time();
    ESP_LOGI(TAG, "battery ADC1_CH9 (GPIO10) ready, eFuse calibration: %s", s_calibrated ? "yes" : "raw fallback");
    return ESP_OK;
}

esp_err_t oguz_power_read(oguz_power_status_t *out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    out->calibrated = s_calibrated;
    if (!s_ready) return ESP_ERR_INVALID_STATE;

    /* Median-of-9 rejects Wi-Fi TX current spikes on the 3.3 V rail. */
    uint32_t samples[9];
    for (unsigned i = 0; i < 9; ++i) {
        int raw = 0, mv = 0;
        if (adc_oneshot_read(s_adc, OGUZ_BATTERY_ADC_CHANNEL, &raw) != ESP_OK) raw = 0;
        if (s_calibrated && adc_cali_raw_to_voltage(s_cali, raw, &mv) == ESP_OK) {
            samples[i] = (uint32_t)(mv < 0 ? 0 : mv);
        } else {
            samples[i] = (uint32_t)raw * 3300u / 4095u;
        }
    }
    for (unsigned i = 1; i < 9; ++i) {
        uint32_t key = samples[i];
        unsigned j = i;
        while (j > 0 && samples[j - 1] > key) { samples[j] = samples[j - 1]; --j; }
        samples[j] = key;
    }
    const uint32_t pin_mv = samples[4];
    const uint32_t bat_mv = pin_mv * OGUZ_BATTERY_DIVIDER_NUM / OGUZ_BATTERY_DIVIDER_DEN;
    out->millivolts = (uint16_t)(bat_mv > 65535u ? 65535u : bat_mv);
    out->plausible = oguz_battery_is_plausible(out->millivolts);
    out->percent = out->plausible ? oguz_battery_percent(out->millivolts) : 0;
    out->low = oguz_battery_is_low(out->millivolts);
    return ESP_OK;
}

void oguz_power_set_brightness(uint8_t percent) {
    if (percent < 10) percent = 10;
    if (percent > 100) percent = 100;
    s_brightness = percent;
    s_dimmed = false;
    s_last_activity_us = esp_timer_get_time();
    (void)oguz_board_set_backlight(s_brightness);
}

void oguz_power_notify_activity(void) {
    s_last_activity_us = esp_timer_get_time();
    if (s_dimmed) {
        s_dimmed = false;
        (void)oguz_board_set_backlight(s_brightness);
    }
}

void oguz_power_idle_tick(void) {
    if (!s_dimmed && esp_timer_get_time() - s_last_activity_us > s_idle_timeout_us) {
        s_dimmed = true;
        (void)oguz_board_set_backlight(10);
    }
}
