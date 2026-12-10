#pragma once
#include <stddef.h>
#include <stdint.h>
#include "oguz_m3u.h"

/* rc41: 26'sı host ağ + codec denetiminden geçmiş, flash'ta sabit katalog. */
#define OGUZ_RADIO_PRESET_COUNT 26
#define OGUZ_RADIO_CODEC_MP3 1
#define OGUZ_RADIO_CODEC_AAC 2

typedef struct {
    oguz_m3u_entry_t stream;
    const char *genre;
    uint16_t kbps;
    uint8_t codec; /* 1 = MP3, 2 = AAC-LC ADTS */
} oguz_radio_preset_t;

const oguz_radio_preset_t *oguz_radio_preset(size_t index);
