#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* User-supplied M3U playlist (/sdcard/oguz/radyo.m3u) — HTTPS MP3/AAC and HLS. */
#define OGUZ_M3U_MAX_ENTRIES 8
#define OGUZ_M3U_NAME_BYTES 40
#define OGUZ_M3U_URL_BYTES 256

typedef struct {
    char name[OGUZ_M3U_NAME_BYTES];
    char url[OGUZ_M3U_URL_BYTES];
} oguz_m3u_entry_t;

/* Validate a direct stream URL (HTTP or HTTPS): no userinfo, whitespace or
 * file/gopher schemes. HTTP is needed by Icecast stations that have no TLS
 * endpoint; HTTPS remains preferred by the built-in catalog. */
bool oguz_m3u_valid_stream_url(const char *url);

/* Backwards-compatible HTTPS-only predicate. */
bool oguz_m3u_valid_https_url(const char *url);

/* Parse an M3U/M3U8 text buffer; only HTTP(S) stream entries are kept. */
size_t oguz_m3u_parse(const char *text, size_t length, oguz_m3u_entry_t *out, size_t max_entries);
