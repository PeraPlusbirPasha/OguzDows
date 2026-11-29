#!/usr/bin/env python3
"""Offline web-only cutouts. Pillow is a development tool, never a visitor dependency.

The sarman is generated artwork, not a real animal recording. Copper props are
crops from the project's existing generated sources. No OS/APK inputs are changed.
"""
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'website/assets'


def cutout(image):
    image = image.convert('RGB')
    result = Image.new('RGBA', image.size)
    pixels = []
    # Support both the system Pillow in CI and current development Pillow.
    data = image.get_flattened_data() if hasattr(image, 'get_flattened_data') else image.getdata()
    for r, g, b in data:
        excess = g - max(r, b)
        # Saturated key, including the source's green ground shadow. Amber eyes
        # and natural olive highlights are below this threshold and survive.
        alpha = max(0, min(255, round((39 - excess) * 255 / 22)))
        if g > max(r, b):
            g = min(g, max(r, b))
        pixels.append((r, g, b, alpha))
    result.putdata(pixels)
    return result


def save(image, name, size):
    image.thumbnail(size, Image.Resampling.LANCZOS)
    image.save(ASSETS / name, 'WEBP', quality=88, method=6, exact=True)


def main():
    with Image.open(ROOT / 'website/artwork/istanbul-sarman-source.webp') as source:
        cat = cutout(source).crop((290, 48, 895, 754))
    # Feather the overlap at the neck, not across the eyes or ears. Both layers
    # share their canvas, so rotation has a stable anatomical neck pivot.
    width, height = cat.size
    for part in ('body', 'head'):
        mask = Image.new('L', cat.size)
        values = []
        for y in range(height):
            original_y = y + 48
            value = ((original_y - 276) / 24 if part == 'body'
                     else (332 - original_y) / 28)
            values.extend([max(0, min(255, round(value * 255)))] * width)
        mask.putdata(values)
        layer = cat.copy()
        layer.putalpha(ImageChops.multiply(cat.getchannel('A'), mask))
        save(layer, f'istanbul-cat-{part}.webp', (360, 420))
    for filename, crop, name, size in (
        ('teapot.png', (55, 36, 742, 730), 'copper-teapot.webp', (352, 356)),
        ('tea-glass.png', (385, 66, 1020, 699), 'tea-glass.webp', (160, 160)),
    ):
        with Image.open(ROOT / 'artwork/rifki' / filename) as source:
            image = cutout(source.crop(crop))
        save(image, name, size)
    print('Four transparent WebP layers prepared offline; no product assets changed.')


if __name__ == '__main__':
    main()
