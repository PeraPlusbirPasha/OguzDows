#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define OGUZ_HLS_URL 512
#define OGUZ_HLS_SEGMENTS 12
typedef struct {
    char urls[OGUZ_HLS_SEGMENTS][OGUZ_HLS_URL];
    uint64_t sequence;
    unsigned count, target_seconds;
    bool master, end, unsupported;
} oguz_hls_playlist_t;
bool oguz_hls_resolve(const char *base, const char *uri, char *out, size_t cap);
bool oguz_hls_parse(const char *text, const char *base, oguz_hls_playlist_t *out);
/* Streaming MPEG-TS -> AAC ADTS elementary stream. Bounded, no heap. */
typedef bool (*oguz_hls_emit_t)(const uint8_t *, size_t, void *);
typedef struct {
    uint8_t packet[188]; size_t used;
    uint16_t pmt_pid, audio_pid;
    uint8_t pat[1024], pmt[1024]; size_t pat_len, pmt_len;
    uint8_t pes[264]; size_t pes_len, pes_need;
    bool pes_ready;
    int last_cc;
} oguz_ts_t;
void oguz_ts_init(oguz_ts_t *);
bool oguz_ts_feed(oguz_ts_t *, const uint8_t *, size_t, oguz_hls_emit_t, void *);
