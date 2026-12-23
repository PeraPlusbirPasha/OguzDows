"""3.0 "Devrim" activation: a source-release receipt, fail-closed, honest downloads."""
import copy
import json
import unittest

from support import ROOT, load

site = load('website_v30_activation_tests', 'website/build.py')
renderer = site.FULL_SITE
RECEIPT = json.loads((ROOT / 'docs/releases/v3.0-release.json').read_text(encoding='utf-8'))


class DevrimV30WebsiteTests(unittest.TestCase):
    def render(self, receipt):
        return renderer['outputs'](ROOT, site.SOURCE, site.CONFIG, receipt, vars(site))

    def test_active_release_is_30_and_gated_by_v30_receipt(self):
        self.assertEqual(site.CONFIG['release'], '3.0')
        self.assertEqual(site.CONFIG['codename'], 'Devrim')
        self.assertEqual(site.FULL_RELEASE_PATH, ROOT / 'docs/releases/v3.0-release.json')
        self.assertIn('source-release-v3.0', renderer['SCOPE'])
        self.assertEqual(site.FULL_RELEASE['release_kind'], 'source')
        self.assertIs(site.FULL_RELEASE['v3_binary_assets_published'], False)
        self.assertIsNone(site.FULL_RELEASE['release_id'])
        outputs = self.render(RECEIPT)
        self.assertEqual(len(outputs), 25)

    def test_receipt_is_bound_to_real_v23_receipt_and_real_files(self):
        manifest = RECEIPT['source_manifest']
        self.assertGreaterEqual(len(manifest), 20)
        import hashlib
        for name in ('website/release30.py', 'website/build.py', 'docs/releases/v3.0.md',
                     'cardputer/main/oguz_shell.c', 'mobile/android/app/build.gradle.kts'):
            self.assertEqual(manifest[name]['sha256'], hashlib.sha256((ROOT / name).read_bytes()).hexdigest(), name)
        self.assertEqual(RECEIPT['inherited_downloads']['receipt_sha256'],
                         hashlib.sha256((ROOT / 'docs/releases/v2.3-release.json').read_bytes()).hexdigest())
        self.assertEqual(RECEIPT['files'], json.loads((ROOT / 'docs/releases/v2.3-release.json').read_text())['files'])

    def test_site_says_30_and_keeps_verified_23_downloads_labelled_as_23(self):
        outputs = self.render(RECEIPT)
        home = outputs['index.html'].decode()
        self.assertIn('3.0 DEVRİM · OĞUZKÖPRÜ 2 · CARDPUTER', home)
        self.assertIn('PC ISO, Pi imajı ve APK indirmeleri 2.3 Akıncı’nın doğrulanmış ikilileridir.', home)
        self.assertNotIn('2.3 AKINCI · OĞUZKÖPRÜ 2', home)
        downloads = outputs['indir/index.html'].decode()
        self.assertIn('3.0 ikilileri henüz yayınlanmadı', downloads)
        self.assertIn('/releases/download/v2.3/OguzDows-amd64.iso', downloads)
        self.assertIn('/releases/download/v2.3/OguzDows-Mobile-2.3-Akinci-debug.apk', downloads)
        self.assertNotIn('/releases/download/v3.0/', downloads)
        self.assertNotIn('/releases/tag/v3.0', outputs['index.html'].decode() + downloads)
        not_found = outputs['404.html'].decode()
        self.assertIn('Devrim burada', not_found)
        self.assertIn('3.0 · DEVRİM', home)

    def test_every_page_reports_30_brand_and_keeps_one_canonical_h1(self):
        import re
        outputs = self.render(RECEIPT)
        for path in site.PAGES:
            html = outputs[path + 'index.html'].decode()
            self.assertIn('<small>3.0 · DEVRİM</small>', html, path)
            self.assertEqual(len(re.findall(r'<h1[ >]', html)), 1, path)
            self.assertLess(len(html.encode()), 32_000, path)
            self.assertIn('<title>', html)

    def test_receipt_fails_closed_on_tampering(self):
        baseline = self.render(RECEIPT)
        self.assertEqual(len(baseline), 25)
        broken = []
        r = copy.deepcopy(RECEIPT); r['release_id'] = 123; broken.append(('release id', r))
        r = copy.deepcopy(RECEIPT); r['published'] = True; broken.append(('published', r))
        r = copy.deepcopy(RECEIPT); r['v3_binary_assets_published'] = True; broken.append(('binary claim', r))
        r = copy.deepcopy(RECEIPT); r['inherited_downloads']['receipt_sha256'] = '0' * 64; broken.append(('v23 binding', r))
        r = copy.deepcopy(RECEIPT); r['files']['OguzDows-amd64.iso']['sha256'] = '0' * 64; broken.append(('file relabel', r))
        r = copy.deepcopy(RECEIPT); r['source_manifest']['website/build.py']['sha256'] = '0' * 64; broken.append(('manifest hash', r))
        r = copy.deepcopy(RECEIPT); del r['source_manifest']['website/build.py']; broken.append(('manifest missing', r))
        r = copy.deepcopy(RECEIPT); r['v3_0_components']['cardputer_firmware']['sha256'] = '0' * 64; broken.append(('firmware claim', r))
        r = copy.deepcopy(RECEIPT); r['v3_0_components']['android']['minSdk'] = 29; broken.append(('android claim', r))
        for label, receipt in broken:
            with self.assertRaises(ValueError, msg=label):
                renderer['validate_receipt'](receipt, site.REPO, historical=site.FILES)
            with self.assertRaises(ValueError, msg=label):
                self.render(receipt)


if __name__ == '__main__':
    unittest.main()
