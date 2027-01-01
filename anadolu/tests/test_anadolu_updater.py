"""Anadolu Faz 3 (3. dilim) testleri: Yükseltici kontrol prototipi."""
import contextlib
import importlib.util
import io
import json
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "anadolu/overlay/system/usr/lib/oguzdows/anadolu-updater.py"


def load_module():
    spec = importlib.util.spec_from_file_location("anadolu_updater_test", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


upd = load_module()
CURRENT = {"product": "OğuzDows Anadolu", "version": "0.1",
           "release_tag": "anadolu-0.1-exp", "release_url": "https://example.invalid/a"}


def product(version, tag=None, url="https://example.invalid/a"):
    return {"product": "OğuzDows Anadolu", "version": version,
            "release_tag": tag or f"anadolu-{version}-exp", "release_url": url}


class CompareTests(unittest.TestCase):
    def test_version_ordering(self):
        self.assertEqual(upd.compare_versions("0.2", "0.1"), 1)
        self.assertEqual(upd.compare_versions("0.1", "0.2"), -1)
        self.assertEqual(upd.compare_versions("0.1", "0.1"), 0)
        self.assertEqual(upd.compare_versions("0.10", "0.9"), 1)
        self.assertEqual(upd.compare_versions("1", "1.0.0"), 0)
        self.assertEqual(upd.compare_versions("0.1.5", "0.1"), 1)

    def test_candidate_validation(self):
        self.assertEqual(upd.candidate_from_product(CURRENT)["version"], "0.1")
        for bad in (dict(CURRENT, version=""),
                    dict(CURRENT, release_tag=None),
                    dict(CURRENT, release_url="http://güvensiz.invalid"),
                    "nesne değil",
                    ["liste"]):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    upd.candidate_from_product(bad)

    def test_parse_product_rejects_broken_json(self):
        with self.assertRaises(ValueError):
            upd.parse_product("{bozuk")


class CheckUpdateTests(unittest.TestCase):
    def test_statuses(self):
        self.assertEqual(upd.check_update(CURRENT, product("0.2"))["status"],
                         "available")
        self.assertEqual(upd.check_update(CURRENT, product("0.1"))["status"],
                         "current")
        self.assertEqual(upd.check_update(CURRENT, product("0.0"))["status"],
                         "ahead")
        report = upd.check_update(CURRENT, product("0.2"))
        self.assertFalse(report["applied"])

    def test_default_product_path_is_overlay_identity(self):
        data = upd.parse_product(upd.default_product_path().read_text(encoding="utf-8"))
        self.assertEqual(data["product"], "OğuzDows Anadolu")
        self.assertTrue(data["release_tag"].startswith("anadolu-"))

    def test_cli_json_available_and_missing_candidate(self):
        with tempfile.TemporaryDirectory() as td:
            current = Path(td) / "current.json"
            candidate = Path(td) / "candidate.json"
            current.write_text(json.dumps(CURRENT), encoding="utf-8")
            candidate.write_text(json.dumps(product("0.2")), encoding="utf-8")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = upd.main(["--json", "--current", str(current),
                                 "--candidate", str(candidate)])
            self.assertEqual(code, 0)
            self.assertEqual(json.loads(out.getvalue())["status"], "available")
            with contextlib.redirect_stderr(io.StringIO()):
                code = upd.main(["--current", str(current),
                                 "--candidate", str(Path(td) / "yok.json")])
            self.assertEqual(code, 2)


class AptPlanTests(unittest.TestCase):
    """--apt-plan: kendisi indirmez; apt-get simülasyonunu çağırır."""

    def test_missing_apt_get_returns_1(self):
        import unittest.mock as mock
        with mock.patch("shutil.which", return_value=None):
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(upd.apt_plan(), 1)

    def test_simulation_invocation(self):
        import subprocess as sp
        import unittest.mock as mock

        done = sp.CompletedProcess([], 0, stdout="sim\n", stderr="")
        with mock.patch("shutil.which", return_value="/usr/bin/apt-get"), \
                mock.patch("subprocess.run", return_value=done) as ask:
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(upd.apt_plan(), 0)
            self.assertEqual(out.getvalue(), "sim\n")
        args = ask.call_args.args[0]
        self.assertEqual(args[:2], ["apt-get", "-s"])
        self.assertIn("oguzdows-anadolu", args)

    def test_cli_apt_plan_flag(self):
        import unittest.mock as mock
        with mock.patch.object(upd, "apt_plan", return_value=0) as plan:
            self.assertEqual(upd.main(["--apt-plan"]), 0)
            plan.assert_called_once()


if __name__ == "__main__":
    unittest.main()
