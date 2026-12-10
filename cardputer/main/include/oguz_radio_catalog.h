#pragma once
#include <stddef.h>
#include <stdint.h>
#include "oguz_m3u.h"
/* Const flash catalog: no heap, no RAM copies of 38 stream URLs. */
#define OGUZ_RADIO_PRESET_COUNT 37
typedef struct {oguz_m3u_entry_t stream;const char *genre;uint16_t kbps;} oguz_radio_preset_t;
const oguz_radio_preset_t *oguz_radio_preset(size_t index);
