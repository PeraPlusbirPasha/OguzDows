#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Minimal streaming PNG decoder for offline map tiles (rc80).
 *
 * Supports 8-bit (and 16-bit via high byte) non-interlaced PNGs: grayscale,
 * RGB, palette, gray+alpha and RGBA, with all five row filters. The zlib
 * stream is inflated with a small built-in inflate that keeps its 32 KiB
 * history window on the heap only while a tile is being decoded, so the
 * decoder costs 0 B of permanent BSS. Rows are produced one at a time as
 * RGBA8888, which lets the caller draw only the visible band of a 256x256
 * slippy tile (e.g. files written by O-NAV-Sync to /map/tiles/z/x/y.png).
 */
typedef struct oguz_png_dec oguz_png_dec_t;

/* Parse headers and prepare the inflate stream. NULL on any failure
 * (unsupported layout, allocation failure, not a PNG). */
oguz_png_dec_t *oguz_png_open(FILE *f);
void oguz_png_close(oguz_png_dec_t *d);

uint32_t oguz_png_width(const oguz_png_dec_t *d);
uint32_t oguz_png_height(const oguz_png_dec_t *d);

/* Decode the next row into rgba_out (width*4 bytes). Returns 1 on a row,
 * 0 when all rows are done, -1 on a decoding error. */
int oguz_png_next_row(oguz_png_dec_t *d, uint8_t *rgba_out);
