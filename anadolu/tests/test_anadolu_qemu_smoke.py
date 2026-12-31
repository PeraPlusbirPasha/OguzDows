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

    def test_build_argv_kernel_mode_adds_direct_boot(self):
        argv = smoke.build_argv("a.iso", "s.log", 2048, "tcg",
                                kernel="vmlinuz", initrd="initrd.img")
        joined = " ".join(argv)
        self.assertIn("-kernel vmlinuz", joined)
        self.assertIn("-initrd initrd.img", joined)
        self.assertIn("console=ttyS0 boot=live", joined)
        self.assertIn("-cdrom a.iso", joined)

    def test_find_marker_line(self):
        self.assertEqual(smoke.find_marker_line("x\nLinux version 6.12 foo\ny"),
                         "Linux version 6.12 foo")
        self.assertIsNone(smoke.find_marker_line("hiçbir şey yok"))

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

FAKE_QEMU_RECORDING = """#!/usr/bin/env python3
import os, sys, time
out = os.environ.get("FAKE_QEMU_ARGV")
if out:
    with open(out, "w") as fh:
        fh.write(" ".join(sys.argv[1:]))
log = None
for arg in sys.argv[1:]:
    if arg.startswith("file:"):
        log = arg[5:]
if log:
    with open(log, "w") as fh:
        fh.write("[    0.000000] Linux version 6.12 (sahte duman)\\n")
        fh.write("[    1.000000] Run /init (sahte)\\n")
time.sleep(60)
"""


class FakeQemuRunTests(unittest.TestCase):
    def _install_fake_qemu(self, td: Path, script=FAKE_QEMU) -> str:
        bindir = td / "bin"
        bindir.mkdir()
        fake = bindir / "qemu-system-x86_64"
        fake.write_text(script, encoding="utf-8")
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


class KernelDirectTests(unittest.TestCase):
    def _install_recording_qemu(self, td: Path) -> str:
        bindir = td / "bin"
        bindir.mkdir()
        fake = bindir / "qemu-system-x86_64"
        fake.write_text(FAKE_QEMU_RECORDING, encoding="utf-8")
        fake.chmod(0o755)
        return str(bindir) + os.pathsep + os.environ.get("PATH", "")

    def test_kernel_mode_runs_and_records(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            iso = td / "sahte.iso"
            iso.write_bytes(b"ISO")
            kernel = td / "vmlinuz-6.12"
            kernel.write_bytes(b"K")
            initrd = td / "initrd.img-6.12"
            initrd.write_bytes(b"I")
            argv_out = td / "argv.txt"
            serial = td / "out" / "serial.log"
            new_path = self._install_recording_qemu(td)
            out = io.StringIO()
            env = {"PATH": new_path, "FAKE_QEMU_ARGV": str(argv_out)}
            with mock.patch.dict(os.environ, env), \
                    contextlib.redirect_stdout(out):
                code = smoke.main([
                    str(iso), "--kernel", str(kernel), "--initrd", str(initrd),
                    "--serial-log", str(serial), "--timeout", "3",
                    "--accel", "tcg",
                ])
            self.assertEqual(code, 0)
            self.assertIn("PASS", out.getvalue())
            self.assertIn("Linux version 6.12", out.getvalue())
            recorded = argv_out.read_text(encoding="utf-8")
            self.assertIn("-kernel " + str(kernel), recorded)
            self.assertIn("console=ttyS0 boot=live", recorded)
            self.assertIn("Linux version 6.12",
                          serial.read_text(encoding="utf-8"))

    def test_kernel_without_initrd_is_usage_error(self):
        with contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as cm:
                smoke.main(["/yok.iso", "--kernel", "/yok-vmlinuz"])
        self.assertEqual(cm.exception.code, 2)

    def test_missing_kernel_file_returns_2(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            iso = td / "sahte.iso"
            iso.write_bytes(b"ISO")
            initrd = td / "initrd.img"
            initrd.write_bytes(b"I")
            with contextlib.redirect_stderr(io.StringIO()):
                code = smoke.main([
                    str(iso), "--kernel", str(td / "yok-vmlinuz"),
                    "--initrd", str(initrd), "--timeout", "1",
                ])
            self.assertEqual(code, 2)


if __name__ == "__main__":
    unittest.main()
