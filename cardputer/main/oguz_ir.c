#include "oguz_ir.h"
#include "oguz_cardputer_adv.h"
#include "oguz_ir_nec.h"

#include <string.h>

#include "driver/rmt_tx.h"
#include "esp_log.h"

static const char *TAG = "oguz_ir";
static rmt_channel_handle_t s_channel;
static rmt_encoder_handle_t s_copy_encoder;

esp_err_t oguz_ir_init(void) {
    if (s_channel) return ESP_OK;
    const rmt_tx_channel_config_t tx_cfg = {
        .gpio_num = OGUZ_IR_PIN_TX,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 1000000, /* 1 tick = 1 us */
        .mem_block_symbols = 64,
        .trans_queue_depth = 1,
        .flags = {.invert_out = false, .with_dma = false},
    };
    esp_err_t err = rmt_new_tx_channel(&tx_cfg, &s_channel);
    if (err != ESP_OK) return err;

    const rmt_carrier_config_t carrier_cfg = {
        .frequency_hz = 38000,
        .duty_cycle = 0.33f,
        .flags = {.polarity_active_low = false, .always_on = false},
    };
    if ((err = rmt_apply_carrier(s_channel, &carrier_cfg)) != ESP_OK) return err;
    const rmt_copy_encoder_config_t copy_cfg = {};
    if ((err = rmt_new_copy_encoder(&copy_cfg, &s_copy_encoder)) != ESP_OK) return err;
    if ((err = rmt_enable(s_channel)) != ESP_OK) return err;
    ESP_LOGI(TAG, "IR NEC transmitter ready on GPIO%d (38 kHz)", OGUZ_IR_PIN_TX);
    return ESP_OK;
}

esp_err_t oguz_ir_send_nec(uint16_t address, uint8_t command, bool extended_address) {
    if (!s_channel && oguz_ir_init() != ESP_OK) return ESP_ERR_INVALID_STATE;
    oguz_ir_pair_t pairs[OGUZ_IR_NEC_PAIR_COUNT];
    const size_t count = oguz_ir_nec_encode(address, command, extended_address, pairs, OGUZ_IR_NEC_PAIR_COUNT);
    if (count == 0) return ESP_ERR_INVALID_ARG;

    rmt_symbol_word_t symbols[OGUZ_IR_NEC_PAIR_COUNT];
    for (size_t i = 0; i < count; ++i) {
        symbols[i].duration0 = pairs[i].duration0;
        symbols[i].level0 = pairs[i].level0 ? 1 : 0;
        symbols[i].duration1 = pairs[i].duration1;
        symbols[i].level1 = pairs[i].level1 ? 1 : 0;
    }
    const rmt_transmit_config_t tx_cfg = {.loop_count = 0};
    esp_err_t err = rmt_transmit(s_channel, s_copy_encoder, symbols, sizeof(symbols[0]) * count, &tx_cfg);
    if (err == ESP_OK) err = rmt_tx_wait_all_done(s_channel, 100);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "IR sent addr=0x%04x cmd=0x%02x ext=%d", address, command, extended_address ? 1 : 0);
    }
    return err;
}

esp_err_t oguz_ir_send_preset(uint8_t preset) {
    switch (preset) {
        case 0: return oguz_ir_send_nec(0x00, 0x0c, false);
        case 1: return oguz_ir_send_nec(0x00, 0x40, false);
        case 2: return oguz_ir_send_nec(0x00, 0x44, false);
        case 3: return oguz_ir_send_nec(0x00, 0x04, false);
        case 4: return oguz_ir_send_nec(0x20df, 0x10, true); /* LG TV power */
        default: return ESP_ERR_INVALID_ARG;
    }
}
