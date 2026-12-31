"""OğuzKöprü üzerinden Cardputer ADV ekranına masaüstü yansıtma (deneysel).

Gönderen taraf: ekranı GdkPixbuf ile yakalar, PIL ile 240x135 RGB565'e
küçültür ve her şeridi Cardputer'daki /v2/frame endpoint'ine gönderir.
Alıcı tarafı cardputer/main/oguz_kopru.c frame_handler()'dır; şeritler TLS
üzerinden gider, böylece yalnızca eşleştirilmiş masaüstü yansıtma yapabilir.

Bu araç kullanıcı tarafından elle başlatılır (oturum menüleri yok):
    cardputer_mirror.py HOST PORT [FPS] [--once]
--once tek kare gönderip çıkar (ölçüm ve test için).
"""
from __future__ import annotations

import argparse
import ssl
import sys
import time
import urllib.request
import urllib.error

WIDTH = 240
HEIGHT = 135
ROWS_PER_STRIPE = 27
MAX_STRIPES = HEIGHT // ROWS_PER_STRIPE  # 5


def capture_rgb565():
    """Ekrandan 240x135 RGB565 baytları al (satır başına 480 bayt)."""
    import gi
    gi.require_version('Gdk', '3.0')
    from gi.repository import Gdk
    from PIL import Image
    window = Gdk.get_default_root_window()
    if window is None:
        raise RuntimeError('ekran penceresi yok')
    pixbuf = Gdk.pixbuf_get_from_window(window, 0, 0,
                                        window.get_width(), window.get_height())
    if pixbuf is None:
        raise RuntimeError('ekran görüntüsü alınamadı')
    # GdkPixbuf bytes() satır adımını (padding) yok sayar; adım başına kopyala.
    stride = pixbuf.get_rowstride()
    channels = pixbuf.get_n_channels()
    raw = pixbuf.get_pixels()  # bytes
    width = pixbuf.get_width()
    height = pixbuf.get_height()
    if width <= 0 or height <= 0:
        raise RuntimeError('boş ekran görüntüsü')
    image = Image.frombytes('RGBA' if channels == 4 else 'RGB',
                            (width, height), b''.join(
                                raw[y * stride:y * stride + width * channels]
                                for y in range(height)))
    small = image.convert('RGB').resize((WIDTH, HEIGHT), Image.LANCZOS)
    pixels = small.load()
    out = bytearray(WIDTH * HEIGHT * 2)
    offset = 0
    for y in range(HEIGHT):
        for x in range(WIDTH):
            r, g, b = pixels[x, y]
            value = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            out[offset] = (value >> 8) & 0xFF
            out[offset + 1] = value & 0xFF
            offset += 2
    return bytes(out)


def stripes(frame):
    """Tam kareyi (y0, baytlar) şeritlerine böl: başlık y0(2)+satır(2)."""
    row_bytes = WIDTH * 2
    result = []
    for y0 in range(0, HEIGHT, ROWS_PER_STRIPE):
        count = min(ROWS_PER_STRIPE, HEIGHT - y0)
        header = bytes([y0 & 0xFF, (y0 >> 8) & 0xFF, count & 0xFF, (count >> 8) & 0xFF])
        result.append((y0, header + frame[y0 * row_bytes:(y0 + count) * row_bytes]))
    return result


def make_context():
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.check_hostname = False
    context.verify_mode = ssl.CERT_NONE
    return context


def send_frame(host, port, frame, context=None, opener=None):
    """Bir kareyi şeritler hâlinde gönder; gönderilen şerit sayısını döndür."""
    context = context or make_context()
    sent = 0
    for _y0, payload in stripes(frame):
        request = urllib.request.Request(
            f'https://{host}:{port}/v2/frame', data=payload, method='POST')
        if opener is not None:
            response = opener.open(request)
        else:
            response = urllib.request.urlopen(request, context=context, timeout=5)
        try:
            body = response.read()
        finally:
            response.close()
        if b'drawn' not in body:
            raise RuntimeError(f'görüntü reddedildi: {body[:80]!r}')
        sent += 1
    return sent


def main(argv=None):
    parser = argparse.ArgumentParser(description='OğuzDows masaüstü → Cardputer yansıtma')
    parser.add_argument('host')
    parser.add_argument('port', type=int)
    parser.add_argument('fps', nargs='?', type=float, default=5.0)
    parser.add_argument('--once', action='store_true', help='tek kare gönderip çık')
    args = parser.parse_args(argv)
    interval = 1.0 / max(0.5, min(args.fps, 15.0))
    frames = 0
    while True:
        started = time.monotonic()
        frame = capture_rgb565()
        send_frame(args.host, args.port, frame)
        frames += 1
        if args.once:
            print(f'gönderildi: {frames} kare, {len(frame)} bayt/kare')
            return 0
        delay = interval - (time.monotonic() - started)
        if delay > 0:
            time.sleep(delay)


if __name__ == '__main__':
    sys.exit(main())
