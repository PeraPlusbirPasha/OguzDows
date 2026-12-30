"""Anadolu Faz 3 (2. dilim) testleri: Eski Donanım ölçüm+plan prototipi."""
import contextlib
import importlib.util
import io
import json
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "anadolu/overlay/system/usr/lib/oguzdows/anadolu-legacy.py"
GIB = 1024 * 1024


def load_module():
    spec = importlib.util.spec_from_file_location("anadolu_legacy_test", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


legacy = load_module()


def meminfo_text(total_kib, available_kib=None, swap_total=0, swap_free=0):
    available_kib = available_kib if available_kib is not None else total_kib // 2
    return (f"MemTotal:       {total_kib} kB\n"
            f"MemFree:        {total_kib // 4} kB\n"
            f"MemAvailable:   {available_kib} kB\n"
            f"SwapTotal:      {swap_total} kB\n"
            f"SwapFree:       {swap_free} kB\n")


class MemoryParsingTests(unittest.TestCase):
    def test_parse_and_summary(self):
        values = legacy.parse_meminfo(meminfo_text(2 * GIB, 900 * 1024,
                                                   1024 * 1024, 512 * 1024))
        self.assertEqual(values["MemTotal"], 2 * GIB)
        summary = legacy.memory_summary(values)
        self.assertEqual(summary, {"total_mb": 2048, "available_mb": 900,
                                   "swap_total_mb": 1024, "swap_free_mb": 512})

    def test_parse_ignores_garbage_lines(self):
        values = legacy.parse_meminfo("çöp satır\nA: değil\nB: 42 kB\n")
        self.assertEqual(values, {"B": 42})


class ProfileTests(unittest.TestCase):
    def test_thresholds_are_exact(self):
        self.assertEqual(legacy.recommend_profile(2 * GIB)["profile"], "ciddi")
        self.assertEqual(legacy.recommend_profile(2 * GIB + 1)["profile"], "hafif")
        self.assertEqual(legacy.recommend_profile(4 * GIB)["profile"], "hafif")
        self.assertEqual(legacy.recommend_profile(4 * GIB + 1)["profile"], "standart")

    def test_invalid_total_rejected(self):
        for bad in (None, 0, -1, "2048", True):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    legacy.recommend_profile(bad)


class ReportTests(unittest.TestCase):
    def test_report_for_small_machine_plans_without_applying(self):
        report = legacy.build_report(
            legacy.parse_meminfo(meminfo_text(1536 * 1024)))
        self.assertEqual(report["recommendation"]["profile"], "ciddi")
        self.assertFalse(report["applied"])
        self.assertEqual([step["id"] for step in report["plan"]],
                         ["compositor-off", "autostart-slim", "swap-check"])
        json.dumps(report, ensure_ascii=False)  # makine-okunur olmalı
        self.assertIn("ciddi", legacy.format_report(report))

    def test_report_for_large_machine_has_no_steps(self):
        report = legacy.build_report(
            legacy.parse_meminfo(meminfo_text(16 * GIB)))
        self.assertEqual(report["recommendation"]["profile"], "standart")
        self.assertEqual(report["plan"], [])

    def test_cli_json_with_meminfo_file(self):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "meminfo"
            path.write_text(meminfo_text(3 * GIB), encoding="utf-8")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = legacy.main(["--json", "--meminfo", str(path)])
            self.assertEqual(code, 0)
            report = json.loads(out.getvalue())
            self.assertEqual(report["recommendation"]["profile"], "hafif")
            self.assertFalse(report["applied"])

    def test_cli_missing_meminfo_fails_cleanly(self):
        with contextlib.redirect_stderr(io.StringIO()):
            code = legacy.main(["--meminfo", "/yok/boyle/bir/meminfo"])
        self.assertEqual(code, 2)


if __name__ == "__main__":
    unittest.main()
