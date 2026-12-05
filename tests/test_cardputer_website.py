"""Fail-closed static-site contracts for the Cardputer ADV Web Serial path."""
import copy
import unittest

from support import ROOT, load

cardputer = load('cardputer_website_contracts', 'website/cardputer.py')
site = load('cardputer_website_build_contracts', 'website/build.py')
REPOSITORY = 'https://github.com/PeraPlusbirPasha/OguzDows'
TAG = 'cardputer-v0.1.0'
REVISION = 'a' * 40


def asset(name, size, digest):
    return {
        'name': name,
        'url': REPOSITORY + '/releases/download/' + TAG + '/' + name,
        'size': size,
        'sha256': digest,
    }


def valid_receipt():
    manifest = asset('firmware-manifest.json', 312, 'b' * 64)
    signature = asset('firmware-manifest.json.sig', 64, 'c' * 64)
    return {
        'schema_version': 1,
        'published': True,
        'draft': False,
        'prerelease': False,
        'tag': TAG,
        'version': '0.1.0',
        'product': 'oguzdows-cep',
        'board': 'm5stack-cardputer-adv',
        'chip': 'esp32s3',
        'flash_size_bytes': 8 * 1024 * 1024,
        'source_revision': REVISION,
        'tag_target': REVISION,
        'release_url': REPOSITORY + '/releases/tag/' + TAG,
        'publisher_key': {'kty': 'OKP', 'crv': 'Ed25519', 'x': 'A' * 43},
        'manifest': manifest,
        'signature': signature,
        'artifacts': [{
            **asset('oguzdows-cep-cardputer-adv.bin', 4096, 'd' * 64),
            'offset': 0,
        }],
        'recovery_url': REPOSITORY + '/blob/main/docs/CARDPUTER-ADV.md',
        'hardware_acceptance': {
            'physical_cardputer_adv': True,
            'usb_serial': True,
            'display': True,
            'keyboard': True,
            'web_serial_flash': True,
            'recovery_documented': True,
        },
        'release_download_audit': {
            'conclusion': 'success',
            'source_revision': REVISION,
            'run_id': 1,
            'manifest_signature_verified': True,
            'all_assets_redownloaded_and_hashed': True,
            'browser_web_serial_reviewed': True,
            'release_modified': False,
        },
    }


class CardputerWebsiteReceiptTests(unittest.TestCase):
    def test_absent_release_generates_no_firmware_or_key_configuration(self):
        self.assertEqual(cardputer.browser_config(None), {'schema_version': 1, 'published': False})
        element = cardputer.config_element(None)
        self.assertIn('"published":false', element)
        self.assertNotIn('publisher_key', element)
        self.assertNotIn('releases/download', element)

    def test_complete_physical_and_independently_audited_release_is_bounded_for_browser(self):
        release = cardputer.validate_release(valid_receipt(), REPOSITORY)
        config = cardputer.browser_config(release)
        self.assertTrue(config['published'])
        self.assertEqual(config['chip'], 'esp32s3')
        self.assertEqual(config['flash_size_bytes'], 8 * 1024 * 1024)
        self.assertEqual(config['artifacts'][0]['offset'], 0)
        self.assertEqual(config['artifacts'][0]['url'], REPOSITORY + '/releases/download/' + TAG + '/oguzdows-cep-cardputer-adv.bin')
        self.assertIn('cardputer-release-config', cardputer.config_element(release))

    def test_complete_receipt_enables_only_the_verified_route_with_release_asset_csp(self):
        outputs = site.FULL_SITE['outputs'](
            ROOT, site.SOURCE, {**site.CONFIG, 'cardputer_release': valid_receipt()},
            site.FULL_RELEASE, vars(site),
        )
        page = outputs['cardputer/index.html'].decode()
        self.assertEqual(len(outputs), 25)
        self.assertIn('"published":true', page)
        self.assertIn('/releases/download/' + TAG + '/firmware-manifest.json', page)
        self.assertIn("connect-src &#x27;self&#x27; https://github.com https://objects.githubusercontent.com https://release-assets.githubusercontent.com", page)
        self.assertIn('type="module" src="/OguzDows/web/cardputer-installer.js', page)
        self.assertIn('cep-local-flasher.js', page)
        self.assertNotIn('cardputer-installer.js', outputs['index.html'].decode())
        self.assertNotIn('cep-local-flasher.js', outputs['index.html'].decode())

    def test_candidate_drafts_unreviewed_hardware_bad_urls_and_overlaps_cannot_activate(self):
        mutations = (
            lambda receipt: receipt.update(published=False),
            lambda receipt: receipt.update(draft=True),
            lambda receipt: receipt.update(prerelease=True),
            lambda receipt: receipt.update(tag='v0.1.0'),
            lambda receipt: receipt.update(tag_target='f' * 40),
            lambda receipt: receipt['publisher_key'].update(x='not-a-jwk'),
            lambda receipt: receipt['manifest'].update(url='https://example.invalid/manifest.json'),
            lambda receipt: receipt['signature'].update(size=63),
            lambda receipt: receipt['hardware_acceptance'].update(web_serial_flash=False),
            lambda receipt: receipt['release_download_audit'].update(browser_web_serial_reviewed=False),
            lambda receipt: receipt['release_download_audit'].update(release_modified=True),
            lambda receipt: receipt['artifacts'].append({
                **receipt['artifacts'][0], 'name': 'overlap.bin', 'offset': 1,
            }),
        )
        for mutate in mutations:
            with self.subTest(mutate=mutate), self.assertRaises(ValueError):
                receipt = copy.deepcopy(valid_receipt())
                mutate(receipt)
                cardputer.validate_release(receipt, REPOSITORY)

    def test_generated_unavailable_page_disables_every_privileged_control(self):
        route = lambda path='': '/OguzDows/' + path
        link = lambda href, text, cls='': '<a href="' + href + '" class="' + cls + '">' + text + '</a>'
        icon = lambda name: '<svg data-icon="' + name + '"></svg>'
        callout = lambda title, text, kind='': '<aside class="' + kind + '"><strong>' + title + '</strong>' + text + '</aside>'
        page = cardputer.page(route, link, icon, callout, None, REPOSITORY)
        self.assertIn('Resmî firmware yayınlanmadı', page)
        self.assertIn('data-local-flasher', page)
        self.assertEqual(page.count(' disabled'), 4)
        self.assertNotIn('/releases/download/', page)
        self.assertNotIn('publisher_key', page)

    def test_installer_source_has_no_candidate_fallback_or_automatic_serial_discovery(self):
        source = (ROOT / 'website/assets/cardputer-installer.js').read_text()
        self.assertIn('navigator.serial.requestPort()', source)
        self.assertIn('crypto.subtle.verify', source)
        self.assertIn('loader.detectFlashSize()', source)
        self.assertIn('loader.readFlash(', source)
        self.assertNotIn('getPorts(', source)
        self.assertNotIn('candidate', source.lower())
        self.assertIn('published: false', source)

    def test_local_bin_burner_never_uses_network_or_background_port_discovery(self):
        source = (ROOT / 'website/assets/cep-local-flasher.js').read_text()
        self.assertIn('navigator.serial.requestPort()', source)
        self.assertNotIn('getPorts(', source)
        self.assertNotIn('fetch(', source)
        self.assertNotIn('XMLHttpRequest', source)
        self.assertNotIn('sendBeacon', source)
        self.assertIn('ESP_IMAGE_MAGIC = 0xe9', source)
        self.assertIn('loader.detectFlashSize()', source)
        self.assertIn('"8MB"', source)
        self.assertIn('loader.readFlash(0, imageBytes.length', source)
        self.assertIn('crypto.subtle.digest("SHA-256"', source)

    def test_unreleased_cardputer_page_offers_local_burner_without_network_csp(self):
        outputs = site.FULL_SITE['outputs'](
            ROOT, site.SOURCE, {**site.CONFIG, 'cardputer_release': None},
            site.FULL_RELEASE, vars(site),
        )
        page = outputs['cardputer/index.html'].decode()
        self.assertIn('data-local-flasher', page)
        self.assertIn('connect-src &#x27;none&#x27;', page)
        self.assertIn('web/cep-local-flasher.js', outputs)
        self.assertNotIn('/releases/download/', page)


if __name__ == '__main__':
    unittest.main()
