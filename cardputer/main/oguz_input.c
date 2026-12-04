#include "oguz_input.h"
#include "oguz_cardputer_adv.h"

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* TCA8418 register subset used by the small keyboard navigation adapter. */
#define TCA8418_REG_CFG 0x01
#define TCA8418_REG_INT_STAT 0x02
#define TCA8418_REG_KEY_LCK_EC 0x03
#define TCA8418_REG_KEY_EVENT_A 0x04
#define TCA8418_REG_KP_GPIO_1 0x1d
#define TCA8418_REG_KP_GPIO_2 0x1e
#define TCA8418_REG_KP_GPIO_3 0x1f
#define TCA8418_REG_DEBOUNCE_DIS_1 0x29
#define TCA8418_REG_DEBOUNCE_DIS_2 0x2a
#define TCA8418_REG_DEBOUNCE_DIS_3 0x2b
#define TCA8418_CFG_KEY_EVENT_INTERRUPT 0x01
#define TCA8418_INT_KEY_EVENT 0x01
#define TCA8418_EVENT_COUNT_MASK 0x0f
#define TCA8418_EVENT_ACTIVE 0x80
#define TCA8418_EVENT_CODE_MASK 0x7f

static const char *TAG = "oguz_input";
static i2c_master_dev_handle_t keyboard;
static oguz_input_handler_t input_handler;
static void *input_handler_context;
static bool fn_held;

static esp_err_t read_register(uint8_t reg, uint8_t *value) {
    if (!keyboard || !value) return ESP_ERR_INVALID_STATE;
    return i2c_master_transmit_receive(keyboard, &reg, 1, value, 1, -1);
}

static esp_err_t write_register(uint8_t reg, uint8_t value) {
    if (!keyboard) return ESP_ERR_INVALID_STATE;
    const uint8_t bytes[] = {reg, value};
    return i2c_master_transmit(keyboard, bytes, sizeof(bytes), -1);
}

static esp_err_t configure_keyboard(void) {
    /* The 7x8 ADV matrix profile is based on M5Stack's MIT-licensed ADV user
     * demo and passed the Cardputer ADV physical key/Fn acceptance recorded
     * for the 0.1.0 release. New board profiles must be accepted separately. */
    esp_err_t result;
    if ((result = write_register(TCA8418_REG_KP_GPIO_1, 0x7f)) != ESP_OK
        || (result = write_register(TCA8418_REG_KP_GPIO_2, 0xff)) != ESP_OK
        || (result = write_register(TCA8418_REG_KP_GPIO_3, 0x00)) != ESP_OK
        || (result = write_register(TCA8418_REG_DEBOUNCE_DIS_1, 0x00)) != ESP_OK
        || (result = write_register(TCA8418_REG_DEBOUNCE_DIS_2, 0x00)) != ESP_OK
        || (result = write_register(TCA8418_REG_DEBOUNCE_DIS_3, 0x00)) != ESP_OK) {
        return result;
    }
    uint8_t config;
    if ((result = read_register(TCA8418_REG_CFG, &config)) != ESP_OK) return result;
    if ((result = write_register(TCA8418_REG_CFG, config | TCA8418_CFG_KEY_EVENT_INTERRUPT)) != ESP_OK) return result;

    /* Empty stale boot events before the UI starts accepting commands. */
    uint8_t event;
    for (unsigned int count = 0; count < 10; ++count) {
        if ((result = read_register(TCA8418_REG_KEY_EVENT_A, &event)) != ESP_OK) return result;
        if (event == 0) break;
    }
    return write_register(TCA8418_REG_INT_STAT, TCA8418_INT_KEY_EVENT);
}

static bool remap_event(uint8_t event, uint8_t *row, uint8_t *column, bool *active) {
    const uint8_t code = event & TCA8418_EVENT_CODE_MASK;
    if (!row || !column || !active || code == 0 || code > 80) return false;
    const uint8_t matrix_row = (code - 1U) / 10U;
    const uint8_t matrix_column = (code - 1U) % 10U;
    if (matrix_row > 7 || matrix_column > 9) return false;

    /* ADV electrical matrix -> the printed 4x14 Cardputer key layout. */
    *column = (uint8_t)(matrix_row * 2U + (matrix_column > 3U ? 1U : 0U));
    *row = (uint8_t)((matrix_column + 4U) % 4U);
    *active = (event & TCA8418_EVENT_ACTIVE) != 0;
    return *column < 14;
}

static void emit_navigation(uint8_t event) {
    uint8_t row, column;
    bool active;
    if (!remap_event(event, &row, &column, &active)) return;

    /* The device's reference keyboard integration marks active events with the
     * event high bit. Release events only clear the Fn modifier. */
    if (row == 2 && column == 0) {
        fn_held = active;
        return;
    }
    if (!active || !input_handler) return;

    oguz_shell_key_t key;
    bool known = true;
    if (row == 2 && column == 13) {
        key = OGUZ_SHELL_KEY_ENTER;
    } else if (fn_held && row == 3 && column == 10) {
        key = OGUZ_SHELL_KEY_LEFT;
    } else if (fn_held && row == 2 && column == 11) {
        key = OGUZ_SHELL_KEY_UP;
    } else if (fn_held && row == 3 && column == 11) {
        key = OGUZ_SHELL_KEY_DOWN;
    } else if (fn_held && row == 3 && column == 12) {
        key = OGUZ_SHELL_KEY_RIGHT;
    } else if (fn_held && row == 0 && column == 0) {
        key = OGUZ_SHELL_KEY_BACK;
    } else {
        known = false;
    }
    if (known) input_handler(key, input_handler_context);
}

static void input_task(void *context) {
    (void)context;
    while (true) {
        if (gpio_get_level(OGUZ_KEYBOARD_PIN_INTERRUPT) == 0) {
            uint8_t count = 0;
            if (read_register(TCA8418_REG_KEY_LCK_EC, &count) == ESP_OK) {
                count &= TCA8418_EVENT_COUNT_MASK;
                for (uint8_t index = 0; index < count; ++index) {
                    uint8_t event = 0;
                    if (read_register(TCA8418_REG_KEY_EVENT_A, &event) != ESP_OK) break;
                    emit_navigation(event);
                }
                (void)write_register(TCA8418_REG_INT_STAT, TCA8418_INT_KEY_EVENT);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(12));
    }
}

esp_err_t oguz_input_set_handler(oguz_input_handler_t handler, void *context) {
    input_handler = handler;
    input_handler_context = context;
    return ESP_OK;
}

esp_err_t oguz_input_init(void) {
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
        ESP_LOGW(TAG, "I2C bus already owned; keyboard is not enabled in this candidate");
        return ESP_OK;
    }
    if (result != ESP_OK) return result;

    if ((result = i2c_master_probe(bus, OGUZ_KEYBOARD_I2C_ADDRESS, 100)) != ESP_OK) {
        ESP_LOGW(TAG, "TCA8418 at 0x%02x did not answer; keyboard stays disabled (%s)",
                 OGUZ_KEYBOARD_I2C_ADDRESS, esp_err_to_name(result));
        return ESP_OK;
    }
    const i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OGUZ_KEYBOARD_I2C_ADDRESS,
        .scl_speed_hz = 400000,
    };
    if ((result = i2c_master_bus_add_device(bus, &device_config, &keyboard)) != ESP_OK) return result;
    if ((result = configure_keyboard()) != ESP_OK) {
        ESP_LOGW(TAG, "TCA8418 profile setup stopped safely: %s", esp_err_to_name(result));
        return ESP_OK;
    }
    if (xTaskCreate(input_task, "oguz_input", 3072, NULL, 5, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "TCA8418 navigation profile enabled; ADV key/Fn acceptance recorded for 0.1.0");
    return ESP_OK;
}
