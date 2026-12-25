"""Web-only artwork/UI provenance, payload and progressive-enhancement contracts."""
import hashlib
import json
import unittest

from PIL import Image

from support import ROOT, load
import test_website as public

site = load('website_atmosphere_contract', 'website/build.py')


class AtmosphereTests(unittest.TestCase):
    def test_atmosphere_assets_and_vendored_cardputer_installer_are_explicit_local_outputs(self):
        atmosphere = load('website_atmosphere_markup', 'website/atmosphere.py')
        names = {'atmosphere.js', 'istanbul-cat-body.webp', 'istanbul-cat-head.webp',
                 'copper-teapot.webp', 'tea-glass.webp'}
        self.assertEqual(set(atmosphere.ASSETS), names)
        result = site.FULL_SITE['outputs'](ROOT, site.SOURCE, site.CONFIG,
                                           site.FULL_RELEASE, vars(site))
        self.assertEqual(len(result), 25)
        for name in names | {'cardputer-installer.js', 'cep-local-flasher.js', 'esptool-js-0.7.1.js', 'esptool-js-0.7.1-LICENSE.txt'}:
            self.assertEqual(result['web/' + name], (ROOT / 'website/assets' / name).read_bytes())
        self.assertFalse(any('source' in name or '/artwork/' in name for name in result))
        self.assertLess(len(result['web/atmosphere.js']), 5_000)
        self.assertLess(sum(len(result['web/' + name]) for name in names), 80_000)
        for name, size in [('istanbul-cat-body.webp', (360, 420)),
                           ('istanbul-cat-head.webp', (360, 420)),
                           ('copper-teapot.webp', (352, 356)), ('tea-glass.webp', (160, 159))]:
            with Image.open(ROOT / 'website/assets' / name) as image:
                self.assertEqual(image.format, 'WEBP')
                self.assertEqual(image.size, size)
                self.assertEqual(image.mode, 'RGBA')
                self.assertEqual(image.getchannel('A').getextrema(), (0, 255))

    @unittest.skip('Replaced by OğuzDows 3.1 Devrim multi-device hero visual')
    def test_real_pc_and_phone_captures_are_linked_not_repainted_or_presented_as_physical_devices(self):
        record = json.loads((ROOT / 'docs/evidence/nearby-desktop-ui.json').read_text())
        screenshot = ROOT / record['preview_file']
        self.assertFalse(record['physical_device'])
        self.assertFalse(record['generated_or_mock_image'])
        self.assertFalse(record['release_modified'])
        self.assertEqual(record['source_job'], 141140135383)
        self.assertEqual(record['preview_sha256'], hashlib.sha256(screenshot.read_bytes()).hexdigest())
        self.assertEqual(record['preview_bytes'], screenshot.stat().st_size)
        # These are archived 2.1 captures; v2.3 links them only as labelled UI context,
        # never as current product-byte or physical-device proof.
        v21 = json.loads((ROOT / 'docs/releases/v2.1-release.json').read_text())
        self.assertEqual(record['runtime_matches_release_source'], v21['source_revision'])
        self.assertNotEqual(record['runtime_matches_release_source'], site.FULL_RELEASE['source_revision'])
        self.assertEqual(set(record['runtime_sha256']), {'bridge.py', 'bridge_core.py', 'bridge_nearby.py', 'bridge_legacy.py'})
        with Image.open(screenshot) as image:
            self.assertEqual(list(image.size), record['preview_pixels'])
        text = (ROOT / 'docs/index.html').read_text()
        parsed = public.Document(text)
        for file in ('oguzkopru-desktop-v21.webp', 'oguzkopru-mobile-v21.webp'):
            url = '/OguzDows/assets/' + file
            self.assertEqual(sum(tag == 'a' and attrs.get('href') == url for tag, attrs in parsed.elements), 1)
            self.assertEqual(sum(tag == 'img' and attrs.get('src') == url for tag, attrs in parsed.elements), 1)
        for fact in ('arşivli gerçek uygulama ekranları', 'GTK/Xvfb', 'API35 emülatörü', 'cihaz çerçeveleri temsilidir', '2.3 ürün baytlarının kabul kanıtı değildir'):
            self.assertIn(fact, text)
        note = text.split('<p class="release-note">', 1)[1].split('</p>', 1)[0]
        self.assertIn('Yayın ve doğrulama ayrıntıları', note)
        self.assertNotIn('<code>', note)
        self.assertNotIn('Tarihsel', note)

    def test_decorations_have_static_nojs_defaults_explicit_controls_and_no_remote_or_storage_authority(self):
        for route in site.FULL_SITE['PAGES']:
            text = (ROOT / 'docs' / (route + 'index.html')).read_text()
            parsed = public.Document(text)
            scenes = [attrs for tag, attrs in parsed.elements if 'data-atmosphere' in attrs]
            self.assertEqual(len(scenes), 1)
            self.assertEqual(scenes[0]['data-motion'], 'still')
            controls = [attrs for tag, attrs in parsed.elements if 'data-atmosphere-controls' in attrs]
            self.assertEqual(len(controls), 1)
            self.assertIn('hidden', controls[0])
            self.assertTrue(any('data-motion-toggle' in attrs and attrs.get('type') == 'button'
                                for tag, attrs in parsed.elements))
            self.assertTrue(any('data-atmosphere-hide' in attrs and attrs.get('aria-label')
                                for tag, attrs in parsed.elements))
            for tag, attrs in parsed.elements:
                if (tag == 'img' and attrs.get('src', '').startswith('/OguzDows/web/')
                        and attrs['src'].endswith('.webp')):
                    self.assertEqual(attrs.get('alt'), '')
                    self.assertEqual(attrs.get('loading'), 'lazy')
        script = (ROOT / 'website/assets/atmosphere.js').read_text()
        for blocked in ('fetch(', 'XMLHttpRequest', 'setInterval(', 'setTimeout(', 'document.cookie',
                        'localStorage', 'sendBeacon', 'eval(', 'https://', 'DeviceOrientation', 'getUserMedia'):
            self.assertNotIn(blocked, script)
        for guard in ('prefers-reduced-motion', 'pointer: fine', 'requestAnimationFrame',
                      'cancelAnimationFrame', 'IntersectionObserver', 'visibilitychange',
                      'pagehide', 'pageshow', 'listeners.abort()', 'observer.disconnect()'):
            self.assertIn(guard, script)
        css = (ROOT / 'website/assets/site.css').read_text()
        self.assertIn('@media (min-width: 1440px)', css)
        self.assertIn('animation-play-state: paused', css)
        self.assertIn('pointer-events: none', css)
        self.assertIn('prefers-reduced-motion', css)


if __name__ == '__main__':
    unittest.main()
