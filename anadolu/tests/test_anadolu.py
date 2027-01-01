"""OğuzDows Anadolu overlay testleri (yalnız standart kütüphane).

Bu testler ana hattın test paketinden ayrıdır; Anadolu CI'ında koşulur.
Savunduğu temel söz: overlay uygulanırken kaynak ağaç DEĞİŞMEZ.
"""
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ANADOLU = ROOT / "anadolu"
OVERLAY = ANADOLU / "overlay"


def run(*args, env=None, cwd=None):
    return subprocess.run(args, capture_output=True, text=True, env=env, cwd=cwd)


class IdentityTests(unittest.TestCase):
    def test_product_json_identity(self):
        data = json.loads((OVERLAY / "system/usr/share/oguzdows/product.json").read_text(encoding="utf-8"))
        self.assertEqual(data["product"], "OğuzDows Anadolu")
        self.assertEqual(data["slug"], "anadolu")
        self.assertTrue(data["release_tag"].startswith("anadolu-"))
        self.assertIn("/anadolu/", data["release_url"])
        # ana hat alanları korunur (launcher vb. aynı kalır)
        self.assertEqual(data["bridge_protocol"], 2)
        self.assertTrue(data["apk_url"].startswith("https://"))

    def test_branding_product_name(self):
        text = (OVERLAY / "installer/branding/branding.desc").read_text(encoding="utf-8")
        self.assertIn('productName: "OğuzDows Anadolu"', text)

    def test_tour_script_compiles(self):
        src = (OVERLAY / "system/usr/lib/oguzdows/anadolu-tour.py").read_text(encoding="utf-8")
        compile(src, "anadolu-tour.py", "exec")  # sözdizimi hatası testten geçerli sayılmaz
        # Pencere Plasma paneli altında kalmayacak biçimde ortalanır.
        self.assertIn("Gtk.WindowPosition.CENTER", src)
        self.assertIn("screen.get_height() - 120", src)

    def test_autostart_points_to_tour(self):
        desk = (OVERLAY / "system/etc/xdg/autostart/oguzdows-anadolu-tour.desktop").read_text(encoding="utf-8")
        self.assertIn("Exec=/usr/bin/python3 /usr/lib/oguzdows/anadolu-tour.py", desk)

    def test_overlay_paths_are_known(self):
        # overlay yalnızca beklenen ağaçların altına dosya ekleyebilir/değiştirebilir
        allowed = ("system/", "installer/", "boot/", "hooks/")
        for path in OVERLAY.rglob("*"):
            if path.is_file():
                rel = path.relative_to(OVERLAY).as_posix()
                self.assertTrue(rel.startswith(allowed), rel)


class AssemblyTests(unittest.TestCase):
    def test_build_script_syntax(self):
        res = run("bash", "-n", str(ANADOLU / "build-anadolu.sh"))
        self.assertEqual(res.returncode, 0, res.stderr)

    def test_sign_script_syntax(self):
        res = run("bash", "-n", str(ANADOLU / "scripts/sign-sums.sh"))
        self.assertEqual(res.returncode, 0, res.stderr)

    def test_assemble_applies_overlay_without_touching_source(self):
        src_product = ROOT / "system/usr/share/oguzdows/product.json"
        before = hashlib.sha256(src_product.read_bytes()).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "src-copy"
            res = run("bash", str(ANADOLU / "build-anadolu.sh"), "amd64",
                      "--assemble-only", "--dest", str(dest))
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            data = json.loads((dest / "system/usr/share/oguzdows/product.json").read_text(encoding="utf-8"))
            self.assertEqual(data["product"], "OğuzDows Anadolu")
            build = (dest / "build.sh").read_text(encoding="utf-8")
            self.assertIn("--iso-volume OGUZDOWS-ANADOLU", build)
            self.assertIn("OguzDows-Anadolu-$ARCH.iso", build)
            self.assertTrue((dest / "system/usr/lib/oguzdows/anadolu-tour.py").is_file())
            # kaynak ağaç değişmedi
            after = hashlib.sha256(src_product.read_bytes()).hexdigest()
            self.assertEqual(before, after)

    def test_render_assets_anadolu_wordmark(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "copy"
            res = run("bash", str(ANADOLU / "build-anadolu.sh"), "amd64",
                      "--assemble-only", "--dest", str(dest))
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            render = (dest / "scripts/render-assets.py").read_text(encoding="utf-8")
            self.assertEqual(render.count('text_image("OğuzDows Anadolu"'), 2)
            self.assertIn(".crop((40, 20, 600, 210))", render)


@unittest.skipUnless(shutil.which("minisign"), "minisign kurulu değil")
class SigningTests(unittest.TestCase):
    def test_sign_verify_roundtrip(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            pub, sk = tmp / "test.pub", tmp / "test.sk"
            gen = run("minisign", "-G", "-W", "-p", str(pub), "-s", str(sk))
            self.assertEqual(gen.returncode, 0, gen.stderr)
            sums = tmp / "SHA256SUMS"
            sums.write_text("0" * 64 + "  OguzDows-Anadolu-amd64.iso\n", encoding="utf-8")
            env = {**os.environ, "ANADOLU_MINISIGN_SK": str(sk)}
            res = run("bash", str(ANADOLU / "scripts/sign-sums.sh"), str(sums), env=env)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            sig = Path(str(sums) + ".minisig")
            self.assertTrue(sig.is_file())
            pubkey = pub.read_text(encoding="utf-8").splitlines()[1].strip()
            ver = run("minisign", "-V", "-P", pubkey, "-m", str(sums), "-x", str(sig))
            self.assertEqual(ver.returncode, 0, ver.stdout + ver.stderr)

    def test_sign_without_key_is_noop(self):
        with tempfile.TemporaryDirectory() as tmp:
            sums = Path(tmp) / "SHA256SUMS"
            sums.write_text("0" * 64 + "  x.iso\n", encoding="utf-8")
            env = {k: v for k, v in os.environ.items() if k != "ANADOLU_MINISIGN_SK"}
            res = run("bash", str(ANADOLU / "scripts/sign-sums.sh"), str(sums), env=env)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            self.assertFalse(Path(str(sums) + ".minisig").exists())
            self.assertIn("imzasız", res.stdout)


class WebpageTests(unittest.TestCase):
    def test_anadolu_page_exists_with_verify_box(self):
        page = ROOT / "docs" / "anadolu" / "index.html"
        self.assertTrue(page.is_file())
        html = page.read_text(encoding="utf-8")
        self.assertIn('id="beklenen"', html)
        self.assertIn("minisign", html.lower())
        self.assertIn("deneysel", html.lower())
        self.assertIn("Köklerinden", html)
        self.assertIn("dener.", html)


if __name__ == "__main__":
    unittest.main()
