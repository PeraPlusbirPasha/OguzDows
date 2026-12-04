#include "oguz_audio.h"
#include "oguz_cardputer_adv.h"

#include "esp_log.h"

static const char *TAG = "oguz_audio";

esp_err_t oguz_audio_init(void) {
    /*
     * The ES8311 needs a verified I2C register sequence and a physical
     * headphone/speaker/microphone acceptance run. Do not emit PCM or claim
     * playback/recording before that work exists.
     */
    ESP_LOGW(TAG, "ES8311/I2S profile recorded; audio remains disabled until hardware acceptance");
    ESP_LOGI(TAG, "I2S pins BCLK=%d WS=%d OUT=%d MIC=%d", OGUZ_AUDIO_I2S_BCLK,
             OGUZ_AUDIO_I2S_WS, OGUZ_AUDIO_I2S_SPEAKER_OUT, OGUZ_AUDIO_I2S_MIC_IN);
    return ESP_OK;
}
