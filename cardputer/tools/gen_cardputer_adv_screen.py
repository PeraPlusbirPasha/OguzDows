"""OğuzDows Cep — Cardputer ADV 240x135 industrial pixel-art screen.

Layout follows the reference mock-up: metal-bevelled tiles on a slate frame,
amber selection with bracket corners, chunky label plates and a status bar.
Everything is drawn on a 1:1 grid with a 16-colour indexed palette, so the
PNG can be shown on the device without scaling. A 3x preview is written too.
"""
from PIL import Image

W, H = 240, 135

PALETTE = [
    (14, 20, 26),     # 0 INK      outline
    (27, 37, 48),     # 1 SLATE    background
    (74, 85, 96),     # 2 METAL_D  shadow bevel
    (110, 122, 114),  # 3 METAL    body metal
    (138, 150, 137),  # 4 METAL_L  highlight bevel
    (10, 15, 20),     # 5 PLATE    label strip
    (232, 169, 58),   # 6 AMBER    selection
    (138, 95, 22),    # 7 AMBER_D  selection shadow
    (242, 240, 230),  # 8 WHITE    primary text
    (147, 160, 168),  # 9 DIM      secondary text
    (111, 211, 162),  # 10 GREEN   wifi / charge
    (42, 52, 61),     # 11 SHADOW  deep line
    (92, 107, 87),    # 12 OLIVE   tile face
    (121, 135, 111),  # 13 OLIVE_L tile face lit
    (255, 208, 112),  # 14 GOLD_L  amber highlight
    (63, 74, 84),     # 15 PLATE_L  plate edge
]
(INK, SLATE, METAL_D, METAL, METAL_L, PLATE, AMBER, AMBER_D, WHITE, DIM,
 GREEN, SHADOW, OLIVE, OLIVE_L, GOLD_L, PLATE_L) = range(16)

img = Image.new("P", (W, H), SLATE)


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


def bevel(x0, y0, x1, y1, lit, shade):
    for x in range(x0, x1 + 1):
        px(x, y0, lit)
        px(x, y1, shade)
    for y in range(y0, y1 + 1):
        px(x0, y, lit)
        px(x1, y, shade)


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
    '.': '.../.../.../.../.#.', ':': '.../.#./.../.#./...', '·': '.../.../.#./.../...',
    '/': '..#/..#/.#./#../#..', '%': '#.#/..#/.#./#../#.#',
    '[': '#../##./##./##./#..', ']': '..#/.##/.##/.##/..#',
    '-': '.../.../###/.../...', ',': '.../.../.../.#./#..',
    '◄': '..#/.##/###/.##/..#', '►': '#../##./###/##./#..',
    '▲': '.#./###/#.#/.../...', '▼': '.../.../#.#/###/.#.',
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


def text_right(s, x1, y, c=WHITE):
    text(s, x1 - text_width(s) + 1, y, c)


# ------------------------------------------------------------------ frame
fill(0, 0, W - 1, H - 1, SLATE)
box(0, 0, W - 1, H - 1, METAL_D)
box(1, 1, W - 2, H - 2, INK)
box(2, 2, W - 3, H - 3, METAL)
for x in range(3, W - 3, 6):
    px(x, 2, METAL_L)
    px(x, H - 3, METAL_D)
for y in range(3, H - 3, 6):
    px(2, y, METAL_L)
    px(W - 3, y, METAL_D)
for cx, cy in ((5, 5), (W - 6, 5), (5, H - 6), (W - 6, H - 6)):
    disc(cx, cy, 1, METAL_L)
    px(cx, cy, INK)

# ------------------------------------------------------------------ status bar
fill(4, 4, W - 5, 27, SLATE)
for x in range(4, W - 4):
    px(x, 27, METAL_D)
    px(x, 28, INK)

disc(10, 12, 4, AMBER)
disc(12, 11, 3, SLATE)
px(15, 8, WHITE)
px(14, 8, WHITE)
px(15, 9, WHITE)

text("OĞUZDOWS v1.0", 20, 8, WHITE)
text("Hazır · rc33", 20, 16, AMBER)
text_center("09.12.2026", 124, 8, WHITE)
text_center("19:14", 124, 16, AMBER)

# SD card
fill(190, 7, 196, 14, METAL_L)
fill(191, 8, 195, 13, SLATE)
px(196, 7, SLATE)
px(196, 8, SLATE)
for x in range(191, 196):
    px(x, 9, METAL_L)
for x in range(191, 196):
    px(x, 12, METAL_L)
# Wi-Fi
for cx, w, y in ((203, 7, 10), (203, 5, 12), (203, 3, 14)):
    for x in range(cx - w // 2, cx + w // 2 + 1):
        px(x, y, GREEN)
# battery
box(210, 8, 221, 14, METAL_L)
fill(222, 10, 222, 12, METAL_L)
fill(212, 10, 219, 12, GREEN)
text_right("96% / 4.1V", W - 8, 17, AMBER)

# ------------------------------------------------------------------ tiles
TILE_W, TILE_H, GAP_X, GAP_Y = 70, 36, 6, 4
TILES = [(8 + col * (TILE_W + GAP_X), 32 + row * (TILE_H + GAP_Y))
         for row in range(2) for col in range(3)]
LABELS = ["MEDYA", "RADYO", "HABER", "ARAÇLAR", "OYUN", "AYARLAR"]


def tile(x0, y0, selected):
    face = OLIVE_L if selected else OLIVE
    fill(x0, y0, x0 + TILE_W - 1, y0 + TILE_H - 1, face)
    for y in range(y0, y0 + TILE_H):
        for x in range(x0, x0 + TILE_W):
            if (x * 3 + y * 5) % 11 == 0:
                px(x, y, OLIVE_L if not selected else METAL_L)
    bevel(x0, y0, x0 + TILE_W - 1, y0 + TILE_H - 1, METAL_L, METAL_D)
    box(x0 - 1, y0 - 1, x0 + TILE_W, y0 + TILE_H, INK)
    # inner shadow line under the top bevel
    for x in range(x0 + 1, x0 + TILE_W - 1):
        px(x, y0 + 1, METAL_D)
    # corner cross marks
    for cx, cy in ((x0 + 3, y0 + 3), (x0 + TILE_W - 4, y0 + 3),
                   (x0 + 3, y0 + TILE_H - 4), (x0 + TILE_W - 4, y0 + TILE_H - 4)):
        px(cx - 1, cy, METAL_D)
        px(cx + 1, cy, METAL_D)
        px(cx, cy - 1, METAL_D)
        px(cx, cy + 1, METAL_D)
    # label plate
    fill(x0, y0 + 26, x0 + TILE_W - 1, y0 + TILE_H - 1, PLATE)
    for x in range(x0, x0 + TILE_W):
        px(x, y0 + 26, METAL_L if not selected else AMBER)
    if selected:
        box(x0 - 2, y0 - 2, x0 + TILE_W + 1, y0 + TILE_H + 1, AMBER_D)
        box(x0, y0, x0 + TILE_W - 1, y0 + TILE_H - 1, AMBER)
        box(x0 + 1, y0 + 1, x0 + TILE_W - 2, y0 + TILE_H - 2, AMBER_D)
        for cx, cy, dx, dy in ((x0 + 2, y0 + 2, 1, 1), (x0 + TILE_W - 3, y0 + 2, -1, 1),
                               (x0 + 2, y0 + TILE_H - 3, 1, -1), (x0 + TILE_W - 3, y0 + TILE_H - 3, -1, -1)):
            for i in range(4):
                px(cx + dx * i, cy, AMBER)
                px(cx, cy + dy * i, AMBER)


ICON_W = 46


def plate(x0, y0, x1, y1):
    """Metal plate: ink outline, lit top-left, shadow bottom-right."""
    fill(x0, y0, x1, y1, METAL)
    box(x0, y0, x1, y1, INK)
    for x in range(x0 + 1, x1):
        px(x, y0 + 1, METAL_L)
        px(x, y1 - 1, METAL_D)
    for y in range(y0 + 1, y1):
        px(x0 + 1, y, METAL_L)
        px(x1 - 1, y, METAL_D)


def icon_media(x, y):
    # headphones on the left, cassette body 34x18 on the right
    for dx, dy in ((4, 4), (3, 5), (2, 6), (1, 7), (5, 4), (6, 5), (7, 6)):
        px(x + 4 + (dx - 4), y + dy, METAL_L)
    fill(x + 1, y + 8, x + 2, y + 12, METAL_L)
    fill(x + 6, y + 8, x + 7, y + 12, METAL_L)
    px(x + 1, y + 9, METAL_D)
    px(x + 7, y + 9, METAL_D)
    plate(x + 10, y + 3, x + 43, y + 20)
    box(x + 13, y + 6, x + 40, y + 15, INK)
    fill(x + 14, y + 7, x + 39, y + 14, PLATE)
    disc(x + 20, y + 10, 3, METAL_L)
    disc(x + 33, y + 10, 3, METAL_L)
    disc(x + 20, y + 10, 1, PLATE)
    disc(x + 33, y + 10, 1, PLATE)
    for xx in range(x + 23, x + 31):
        px(xx, y + 10, METAL_D)
    fill(x + 21, y + 16, x + 32, y + 19, METAL_D)
    px(x + 24, y + 17, PLATE)
    px(x + 29, y + 17, PLATE)


def icon_radio(x, y):
    plate(x + 2, y + 6, x + 35, y + 20)
    line(x + 32, y + 6, x + 40, y, METAL_L)
    px(x + 40, y, AMBER)
    fill(x + 5, y + 9, x + 13, y + 18, PLATE)
    for yy in range(y + 10, y + 18, 2):
        for xx in range(x + 6, x + 13, 2):
            px(xx, yy, METAL_L)
    fill(x + 16, y + 9, x + 28, y + 13, PLATE)
    px(x + 20, y + 10, AMBER)
    px(x + 21, y + 10, AMBER)
    for xx in range(x + 17, x + 28, 3):
        px(xx, y + 12, METAL_D)
    fill(x + 30, y + 9, x + 32, y + 11, METAL_L)
    px(x + 31, y + 10, METAL_D)


def icon_news(x, y):
    fill(x + 8, y + 1, x + 37, y + 20, METAL_L)
    box(x + 8, y + 1, x + 37, y + 20, INK)
    fill(x + 9, y + 2, x + 36, y + 19, METAL)
    fill(x + 9, y + 2, x + 36, y + 8, PLATE)
    text("NEWS", x + 15, y + 3, WHITE)
    for row in range(8):
        for col in range(4):
            if (row + col) % 5 != 4:
                px(x + 11 + col * 2, y + 11 + row, METAL_D)
    for row in range(8):
        for col in range(3):
            px(x + 24 + col * 2, y + 11 + row, METAL_L)
    for yy in range(y + 2, y + 20):
        px(x + 37, yy, METAL_D)


def gear(cx, cy, r, body=METAL_L, hole=PLATE):
    disc(cx, cy, r, body)
    ring(cx, cy, r, METAL_D)
    for dx, dy in ((0, -r - 1), (r + 1, 0), (0, r + 1), (-r - 1, 0),
                   (r, -r), (-r, -r), (r, r), (-r, r)):
        fill(cx + dx - 1, cy + dy - 1, cx + dx + 1, cy + dy + 1, body)
        px(cx + dx, cy + dy, body)
    disc(cx, cy, max(1, r // 3), hole)
    ring(cx, cy, max(1, r // 3), METAL_D)


def icon_tools(x, y):
    # thick wrench shaft, bottom left to top right
    ax, ay, bx, by = x + 3, y + 19, x + 25, y + 8
    for w in range(4):
        line(ax, ay + w, bx, by + w, METAL_L)
    line(ax, ay + 4, bx + 1, by + 4, INK)
    line(ax - 1, ay, ax + 1, ay + 2, INK)
    # open jaw: C with the gap to the top right
    for rr, col in ((6, INK), (5, METAL_L)):
        jx, jy, d = rr, 0, 1 - rr
        while jx >= jy:
            for sx, sy in ((jx, jy), (jy, jx), (-jy, jx), (-jx, jy),
                           (-jx, -jy), (-jy, -jx), (jy, -jx), (jx, -jy)):
                if sx > 1 and sy < -1:
                    continue
                px(x + 32 + sx, y + 5 + sy, col)
            jy += 1
            if d < 0:
                d += 2 * jy + 1
            else:
                jx -= 1
                d += 2 * (jy - jx) + 1
    disc(x + 32, y + 5, 2, PLATE)
    gear(x + 38, y + 16, 4)


def icon_games(x, y):
    fill(x + 2, y + 5, x + 43, y + 20, METAL)
    disc(x + 5, y + 14, 5, METAL)
    disc(x + 40, y + 14, 5, METAL)
    box(x + 2, y + 5, x + 43, y + 20, INK)
    for xx in range(x + 4, x + 42):
        px(xx, y + 6, METAL_L)
        px(xx, y + 19, METAL_D)
    # d-pad
    fill(x + 5, y + 11, x + 14, y + 15, METAL_D)
    fill(x + 8, y + 8, x + 11, y + 18, METAL_D)
    px(x + 9, y + 12, METAL)
    # face buttons
    disc(x + 26, y + 9, 2, PLATE)
    disc(x + 32, y + 9, 2, AMBER)
    disc(x + 26, y + 16, 2, AMBER)
    disc(x + 32, y + 16, 2, PLATE)
    for yy in range(y + 8, y + 18):
        px(x + 20, yy, METAL_D)


def icon_settings(x, y):
    gear(x + 16, y + 11, 9)
    gear(x + 35, y + 16, 5, METAL, PLATE)


ICONS = [icon_media, icon_radio, icon_news, icon_tools, icon_games, icon_settings]

for idx, ((x0, y0), label) in enumerate(zip(TILES, LABELS)):
    selected = idx == 0
    tile(x0, y0, selected)
    ICONS[idx](x0 + (TILE_W - ICON_W) // 2, y0 + 2)
    text_center(label, x0 + TILE_W // 2, y0 + 29, AMBER if selected else WHITE)

# ------------------------------------------------------------------ footer
fill(4, 110, W - 5, H - 5, PLATE)
for x in range(4, W - 4):
    px(x, 110, METAL_D)
text("MEDYA · SD karttan MP3/WAV çal", 8, 115, WHITE)
text_right("CARDPUTER ADV", W - 8, 115, DIM)
text("Durdur: Geri · Ses: ◄ ►", 8, 123, DIM)
text_right("Seç · ENTER Aç", W - 8, 123, AMBER_D)

# ------------------------------------------------------------------ save
flat = []
for r, g, b in PALETTE:
    flat += [r, g, b]
flat += [0, 0, 0] * (256 - len(PALETTE))
img.putpalette(flat)

target = __file__.rsplit("\\", 1)[0].rsplit("/", 1)[0] + "/cardputer-adv-screen-template.png"
img.save(target)
img.resize((W * 3, H * 3), Image.NEAREST).convert("RGB").save(target.replace("template", "preview"))
img.convert("RGB").resize((W * 2, H * 2), Image.NEAREST).save(target.replace("template", "actual"))
print("saved", img.size, img.mode, target)
