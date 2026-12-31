"""Cardputer Wi-Fi masaüstü yansıtma: gönderici sözleşmesi + firmware ucu."""
import io
import unittest

from support import ROOT, load

mirror = load('cardputer_mirror', 'system/usr/lib/oguzdows/cardputer_mirror.py')


class FrameSenderTests(unittest.TestCase):
    def test_stripes_cover_frame_exactly(self):
        frame = bytes(mirror.WIDTH * mirror.HEIGHT * 2)
        parts = mirror.stripes(frame)
        self.assertEqual(len(parts), 5)
        covered = []
        for y0, payload in parts:
            head_y = payload[0] | (payload[1] << 8)
            count = payload[2] | (payload[3] << 8)
            self.assertEqual(head_y, y0)
            self.assertEqual(len(payload), 4 + count * mirror.WIDTH * 2)
            covered.append((y0, y0 + count))
        self.assertEqual(covered, [(0, 27), (27, 54), (54, 81), (81, 108), (108, 135)])

    def test_send_frame_posts_each_stripe(self):
        calls = []

        class Response:
            def read(self):
                return b'{"status":"drawn"}'

            def close(self):
                pass

        class Opener:
            def open(self, request):
                calls.append((request.full_url, request.data))
                return Response()

        frame = bytes(mirror.WIDTH * mirror.HEIGHT * 2)
        sent = mirror.send_frame('192.168.1.50', 51234, frame, opener=Opener())
        self.assertEqual(sent, 5)
        self.assertTrue(all(url.endswith('/v2/frame') for url, _ in calls))
        self.assertEqual(calls[0][1][:4], bytes([0, 0, 27, 0]))
        self.assertEqual(calls[-1][1][:4], bytes([108, 0, 27, 0]))

    def test_firmware_frame_endpoint_exists(self):
        firmware = (ROOT / 'cardputer/main/oguz_kopru.c').read_text(encoding='utf-8', errors='replace')
        self.assertIn('frame_handler', firmware)
        self.assertIn('"/v2/frame"', firmware)
        self.assertIn('oguz_lcd_draw', firmware)
        self.assertIn('#include "oguz_lcd.h"', firmware)

    def test_sender_defaults_are_small_and_safe(self):
        self.assertEqual((mirror.WIDTH, mirror.HEIGHT), (240, 135))
        self.assertEqual(mirror.MAX_STRIPES, 5)


if __name__ == '__main__':
    unittest.main()
