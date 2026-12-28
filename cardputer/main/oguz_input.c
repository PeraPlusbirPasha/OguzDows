#include "oguz_input.h"
#include "oguz_board.h"
#include "oguz_cardputer_adv.h"
#include "oguz_i2c.h"
#include "oguz_power.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

/* TCA8418 register subset. */
#define REG_CFG 0x01
#define REG_INT_STAT 0x02
#define REG_KEY_LCK_EC 0x03
#define REG_KEY_EVENT_A 0x04
#define REG_KP_GPIO_1 0x1d
#define REG_KP_GPIO_2 0x1e
#define REG_KP_GPIO_3 0x1f
#define REG_DEBOUNCE_DIS_1 0x29
#define REG_DEBOUNCE_DIS_2 0x2a
#define REG_DEBOUNCE_DIS_3 0x2b
#define CFG_KE_IEN 0x01
#define INT_K_INT 0x01

#define REPEAT_DELAY_MS 420
#define REPEAT_RATE_MS 70
#define G0_LONG_PRESS_MS 900

static const char *TAG = "oguz_input";
static oguz_input_handler_t s_handler;
static oguz_input_mode_query_t s_text_query;
static void *s_context;
static oguz_keymap_state_t s_keymap;
/* rc83: arcade oyunlari icin basili-tus anlik goruntusu (ham kod -> semantik).
 * drain_keyboard her ham baytta gunceller; sorgu gorevleri kilitsiz okur. */
static volatile uint8_t s_held_nav_code[16];
typedef struct { volatile uint8_t code; volatile char ch; } held_char_t;
static held_char_t s_held_char[8];
static uint8_t s_held_char_next;
static TaskHandle_t s_task;
static bool s_keyboard_present;

static void IRAM_ATTR keyboard_isr(void *arg) {
    (void)arg;
    BaseType_t woken = pdFALSE;
    if (s_task) vTaskNotifyGiveFromISR(s_task, &woken);
    if (woken) portYIELD_FROM_ISR();
}

static esp_err_t configure_tca8418(void) {
    /* 7 rows x 8 columns ADV matrix; physical key/Fn acceptance recorded for
     * 0.1.0 navigation is preserved and extended to all 56 keys in 0.2.0. */
    oguz_i2c_lock();
    esp_err_t err = oguz_i2c_write_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_KP_GPIO_1, 0x7f);
    if (err == ESP_OK) err = oguz_i2c_write_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_KP_GPIO_2, 0xff);
    if (err == ESP_OK) err = oguz_i2c_write_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_KP_GPIO_3, 0x00);
    if (err == ESP_OK) err = oguz_i2c_write_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_DEBOUNCE_DIS_1, 0x00);
    if (err == ESP_OK) err = oguz_i2c_write_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_DEBOUNCE_DIS_2, 0x00);
    if (err == ESP_OK) err = oguz_i2c_write_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_DEBOUNCE_DIS_3, 0x00);
    uint8_t cfg = 0;
    if (err == ESP_OK) err = oguz_i2c_read_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_CFG, &cfg);
    if (err == ESP_OK) err = oguz_i2c_write_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_CFG, cfg | CFG_KE_IEN);
    for (unsigned i = 0; i < 10 && err == ESP_OK; ++i) {
        uint8_t ev = 0;
        err = oguz_i2c_read_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_KEY_EVENT_A, &ev);
        if (ev == 0) break;
    }
    if (err == ESP_OK) err = oguz_i2c_write_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_INT_STAT, INT_K_INT);
    oguz_i2c_unlock();
    return err;
}

static bool in_text_mode(void) {
    return s_text_query ? s_text_query(s_context) : false;
}

static void dispatch(const oguz_key_output_t *event) {
    if (!event || event->action == OGUZ_KEY_ACTION_NONE) return;
    oguz_power_notify_activity();
    if (s_handler) s_handler(event, s_context);
}

static void drain_keyboard(void) {
    if (!s_keyboard_present) return;
    uint8_t count = 0;
    if (oguz_i2c_read_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_KEY_LCK_EC, &count) != ESP_OK) return;
    count &= 0x0fu;
    for (uint8_t i = 0; i < count && i < 10; ++i) {
        uint8_t raw = 0;
        if (oguz_i2c_read_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_KEY_EVENT_A, &raw) != ESP_OK) break;
        const uint8_t code = raw & 0x7fu;
        const bool pressed = (raw & 0x80u) != 0;
        oguz_key_output_t out;
        /* rc83: oyun gorunumleri metin modu olmadigi icin keymap B/P gibi
         * harfleri tus olayina cevirmez. Basili-tus anlik goruntusu icin
         * ayni olayi kopya durumla metin modunda coz; gercek durum ve
         * dispatch akisi degismez. */
        oguz_key_output_t predicted;
        memset(&predicted, 0, sizeof(predicted));
        if (pressed && !in_text_mode()) {
            oguz_keymap_state_t copy = s_keymap;
            (void)oguz_keymap_feed(&copy, raw, true, &predicted);
        }
        const bool feed_ok = oguz_keymap_feed(&s_keymap, raw, in_text_mode(), &out);
        if (pressed && feed_ok && out.action == OGUZ_KEY_ACTION_NAV && out.nav > 0 && out.nav < 16)
            s_held_nav_code[out.nav] = code;
        if (pressed) {
            const oguz_key_output_t *text_out =
                (feed_ok && out.action == OGUZ_KEY_ACTION_TEXT) ? &out : &predicted;
            if (text_out->action == OGUZ_KEY_ACTION_TEXT && text_out->text[0]) {
                unsigned char lc = (unsigned char)text_out->text[0];
                if (lc >= 'A' && lc <= 'Z') lc = (unsigned char)(lc - 'A' + 'a');
                bool placed = false;
                for (uint8_t k = 0; k < 8; ++k)
                    if (s_held_char[k].code == code) { s_held_char[k].ch = (char)lc; placed = true; break; }
                if (!placed) {
                    s_held_char[s_held_char_next].code = code;
                    s_held_char[s_held_char_next].ch = (char)lc;
                    s_held_char_next = (uint8_t)((s_held_char_next + 1u) % 8u);
                }
            }
        } else if (!pressed) {
            for (uint8_t k = 0; k < 16; ++k)
                if (s_held_nav_code[k] == code) s_held_nav_code[k] = 0;
            for (uint8_t k = 0; k < 8; ++k)
                if (s_held_char[k].code == code) s_held_char[k].code = 0;
        }
        if (feed_ok) dispatch(&out);
    }
    /* Must clear K_INT after draining or INT stays asserted. */
    (void)oguz_i2c_write_reg8(OGUZ_KEYBOARD_I2C_ADDRESS, REG_INT_STAT, INT_K_INT);
}

static void input_task(void *arg) {
    (void)arg;
    TickType_t held_since = 0, last_repeat = 0;
    TickType_t g0_since = 0;
    bool g0_long_sent = false;
    const TickType_t delay_ticks = pdMS_TO_TICKS(REPEAT_DELAY_MS);
    const TickType_t rate_ticks = pdMS_TO_TICKS(REPEAT_RATE_MS);

    for (;;) {
        /* Wake immediately on INT falling edge; 20 ms timeout covers auto-repeat,
         * G0 polling and any missed edge while keeping idle CPU near zero. */
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
        if (gpio_get_level(OGUZ_KEYBOARD_PIN_INTERRUPT) == 0) drain_keyboard();

        const TickType_t now = xTaskGetTickCount();
        if (s_keymap.has_held) {
            if (held_since == 0) {
                held_since = now;
                last_repeat = now;
            } else if (now - held_since >= delay_ticks && now - last_repeat >= rate_ticks) {
                oguz_key_output_t out;
                if (oguz_keymap_repeat(&s_keymap, in_text_mode(), &out)) {
                    dispatch(&out);
                    last_repeat = now;
                }
            }
        } else {
            held_since = 0;
        }

        if (oguz_board_g0_pressed()) {
            if (g0_since == 0) {
                g0_since = now;
                g0_long_sent = false;
                oguz_power_notify_activity();
            } else if (!g0_long_sent && now - g0_since >= pdMS_TO_TICKS(G0_LONG_PRESS_MS)) {
                g0_long_sent = true;
                oguz_key_output_t out = {.action = OGUZ_KEY_ACTION_NAV, .nav = OGUZ_SHELL_KEY_BACK};
                dispatch(&out);
                oguz_key_output_t home = {.action = OGUZ_KEY_ACTION_NAV, .nav = OGUZ_SHELL_KEY_BACK};
                dispatch(&home);
            }
        } else if (g0_since != 0) {
            if (!g0_long_sent) {
                oguz_key_output_t out = {.action = OGUZ_KEY_ACTION_NAV, .nav = OGUZ_SHELL_KEY_BACK};
                dispatch(&out);
            }
            g0_since = 0;
        }
    }
}

bool oguz_input_nav_down(oguz_shell_key_t nav) {
    return nav > 0 && nav < 16 && s_held_nav_code[nav] != 0;
}

bool oguz_input_char_down(char c) {
    unsigned char lc = (unsigned char)c;
    if (lc >= 'A' && lc <= 'Z') lc = (unsigned char)(lc - 'A' + 'a');
    for (uint8_t k = 0; k < 8; ++k)
        if (s_held_char[k].code != 0 && s_held_char[k].ch == (char)lc) return true;
    return false;
}

esp_err_t oguz_input_set_handler(oguz_input_handler_t handler,
                                 oguz_input_mode_query_t text_mode_query,
                                 void *context) {
    s_handler = handler;
    s_text_query = text_mode_query;
    s_context = context;
    return ESP_OK;
}

bool oguz_input_keyboard_present(void) {
    return s_keyboard_present;
}

uint8_t oguz_input_modifiers(void) {
    return s_keymap.modifiers;
}

esp_err_t oguz_input_init(void) {
    oguz_keymap_init(&s_keymap);
    if (oguz_i2c_bus() == NULL && oguz_i2c_init() != ESP_OK) return ESP_FAIL;

    if (oguz_i2c_probe(OGUZ_KEYBOARD_I2C_ADDRESS) != ESP_OK) {
        ESP_LOGW(TAG, "TCA8418 at 0x%02x absent; keyboard disabled safely", OGUZ_KEYBOARD_I2C_ADDRESS);
        return ESP_OK;
    }
    esp_err_t err = configure_tca8418();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "TCA8418 setup failed safely: %s", esp_err_to_name(err));
        return ESP_OK;
    }
    s_keyboard_present = true;

    gpio_set_intr_type(OGUZ_KEYBOARD_PIN_INTERRUPT, GPIO_INTR_NEGEDGE);
    err = gpio_install_isr_service(ESP_INTR_FLAG_SHARED);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    if (xTaskCreate(input_task, "oguz_input", 3584, NULL, 6, &s_task) != pdPASS) return ESP_ERR_NO_MEM;
    if ((err = gpio_isr_handler_add(OGUZ_KEYBOARD_PIN_INTERRUPT, keyboard_isr, NULL)) != ESP_OK) return err;

    ESP_LOGI(TAG, "TCA8418 56-key + Turkish Alt layer + G0 button enabled");
    return ESP_OK;
}
