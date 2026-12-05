#include "esp_log.h"
#include "nvs_flash.h"

#include "oguz_audio.h"
#include "oguz_board.h"
#include "oguz_i2c.h"
#include "oguz_imu.h"
#include "oguz_input.h"
#include "oguz_ir.h"
#include "oguz_lvgl.h"
#include "oguz_power.h"
#include "oguz_preferences.h"
#include "oguz_storage.h"

static const char *TAG = "oguz_cep";

void app_main(void) {
    esp_err_t result = nvs_flash_init();
    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(result);

    oguz_preferences_t preferences;
    ESP_ERROR_CHECK(oguz_preferences_load(&preferences));
    ESP_ERROR_CHECK(oguz_board_init());
    ESP_ERROR_CHECK(oguz_i2c_init());
    /* Early speaker/codec bring-up lets ES8311 registers settle before any
     * user-initiated microphone capture (M5Unified hardware bring-up order). */
    ESP_ERROR_CHECK(oguz_audio_init());
    ESP_ERROR_CHECK(oguz_audio_set_volume(preferences.volume));
    ESP_ERROR_CHECK(oguz_power_init());
    oguz_power_set_brightness(preferences.brightness);

    ESP_ERROR_CHECK(oguz_lvgl_init(&preferences));
    oguz_lvgl_show_boot_status("Donanım hazırlanıyor...");

    ESP_ERROR_CHECK(oguz_input_init());
    ESP_ERROR_CHECK(oguz_input_set_handler(oguz_lvgl_handle_input, oguz_lvgl_text_mode_query, NULL));
    /* Optional peripherals never abort boot when absent. */
    (void)oguz_imu_init();
    (void)oguz_ir_init();
    (void)oguz_storage_mount();

    /* Confirm a newly booted OTA image only after display, input, audio and
     * network tasks are all alive; failed boots roll back automatically. */
    oguz_board_confirm_ota();

    oguz_lvgl_show_boot_status("Hazır · v0.2.0");
    ESP_LOGI(TAG, "Boot complete. No radio, feed, media, recording, emulator or Bluetooth session starts at boot.");
}
