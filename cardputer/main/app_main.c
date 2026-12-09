#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "oguz_audio.h"
#include "oguz_board.h"
#include "oguz_i2c.h"
#include "oguz_imu.h"
#include "oguz_input.h"
#include "oguz_lvgl.h"
#include "oguz_power.h"
#include "oguz_preferences.h"

static const char *TAG="oguz_cep";
static void optional(const char *stage,esp_err_t err) {
    if (err!=ESP_OK) {
        ESP_LOGE(TAG,"BOOT optional %s: %s (display remains alive)",stage,esp_err_to_name(err));
        oguz_lvgl_show_boot_status("Çevre birimi hatası; menü çalışıyor");
    }
}
/* No radio, feed, media, recording, emulator or Bluetooth session starts at boot.
 * Every RF, playback and capture path needs an explicit user key. */
void app_main(void) {
    ESP_LOGI(TAG,"BOOT: rc30 connection lifecycle + pixel arcade, reference LCD profile");
    ESP_LOGI(TAG,"BOOT reset_reason=%d heap=%u",(int)esp_reset_reason(),(unsigned)esp_get_free_heap_size());
    esp_err_t err=nvs_flash_init();
    if (err==ESP_ERR_NVS_NO_FREE_PAGES || err==ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err=nvs_flash_erase();
        if (err==ESP_OK) err=nvs_flash_init();
    }
    oguz_preferences_t preferences;
    oguz_preferences_defaults(&preferences);
    if (err==ESP_OK) optional("preferences",oguz_preferences_load(&preferences));
    else ESP_LOGE(TAG,"NVS unavailable; default presentation settings: %s",esp_err_to_name(err));

    err=oguz_board_init();
    if (err==ESP_OK) err=oguz_lvgl_init(&preferences);
    if (err!=ESP_OK) {
        ESP_LOGE(TAG,"LCD/board failed: %s; staying alive for USB diagnostics",esp_err_to_name(err));
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    oguz_lvgl_show_boot_status("Ekran hazır; çevre birimleri hazırlanıyor");
    err=oguz_i2c_init();
    optional("i2c",err);
    if (err==ESP_OK) {
        optional("audio",oguz_audio_init());
        optional("volume",oguz_audio_set_volume(preferences.volume));
        if(preferences.volume)optional("startup",oguz_audio_startup());
        optional("keyboard",oguz_input_init());
        optional("input-handler",oguz_input_set_handler(oguz_lvgl_handle_input,oguz_lvgl_text_mode_query,NULL));
        optional("imu",oguz_imu_init());
    }
    optional("battery",oguz_power_init());
    oguz_power_set_brightness(preferences.brightness);
    oguz_board_confirm_ota();
    oguz_lvgl_show_boot_status("Hazır · rc32");
    ESP_LOGI(TAG,"BOOT complete: AAC/HLS + RSS retained; no autoplay or RF at boot");
}
