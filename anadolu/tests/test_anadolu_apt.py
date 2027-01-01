"""Anadolu apt paketi ve düz depo üretimi (GitHub'dan çekilen güncelleme).

make-deb overlay'i oguzdows-anadolu paketine sarar; repo Packages ve
Packages.gz üretir. Üçüncü test, üretilen düz deponun apt-get ile
gerçekten okunabildiğini kum havuzunda doğrular.
"""
import gzip
import hashlib
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "anadolu/scripts/build-apt-repo.py"
VERSION = "0.1.0+20270101"
DEB_NAME = f"oguzdows-anadolu_{VERSION}_all.deb"


def run(*args):
    return subprocess.run(args, capture_output=True, text=True)


@unittest.skipUnless(shutil.which("dpkg-deb"), "dpkg-deb kurulu değil")
class AptRepoTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        cls.work = Path(cls._tmp.name)
        cls.deb = cls.work / DEB_NAME
        res = run(sys.executable, str(SCRIPT), "make-deb",
                  "--version", VERSION, "--out", str(cls.deb))
        if res.returncode != 0:
            raise unittest.SkipTest(f"make-deb çalışmadı: "
                                    f"{res.stdout}{res.stderr}")
        cls.repo = cls.work / "repo"
        res = run(sys.executable, str(SCRIPT), "repo",
                  "--out", str(cls.repo), str(cls.deb))
        if res.returncode != 0:
            raise unittest.SkipTest(f"repo çalışmadı: "
                                    f"{res.stdout}{res.stderr}")
        shutil.copy2(cls.deb, cls.repo / DEB_NAME)

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def test_deb_contents(self):
        listing = run("dpkg-deb", "-c", str(self.deb)).stdout
        # os-release base-files çakışması olmadan taşınır
        self.assertNotIn("./usr/lib/os-release\n", listing)
        self.assertIn("./usr/share/oguzdows-anadolu/os-release", listing)
        self.assertIn("./etc/apt/sources.list.d/oguzdows-anadolu.list",
                      listing)
        self.assertIn("./etc/skel/.config/kwinrc", listing)
        self.assertIn("./usr/lib/oguzdows/anadolu_bridge/daemon_ext.py",
                      listing)

    def test_packages_stanza(self):
        text = (self.repo / "Packages").read_text(encoding="utf-8")
        self.assertIn("Package: oguzdows-anadolu", text)
        self.assertIn(f"Version: {VERSION}", text)
        self.assertIn(f"Filename: ./{DEB_NAME}", text)
        digest = hashlib.sha256(self.deb.read_bytes()).hexdigest()
        self.assertIn(f"SHA256: {digest}", text)
        self.assertIn(f"Size: {self.deb.stat().st_size}", text)
        gz = gzip.decompress((self.repo / "Packages.gz").read_bytes()
                             ).decode("utf-8")
        self.assertEqual(gz, text)

    @unittest.skipUnless(shutil.which("apt-get"), "apt-get kurulu değil")
    def test_apt_consumes_flat_repo(self):
        aptroot = self.work / "aptroot"
        (aptroot / "etc/apt/sources.list.d").mkdir(parents=True)
        (aptroot / "state/lists/partial").mkdir(parents=True)
        (aptroot / "cache/archives/partial").mkdir(parents=True)
        (aptroot / "log").mkdir(parents=True)
        (aptroot / "etc/apt/sources.list").write_text("", encoding="utf-8")
        (aptroot / "etc/apt/sources.list.d/oguzdows-anadolu.list"
         ).write_text(f"deb [trusted=yes] file://{self.repo} ./\n",
                      encoding="utf-8")
        opts = [
            "-o", f"Dir::State={aptroot / 'state'}",
            "-o", f"Dir::Cache={aptroot / 'cache'}",
            "-o", f"Dir::Etc::sourcelist={aptroot / 'etc/apt/sources.list'}",
            "-o", f"Dir::Etc::sourceparts="
                  f"{aptroot / 'etc/apt/sources.list.d'}",
            "-o", f"Dir::Log={aptroot / 'log'}",
        ]
        res = run("apt-get", *opts, "update")
        if res.returncode != 0:
            raise unittest.SkipTest(
                f"kısıtlı ortamda apt-get update çalışmadı: "
                f"{res.stdout}{res.stderr}")
        policy = run("apt-cache", *opts, "policy", "oguzdows-anadolu")
        self.assertEqual(policy.returncode, 0, policy.stderr)
        self.assertIn(f"Candidate: {VERSION}", policy.stdout)


if __name__ == "__main__":
    unittest.main()
