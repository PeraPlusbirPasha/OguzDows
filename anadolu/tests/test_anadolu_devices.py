"""Anadolu Faz 4 (1. dilim) testleri: cihaz matrisi verisi + sayfa senkronu."""
import contextlib
import importlib.util
import io
import json
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "anadolu/scripts/check-devices.py"
DEVICES = ROOT / "anadolu/devices.json"
PAGE = ROOT / "docs/anadolu/index.html"


def load_module():
    spec = importlib.util.spec_from_file_location("anadolu_check_devices", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


check = load_module()
GOOD = {"id": "deneme-1", "name": "Deneme Cihazı", "arch": "amd64",
        "build": "pass", "boot": "untested", "notes": "kısa not"}


class DeviceMatrixTests(unittest.TestCase):
    def test_real_matrix_and_page_are_in_sync(self):
        data = json.loads(DEVICES.read_text(encoding="utf-8"))
        page = PAGE.read_text(encoding="utf-8")
        self.assertEqual(check.validate(data, page), [])

    def test_validate_rejects_bad_records(self):
        cases = [
            ({"schema": 2, "devices": [GOOD]}, "şema"),
            ({"schema": 1, "devices": []}, "boş"),
            ({"schema": 1, "devices": [dict(GOOD, id="Kötü ID")]}, "geçersiz id"),
            ({"schema": 1, "devices": [GOOD, GOOD]}, "yinelenen"),
            ({"schema": 1, "devices": [dict(GOOD, arch="sparc")]}, "mimari"),
            ({"schema": 1, "devices": [dict(GOOD, build="belki")]}, "build"),
            ({"schema": 1, "devices": [dict(GOOD, boot="uçtu")]}, "boot"),
            ({"schema": 1, "devices": [dict(GOOD, notes="x" * 201)]}, "200"),
        ]
        for data, needle in cases:
            with self.subTest(needle=needle):
                errors = check.validate(data)
                self.assertTrue(any(needle in e for e in errors), errors)

    def test_validate_checks_page_presence(self):
        data = {"schema": 1, "devices": [GOOD]}
        self.assertEqual(check.validate(data, "Deneme Cihazı var"), [])
        errors = check.validate(data, "sayfada yok")
        self.assertTrue(any("sayfada yok" in e for e in errors))

    def test_community_program_doc_covers_privacy_and_recording(self):
        doc = (ROOT / "anadolu/community/TEST-PROGRAMI.md").read_text(encoding="utf-8")
        for needle in ("devices.json", "check-devices.py", "ogzpair1:",
                       "untested", "eşleme kodu"):
            self.assertIn(needle, doc)
        self.assertIn("Gizlilik (zorunlu)", doc)
        self.assertIn("yapıştırma", doc)

    def test_cli_ok_on_real_files_and_bad_on_broken_json(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(check.main([]), 0)
        self.assertIn("OK", out.getvalue())
        with tempfile.TemporaryDirectory() as td:
            bad = Path(td) / "bozuk.json"
            bad.write_text("{bozuk", encoding="utf-8")
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(check.main(["--devices", str(bad)]), 2)


if __name__ == "__main__":
    unittest.main()
