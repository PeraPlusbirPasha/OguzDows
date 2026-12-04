#include "oguz_input.h"
#include "oguz_cardputer_adv.h"

#include "driver/i2c_master.h"
#include "esp_log.h"

static const char *TAG = "oguz_input";

esp_err_t oguz_input_init(void) {
    /*
     * Bus setup is safe; event reads/mapping are held until a physical ADV
     * checks the exact TCA8418 matrix and interrupt behavior.
     */
    i2c_master_bus_config_t config = {
        .i2c_port = OGUZ_I2C_PORT,
        .sda_io_num = OGUZ_I2C_PIN_SDA,
        .scl_io_num = OGUZ_I2C_PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus = NULL;
    esp_err_t result = i2c_new_master_bus(&config, &bus);
    if (result == ESP_ERR_INVALID_STATE) {
        ESP_LOGI(TAG, "I2C bus already owned by another board service");
        return ESP_OK;
    }
    if (result != ESP_OK) {
        return result;
    }
    ESP_LOGI(TAG, "TCA8418 profile address 0x%02x; mapping awaits hardware acceptance",
             OGUZ_KEYBOARD_I2C_ADDRESS);
    return ESP_OK;
}
