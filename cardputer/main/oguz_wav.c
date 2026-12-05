#include "oguz_wav.h"

#include <string.h>

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

oguz_wav_result_t oguz_wav_parse(const uint8_t *h, size_t len, oguz_wav_info_t *out) {
    if (out) memset(out, 0, sizeof(*out));
    if (!h || !out || len < 12) return OGUZ_WAV_ERR_TRUNCATED;
    if (memcmp(h, "RIFF", 4) != 0 || memcmp(h + 8, "WAVE", 4) != 0) return OGUZ_WAV_ERR_NOT_RIFF;

    bool have_fmt = false, have_data = false;
    uint16_t audio_format = 0, channels = 0, bits = 0, block_align = 0;
    uint32_t rate = 0, data_off = 0, data_len = 0;
    size_t pos = 12;
    while (pos + 8 <= len) {
        const uint8_t *chunk = h + pos;
        const uint32_t size = rd32(chunk + 4);
        pos += 8;
        if (memcmp(chunk, "fmt ", 4) == 0) {
            if (size < 16 || pos + 16 > len) return OGUZ_WAV_ERR_TRUNCATED;
            audio_format = rd16(h + pos);
            channels = rd16(h + pos + 2);
            rate = rd32(h + pos + 4);
            block_align = rd16(h + pos + 12);
            bits = rd16(h + pos + 14);
            have_fmt = true;
        } else if (memcmp(chunk, "data", 4) == 0) {
            data_off = (uint32_t)pos;
            data_len = size;
            have_data = true;
            break;
        }
        /* Chunks are word-aligned; guard overflow before advancing. */
        const uint64_t next = (uint64_t)pos + size + (size & 1u);
        if (next > len) {
            if (memcmp(chunk, "data", 4) == 0) break;
            return have_fmt ? OGUZ_WAV_ERR_TRUNCATED : OGUZ_WAV_ERR_TRUNCATED;
        }
        pos = (size_t)next;
    }

    if (!have_fmt || !have_data) return OGUZ_WAV_ERR_FORMAT;
    if (audio_format != 1 && audio_format != 0xfffe) return OGUZ_WAV_ERR_FORMAT;
    if (channels < 1 || channels > 2 || (bits != 8 && bits != 16)
        || rate < OGUZ_WAV_MIN_SAMPLE_RATE || rate > OGUZ_WAV_MAX_SAMPLE_RATE) {
        return OGUZ_WAV_ERR_UNSUPPORTED;
    }
    const uint16_t expected_align = (uint16_t)(channels * (bits / 8u));
    if (block_align != expected_align) return OGUZ_WAV_ERR_FORMAT;

    out->channels = channels;
    out->sample_rate = rate;
    out->bits_per_sample = bits;
    out->data_offset = data_off;
    out->data_bytes = data_len & ~(uint32_t)(expected_align - 1u);
    out->duration_ms = (uint32_t)(((uint64_t)out->data_bytes * 1000ull) / ((uint64_t)rate * expected_align));
    return OGUZ_WAV_OK;
}

size_t oguz_wav_write_header(uint8_t out44[44], uint32_t sample_rate, uint16_t channels,
                             uint32_t data_bytes) {
    if (!out44) return 0;
    if (channels == 0) channels = 1;
    const uint16_t block_align = (uint16_t)(channels * 2u);
    const uint32_t byte_rate = sample_rate * block_align;
    memcpy(out44, "RIFF", 4);
    wr32(out44 + 4, data_bytes + 36u);
    memcpy(out44 + 8, "WAVE", 4);
    memcpy(out44 + 12, "fmt ", 4);
    wr32(out44 + 16, 16u);
    wr16(out44 + 20, 1u); /* PCM */
    wr16(out44 + 22, channels);
    wr32(out44 + 24, sample_rate);
    wr32(out44 + 28, byte_rate);
    wr16(out44 + 32, block_align);
    wr16(out44 + 34, 16u);
    memcpy(out44 + 36, "data", 4);
    wr32(out44 + 40, data_bytes);
    return 44;
}
