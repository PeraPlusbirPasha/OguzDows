"""2.2 public-site activation: only the audited, published receipt can switch URLs."""
import copy
import json
import unittest

from support import ROOT, load

site = load('website_v22_activation_tests', 'website/build.py')
renderer = site.FULL_SITE
RECEIPT = json.loads((ROOT / 'docs/releases/v2.3-release.json').read_text())


class FullReleaseV22WebsiteTests(unittest.TestCase):
    def render(self, receipt):
        return renderer['outputs'](ROOT, site.SOURCE, site.CONFIG, receipt, vars(site))

    def test_active_receipt_is_public_same_source_and_exposes_only_v22_urls(self):
        self.assertEqual(site.CONFIG['release'], '2.3')
        self.assertEqual(site.FULL_RELEASE_PATH, ROOT / 'docs/releases/v2.3-release.json')
        renderer['validate_receipt'](RECEIPT, site.REPO, historical=site.FILES)
        outputs = self.render(RECEIPT)
        self.assertEqual(len(outputs), 25)
        downloads = outputs['indir/index.html'].decode()
        self.assertIn('/releases/download/v2.3/OguzDows-amd64.iso', downloads)
        self.assertIn('/releases/download/v2.3/OguzDows-rpi-arm64.img.xz', downloads)
        self.assertIn('/releases/download/v2.3/OguzDows-Mobile-2.3-Akinci-debug.apk', downloads)
        self.assertNotIn('/releases/download/v2.1/', downloads)
        self.assertIn('versionCode 23', outputs['telefon/index.html'].decode())
        # UI captures are historical context and must not be presented as 2.2 byte evidence.
        home = outputs['index.html'].decode()
        self.assertIn('2.1’den arşivli gerçek uygulama ekranları', home)
        self.assertIn('2.3 ürün baytlarının kabul kanıtı değildir', home)

    def test_draft_incomplete_or_changed_independent_audit_cannot_activate_v22(self):
        for changes in (
            {'published': False}, {'draft': True}, {'prerelease': True}, {'tag': 'v2.1'},
            {'product_version': '2.1'}, {'tag_target': 'a' * 40}, {'asset_count': 25},
            {'historical_release_assets_modified': True},
        ):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.render({**RECEIPT, **changes})
        for changes in (
            {'all_release_assets_redownloaded_and_hashed': False},
            {'draft': False},
            {'metadata_rechecked_live_by_auditor': True},
            {'publication_collector_must_recheck_live_metadata': False},
            {'all_four_images_reinspected_read_only': False},
            {'nearby_and_mac_source_bytes_matched': False},
            {'pi_exact_source_asset_hashes': 77},
            {'mobile_nearby_and_background_acceptance_revalidated': False},
            {'metadata_snapshot_matched_immediately_before_publish': False},
            {'postpublish_remote_metadata_matches': False},
        ):
            receipt = copy.deepcopy(RECEIPT)
            receipt['release_download_audit'].update(changes)
            with self.subTest(audit=changes), self.assertRaises(ValueError):
                self.render(receipt)

    def test_reusable_pi_dispatch_path_is_explicit_but_unknown_run_or_asset_is_rejected(self):
        # v2.3 was dispatched from main.yml, which invokes the two-architecture
        # Pi workflow. Do not accept arbitrary source workflow paths.
        renderer['validate_receipt'](RECEIPT, site.REPO, historical=site.FILES)
        receipt = copy.deepcopy(RECEIPT)
        receipt['source_runs']['pi']['path'] = '.github/workflows/unknown.yml'
        with self.assertRaises(ValueError):
            self.render(receipt)
        receipt = copy.deepcopy(RECEIPT)
        receipt['files']['OguzDows-amd64.iso']['url'] = 'https://example.invalid/iso'
        with self.assertRaises(ValueError):
            self.render(receipt)


if __name__ == '__main__':
    unittest.main()
