"""3.0 public-site activation: only the audited v3.0 receipt may switch the 3.0 site, and it inherits only real 2.3 files."""
import copy
import json
import unittest

from support import ROOT, load

site = load('website_v22_activation_tests', 'website/build.py')
renderer = site.FULL_SITE
RECEIPT = json.loads((ROOT / 'docs/releases/v3.0-release.json').read_text())


class FullReleaseV22WebsiteTests(unittest.TestCase):
    def render(self, receipt):
        return renderer['outputs'](ROOT, site.SOURCE, site.CONFIG, receipt, vars(site))

    def test_active_receipt_is_source_30_bound_to_audited_23_files(self):
        self.assertEqual(site.CONFIG['release'], '3.0')
        self.assertEqual(site.CONFIG['codename'], 'Devrim')
        self.assertEqual(site.FULL_RELEASE_PATH, ROOT / 'docs/releases/v3.0-release.json')
        self.assertEqual(site.FULL_SITE['APK'], 'OguzDows-Mobile-2.3-Akinci-debug.apk')
        renderer['validate_receipt'](RECEIPT, site.REPO, historical=site.FILES)
        outputs = self.render(RECEIPT)
        self.assertEqual(len(outputs), 25)
        downloads = outputs['indir/index.html'].decode()
        self.assertIn('/releases/download/v2.3/OguzDows-amd64.iso', downloads)
        self.assertIn('/releases/download/v2.3/OguzDows-rpi-arm64.img.xz', downloads)
        self.assertIn('/releases/download/v2.3/OguzDows-Mobile-2.3-Akinci-debug.apk', downloads)
        self.assertNotIn('/releases/download/v2.1/', downloads)
        self.assertNotIn('/releases/download/v3.0/', downloads)
        self.assertIn('versionCode 23', outputs['telefon/index.html'].decode())
        # UI captures are historical context and must not be presented as product-byte evidence.
        home = outputs['index.html'].decode()
        self.assertIn('2.1’den arşivli gerçek uygulama ekranları', home)
        self.assertIn('2.3 ürün baytlarının kabul kanıtı değildir', home)

    def test_draft_incomplete_or_relabelled_receipt_cannot_activate_v30(self):
        for changes in (
            {'published': True}, {'release_kind': 'binary'}, {'tag': 'v2.3'}, {'product_version': '2.3'},
            {'codename': 'Akıncı'}, {'v3_binary_assets_published': True}, {'release_id': 12},
            {'scope': 'published-v3.0-binaries'}, {'url': 'https://example.invalid/v3.0'},
        ):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.render({**RECEIPT, **changes})
        for changes in (
            {'tag': 'v2.2'}, {'codename': 'Devrim'}, {'asset_count': 25}, {'relabelled_as_3_0_binaries': True},
            {'receipt_sha256': '0' * 64}, {'receipt': 'docs/releases/v2.2-release.json'},
        ):
            receipt = copy.deepcopy(RECEIPT)
            receipt['inherited_downloads'].update(changes)
            with self.subTest(inherited=changes), self.assertRaises(ValueError):
                self.render(receipt)

    def test_unknown_manifest_or_asset_change_is_rejected(self):
        renderer['validate_receipt'](RECEIPT, site.REPO, historical=site.FILES)
        receipt = copy.deepcopy(RECEIPT)
        receipt['source_manifest']['website/release23.py']['sha256'] = 'f' * 64
        with self.assertRaises(ValueError):
            self.render(receipt)
        receipt = copy.deepcopy(RECEIPT)
        receipt['files']['OguzDows-amd64.iso']['url'] = 'https://example.invalid/iso'
        with self.assertRaises(ValueError):
            self.render(receipt)
        receipt = copy.deepcopy(RECEIPT)
        receipt['files']['OguzDows-amd64.iso']['sha256'] = '0' * 64
        with self.assertRaises(ValueError):
            self.render(receipt)


if __name__ == '__main__':
    unittest.main()
