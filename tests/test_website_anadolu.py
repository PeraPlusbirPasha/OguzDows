"""Anadolu (deneysel KDE Plasma kanalı) sayfası sözleşmeleri."""
import re
import unittest

from support import ROOT, load

site = load('oguzdows_public_website', 'website/build.py')
PAGE = ROOT / 'docs/anadolu/index.html'


class AnadoluPageTests(unittest.TestCase):
    def setUp(self):
        self.text = PAGE.read_text(encoding='utf-8')

    def test_page_is_generated_from_the_build_pipeline(self):
        self.assertIn('anadolu/index.html', site.outputs())

    def test_download_anchor_and_sections_exist(self):
        for anchor in ('id="indir"', 'id="neden"', 'id="ozellikler"',
                       'id="yol-haritasi"', 'id="cihaz-matrisi"', 'id="dogrula"'):
            self.assertIn(anchor, self.text)
        self.assertIn('href="#indir"', self.text)

    def test_plasma_identity_and_verify_contract(self):
        self.assertIn('KDE Plasma', self.text)
        self.assertIn('id="beklenen"', self.text)
        self.assertIn('minisign', self.text.lower())
        self.assertIn('deneysel', self.text.lower())
        self.assertIn('Köklerinden', self.text)
        self.assertIn('dener.', self.text)

    def test_download_links_point_at_real_public_releases(self):
        iso = re.search(r'href="(https://github\.com/PeraPlusbirPasha/OguzDows/releases/download/[^"]+OguzDows-Anadolu-amd64\.iso)"', self.text)
        self.assertIsNotNone(iso)
        self.assertIn('/anadolu-experimental-', iso.group(1))
        self.assertIn('OguzDows-Anadolu-amd64.iso.sha256', self.text)
        iso32 = re.search(r'href="(https://github\.com/PeraPlusbirPasha/OguzDows/releases/download/[^"]+OguzDows-Anadolu-i386\.iso)"', self.text)
        self.assertIsNotNone(iso32)
        self.assertIn('/anadolu-experimental-', iso32.group(1))
        self.assertIn('OguzDows-Anadolu-i386.iso.sha256', self.text)
        # İki ISO da tek deneysel yayından iner (arch=all koşusu).
        self.assertEqual(iso.group(1).split('/')[-2], iso32.group(1).split('/')[-2])
        self.assertIn('anadolu-apt-latest', self.text)
        self.assertIn('cardputer-v0.2.0-rc89', self.text)
        self.assertIn('v3.1.5-devrim', self.text)

    def test_no_remote_scripts_or_storage_authority(self):
        for blocked in ('<script src="http', 'localStorage', 'document.cookie', 'fetch('):
            self.assertNotIn(blocked, self.text)
        self.assertIn("connect-src &#x27;none&#x27;", self.text)

    def test_device_matrix_matches_checked_in_devices_file(self):
        devices = (ROOT / 'anadolu/devices.json').read_text(encoding='utf-8')
        import json
        for entry in json.loads(devices)['devices']:
            self.assertIn(entry['name'], self.text)


if __name__ == '__main__':
    unittest.main()
