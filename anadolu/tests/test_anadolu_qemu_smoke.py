"""Anadolu Faz 4 (4. dilim) testleri: QEMU açılış duman aracı mantığı."""
import contextlib
import importlib.util
import io
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "anadolu/scripts/qemu-smoke.py"


def load_module():
    spec = importlib.util.spec_from_file_location("anadolu_qemu_smoke", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


smoke = load_module()


class ArgvAndClassifyTests(unittest.TestCase):
    def test_build_argv_shape(self):
        argv = smoke.build_argv("a.iso", "s.log", 4096, "tcg")
        self.assertEqual(argv[0], "qemu-system-x86_64")
        self.assertIn("4096", argv)
        self.assertIn("-display", argv)
        self.assertIn("file:s.log", argv)
        self.assertIn("a.iso", argv)

    def test_choose_accel(self):
        self.assertEqual(smoke.choose_accel("auto", True), "kvm")
        self.assertEqual(smoke.choose_accel("auto", False), "tcg")
        self.assertEqual(smoke.choose_accel("tcg", True), "tcg")

    def test_marker_detection(self):
        self.assertTrue(smoke.has_boot_marker("... Linux version 6.x ..."))
        self.assertFalse(smoke.has_boot_marker("sadece plymouth\n"))

    def test_classify_cases(self):
        ok, _ = smoke.classify(-9, True, "Linux version 6.x")
        self.assertTrue(ok)
        ok, reason = smoke.classify(1, False, "hiçbir şey")
        self.assertFalse(ok)
        self.assertIn("erken", reason)
        ok, reason = smoke.classify(None, True, "")
        self.assertFalse(ok)
        self.assertIn("kanıt yok", reason)
        ok, reason = smoke.classify(0, False, "")
        self.assertFalse(ok)
        self.assertIn("işareti olmadan", reason)


FAKE_QEMU = """#!/usr/bin/env python3
import sys, time
log = None
for arg in sys.argv[1:]:
    if arg.startswith("file:"):
        log = arg[5:]
if log:
    with open(log, "w") as fh:
        fh.write("Linux version 6.12 (sahte duman)\\n")
time.sleep(60)
"""


class FakeQemuRunTests(unittest.TestCase):
    def _install_fake_qemu(self, td: Path) -> str:
        bindir = td / "bin"
        bindir.mkdir()
        fake = bindir / "qemu-system-x86_64"
        fake.write_text(FAKE_QEMU, encoding="utf-8")
        fake.chmod(0o755)
        return str(bindir) + os.pathsep + os.environ.get("PATH", "")

    def test_main_passes_with_fake_qemu_marker(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            iso = td / "sahte.iso"
            iso.write_bytes(b"ISO")
            new_path = self._install_fake_qemu(td)
            out = io.StringIO()
            with mock.patch.dict(os.environ, {"PATH": new_path}), \
                    contextlib.redirect_stdout(out):
                code = smoke.main([str(iso), "--timeout", "3", "--accel", "tcg"])
            self.assertEqual(code, 0)
            self.assertIn("PASS", out.getvalue())

    def test_main_rejects_missing_iso(self):
        with contextlib.redirect_stderr(io.StringIO()):
            code = smoke.main(["/yok/boyle.iso", "--timeout", "1"])
        self.assertEqual(code, 2)


if __name__ == "__main__":
    unittest.main()
