#pragma once

#include "esp_err.h"

/* Codec configuration and PCM transport only. Decoders/recording policy are separate. */
esp_err_t oguz_audio_init(void);
