"""Synthetic metadata/HTML tests. Never create a production publication receipt."""
import copy
import hashlib
import re
import unittest
from unittest.mock import patch

from support import ROOT, load
import test_website as legacy_tests

site = load('website_v21_activation_tests', 'website/build.py')
# Keep historical v2.1 receipt validation covered after 2.2 becomes active.
new = vars(load('website_v21_renderer', 'website/release21.py'))
REVISION = 'a' * 40


def synthetic_receipt():
    paths = {'pc': 'main.yml', 'pi': 'raspberrypi.yml', 'mobile': 'mobile-emulator.yml',
             'desktop': 'desktop.yml', 'portable': 'portable.yml'}
    audit = dict(conclusion='success', source_revision=REVISION, run_id=999,
                 auditor_permissions={'contents': 'read', 'actions': 'read'}, release_modified=False,
                 metadata_snapshot_sha256='b' * 64)
    for name in ('all_release_assets_redownloaded_and_hashed', 'all_four_images_reinspected_read_only',
                 'nearby_source_bytes_and_77_pi_hashes_matched', 'mobile_nearby_and_background_acceptance_revalidated',
                 'metadata_snapshot_matched_immediately_before_publish', 'postpublish_remote_metadata_matches'):
        audit[name] = True
    return dict(schema_version=1, tag='v2.1', product_version='2.1', published=True, draft=False, prerelease=False,
                release_id=456, source_revision=REVISION, tag_target=REVISION, all_four_images_and_mobile_rebuilt=True,
                historical_release_assets_modified=False, asset_count=26, release_download_audit=audit,
                mobile_acceptance=dict(source_sha=REVISION, passed=True, native_cases=27, jvm_cases=20,
                                       interop_files=4, nearby_interop_files=2, nearby_protocol=2,
                                       nearby_native_and_background_accepted=True, physical_devices_tested=False),
                mobile_observed_main_thread_stall={'main_delay_ms': 2247},
                source_runs={name: dict(run_id=100 + i, path='.github/workflows/' + path,
                                       source_revision=REVISION, conclusion='success')
                             for i, (name, path) in enumerate(paths.items())},
                files={name: dict(id=1000 + i, size=12345, sha256=hashlib.sha256(('synthetic ' + name).encode()).hexdigest(),
                                 state='uploaded', url=site.REPO + '/releases/download/v2.1/' + name)
                       for i, name in enumerate(sorted(new['NAMES']))})


class FullReleaseWebsiteTests(unittest.TestCase):
    def render(self, receipt):
        return new['outputs'](ROOT, site.SOURCE, site.CONFIG, receipt, vars(site))

    def test_no_receipt_means_no_candidate_urls_or_download_switch(self):
        # Exercise the historical renderer even after a genuine 2.1 publication.
        with patch.object(site, 'FULL_RELEASE', None):
            outputs = site.outputs()
        page = outputs['indir/index.html'].decode()
        self.assertNotIn('/releases/download/v2.1/', page)
        self.assertIn('/releases/download/v2.0/', page)
        self.assertEqual(len(outputs), 19)

    def test_drafts_partial_images_old_apk_failed_background_and_missing_independent_audit_cannot_switch(self):
        receipt = synthetic_receipt()
        new['validate_receipt'](receipt, site.REPO, historical=site.FILES)
        for changes in ({'published': False}, {'draft': True}, {'prerelease': True}, {'tag': 'v2.0'},
                        {'tag_target': 'c' * 40}, {'all_four_images_and_mobile_rebuilt': False},
                        {'historical_release_assets_modified': True}, {'asset_count': 25}):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.render({**receipt, **changes})
        for section, changes in [('mobile_acceptance', {'native_cases': 24}),
                                 ('mobile_acceptance', {'nearby_native_and_background_accepted': False}),
                                 ('mobile_acceptance', {'nearby_interop_files': 0}),
                                 ('mobile_acceptance', {'physical_devices_tested': True}),
                                 ('release_download_audit', {'all_four_images_reinspected_read_only': False}),
                                 ('release_download_audit', {'postpublish_remote_metadata_matches': False}),
                                 ('release_download_audit', {'metadata_snapshot_matched_immediately_before_publish': False}),
                                 ('release_download_audit', {'auditor_permissions': {'contents': 'write', 'actions': 'read'}})]:
            bad = copy.deepcopy(receipt); bad[section].update(changes)
            with self.subTest(section=section, changes=changes), self.assertRaises(ValueError): self.render(bad)
        for change in ({'source_revision': 'b' * 40}, {'conclusion': 'failure'}, {'path': '.github/workflows/other.yml'}):
            bad = copy.deepcopy(receipt); bad['source_runs']['mobile'].update(change)
            with self.subTest(change=change), self.assertRaises(ValueError): self.render(bad)

    def test_unknown_url_changed_inventory_and_historical_renaming_are_refused(self):
        receipt = synthetic_receipt()
        for change in ({'url': 'https://example.com/not-the-accepted-apk'}, {'state': 'starter'},
                       {'sha256': 'broken'}, {'size': 0}, {'id': -1}, {'id': receipt['files']['SHA256SUMS']['id']},
                       {'sha256': site.FILES['OguzDows-amd64.iso']['sha256']}):
            bad = copy.deepcopy(receipt); bad['files'][new['APK']].update(change)
            with self.subTest(change=change), self.assertRaises(ValueError): self.render(bad)
        bad = copy.deepcopy(receipt); del bad['files']['OguzDows-rpi-armhf.img.xz']
        with self.assertRaises(ValueError): self.render(bad)
        bad = copy.deepcopy(receipt); bad['files']['unknown'] = {}
        with self.assertRaises(ValueError): self.render(bad)

    def test_seven_turkish_static_pages_have_current_links_actual_hash_fields_and_no_pairing_code_flow(self):
        receipt = synthetic_receipt(); outputs = self.render(receipt)
        self.assertEqual(len(outputs), 20)
        for path in new['PAGES']:
            text = outputs[path + 'index.html'].decode()
            parsed = legacy_tests.Document(text)
            self.assertEqual(sum(tag == 'h1' for tag, _ in parsed.elements), 1, path)
            self.assertLess(len(text.encode()), 32_000, path)
            self.assertGreater(len(re.sub(r'<[^>]+>', '', text)), 1500, path)
            self.assertIn('lang="tr"', text)
            self.assertIn('href="' + site.BASE + path + '"', text)
            self.assertNotIn('style=', text)
            self.assertNotIn('/releases/download/v2.0/', text)
            self.assertEqual(len(parsed.jsonld), 1)
            metadata = {attrs.get('name'): attrs.get('content') for tag, attrs in parsed.elements if tag == 'meta'}
            self.assertTrue(90 <= len(metadata['description']) <= 200, path)
            for node in parsed.jsonld[0]['@graph']:
                if node['@type'] == 'SoftwareApplication':
                    self.assertIn(node['downloadUrl'], {item['url'] for item in receipt['files'].values()})
                    self.assertIn(node['softwareVersion'], ('2.1', '2.1.0-akinci'))
        downloads = outputs['indir/index.html'].decode()
        for name in new['IMAGES'] | {new['APK']}:
            self.assertIn(receipt['files'][name]['url'], downloads)
            self.assertIn(receipt['files'][name]['sha256'], downloads)
            self.assertIn(receipt['files'][name + '.sha256']['url'], downloads)
        bridge = outputs['oguzkopru/index.html'].decode()
        for item in ('Kabul et / Reddet', 'kod karşılaştırmak yok', 'kendi beyanıdır', '4 GiB', 'kalıcı kayıt'):
            self.assertIn(item, bridge)
        self.assertNotIn('İlk eşleştirme', bridge)
        phone = outputs['telefon/index.html'].decode()
        self.assertIn('27 native + 20 JVM', phone)
        self.assertIn('bildirimden Durdur', phone)
        self.assertIn('2247 ms HWUI', phone)
        self.assertEqual(outputs['web/oguzdows-akinci.jpg'], (site.SOURCE / 'assets/oguzdows-akinci-v21.jpg').read_bytes())
        self.assertNotEqual(outputs['web/oguzdows-akinci.jpg'], (site.SOURCE / 'assets/oguzdows-akinci.jpg').read_bytes())
        self.assertNotIn('2205 ms', phone)  # Historical 2.0 timing is not a 2.1 measurement.
        self.assertIn('77 kaynak/varlık', outputs['raspberry-pi/index.html'].decode())


if __name__ == '__main__':
    unittest.main()
