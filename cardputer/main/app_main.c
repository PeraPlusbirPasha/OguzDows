#include "esp_log.h"
#include "nvs_flash.h"

#include "oguz_audio.h"
#include "oguz_board.h"
#include "oguz_input.h"
#include "oguz_lvgl.h"

static const char *TAG = "oguz_cep";

void app_main(void) {
    esp_err_t result = nvs_flash_init();
    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(result);

    ESP_ERROR_CHECK(oguz_board_init());
    ESP_ERROR_CHECK(oguz_input_init());
    ESP_ERROR_CHECK(oguz_audio_init());
    ESP_ERROR_CHECK(oguz_lvgl_init());
    oguz_lvgl_show_boot_status("donanım kabulü bekleniyor");
    ESP_LOGI(TAG, "No radio, feed, media, recording, emulator or Bluetooth session starts at boot.");
}
