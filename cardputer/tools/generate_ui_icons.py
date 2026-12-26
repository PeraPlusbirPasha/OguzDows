#!/usr/bin/env python3
"""Generate the 46x13 home-screen icon bitmaps and the 240x135 preview.

rc50: the home grid has nine tiles (MEDYA, RADYO, HABER, ARAÇLAR, OYUN,
AYARLAR, BELLEK, M.LAUNCH, SD APPS). Each 70x27 tile keeps a 15 px icon
window above a 12 px label plate, so the icons are 46x13 role grids.

Roles are palette slots, not colours: the LVGL side maps them to the active
theme, which keeps all nine themes readable.
"""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

W, H = 240, 135
ICON_W, ICON_H = 46, 13
TILE_W, TILE_H = 70, 27

# Palette roles shared with oguz_lvgl.c.
TRANSPARENT, INK, METAL_D, METAL, METAL_L, PLATE, ACCENT, TEXT, OK = range(9)

PREVIEW = {
    INK: (26, 32, 25),
    METAL_D: (111, 117, 98),
    METAL: (135, 146, 122),
    METAL_L: (154, 162, 136),
    PLATE: (26, 32, 25),
    ACCENT: (224, 162, 58),
    TEXT: (236, 229, 204),
    OK: (143, 191, 114),
}
ICON_PREVIEW = {**PREVIEW, METAL_D: (111, 117, 98), METAL: (185, 181, 157)}

SLATE = (60, 71, 56)
OLIVE = (76, 87, 71)
OLIVE_L = (50, 62, 48)
AMBER_D = (120, 75, 20)
DIM = (174, 180, 155)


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
    """Çift nota: iki nota başlı, birleşik gövde."""
    g = Grid()
    g.disc(x + 9, y + 9, 2, METAL_L)
    g.disc(x + 27, y + 7, 2, METAL_L)
    g.set(x + 9, y + 9, PLATE)
    g.set(x + 27, y + 7, PLATE)
    g.fill(x + 11, y + 1, x + 12, y + 8, METAL_L)
    g.fill(x + 29, y + 1, x + 30, y + 6, METAL_L)
    g.fill(x + 11, y + 1, x + 30, y + 2, ACCENT)
    g.fill(x + 15, y + 6, x + 17, y + 8, METAL_D)
    g.fill(x + 33, y + 4, x + 35, y + 6, METAL_D)
    return g


def icon_radio(x, y):
    """Radyo kulesi + sinyal yayları + alıcı."""
    g = Grid()
    g.fill(x + 5, y + 1, x + 6, y + 9, METAL_L)
    g.fill(x + 3, y + 10, x + 8, y + 11, METAL_D)
    g.set(x + 5, y, ACCENT)
    g.set(x + 6, y, ACCENT)
    for r, role in ((3, METAL_L), (6, METAL_D), (9, METAL)):
        g.set(x + 5 + r, y + 4 - r // 2, role)
        g.set(x + 6 + r, y + 5 - r // 2, role)
        g.set(x + 9, y + 3, role)
    g.plate(x + 22, y + 3, x + 44, y + 11)
    g.box(x + 25, y + 5, x + 34, y + 9, INK)
    g.fill(x + 26, y + 6, x + 33, y + 8, PLATE)
    g.set(x + 28, y + 7, ACCENT)
    g.set(x + 31, y + 7, ACCENT)
    for xx in range(x + 37, x + 43, 2):
        g.set(xx, y + 6, METAL_D)
        g.set(xx, y + 8, METAL_D)
    return g


def icon_news(x, y):
    """Gazete: başlık bandı, sütunlar, katlanmış kenar."""
    g = Grid()
    g.fill(x + 8, y + 1, x + 37, y + 11, METAL_L)
    g.box(x + 8, y + 1, x + 37, y + 11, INK)
    g.fill(x + 10, y + 3, x + 35, y + 5, ACCENT)
    for row in range(4):
        for col in range(4):
            if (row + col) % 4 != 3:
                g.set(x + 11 + col * 2, y + 7 + row, INK)
        for col in range(3):
            g.set(x + 24 + col * 2, y + 7 + row, METAL_D)
    g.fill(x + 17, y, x + 28, y, PLATE)
    g.set(x + 9, y, METAL_L)
    return g


def icon_tools(x, y):
    """İngiliz anahtarı + dişli."""
    g = Grid()
    for w in range(2):
        g.line(x + 3, y + 10 + w, x + 21, y + 3 + w, METAL_L)
    g.line(x + 3, y + 12, x + 21, y + 5, INK)
    for dx, dy in ((0, 0), (20, -6)):
        g.disc(x + 22 + dx - 20, y + 2 + dy + 4, 3, INK)
        g.disc(x + 22 + dx - 20, y + 2 + dy + 4, 2, METAL_L)
    g.disc(x + 22, y + 2, 2, METAL_L)
    g.disc(x + 22, y + 2, 1, PLATE)
    g.disc(x + 36, y + 8, 4, METAL_L)
    g.ring(x + 36, y + 8, 4, METAL_D)
    for dx, dy in ((0, -5), (5, 0), (0, 5), (-5, 0)):
        g.fill(x + 36 + dx - 1, y + 8 + dy - 1, x + 36 + dx + 1, y + 8 + dy + 1, METAL_L)
    g.disc(x + 36, y + 8, 1, PLATE)
    return g


def icon_games(x, y):
    """Oyun kolu: D-pad, düğmeler, antenler."""
    g = Grid()
    g.fill(x + 12, y + 1, x + 13, y + 3, METAL_D)
    g.fill(x + 32, y + 1, x + 33, y + 3, METAL_D)
    g.fill(x + 8, y + 3, x + 38, y + 10, METAL_L)
    g.disc(x + 10, y + 8, 3, METAL_L)
    g.disc(x + 36, y + 8, 3, METAL_L)
    g.box(x + 8, y + 3, x + 38, y + 10, INK)
    g.fill(x + 10, y + 4, x + 36, y + 4, METAL_L)
    g.fill(x + 13, y + 6, x + 18, y + 7, PLATE)
    g.fill(x + 15, y + 4, x + 16, y + 9, PLATE)
    g.disc(x + 27, y + 6, 1, ACCENT)
    g.disc(x + 32, y + 8, 1, ACCENT)
    g.disc(x + 24, y + 8, 1, PLATE)
    return g


def gear(g, cx, cy, r, body=METAL_L, hole=PLATE):
    g.disc(cx, cy, r, body)
    g.ring(cx, cy, r, METAL_D)
    for dx, dy in ((0, -r - 1), (r + 1, 0), (0, r + 1), (-r - 1, 0)):
        g.fill(cx + dx - 1, cy + dy - 1, cx + dx + 1, cy + dy + 1, body)
    g.disc(cx, cy, max(1, r // 3), hole)


def icon_settings(x, y):
    g = Grid()
    gear(g, x + 16, y + 6, 5)
    gear(g, x + 34, y + 8, 3, METAL, PLATE)
    return g


def icon_memory(x, y):
    """RAM çipi: bacaklar, gövde, bellek hücreleri."""
    g = Grid()
    for xx in range(x + 5, x + 42, 4):
        g.fill(xx, y + 1, xx + 1, y + 2, METAL_D)
        g.fill(xx, y + 10, xx + 1, y + 11, METAL_D)
    g.fill(x + 3, y + 3, x + 43, y + 9, METAL_L)
    g.box(x + 3, y + 3, x + 43, y + 9, INK)
    for i in range(5):
        for j in range(2):
            g.fill(x + 6 + i * 8, y + 5 + j * 3, x + 10 + i * 8, y + 6 + j * 3,
                   ACCENT if (i + j) % 3 == 0 else PLATE)
    g.disc(x + 40, y + 4, 1, OK)
    return g


def icon_mlaunch(x, y):
    """Roket: gövde, pencere, kanatçıklar, alev."""
    g = Grid()
    g.fill(x + 21, y + 0, x + 22, y + 1, ACCENT)
    g.fill(x + 19, y + 2, x + 24, y + 8, METAL_L)
    g.box(x + 19, y + 2, x + 24, y + 8, INK)
    g.fill(x + 21, y + 3, x + 22, y + 4, PLATE)
    g.fill(x + 16, y + 7, x + 18, y + 10, METAL_D)
    g.fill(x + 25, y + 7, x + 27, y + 10, METAL_D)
    g.fill(x + 20, y + 9, x + 23, y + 10, METAL_D)
    g.fill(x + 21, y + 11, x + 22, y + 12, ACCENT)
    g.set(x + 8, y + 4, ACCENT)
    g.set(x + 12, y + 2, METAL_L)
    g.set(x + 35, y + 3, METAL_L)
    g.set(x + 38, y + 7, ACCENT)
    return g


def icon_sd_apps(x, y):
    """SD kart + 2x2 uygulama ızgarası."""
    g = Grid()
    g.fill(x + 5, y + 1, x + 17, y + 11, METAL_L)
    g.box(x + 5, y + 1, x + 17, y + 11, INK)
    g.fill(x + 8, y + 3, x + 14, y + 4, PLATE)
    for xx in range(x + 8, x + 15, 2):
        g.set(xx, y + 3, ACCENT)
    g.fill(x + 8, y + 6, x + 14, y + 9, PLATE)
    for col in range(3):
        g.set(x + 9 + col * 2, y + 7, METAL_D)
    g.set(x + 6, y + 2, INK)
    for gx in range(2):
        for gy in range(2):
            bx = x + 24 + gx * 10
            by = y + 1 + gy * 6
            g.fill(bx, by, bx + 7, by + 4, ACCENT if (gx + gy) == 0 else METAL_L)
            g.box(bx, by, bx + 7, by + 4, INK)
            g.fill(bx + 2, by + 2, bx + 5, by + 2, PLATE)
    return g


ICON_BUILDERS = [icon_media, icon_radio, icon_news, icon_tools, icon_games, icon_settings,
                 icon_memory, icon_mlaunch, icon_sd_apps]
ICON_NAMES = ['media', 'radio', 'news', 'tools', 'games', 'settings', 'memory', 'mlaunch', 'sdapps']
ICONS = [builder(0, 0) for builder in ICON_BUILDERS]


def nibble_rows(grid):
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
        ' * rc50: 46x13 4-bit role grids for the nine home tiles.',
        ' * 0=transparent 1=ink 2=metal_d 3=metal 4=metal_l 5=plate 6=accent 7=text 8=ok',
        ' */',
        '#pragma once',
        '',
        '#include <stdint.h>',
        '',
        '#define OGUZ_UI_ICON_W 46',
        '#define OGUZ_UI_ICON_H 13',
        '#define OGUZ_UI_ICON_ROW_BYTES 23',
        '#define OGUZ_UI_ICON_COUNT 9',
        '',
        'typedef struct {',
        '    uint8_t rows[OGUZ_UI_ICON_H][OGUZ_UI_ICON_ROW_BYTES];',
        '} oguz_ui_icon_t;',
        '',
        'static const oguz_ui_icon_t OGUZ_UI_ICONS[OGUZ_UI_ICON_COUNT] = {',
    ]
    for name, grid in zip(ICON_NAMES, ICONS):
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
    small = ImageFont.truetype(str(font_path), 8)

    def text(s, x, y, fill, anchor='la', f=None):
        draw.text((x, y), s, fill=fill, font=f or small, anchor=anchor)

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

    # Metal frame.
    box(0, 0, W - 1, H - 1, PREVIEW[METAL_D])
    box(1, 1, W - 2, H - 2, PREVIEW[INK])
    box(2, 2, W - 3, H - 3, PREVIEW[METAL])
    # Status bar.
    fill(3, 3, W - 4, 22, PREVIEW[INK])
    disc(9, 12, 3, PREVIEW[ACCENT])
    disc(11, 11, 2, PREVIEW[INK])
    text('OĞUZDOWS', 17, 12, PREVIEW[TEXT], anchor='lm')
    text('26.12.2026  19:40', 120, 12, PREVIEW[TEXT], anchor='mm', f=small)
    for i, wdt in enumerate((2, 4, 6, 8)):
        fill(182 + i * 4, 16 - wdt // 2, 184 + i * 4, 16 + wdt // 2, PREVIEW[OK])
    box(210, 8, 225, 16, PREVIEW[METAL_L])
    fill(212, 10, 223, 14, PREVIEW[OK])
    fill(226, 10, 227, 14, PREVIEW[METAL_L])
    fill(3, 23, W - 4, 109, SLATE)

    # Nine tiles: 70x27, x = 6 + col*76 (+ body offset 3), y = 26 + row*28.
    labels = ['MEDYA', 'RADYO', 'HABER', 'ARAÇLAR', 'OYUN', 'AYARLAR', 'BELLEK', 'M.LAUNCH', 'SD APPS']
    for idx, label in enumerate(labels):
        x0 = 9 + (idx % 3) * 76
        y0 = 26 + (idx // 3) * 28
        selected = idx == 0
        fill(x0, y0, x0 + TILE_W - 1, y0 + TILE_H - 1, OLIVE_L if selected else OLIVE)
        box(x0, y0, x0 + TILE_W - 1, y0 + TILE_H - 1, PREVIEW[METAL_L])
        for x in range(x0 + 1, x0 + TILE_W - 1):
            img.putpixel((x, y0 + 1), PREVIEW[METAL_D])
        # Label plate.
        fill(x0 + 1, y0 + TILE_H - 12, x0 + TILE_W - 2, y0 + TILE_H - 2, PREVIEW[PLATE])
        for x in range(x0 + 1, x0 + TILE_W - 1):
            img.putpixel((x, y0 + TILE_H - 12), PREVIEW[ACCENT] if selected else PREVIEW[METAL_L])
        draw_icon(img, ICONS[idx], x0 + (TILE_W - ICON_W) // 2, y0 + 1)
        text(label, x0 + TILE_W // 2, y0 + TILE_H - 6,
             PREVIEW[ACCENT] if selected else PREVIEW[TEXT], anchor='mm')
        if selected:
            for cx, cy, dx, dy in ((x0 + 1, y0 + 1, 1, 1), (x0 + TILE_W - 2, y0 + 1, -1, 1)):
                for i in range(4):
                    img.putpixel((cx + dx * i, cy), PREVIEW[ACCENT])
                    img.putpixel((cx, cy + dy * i), PREVIEW[ACCENT])

    # Footer.
    fill(3, 110, W - 4, H - 4, PREVIEW[INK])
    box(6, 113, 57, 127, PREVIEW[METAL_D])
    text('? Nedir?', 31, 120, PREVIEW[ACCENT], anchor='mm', f=small)
    text('SD karttan MP3/WAV çal veya mikrofonla WAV kaydet.', 64, 120, PREVIEW[TEXT], anchor='lm', f=small)
    img.save(path)
    img.resize((W * 3, H * 3), Image.NEAREST).save(path.with_name('cardputer-adv-screen-preview.png'))
    img.resize((W * 2, H * 2), Image.NEAREST).save(path.with_name('cardputer-adv-screen-actual.png'))


def main():
    root = Path(__file__).resolve().parents[1]
    (root / 'main/oguz_ui_icons.h').write_text(header_text(), encoding='utf-8')
    render_preview(root / 'tools/cardputer-adv-screen-template.png')
    print('wrote oguz_ui_icons.h (%d icons, %dx%d) and 240x135 preview' % (len(ICONS), ICON_W, ICON_H))


if __name__ == '__main__':
    main()
