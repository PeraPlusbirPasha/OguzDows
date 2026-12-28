#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* radio-browser.info chart scanner (rc80, Archy Radio architecture).
 *
 * Parses a stations/search JSON array one flat object at a time (no DOM,
 * no heap) and keeps the first `cap` playable entries: MP3/AAC/AAC+
 * codecs, plus HLS entries the radio path can demux. Names and URLs are
 * deduplicated by name. String escapes (including \\uXXXX) are decoded. */
#define OGUZ_CHART_MAX 24

typedef struct {
    char name[48];
    char url[256];
    uint8_t codec; /* 0 = unknown, 1 = MP3, 2 = AAC (hint for the player) */
} oguz_chart_entry_t;

size_t oguz_charts_parse(const char *json, size_t len, oguz_chart_entry_t *out, size_t cap);
