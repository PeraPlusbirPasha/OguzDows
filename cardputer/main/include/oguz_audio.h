#pragma once

#include <stdbool.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"

typedef enum {
    OGUZ_AUDIO_IDLE = 0,
    OGUZ_AUDIO_TONE,
    OGUZ_AUDIO_PLAYING,
    OGUZ_AUDIO_PAUSED,
    OGUZ_AUDIO_STREAMING,
    OGUZ_AUDIO_RECORDING,
} oguz_audio_mode_t;

typedef struct {
    oguz_audio_mode_t mode;
    bool codec_present;
    uint8_t volume;
    uint32_t sample_rate;
    uint16_t channels;
    uint32_t elapsed_ms;
    uint32_t duration_ms;
    uint32_t recorded_bytes;
    uint8_t stream_codec; /* 0 unknown, 1 MP3, 2 AAC-LC; decoder-confirmed */
    uint8_t queue_percent;
    bool queue_known;
    char detail[48];
} oguz_audio_status_t;

/* Producer (oguz_net) owns allocation and deletion; audio marks consumer_done. */
typedef struct {
    RingbufHandle_t ring;
    atomic_int codec; /* 0 = auto/MP3, 2 = AAC ADTS */
    atomic_bool producer_done;
    atomic_bool consumer_done;
    atomic_bool abort;
} oguz_stream_session_t;

esp_err_t oguz_audio_init(void);
/* Reserve the AAC arena before TLS/ring allocations fragment the heap. */
esp_err_t oguz_audio_prepare_aac(void);
esp_err_t oguz_audio_prepare_mp3(void); /* rc71 */
void oguz_audio_release_mp3(void); /* rc86: tuketici baslamadiysa scratch'i birak */
void oguz_audio_release_aac(void);
bool oguz_audio_present(void);
esp_err_t oguz_audio_set_volume(uint8_t percent);
esp_err_t oguz_audio_beep(uint16_t freq_hz, uint16_t duration_ms);
/* rc55: metni konus (TTS, en fazla ~150 karakter anlamli) */
esp_err_t oguz_audio_speak(const char *text);
/* rc57: uzun metni cumle sinirlarinda parcalayip sirayla konusur (haber tam metni). */
esp_err_t oguz_audio_speak_long(const char *text, size_t len);
esp_err_t oguz_audio_play_file(const char *path);
esp_err_t oguz_audio_play_stream(oguz_stream_session_t *session, const char *title);
void oguz_audio_pause_toggle(void);
void oguz_audio_stop(void);

/* Explicit user-initiated microphone capture to a 16 kHz mono WAV on SD. */
esp_err_t oguz_audio_record_start(const char *path, uint16_t max_seconds);
void oguz_audio_record_stop(void);

void oguz_audio_get_status(oguz_audio_status_t *out);

esp_err_t oguz_audio_startup(void);
