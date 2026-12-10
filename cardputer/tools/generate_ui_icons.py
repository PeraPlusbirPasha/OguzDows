#!/usr/bin/env python3
"""Generate the 46x22 home-screen icon bitmaps and the 240x135 preview.

The firmware renders the same 4-bit role grids that this tool writes to
cardputer/main/oguz_ui_icons.h, so the committed preview PNG and the device
show one design instead of two drifting mock-ups.

Roles are palette slots, not colours: the LVGL side maps them to the active
theme, which keeps all nine themes readable.
"""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

W, H = 240, 135
ICON_W, ICON_H = 46, 22

# Palette roles shared with oguz_lvgl.c.
TRANSPARENT, INK, METAL_D, METAL, METAL_L, PLATE, ACCENT, TEXT, OK = range(9)

# Preview palette (RGB) for each role, matching the default "Gündüz · açık" theme.
PREVIEW = {
    INK: (42, 41, 35),
    METAL_D: (154, 147, 126),
    METAL: (207, 200, 179),
    METAL_L: (222, 215, 195),
    PLATE: (247, 243, 232),
    ACCENT: (178, 107, 31),
    TEXT: (42, 41, 35),
    OK: (62, 125, 82),
}
# Icons sit on the lighter stone tile, so their body/shadow need more contrast
# than the frame metal used by the rest of the preview.
ICON_PREVIEW = {**PREVIEW, METAL_D: (124, 117, 100), METAL: (179, 170, 148)}

SLATE = (236, 230, 215)
OLIVE = (222, 215, 195)
OLIVE_L = (207, 200, 179)
AMBER_D = (178, 107, 31)
GOLD_L = (255, 208, 112)
DIM = (111, 106, 92)

FONT = {
    'N': '#.#/##./###/.##/#.#', 'E': '###/#../##./#../###',
    'W': '#.#/#.#/###/###/#.#', 'S': '.##/#../.#./..#/##.',
    ' ': '.../.../.../.../...',
}


class Grid:
    def __init__(self, w=ICON_W, h=ICON_H):
        self.w, self.h = w, h
        self.px = [[TRANSPARENT] * w for _ in range(h)]

    def set(self, x, y, role):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[int(y)][int(x)] = role

    def fill(self, x0, y0, x1, y1, role):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.set(x, y, role)

    def box(self, x0, y0, x1, y1, role):
        for x in range(x0, x1 + 1):
            self.set(x, y0, role)
            self.set(x, y1, role)
        for y in range(y0, y1 + 1):
            self.set(x0, y, role)
            self.set(x1, y, role)

    def line(self, x0, y0, x1, y1, role):
        dx, dy = abs(x1 - x0), abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        err = dx - dy
        while True:
            self.set(x0, y0, role)
            if x0 == x1 and y0 == y1:
                return
            e2 = err * 2
            if e2 > -dy:
                err -= dy
                x0 += sx
            if e2 < dx:
                err += dx
                y0 += sy

    def ring(self, cx, cy, r, role):
        x, y, d = r, 0, 1 - r
        while x >= y:
            for sx, sy in ((x, y), (y, x), (-x, y), (-y, x), (-x, -y), (-y, -x), (x, -y), (y, -x)):
                self.set(cx + sx, cy + sy, role)
            y += 1
            if d < 0:
                d += 2 * y + 1
            else:
                x -= 1
                d += 2 * (y - x) + 1

    def disc(self, cx, cy, r, role):
        for y in range(-r, r + 1):
            for x in range(-r, r + 1):
                if x * x + y * y <= r * r + r // 2:
                    self.set(cx + x, cy + y, role)

    def text(self, s, x, y, role):
        cx = x
        for ch in s:
            glyph = FONT.get(ch.upper()) or FONT[' ']
            for row, pattern in enumerate(glyph.split('/')):
                for col, mark in enumerate(pattern):
                    if mark == '#':
                        self.set(cx + col, y + row, role)
            cx += 4

    def plate(self, x0, y0, x1, y1):
        """Metal plate: ink outline, lit top-left, shadow bottom-right."""
        self.fill(x0, y0, x1, y1, METAL)
        self.box(x0, y0, x1, y1, INK)
        for x in range(x0 + 1, x1):
            self.set(x, y0 + 1, METAL_L)
            self.set(x, y1 - 1, METAL_D)
        for y in range(y0 + 1, y1):
            self.set(x0 + 1, y, METAL_L)
            self.set(x1 - 1, y, METAL_D)


def icon_media(x, y):
    g = Grid()
    # Headphones on the left.
    for dx, dy in ((4, 4), (3, 5), (2, 6), (1, 7), (5, 4), (6, 5), (7, 6)):
        g.set(x + 4 + (dx - 4), y + dy, METAL_L)
    g.fill(x + 1, y + 8, x + 2, y + 12, METAL_L)
    g.fill(x + 6, y + 8, x + 7, y + 12, METAL_L)
    g.set(x + 1, y + 9, METAL_D)
    g.set(x + 7, y + 9, METAL_D)
    # Cassette body.
    g.plate(x + 10, y + 3, x + 43, y + 20)
    g.box(x + 13, y + 6, x + 40, y + 15, INK)
    g.fill(x + 14, y + 7, x + 39, y + 14, PLATE)
    g.disc(x + 20, y + 10, 3, METAL_L)
    g.disc(x + 33, y + 10, 3, METAL_L)
    g.disc(x + 20, y + 10, 1, PLATE)
    g.disc(x + 33, y + 10, 1, PLATE)
    for xx in range(x + 23, x + 31):
        g.set(xx, y + 10, METAL_D)
    g.fill(x + 21, y + 16, x + 32, y + 19, METAL_D)
    g.set(x + 24, y + 17, PLATE)
    g.set(x + 29, y + 17, PLATE)
    return g


def icon_radio(x, y):
    g = Grid()
    g.plate(x + 2, y + 6, x + 35, y + 20)
    g.line(x + 32, y + 6, x + 40, y, METAL_L)
    g.set(x + 40, y, ACCENT)
    g.fill(x + 5, y + 9, x + 13, y + 18, PLATE)
    for yy in range(y + 10, y + 18, 2):
        for xx in range(x + 6, x + 13, 2):
            g.set(xx, yy, METAL_L)
    g.fill(x + 16, y + 9, x + 28, y + 13, PLATE)
    g.set(x + 20, y + 10, ACCENT)
    g.set(x + 21, y + 10, ACCENT)
    for xx in range(x + 17, x + 28, 3):
        g.set(xx, y + 12, METAL_D)
    g.fill(x + 30, y + 9, x + 32, y + 11, METAL_L)
    g.set(x + 31, y + 10, METAL_D)
    return g


def icon_news(x, y):
    g = Grid()
    g.fill(x + 8, y + 1, x + 37, y + 20, METAL_L)
    g.box(x + 8, y + 1, x + 37, y + 20, INK)
    g.fill(x + 9, y + 2, x + 36, y + 19, METAL)
    g.fill(x + 9, y + 2, x + 36, y + 8, PLATE)
    g.text('NEWS', x + 15, y + 3, TEXT)
    for row in range(8):
        for col in range(4):
            if (row + col) % 5 != 4:
                g.set(x + 11 + col * 2, y + 11 + row, METAL_D)
    for row in range(8):
        for col in range(3):
            g.set(x + 24 + col * 2, y + 11 + row, METAL_L)
    for yy in range(y + 2, y + 20):
        g.set(x + 37, yy, METAL_D)
    return g


def gear(g, cx, cy, r, body=METAL_L, hole=PLATE):
    g.disc(cx, cy, r, body)
    g.ring(cx, cy, r, METAL_D)
    for dx, dy in ((0, -r - 1), (r + 1, 0), (0, r + 1), (-r - 1, 0),
                   (r, -r), (-r, -r), (r, r), (-r, r)):
        g.fill(cx + dx - 1, cy + dy - 1, cx + dx + 1, cy + dy + 1, body)
        g.set(cx + dx, cy + dy, body)
    g.disc(cx, cy, max(1, r // 3), hole)
    g.ring(cx, cy, max(1, r // 3), METAL_D)


def icon_tools(x, y):
    g = Grid()
    # Thick wrench shaft, bottom left to top right.
    ax, ay, bx, by = x + 3, y + 19, x + 25, y + 8
    for w in range(4):
        g.line(ax, ay + w, bx, by + w, METAL_L)
    g.line(ax, ay + 4, bx + 1, by + 4, INK)
    g.line(ax - 1, ay, ax + 1, ay + 2, INK)
    # Open jaw.
    for rr, role in ((6, INK), (5, METAL_L)):
        jx, jy, d = rr, 0, 1 - rr
        while jx >= jy:
            for sx, sy in ((jx, jy), (jy, jx), (-jy, jx), (-jx, jy),
                           (-jx, -jy), (-jy, -jx), (jy, -jx), (jx, -jy)):
                if sx > 1 and sy < -1:
                    continue
                g.set(x + 32 + sx, y + 5 + sy, role)
            jy += 1
            if d < 0:
                d += 2 * jy + 1
            else:
                jx -= 1
                d += 2 * (jy - jx) + 1
    g.disc(x + 32, y + 5, 2, PLATE)
    gear(g, x + 38, y + 16, 4)
    return g


def icon_games(x, y):
    g = Grid()
    g.fill(x + 2, y + 5, x + 43, y + 20, METAL)
    g.disc(x + 5, y + 14, 5, METAL)
    g.disc(x + 40, y + 14, 5, METAL)
    g.box(x + 2, y + 5, x + 43, y + 20, INK)
    for xx in range(x + 4, x + 42):
        g.set(xx, y + 6, METAL_L)
        g.set(xx, y + 19, METAL_D)
    # D-pad.
    g.fill(x + 5, y + 11, x + 14, y + 15, METAL_D)
    g.fill(x + 8, y + 8, x + 11, y + 18, METAL_D)
    g.set(x + 9, y + 12, METAL)
    # Face buttons.
    g.disc(x + 26, y + 9, 2, PLATE)
    g.disc(x + 32, y + 9, 2, ACCENT)
    g.disc(x + 26, y + 16, 2, ACCENT)
    g.disc(x + 32, y + 16, 2, PLATE)
    for yy in range(y + 8, y + 18):
        g.set(x + 20, yy, METAL_D)
    return g


def icon_settings(x, y):
    g = Grid()
    gear(g, x + 16, y + 11, 9)
    gear(g, x + 35, y + 16, 5, METAL, PLATE)
    return g


ICON_BUILDERS = [icon_media, icon_radio, icon_news, icon_tools, icon_games, icon_settings]
ICONS = [builder(0, 0) for builder in ICON_BUILDERS]


def nibble_rows(grid):
    """Pack two horizontal pixels per byte, low nibble first."""
    out = []
    for row in grid.px:
        packed = []
        for i in range(0, grid.w, 2):
            left = row[i] & 0x0F
            right = (row[i + 1] & 0x0F) if i + 1 < grid.w else 0
            packed.append(left | (right << 4))
        out.append(packed)
    return out


def header_text():
    lines = [
        '/* Auto-generated by cardputer/tools/generate_ui_icons.py. Do not edit by hand.',
        ' * 46x22 4-bit role grids; roles map to the active theme palette at draw time.',
        ' * 0=transparent 1=ink 2=metal_d 3=metal 4=metal_l 5=plate 6=accent 7=text 8=ok',
        ' */',
        '#pragma once',
        '',
        '#include <stdint.h>',
        '',
        '#define OGUZ_UI_ICON_W 46',
        '#define OGUZ_UI_ICON_H 22',
        '#define OGUZ_UI_ICON_ROW_BYTES 23',
        '#define OGUZ_UI_ICON_COUNT 6',
        '',
        'typedef struct {',
        '    uint8_t rows[OGUZ_UI_ICON_H][OGUZ_UI_ICON_ROW_BYTES];',
        '} oguz_ui_icon_t;',
        '',
        'static const oguz_ui_icon_t OGUZ_UI_ICONS[OGUZ_UI_ICON_COUNT] = {',
    ]
    names = ['media', 'radio', 'news', 'tools', 'games', 'settings']
    for name, grid in zip(names, ICONS):
        lines.append('    { /* %s */ {' % name)
        for row in nibble_rows(grid):
            lines.append('        {' + ', '.join('0x%02x' % b for b in row) + '},')
        lines.append('    } },')
    lines += ['};', '']
    return '\n'.join(lines)


def draw_icon(img, grid, x0, y0):
    for y in range(grid.h):
        for x in range(grid.w):
            role = grid.px[y][x]
            if role:
                img.putpixel((x0 + x, y0 + y), ICON_PREVIEW[role])


def render_preview(path):
    img = Image.new('RGB', (W, H), SLATE)
    draw = ImageDraw.Draw(img)
    font_path = Path(__file__).resolve().parent / 'fonts/Montserrat-Medium.ttf'
    font = ImageFont.truetype(str(font_path), 9)
    small = ImageFont.truetype(str(font_path), 8)

    def text(s, x, y, fill, anchor='la', f=None):
        draw.text((x, y), s, fill=fill, font=f or font, anchor=anchor)

    def fill(x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                if 0 <= x < W and 0 <= y < H:
                    img.putpixel((x, y), c)

    def box(x0, y0, x1, y1, c):
        for x in range(x0, x1 + 1):
            img.putpixel((x, y0), c)
            img.putpixel((x, y1), c)
        for y in range(y0, y1 + 1):
            img.putpixel((x0, y), c)
            img.putpixel((x1, y), c)

    def disc(cx, cy, r, c):
        for y in range(-r, r + 1):
            for x in range(-r, r + 1):
                if x * x + y * y <= r * r + r // 2:
                    img.putpixel((cx + x, cy + y), c)

    # Metal frame with rivets.
    box(0, 0, W - 1, H - 1, PREVIEW[METAL_D])
    box(1, 1, W - 2, H - 2, PREVIEW[INK])
    box(2, 2, W - 3, H - 3, PREVIEW[METAL])
    for cx, cy in ((5, 5), (W - 6, 5), (5, H - 6), (W - 6, H - 6)):
        disc(cx, cy, 1, PREVIEW[METAL_L])
        img.putpixel((cx, cy), PREVIEW[INK])

    # Status bar.
    fill(3, 3, W - 4, 21, SLATE)
    box(3, 21, W - 4, 21, PREVIEW[METAL_D])
    disc(9, 11, 4, PREVIEW[ACCENT])
    disc(11, 10, 3, SLATE)
    fill(17, 4, 120, 15, SLATE)
    fill(17, 13, 120, 21, SLATE)
    # Status icons.
    fill(186, 6, 192, 13, PREVIEW[METAL_L])
    fill(187, 7, 191, 12, SLATE)
    img.putpixel((192, 6), SLATE)
    img.putpixel((192, 7), SLATE)
    for x in range(187, 192):
        img.putpixel((x, 8), PREVIEW[METAL_L])
        img.putpixel((x, 11), PREVIEW[METAL_L])
    for cx, wdt, yy in ((203, 7, 9), (203, 5, 11), (203, 3, 13)):
        for x in range(cx - wdt // 2, cx + wdt // 2 + 1):
            img.putpixel((x, yy), PREVIEW[OK])
    box(211, 7, 223, 13, PREVIEW[METAL_L])
    fill(224, 9, 224, 11, PREVIEW[METAL_L])
    fill(213, 9, 221, 11, PREVIEW[OK])

    # Light working surface between the status bar and the footer.
    fill(3, 22, W - 4, 109, SLATE)

    # Tiles.
    tile_w, tile_h, gap_x, gap_y = 70, 38, 6, 4
    tiles = [(9 + col * (tile_w + gap_x), 26 + row * (tile_h + gap_y))
             for row in range(2) for col in range(3)]
    labels = ['MEDYA', 'RADYO', 'HABER', 'ARAÇLAR', 'OYUN', 'AYARLAR']
    for idx, ((x0, y0), label) in enumerate(zip(tiles, labels)):
        selected = idx == 0
        fill(x0, y0, x0 + tile_w - 1, y0 + tile_h - 1, OLIVE_L if selected else OLIVE)
        for y in range(y0, y0 + tile_h):
            for x in range(x0, x0 + tile_w):
                if (x * 3 + y * 5) % 11 == 0:
                    img.putpixel((x, y), OLIVE_L if not selected else PREVIEW[METAL_L])
        box(x0, y0, x0 + tile_w - 1, y0 + tile_h - 1, PREVIEW[INK])
        for x in range(x0 + 1, x0 + tile_w - 1):
            img.putpixel((x, y0 + 1), PREVIEW[METAL_D])
        for cx, cy in ((x0 + 3, y0 + 3), (x0 + tile_w - 4, y0 + 3),
                       (x0 + 3, y0 + tile_h - 4), (x0 + tile_w - 4, y0 + tile_h - 4)):
            img.putpixel((cx - 1, cy), PREVIEW[METAL_D])
            img.putpixel((cx + 1, cy), PREVIEW[METAL_D])
            img.putpixel((cx, cy - 1), PREVIEW[METAL_D])
            img.putpixel((cx, cy + 1), PREVIEW[METAL_D])
        # Label plate.
        fill(x0, y0 + tile_h - 12, x0 + tile_w - 1, y0 + tile_h - 1, PREVIEW[PLATE])
        for x in range(x0, x0 + tile_w):
            img.putpixel((x, y0 + tile_h - 12), PREVIEW[METAL_L] if not selected else PREVIEW[ACCENT])
        if selected:
            box(x0 - 2, y0 - 2, x0 + tile_w + 1, y0 + tile_h + 1, AMBER_D)
            box(x0, y0, x0 + tile_w - 1, y0 + tile_h - 1, PREVIEW[ACCENT])
            box(x0 + 1, y0 + 1, x0 + tile_w - 2, y0 + tile_h - 2, AMBER_D)
            for cx, cy, dx, dy in ((x0 + 2, y0 + 2, 1, 1), (x0 + tile_w - 3, y0 + 2, -1, 1),
                                   (x0 + 2, y0 + tile_h - 3, 1, -1), (x0 + tile_w - 3, y0 + tile_h - 3, -1, -1)):
                for i in range(4):
                    img.putpixel((cx + dx * i, cy), PREVIEW[ACCENT])
                    img.putpixel((cx, cy + dy * i), PREVIEW[ACCENT])
        draw_icon(img, ICONS[idx], x0 + (tile_w - ICON_W) // 2, y0 + 1)
        text(label, x0 + tile_w // 2, y0 + tile_h - 6,
             PREVIEW[ACCENT] if selected else PREVIEW[TEXT], anchor='mm')

    # Status text.
    text('OğuzDows v1.0', 17, 3, PREVIEW[TEXT])
    text('Hazır · rc38', 17, 12, PREVIEW[ACCENT])
    text('10.12.2026', 120, 3, PREVIEW[TEXT], anchor='ma')
    text('14:35', 120, 12, PREVIEW[ACCENT], anchor='ma')
    text('96% / 4.1V', 231, 12, PREVIEW[ACCENT], anchor='ra')

    # Footer plate.
    fill(3, 110, W - 4, H - 4, PREVIEW[PLATE])
    box(3, 110, W - 4, 110, PREVIEW[METAL_D])
    text('MEDYA: SD karttan MP3/WAV çal veya oynat...', 7, 111, PREVIEW[TEXT], f=small)
    text('←↑↓→ Seç · [ENTER] Aç · CARDPUTER ADV', 7, 121, PREVIEW[ACCENT], f=small)
    img.save(path)
    img.resize((W * 3, H * 3), Image.NEAREST).save(path.with_name('cardputer-adv-screen-preview.png'))
    img.resize((W * 2, H * 2), Image.NEAREST).save(path.with_name('cardputer-adv-screen-actual.png'))


def main():
    root = Path(__file__).resolve().parents[1]
    (root / 'main/oguz_ui_icons.h').write_text(header_text(), encoding='utf-8')
    render_preview(root / 'tools/cardputer-adv-screen-template.png')
    print('wrote oguz_ui_icons.h and 240x135 preview')


if __name__ == '__main__':
    main()
