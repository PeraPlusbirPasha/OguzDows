"""Anadolu Faz 4 (2. dilim) testleri: Rıfkı rutinleri plan prototipi."""
import contextlib
import importlib.util
import io
import json
import tempfile
import unittest
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "anadolu/overlay/system/usr/lib/oguzdows/anadolu-routines.py"


def load_module():
    spec = importlib.util.spec_from_file_location("anadolu_routines_test", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


routines_mod = load_module()
GOOD = {"id": "sabah-kaydi", "label": "Sabah kurtarma kaydı", "time": "09:00",
        "action": "recovery-create", "enabled": True}


class ValidateTests(unittest.TestCase):
    def test_good_routine_and_list(self):
        self.assertEqual(routines_mod.validate_routine(dict(GOOD)), GOOD)
        self.assertEqual(
            routines_mod.validate_routines({"schema": 1, "routines": [GOOD]}),
            [GOOD])

    def test_rejects_bad_variants(self):
        bad_variants = [
            dict(GOOD, time="9:00"),
            dict(GOOD, time="24:00"),
            dict(GOOD, time="09:60"),
            dict(GOOD, action="systemctl-restart"),
            dict(GOOD, enabled="evet"),
            dict(GOOD, enabled=1),
            dict(GOOD, id="Bozuk ID"),
            dict(GOOD, label="kötü\x07etiket"),
            dict(GOOD, extra=1),
            {k: v for k, v in GOOD.items() if k != "label"},
        ]
        for bad in bad_variants:
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    routines_mod.validate_routine(bad)

    def test_rejects_duplicate_ids_and_bad_schema(self):
        with self.assertRaises(ValueError):
            routines_mod.validate_routines(
                {"schema": 1, "routines": [GOOD, dict(GOOD)]})
        with self.assertRaises(ValueError):
            routines_mod.validate_routines({"schema": 2, "routines": []})


class DueAndNextTests(unittest.TestCase):
    def setUp(self):
        self.routines = routines_mod.validate_routines({"schema": 1, "routines": [
            GOOD,
            dict(GOOD, id="aksam-ozet", time="20:30", action="announce"),
            dict(GOOD, id="kapali", time="09:00", enabled=False),
        ]})

    def test_due_exact_minute_enabled_only(self):
        due = routines_mod.due_routines(
            self.routines, datetime(2026, 12, 30, 9, 0, 30))
        self.assertEqual([r["id"] for r in due], ["sabah-kaydi"])
        self.assertEqual(routines_mod.due_routines(
            self.routines, datetime(2026, 12, 30, 9, 1)), [])

    def test_next_run_same_day_and_tomorrow(self):
        morning, evening = self.routines[0], self.routines[1]
        self.assertEqual(
            routines_mod.next_run(morning, datetime(2026, 12, 30, 8, 0)),
            datetime(2026, 12, 30, 9, 0))
        self.assertEqual(
            routines_mod.next_run(evening, datetime(2026, 12, 30, 21, 0)),
            datetime(2026, 12, 31, 20, 30))
        # Tam dakikanın kendisi: sonraki çalışma yarındır (katı gelecek).
        self.assertEqual(
            routines_mod.next_run(morning, datetime(2026, 12, 30, 9, 0)),
            datetime(2026, 12, 31, 9, 0))

    def test_report_shape_and_no_apply(self):
        report = routines_mod.build_report(
            self.routines, datetime(2026, 12, 30, 9, 0), "test")
        self.assertFalse(report["applied"])
        self.assertEqual([r["id"] for r in report["due"]], ["sabah-kaydi"])
        self.assertEqual([n["id"] for n in report["next"]],
                         ["aksam-ozet", "sabah-kaydi"])
        json.dumps(report, ensure_ascii=False)


class CliTests(unittest.TestCase):
    def test_cli_json_with_file_and_now(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "routines.json"
            path.write_text(json.dumps(
                {"schema": 1, "routines": [GOOD]}, ensure_ascii=False),
                encoding="utf-8")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = routines_mod.main(
                    ["--json", "--file", str(path), "--now", "2026-12-30T09:00:00"])
            self.assertEqual(code, 0)
            report = json.loads(out.getvalue())
            self.assertEqual(report["due"][0]["id"], "sabah-kaydi")

    def test_cli_missing_file_is_empty_report(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = routines_mod.main(
                ["--file", "/yok/boyle/routines.json",
                 "--now", "2026-12-30T09:00:00"])
        self.assertEqual(code, 0)
        self.assertIn("rutin yok", out.getvalue())

    def test_cli_malformed_file_fails_cleanly(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "routines.json"
            path.write_text("{bozuk", encoding="utf-8")
            with contextlib.redirect_stderr(io.StringIO()):
                code = routines_mod.main(["--file", str(path)])
            self.assertEqual(code, 2)


if __name__ == "__main__":
    unittest.main()
