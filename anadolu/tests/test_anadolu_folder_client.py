"""Anadolu Faz 2 (8. dilim) testleri: klasör gönderim planı."""
import hashlib
import os
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "anadolu"))

from bridge import folder_client as fc        # noqa: E402
from bridge import folder_proto as fp         # noqa: E402

SENDER = {"id": "a" * 32, "name": "Masaüstü PC", "os": "OguzDows 3.1", "kind": "pc"}


class FolderPlanTests(unittest.TestCase):
    def _tree(self, tmp: Path) -> Path:
        root = tmp / "gonderilecek"
        (root / "alt").mkdir(parents=True)
        (root / "a.txt").write_text("bir", encoding="utf-8")
        (root / "alt" / "b.txt").write_text("iki!", encoding="utf-8")
        return root

    def test_build_plan_nested_unique_basenames(self):
        with tempfile.TemporaryDirectory() as td:
            plan = fc.build_plan(self._tree(Path(td)), dict(SENDER))
            fp.validate_manifest(plan["manifest"])  # plan manifestosu geçerli
            self.assertEqual(len(plan["offers"]), 2)
            by_path = {o["path"]: o["offer"] for o in plan["offers"]}
            self.assertEqual(set(by_path), {"a.txt", "alt/b.txt"})
            self.assertEqual(by_path["a.txt"]["sender"], SENDER)
            self.assertEqual(by_path["alt/b.txt"]["file"], {
                "name": "b.txt", "bytes": 4,
                "sha256": hashlib.sha256("iki!".encode()).hexdigest()})

    def test_duplicate_basename_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td) / "kok"
            (root / "x").mkdir(parents=True)
            (root / "y").mkdir(parents=True)
            (root / "x" / "ayni.txt").write_text("1", encoding="utf-8")
            (root / "y" / "ayni.txt").write_text("2", encoding="utf-8")
            with self.assertRaises(ValueError):
                fc.build_plan(root, dict(SENDER))

    def test_validate_sender_strict(self):
        self.assertEqual(fc.validate_sender(dict(SENDER)), SENDER)
        bad_variants = [
            dict(SENDER, extra=1),
            dict(SENDER, id="A" * 32),
            dict(SENDER, id="kısa"),
            dict(SENDER, kind="telefon"),
            dict(SENDER, name="kötü\x07ad"),
            dict(SENDER, name="   "),
            dict(SENDER, os="x" * 129),
        ]
        for bad in bad_variants:
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    fc.validate_sender(bad)

    def test_empty_folder_plan(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td) / "bos"
            root.mkdir()
            plan = fc.build_plan(root, dict(SENDER))
            self.assertEqual(plan["manifest"]["entries"], [])
            self.assertEqual(plan["offers"], [])


if __name__ == "__main__":
    unittest.main()
