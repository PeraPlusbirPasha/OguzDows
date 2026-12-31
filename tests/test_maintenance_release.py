"""OğuzDows Güncelleyici sürüm denetimi çekirdek testleri (ağsız).

check_release yalnızca okur: indirmez, kurmaz, uygulamaz. Çevrimdışı
durumda dürüstçe 'unknown' dönmelidir.
"""
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'system/usr/lib/oguzdows'))
import maintenance


def write_product(directory, **overrides):
    data = {
        'schema_version': 1,
        'product': 'OğuzDows',
        'version': '3.1',
        'codename': 'Devrim',
        'release_tag': 'v3.1.5-devrim',
        'release_url': 'https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/v3.1.5-devrim',
    }
    data.update(overrides)
    path = Path(directory) / 'product.json'
    path.write_text(json.dumps(data), encoding='utf-8')
    return path


def latest_payload(tag, url=None):
    return {
        'tag_name': tag,
        'html_url': url or f'https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/{tag}',
    }


class CompareVersionsTests(unittest.TestCase):
    def test_ordering(self):
        self.assertGreater(maintenance.compare_versions('3.1.5', '3.1'), 0)
        self.assertGreater(maintenance.compare_versions('3.10', '3.9'), 0)
        self.assertLess(maintenance.compare_versions('2.9', '3.0'), 0)

    def test_trailing_zeros_equal(self):
        self.assertEqual(maintenance.compare_versions('3.1', '3.1.0'), 0)
        self.assertEqual(maintenance.compare_versions('3.1.5', '3.1.5'), 0)


class ProductInfoTests(unittest.TestCase):
    def test_valid_product(self):
        with tempfile.TemporaryDirectory() as td:
            info = maintenance.product_info(write_product(td))
        self.assertEqual(info['version'], '3.1')
        self.assertEqual(info['release_tag'], 'v3.1.5-devrim')

    def test_wrong_product_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            with self.assertRaises(maintenance.MaintenanceError):
                maintenance.product_info(write_product(td, product='BaşkaOS'))

    def test_insecure_release_url_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            path = write_product(td, release_url='http://example.invalid/x')
            with self.assertRaises(maintenance.MaintenanceError):
                maintenance.product_info(path)

    def test_missing_file_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            with self.assertRaises(maintenance.MaintenanceError):
                maintenance.product_info(Path(td) / 'yok.json')


class CheckReleaseTests(unittest.TestCase):
    def _check(self, td, fetch):
        return maintenance.check_release(fetch=fetch,
                                          product_path=write_product(td))

    def test_same_tag_is_current(self):
        with tempfile.TemporaryDirectory() as td:
            result = self._check(td, lambda: latest_payload('v3.1.5-devrim'))
        self.assertEqual(result['state'], 'current')
        self.assertEqual(result['candidate_tag'], 'v3.1.5-devrim')

    def test_newer_tag_is_available(self):
        with tempfile.TemporaryDirectory() as td:
            result = self._check(td, lambda: latest_payload('v3.2.0-devrim'))
        self.assertEqual(result['state'], 'available')
        self.assertEqual(result['candidate_version'], '3.2.0')
        self.assertTrue(result['url'].endswith('/releases/tag/v3.2.0-devrim'))

    def test_older_tag_is_ahead(self):
        with tempfile.TemporaryDirectory() as td:
            result = self._check(td, lambda: latest_payload('v3.0.9'))
        self.assertEqual(result['state'], 'ahead')

    def test_offline_is_unknown_not_error(self):
        def offline():
            raise OSError('ağ yok')
        with tempfile.TemporaryDirectory() as td:
            result = self._check(td, offline)
        self.assertEqual(result['state'], 'unknown')
        self.assertEqual(result['current_tag'], 'v3.1.5-devrim')
        self.assertIsNone(result['candidate_tag'])

    def test_malformed_payload_is_unknown(self):
        with tempfile.TemporaryDirectory() as td:
            result = self._check(td, lambda: {'tag_name': 'sürümX'})
        self.assertEqual(result['state'], 'unknown')

    def test_foreign_url_is_unknown(self):
        payload = latest_payload('v3.2.0',
                                   url='https://example.invalid/tag/v3.2.0')
        with tempfile.TemporaryDirectory() as td:
            result = self._check(td, lambda: payload)
        self.assertEqual(result['state'], 'unknown')


if __name__ == '__main__':
    unittest.main()
