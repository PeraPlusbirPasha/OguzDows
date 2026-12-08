#!/usr/bin/env python3
"""Generate the LVGL 9 Turkish/Latin-1 fallback font paired with Montserrat 14.

LVGL 9.2.2's built-in `lv_font_montserrat_14` contains only ASCII (0x20-0x7F),
U+00B0, U+2022 and a small FontAwesome symbol set. Turkish letters (ÇçĞğİıÖöŞşÜü)
and typographic punctuation therefore render as placeholder boxes on Cardputer.

This script rasterizes the missing codepoints from SIL OFL Montserrat-Medium at
14 px / 4 bpp (matching LVGL's built-in font metrics) and emits a tiny primary
`lv_font_t` whose `.fallback` is `&lv_font_montserrat_14`.

Usage (host Python 3 with Pillow and fontTools):
    python3 cardputer/tools/generate_tr_font.py --check   # verify committed .c
    python3 cardputer/tools/generate_tr_font.py           # regenerate .c
"""
from __future__ import annotations

import argparse
import hashlib
import sys
from pathlib import Path

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
TTF_PATH = ROOT / 'tools/fonts/Montserrat-Medium.ttf'
OUTPUT_PATH = ROOT / 'main/oguz_font_tr.c'
SIZE_PX = 14
LINE_HEIGHT = 16
BASE_LINE = 3

# Turkish letters, Latin-1 supplement (accented track/feed titles) and common
# typography. Every entry must exist in the OFL Montserrat-Medium cmap.
CODEPOINTS = sorted(
    [0x00AB, 0x00B1, 0x00B7, 0x00BB]
    + list(range(0x00C0, 0x0100))
    + [0x011E, 0x011F, 0x0130, 0x0131, 0x0152, 0x0153, 0x015E, 0x015F]
    + [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x20BA]
    + [0x2190, 0x2191, 0x2192, 0x2193]
)
REQUIRED_TURKISH = {0x00C7, 0x00E7, 0x011E, 0x011F, 0x0130, 0x0131, 0x00D6, 0x00F6, 0x015E, 0x015F, 0x00DC, 0x00FC}


def pack_4bpp(pixels: list[int], width: int, height: int) -> bytes:
    # LVGL fmt_txt advances a continuous nibble index across rows.
    # Padding each odd-width row corrupts every following scanline.
    assert len(pixels)==width*height
    out=bytearray()
    for i in range(0,len(pixels),2):
        hi=pixels[i]&15
        lo=(pixels[i+1]&15) if i+1<len(pixels) else 0
        out.append((hi<<4)|lo)
    return bytes(out)


def generate() -> str:
    ttf_bytes = TTF_PATH.read_bytes()
    ttf_sha = hashlib.sha256(ttf_bytes).hexdigest()
    cmap = TTFont(str(TTF_PATH)).getBestCmap()
    missing = REQUIRED_TURKISH - set(cmap)
    if missing:
        raise SystemExit(f'Montserrat-Medium.ttf missing Turkish codepoints: {sorted(hex(c) for c in missing)}')

    font = ImageFont.truetype(str(TTF_PATH), SIZE_PX)
    ascent, _descent = font.getmetrics()
    bitmap = bytearray()
    dsc_rows = ['    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0}, /* id = 0 */']
    unicode_offsets: list[int] = []
    kept = 0
    range_start = CODEPOINTS[0]

    for cp in CODEPOINTS:
        if cp not in cmap:
            continue
        ch = chr(cp)
        # Render on a generous canvas, then trim transparent columns/rows like
        # lv_font_conv does with FreeType's hinted glyph bitmap.
        canvas = Image.new('L', (48, 48), 0)
        draw = ImageDraw.Draw(canvas)
        origin_x, origin_y = 8, 4
        draw.text((origin_x, origin_y), ch, font=font, fill=255)
        box = canvas.getbbox()
        adv_w = round(font.getlength(ch) * 16)
        if box is None:
            dsc_rows.append(
                f'    {{.bitmap_index = {len(bitmap)}, .adv_w = {adv_w}, .box_w = 0, .box_h = 0, '
                f'.ofs_x = 0, .ofs_y = 0}}, /* U+{cp:04X} */'
            )
        else:
            x0, y0, x1, y1 = box
            box_w, box_h = x1 - x0, y1 - y0
            cropped = canvas.crop(box)
            pixels = [(value + 8) // 17 for value in cropped.tobytes()]
            ofs_x = x0 - origin_x
            # Pillow places the baseline at origin_y + ascent. LVGL's fmt_txt
            # ofs_y is the glyph bottom relative to the baseline (negative for
            # descenders), verified against LVGL's own 'A'(0), 'g'(-3), '"'(5).
            baseline = origin_y + ascent
            ofs_y = baseline - y1
            stride = (box_w + 1) // 2
            if len(bitmap) + stride * box_h >= (1 << 20):
                raise SystemExit('fallback bitmap exceeds 20-bit LVGL index')
            dsc_rows.append(
                f'    {{.bitmap_index = {len(bitmap)}, .adv_w = {adv_w}, .box_w = {box_w}, .box_h = {box_h}, '
                f'.ofs_x = {ofs_x}, .ofs_y = {ofs_y}}}, /* U+{cp:04X} {ch} */'
            )
            bitmap.extend(pack_4bpp(pixels, box_w, box_h))
        unicode_offsets.append(cp - range_start)
        kept += 1

    last_cp = range_start + unicode_offsets[-1]
    range_length = last_cp - range_start + 1
    if range_length > 0xFFFF:
        raise SystemExit('cmap range exceeds uint16')

    bitmap_lines = []
    for i in range(0, len(bitmap), 12):
        bitmap_lines.append('    ' + ', '.join(f'0x{b:02x}' for b in bitmap[i:i + 12]) + ',')

    unicode_lines = []
    for i in range(0, len(unicode_offsets), 12):
        unicode_lines.append('    ' + ', '.join(f'0x{v:x}' for v in unicode_offsets[i:i + 12]) + ',')

    return f'''/* Auto-generated by cardputer/tools/generate_tr_font.py. Do not edit by hand.
 * Source typeface: Montserrat-Medium (SIL Open Font License 1.1, see
 * cardputer/tools/fonts/OFL.txt), SHA-256 {ttf_sha}.
 * 14 px, 4 bpp, {kept} non-ASCII glyphs; ASCII resolves via lv_font_montserrat_14.
 */
#include "oguz_font_tr.h"

#if LVGL_VERSION_MAJOR != 9
#error "oguz_font_tr_14 is generated for LVGL 9 fmt_txt descriptors"
#endif

static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {{
{chr(10).join(bitmap_lines)}
}};

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {{
{chr(10).join(dsc_rows)}
}};

static const uint16_t unicode_list_0[] = {{
{chr(10).join(unicode_lines)}
}};

static const lv_font_fmt_txt_cmap_t cmaps[] = {{
    {{
        .range_start = {range_start}, .range_length = {range_length}, .glyph_id_start = 1,
        .unicode_list = unicode_list_0, .glyph_id_ofs_list = NULL,
        .list_length = {len(unicode_offsets)}, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY,
    }},
}};

static const lv_font_fmt_txt_dsc_t font_dsc = {{
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 4,
    .kern_classes = 0,
    .bitmap_format = 0,
}};

const lv_font_t oguz_font_tr_14 = {{
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .release_glyph = NULL,
    .line_height = {LINE_HEIGHT},
    .base_line = {BASE_LINE},
    .subpx = LV_FONT_SUBPX_NONE,
    .kerning = LV_FONT_KERNING_NONE,
    .underline_position = -1,
    .underline_thickness = 1,
    .dsc = &font_dsc,
    .fallback = &lv_font_montserrat_14,
    .user_data = NULL,
}};
'''


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='fail if the committed C file differs')
    args = parser.parse_args()
    rendered = generate()
    if args.check:
        if not OUTPUT_PATH.is_file() or OUTPUT_PATH.read_text(encoding='utf-8') != rendered:
            print('oguz_font_tr.c is stale; run cardputer/tools/generate_tr_font.py', file=sys.stderr)
            return 1
        print('oguz_font_tr.c matches Montserrat-Medium.ttf generator output.')
        return 0
    OUTPUT_PATH.write_text(rendered, encoding='utf-8')
    print(f'Wrote {OUTPUT_PATH} ({len(rendered)} bytes).')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
