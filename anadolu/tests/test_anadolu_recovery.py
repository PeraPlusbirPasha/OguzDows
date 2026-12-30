"""Anadolu Faz 3 (1. dilim) testleri: Kurtarma Noktası kayıt prototipi."""
import hashlib
import importlib.util
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "anadolu/overlay/system/usr/lib/oguzdows/anadolu-recovery.py"


def load_module():
    spec = importlib.util.spec_from_file_location("anadolu_recovery_test", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


rec = load_module()


class RecoveryRecordTests(unittest.TestCase):
    def test_parse_packages(self):
        text = "bash=5.2\ncoreutils=9.4\nbozuk satır\n=versiyonsuz\n"
        self.assertEqual(rec.parse_packages(text),
                         {"bash": "5.2", "coreutils": "9.4"})

    def test_describe_file_hashes_and_missing(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "a.conf"
            path.write_text("merhaba", encoding="utf-8")
            info = rec.describe_file(path)
            self.assertTrue(info["exists"])
            self.assertEqual(info["bytes"], 7)
            self.assertEqual(info["sha256"], hashlib.sha256(b"merhaba").hexdigest())
            missing = rec.describe_file(Path(td) / "yok.conf")
            self.assertFalse(missing["exists"])
            self.assertIsNone(missing["sha256"])

    def test_save_load_roundtrip_and_listing(self):
        with tempfile.TemporaryDirectory() as td:
            state = Path(td) / "points"
            record = rec.build_record(
                "2026-12-30T18:00:00+00:00", {"bash": "5.2"},
                {"/etc/hostname": {"path": "/etc/hostname", "exists": True,
                                   "bytes": 3, "sha256": "a" * 64}},
                "deneme-pc", label="öncesi")
            path = rec.save_record(record, state)
            self.assertIn("2026-12-30T18-00-00-00-00", path.name)
            self.assertEqual(rec.list_records(state), [path.name])
            loaded = rec.load_record(path)
            self.assertEqual(loaded["packages"], {"bash": "5.2"})
            self.assertEqual(loaded["label"], "öncesi")

    def test_diff_packages_and_files(self):
        old = rec.build_record("t1", {"a": "1", "b": "1", "c": "1"},
                               {"/x": {"exists": True, "sha256": "1" * 64},
                                "/y": {"exists": True, "sha256": "2" * 64}}, "h")
        new = rec.build_record("t2", {"a": "1", "b": "2", "d": "1"},
                               {"/x": {"exists": True, "sha256": "1" * 64},
                                "/y": {"exists": True, "sha256": "3" * 64},
                                "/z": {"exists": False, "sha256": None}}, "h")
        diff = rec.diff_records(old, new)
        self.assertEqual(diff["packages"],
                         {"added": ["d"], "removed": ["c"], "changed": ["b"]})
        self.assertEqual(diff["files"],
                         {"added": ["/z"], "removed": [], "changed": ["/y"]})
        self.assertIn("  ~ b", rec.format_diff(diff))

    def test_resolve_record_rejects_traversal(self):
        with tempfile.TemporaryDirectory() as td:
            state = Path(td) / "points"
            record = rec.build_record("2026-01-01T00:00:00+00:00", {}, {}, "h")
            path = rec.save_record(record, state)
            self.assertEqual(rec.resolve_record(path.name, state), path.resolve())
            # Kaçış denemesi kayıt dışına çıkamaz (ad düzleştirilir/bulunamaz).
            with self.assertRaises(ValueError):
                rec.resolve_record("../../etc/hostname", state)

    def test_load_record_rejects_corrupt(self):
        with tempfile.TemporaryDirectory() as td:
            bad = Path(td) / "bozuk.json"
            bad.write_text(json.dumps({"schema": 99}), encoding="utf-8")
            with self.assertRaises(ValueError):
                rec.load_record(bad)


if __name__ == "__main__":
    unittest.main()
