#include "esp_log.h"
#include "nvs_flash.h"

#include "oguz_audio.h"
#include "oguz_board.h"
#include "oguz_input.h"
#include "oguz_lvgl.h"
#include "oguz_preferences.h"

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
    ESP_ERROR_CHECK(oguz_input_init());
    ESP_ERROR_CHECK(oguz_audio_init());
    ESP_ERROR_CHECK(oguz_lvgl_init(&preferences));
    ESP_ERROR_CHECK(oguz_input_set_handler(oguz_lvgl_handle_key, NULL));
    oguz_lvgl_show_boot_status("DONANIM KABULÜ BEKLİYOR");
    ESP_LOGI(TAG, "No radio, feed, media, recording, emulator or Bluetooth session starts at boot.");
}
