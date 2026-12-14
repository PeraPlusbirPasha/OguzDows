import tempfile
import unittest
from pathlib import Path

import core


class PocketCoreTests(unittest.TestCase):
    def test_notes_atomic_roundtrip(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "notes.txt"
            core.save_note("çay ve merak", path)
            self.assertEqual(core.load_note(path), "çay ve merak")
            self.assertFalse(path.with_suffix(".txt.tmp").exists())

    def test_events_validate_date_and_sort(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "events.json"
            core.add_event("2027-01-02", "Yeni yıl", path)
            core.add_event("2026-12-31", "Yıl sonu", path)
            self.assertEqual([e["date"] for e in core.list_events(path)], ["2026-12-31", "2027-01-02"])
            with self.assertRaises(ValueError):
                core.add_event("not-a-date", "Hata", path)

    def test_calculator_only_arithmetic(self):
        self.assertEqual(core.safe_calculate("(2 + 3) * 4"), 20)
        with self.assertRaises(ValueError):
            core.safe_calculate("__import__('os').system('id')")

    def test_2048_merge_once_per_pair(self):
        self.assertEqual(core.merge_2048_line([2, 2, 2, 2]), [4, 4, 0, 0])
        self.assertEqual(core.merge_2048_line([2, 2, 4, 0]), [4, 4, 0, 0])


if __name__ == "__main__":
    unittest.main()
