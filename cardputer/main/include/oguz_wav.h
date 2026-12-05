#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Bounded RIFF/WAVE PCM header parser (pure C, host-testable). */
#define OGUZ_WAV_MAX_SAMPLE_RATE 48000u
#define OGUZ_WAV_MIN_SAMPLE_RATE 8000u

typedef struct {
    uint16_t channels;        /* 1 or 2 */
    uint32_t sample_rate;     /* 8000..48000 Hz */
    uint16_t bits_per_sample; /* 8 or 16 */
    uint32_t data_offset;     /* byte offset of PCM payload in file */
    uint32_t data_bytes;      /* PCM payload length in bytes */
    uint32_t duration_ms;
} oguz_wav_info_t;

typedef enum {
    OGUZ_WAV_OK = 0,
    OGUZ_WAV_ERR_TRUNCATED,
    OGUZ_WAV_ERR_NOT_RIFF,
    OGUZ_WAV_ERR_FORMAT,      /* compressed / float / missing chunks */
    OGUZ_WAV_ERR_UNSUPPORTED, /* channel/rate/depth outside device limits */
} oguz_wav_result_t;

oguz_wav_result_t oguz_wav_parse(const uint8_t *header, size_t length, oguz_wav_info_t *out);
size_t oguz_wav_write_header(uint8_t out44[44], uint32_t sample_rate, uint16_t channels,
                             uint32_t data_bytes);
