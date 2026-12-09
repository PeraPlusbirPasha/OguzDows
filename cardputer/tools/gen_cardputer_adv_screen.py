"""OğuzDows Cep — Cardputer ADV 240x135 pixel-art screen template.

The device panel is 240x135 (ST7789V2). Everything here is drawn on a 1:1
pixel grid with an 8-colour indexed palette, so the file loads on the board
without scaling or anti-aliasing. A 3x nearest-neighbour preview is written
next to it for review.
"""
from PIL import Image, ImageDraw

W, H = 240, 135

PALETTE = [
    (11, 15, 23),     # 0 BG      deep slate
    (17, 24, 35),     # 1 PANEL   panel / header
    (44, 56, 80),     # 2 LINE    frame
    (239, 237, 228),  # 3 WHITE   text
    (224, 166, 42),   # 4 AMBER   selection
    (124, 135, 152),  # 5 DIM     secondary text
    (111, 211, 162),  # 6 GREEN   wifi / battery
    (26, 34, 51),     # 7 DOT     texture
]
BG, PANEL, LINE, WHITE, AMBER, DIM, GREEN, DOT = range(8)

img = Image.new("P", (W, H), BG)


def px(x, y, c):
    if 0 <= x < W and 0 <= y < H:
        img.putpixel((int(x), int(y)), c)


def fill(x0, y0, x1, y1, c):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            px(x, y, c)


def box(x0, y0, x1, y1, c):
    for x in range(x0, x1 + 1):
        px(x, y0, c)
        px(x, y1, c)
    for y in range(y0, y1 + 1):
        px(x0, y, c)
        px(x1, y, c)


def line(x0, y0, x1, y1, c):
    dx, dy = abs(x1 - x0), abs(y1 - y0)
    sx = 1 if x0 < x1 else -1
    sy = 1 if y0 < y1 else -1
    err = dx - dy
    while True:
        px(x0, y0, c)
        if x0 == x1 and y0 == y1:
            return
        e2 = err * 2
        if e2 > -dy:
            err -= dy
            x0 += sx
        if e2 < dx:
            err += dx
            y0 += sy


def ring(cx, cy, r, c):
    x, y, d = r, 0, 1 - r
    while x >= y:
        for sx, sy in ((x, y), (y, x), (-x, y), (-y, x), (-x, -y), (-y, -x), (x, -y), (y, -x)):
            px(cx + sx, cy + sy, c)
        y += 1
        if d < 0:
            d += 2 * y + 1
        else:
            x -= 1
            d += 2 * (y - x) + 1


def disc(cx, cy, r, c):
    for y in range(-r, r + 1):
        for x in range(-r, r + 1):
            if x * x + y * y <= r * r + r // 2:
                px(cx + x, cy + y, c)


# ---------------------------------------------------------------- 3x5 font
# Rows separated by '/', '#' is ink. Lowercase reuses the uppercase shape:
# a 3x5 cell has no room for real lowercase at 240 px.
FONT = {
    'A': '.#./#.#/###/#.#/#.#', 'B': '##./#.#/##./#.#/##.', 'C': '.##/#../#../#../.##',
    'Ç': '.##/#../#../.##/..#', 'D': '##./#.#/#.#/#.#/##.', 'E': '###/#../##./#../###',
    'F': '###/#../##./#../#..', 'G': '.##/#../#.#/#.#/.##', 'Ğ': '###/#../#.#/#.#/.##',
    'H': '#.#/#.#/###/#.#/#.#', 'I': '.#./.#./.#./.#./.#.', 'K': '#.#/#.#/##./#.#/#.#',
    'L': '#../#../#../#../###', 'M': '#.#/###/###/#.#/#.#', 'N': '#.#/##./###/.##/#.#',
    'O': '.#./#.#/#.#/#.#/.#.', 'P': '##./#.#/##./#../#..', 'R': '##./#.#/##./#.#/#.#',
    'S': '.##/#../.#./..#/##.', 'Ş': '.##/#../.#./..#/##.', 'T': '###/.#./.#./.#./.#.',
    'U': '#.#/#.#/#.#/#.#/###', 'V': '#.#/#.#/#.#/.#./.#.', 'W': '#.#/#.#/###/###/#.#',
    'Y': '#.#/#.#/.#./.#./.#.', 'Z': '###/..#/.#./#../###',
    '0': '###/#.#/#.#/#.#/###', '1': '.#./##./.#./.#./###', '2': '##./..#/.#./#../###',
    '3': '###/..#/.##/..#/###', '4': '#.#/#.#/###/..#/..#', '5': '###/#../##./..#/##.',
    '6': '.##/#../###/#.#/###', '7': '###/..#/.#./.#./.#.', '8': '###/#.#/###/#.#/###',
    '9': '###/#.#/###/..#/##.',
    'ı': '.#./.#./.#./.#./.#.',
    '◄': '..#/.##/###/.##/..#', '►': '#../##./###/##./#..',
    '.': '.../.../.../.../.#.', ':': '.../.#./.../.#./...', '·': '.../.../.#./.../...',
    '/': '..#/..#/.#./#../#..', '%': '#.#/..#/.#./#../#.#',
    '[': '#../##./##./##./#..', ']': '..#/.##/.##/.##/..#',
    '-': '.../.../###/.../...', ',': '.../.../.../.#./#..',
    ' ': '.../.../.../.../...',
}

CHAR_W, CHAR_H, GAP = 3, 5, 1


def text(s, x, y, c=WHITE):
    cx = x
    for ch in s:
        glyph = FONT.get(ch) or FONT.get(ch.upper()) or FONT[' ']
        for row, pattern in enumerate(glyph.split('/')):
            for col, mark in enumerate(pattern):
                if mark == '#':
                    px(cx + col, y + row, c)
        cx += CHAR_W + GAP


def text_width(s):
    return len(s) * (CHAR_W + GAP) - GAP


def text_center(s, cx, y, c=WHITE):
    text(s, cx - text_width(s) // 2, y, c)


# ---------------------------------------------------------------- texture
for y in range(H):
    for x in range(W):
        if x % 4 == 0 and y % 4 == 0:
            px(x, y, DOT)

# ---------------------------------------------------------------- header
HEADER_H = 23
fill(0, 0, W - 1, HEADER_H, PANEL)
for x in range(W):
    px(x, HEADER_H, LINE)

# crescent + star mark
disc(11, 10, 5, AMBER)
disc(13, 9, 4, PANEL)
px(16, 6, WHITE)
px(15, 6, WHITE)
px(16, 7, WHITE)

# left block: mark, name, build state
text("OĞUZDOWS", 21, 5, WHITE)
text("v1.0 · rc31", 21, 13, AMBER)

# centre block: date and clock
text_center("09.12.2026", 120, 5, WHITE)
text_center("19:14", 120, 13, AMBER)

# right block: SD, Wi-Fi, battery
# microSD: 7x8 body, cut top-right corner, contact strips
for y in range(0, 8):
    for x in range(0, 7):
        edge = x == 0 or x == 6 or y == 0 or y == 7
        if y == 0 and x >= 5:
            edge = False
        if y == 1 and x == 6:
            edge = False
        if edge:
            px(177 + x, 4 + y, WHITE)
for x in range(1, 5):
    px(177 + x, 6, WHITE)
for x in range(1, 5):
    px(177 + x, 9, WHITE)

# Wi-Fi: three short arcs over a dot
for cx, w, y in ((192, 7, 7), (192, 5, 9), (192, 3, 11)):
    for x in range(cx - w // 2, cx + w // 2 + 1):
        px(x, y, GREEN)
px(192, 13, GREEN)

# battery: shell, terminal, charge
box(205, 5, 215, 10, WHITE)
fill(216, 6, 216, 9, WHITE)
fill(207, 7, 214, 8, GREEN)
text("96%", 205, 12, AMBER)
text("4.1V", 223, 12, DIM)

# ---------------------------------------------------------------- tiles
TILE_X, TILE_Y, TILE_W, TILE_H, GAP_X, GAP_Y = 9, 28, 70, 38, 6, 5
TILES = [
    (TILE_X, TILE_Y), (TILE_X + TILE_W + GAP_X, TILE_Y), (TILE_X + 2 * (TILE_W + GAP_X), TILE_Y),
    (TILE_X, TILE_Y + TILE_H + GAP_Y), (TILE_X + TILE_W + GAP_X, TILE_Y + TILE_H + GAP_Y),
    (TILE_X + 2 * (TILE_W + GAP_X), TILE_Y + TILE_H + GAP_Y),
]
LABELS = ["MEDYA", "RADYO", "HABER", "ARAÇLAR", "OYUN", "AYARLAR"]


def sprite(rows, x, y, c):
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch != '.':
                px(x + i, y + j, c if ch == '#' else (AMBER if ch == 'o' else DIM))


def icon_media(x, y):
    sprite([
        '##############',
        '#............#',
        '#..##....##..#',
        '#..##....##..#',
        '#............#',
        '#....####....#',
        '#...#....#...#',
        '#....####....#',
        '##############',
    ], x, y + 4, WHITE)
    sprite([
        '...##...',
        '..#..#..',
        '.#....#.',
        '#......#',
        '#......#',
        '###..###',
        '###..###',
        '###..###',
    ], x + 15, y + 2, WHITE)


def icon_radio(x, y):
    # antenna
    line(x + 15, y + 1, x + 12, y + 5, WHITE)
    px(x + 15, y, AMBER)
    # body
    box(x + 1, y + 6, x + 16, y + 14, WHITE)
    fill(x + 3, y + 8, x + 9, y + 11, DIM)
    fill(x + 4, y + 9, x + 8, y + 10, BG)
    px(x + 12, y + 9, AMBER)
    px(x + 14, y + 9, AMBER)
    px(x + 12, y + 11, WHITE)
    px(x + 14, y + 11, WHITE)
    for x2 in range(x + 3, x + 15):
        px(x2, y + 13, LINE)


def icon_news(x, y):
    box(x + 3, y + 3, x + 19, y + 13, WHITE)
    for x2 in range(x + 5, x + 18):
        px(x2, y + 5, WHITE)
    for x2 in range(x + 5, x + 18):
        px(x2, y + 6, LINE)
    for row in range(3):
        for x2 in range(x + 5, x + 12):
            if (x2 + row) % 3:
                px(x2, y + 8 + row, DIM)
    for x2 in range(x + 14, x + 18):
        px(x2, y + 8, DIM)
        px(x2, y + 10, DIM)
        px(x2, y + 12, DIM)


def icon_tools(x, y):
    # crossed wrench and screwdriver
    for i in range(11):
        px(x + 3 + i, y + 13 - i, WHITE)
        px(x + 4 + i, y + 13 - i, WHITE)
        px(x + 20 - i, y + 13 - i, WHITE)
        px(x + 21 - i, y + 13 - i, WHITE)
    ring(x + 4, y + 3, 2, WHITE)
    fill(x + 19, y + 1, x + 21, y + 4, AMBER)
    px(x + 20, y + 5, WHITE)


def icon_games(x, y):
    box(x + 3, y + 5, x + 20, y + 13, WHITE)
    for dx, dy in ((0, 0), (1, 0), (2, 0), (1, 1), (1, -1)):
        px(x + 7 + dx, y + 9 + dy, WHITE)
    px(x + 15, y + 8, AMBER)
    px(x + 16, y + 8, AMBER)
    px(x + 16, y + 9, AMBER)
    px(x + 18, y + 9, AMBER)
    px(x + 17, y + 10, AMBER)
    px(x + 5, y + 12, LINE)
    px(x + 18, y + 12, LINE)


def icon_settings(x, y):
    cx, cy = x + 12, y + 8
    ring(cx, cy, 5, WHITE)
    disc(cx, cy, 2, BG)
    ring(cx, cy, 2, AMBER)
    for dx, dy in ((0, -7), (5, -5), (7, 0), (5, 5), (0, 7), (-5, 5), (-7, 0), (-5, -5)):
        fill(cx + dx - 1, cy + dy - 1, cx + dx, cy + dy - 1 + 1, WHITE)


ICONS = [icon_media, icon_radio, icon_news, icon_tools, icon_games, icon_settings]


def corner_ticks(x0, y0, x1, y1, c):
    for cx, cy, dx, dy in ((x0, y0, 1, 1), (x1, y0, -1, 1), (x0, y1, 1, -1), (x1, y1, -1, -1)):
        for i in range(1, 4):
            px(cx + dx * i, cy, c)
            px(cx, cy + dy * i, c)


for idx, ((x0, y0), label) in enumerate(zip(TILES, LABELS)):
    selected = idx == 0
    fill(x0, y0, x0 + TILE_W - 1, y0 + TILE_H - 1, PANEL)
    box(x0, y0, x0 + TILE_W - 1, y0 + TILE_H - 1, AMBER if selected else LINE)
    if selected:
        corner_ticks(x0, y0, x0 + TILE_W - 1, y0 + TILE_H - 1, AMBER)
    ICONS[idx](x0 + (TILE_W - 24) // 2, y0 + 5)
    text_center(label, x0 + TILE_W // 2, y0 + 27, AMBER if selected else WHITE)

# ---------------------------------------------------------------- footer
FOOT_Y = 111
fill(0, FOOT_Y, W - 1, H - 1, BG)
for x in range(W):
    px(x, FOOT_Y, LINE)
text("MEDYA: SD karttan MP3/WAV", 6, 116, WHITE)
text("Durdur: Geri · Ses: ◄ ►", 6, 124, DIM)
text("Seç · ENTER Aç", 174, 116, WHITE)

# ---------------------------------------------------------------- save
flat = []
for r, g, b in PALETTE:
    flat += [r, g, b]
flat += [0, 0, 0] * (256 - len(PALETTE))
img.putpalette(flat)

target = __file__.rsplit("\\", 1)[0].rsplit("/", 1)[0] + "/cardputer-adv-screen-template.png"
img.save(target)
img.resize((W * 3, H * 3), Image.NEAREST).convert("RGB").save(
    target.replace("template", "preview"))
print("saved", img.size, img.mode, target)
