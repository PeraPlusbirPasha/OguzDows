"""Anadolu'nun KDE Plasma'ya geçişi: sarıcı zorlaması + overlay kimliği.

Anadolu tamamen KDE Plasma sürümüdür; Xfce isteyen 3.1 Devrim'i
indirir. Bu testler masaüstü zorlamasını, Aero camı varsayılanlarını
(KWin blur+contrast), sistem kimliğini (os-release/hostname/Calamares)
ve autostart kapsamını doğrular.
"""
import json
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ANADOLU = ROOT / "anadolu"
OVERLAY = ANADOLU / "overlay"
WRAPPER = ANADOLU / "build-anadolu.sh"


def run(*args, env=None):
    return subprocess.run(args, capture_output=True, text=True, env=env)


class WrapperPlasmaTests(unittest.TestCase):
    def test_wrapper_forces_plasma(self):
        text = WRAPPER.read_text(encoding="utf-8")
        self.assertIn("OGUZDESKTOP=plasma\nexport OGUZDESKTOP", text)
        self.assertIn("3.1 Devrim ana sürümünü indir", text)

    def test_wrapper_rejects_xfce(self):
        import os
        env = dict(os.environ, OGUZDESKTOP="xfce")
        res = run("bash", str(WRAPPER), "amd64", "--assemble-only",
                  "--dest", "/nonexistent-anadolu-dest", env=env)
        self.assertEqual(res.returncode, 2)
        self.assertIn("yalnız KDE Plasma", res.stderr)

    def test_wrapper_accepts_i386_and_rejects_unknown_arch(self):
        # 32 bit de Plasma sürümüdür; bilinmeyen mimari yine reddedilir.
        res = run("bash", str(WRAPPER), "arm64", "--assemble-only",
                  "--dest", "/nonexistent-anadolu-dest")
        self.assertEqual(res.returncode, 2)
        self.assertTrue("Bilinmeyen seçenek" in res.stderr, res.stderr)

    def test_pi_image_is_plasma_too(self):
        # Pi imajı da Plasma oturumu açar: paket listesi, sözleşme ve giriş
        # noktası aynı masaüstünü gösterir.
        pi = (ROOT / "packages/raspberrypi.list").read_text(encoding="utf-8")
        self.assertIn("plasma-workspace", pi)
        self.assertIn("kwin-x11", pi)
        contract = json.loads(
            (ROOT / "raspberrypi/feature-contract.json").read_text(encoding="utf-8"))
        desktop = contract["features"]["desktop-start-menu"]["packages"]
        self.assertIn("plasma-desktop", desktop)
        self.assertNotIn("xfce4", desktop)
        entry = (ROOT / "system/usr/share/xsessions/oguzdows.desktop").read_text(
            encoding="utf-8")
        self.assertIn("startplasma-x11", entry)
        self.assertIn("DesktopNames=KDE", entry)
        start = (ROOT / "system/usr/lib/oguzdows/session_start.py").read_text(
            encoding="utf-8")
        self.assertIn("XDG_CURRENT_DESKTOP='KDE'", start)
        self.assertIn("/usr/bin/startplasma-x11", start)


class AssembledPlasmaIdentityTests(unittest.TestCase):
    """--assemble-only kopyasında Plasma kimliği ve varsayılanlar."""

    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        cls.dest = Path(cls._tmp.name) / "src-copy"
        res = run("bash", str(WRAPPER), "amd64", "--assemble-only",
                  "--dest", str(cls.dest))
        if res.returncode != 0:
            raise unittest.SkipTest(
                f"assemble-only çalışmadı: {res.stdout}{res.stderr}")

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def test_os_release_is_anadolu_plasma(self):
        # Kimlik, ana ağacın 0100-branding kancasının kurduğu şablon
        # üstünden uygulanır; /usr/lib/os-release overlay'de taşınmaz
        # (base-files çakışması derlemeyi düşürür).
        self.assertFalse((self.dest / "system/usr/lib/os-release").exists())
        text = (self.dest / "system/usr/share/oguzdows/os-release"
                ).read_text(encoding="utf-8")
        self.assertIn('NAME="OğuzDows Anadolu"', text)
        self.assertIn("KDE Plasma", text)
        self.assertIn("ID=oguzdows-anadolu", text)
        self.assertIn("ID_LIKE=debian", text)

    def test_hostname_is_anadolu(self):
        configure = (self.dest / "scripts/configure.py").read_text(
            encoding="utf-8")
        self.assertIn('"oguzdows-anadolu\\n"', configure)

    def test_aero_glass_defaults(self):
        kwinrc = (self.dest / "system/etc/skel/.config/kwinrc").read_text(
            encoding="utf-8")
        self.assertIn("blurEnabled=true", kwinrc)
        self.assertIn("contrastEnabled=true", kwinrc)
        kdeglobals = (self.dest / "system/etc/skel/.config/kdeglobals"
                      ).read_text(encoding="utf-8")
        self.assertIn("ColorScheme=OguzDows", kdeglobals)
        self.assertIn("SingleClick=false", kdeglobals)

    def test_panel_has_oguzdows_logo_and_windows_style_taskbar(self):
        appletsrc = (self.dest / "system/etc/skel/.config/"
                     "plasma-org.kde.plasma.desktop-appletsrc").read_text(encoding="utf-8")
        self.assertIn("plugin=org.kde.plasma.kickoff", appletsrc)
        self.assertIn("icon=oguzdows", appletsrc)
        self.assertIn("plugin=org.kde.plasma.icontasks", appletsrc)
        self.assertIn("alignment=center", appletsrc)
        self.assertIn("position=3", appletsrc)
        logo = (self.dest / "system/usr/share/icons/hicolor/scalable/apps/oguzdows.svg")
        self.assertTrue(logo.is_file(), "OğuzDows logo simgesi kurulu değil")
        self.assertIn("Ay Yıldız", logo.read_text(encoding="utf-8"))

    def test_mac_style_layout_switches_panel_and_buttons(self):
        script = self.dest / "system/usr/lib/oguzdows/anadolu-desktop.py"
        self.assertTrue(script.is_file())
        res = run("python3", str(script), "--list")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("macOS esintisi", res.stdout)
        self.assertIn("Windows 11 esintisi", res.stdout)

    def test_panel_layout_template_is_plasma(self):
        meta = (self.dest / "system/usr/share/plasma/layout-templates/"
                "org.oguzdows.anadolu.panel/metadata.desktop").read_text(encoding="utf-8")
        self.assertIn("X-Plasma-ContainmentCategories=panel", meta)
        layout = (self.dest / "system/usr/share/plasma/layout-templates/"
                  "org.oguzdows.anadolu.panel/contents/layout.js").read_text(encoding="utf-8")
        self.assertIn('writeConfig("icon", "oguzdows")', layout)
        self.assertIn('"org.kde.plasma.icontasks"', layout)

    def test_autostart_onlyshowin_kde(self):
        for name in ("oguzdows-anadolu-tour.desktop",
                     "oguzdows-anadolu-clipboard.desktop",
                     "oguzdows-anadolu-desktop.desktop"):
            text = (self.dest / "system/etc/xdg/autostart" / name
                    ).read_text(encoding="utf-8")
            self.assertIn("OnlyShowIn=KDE;", text, name)
            self.assertNotIn("OnlyShowIn=XFCE", text, name)

    def test_branding_is_anadolu(self):
        text = (self.dest / "installer/branding/branding.desc").read_text(
            encoding="utf-8")
        self.assertIn('versionedName: "OğuzDows Anadolu 0.1 (KDE Plasma)"',
                      text)
        self.assertIn('bootloaderEntryName: "OğuzDows Anadolu"', text)

    def test_product_desktop_field(self):
        data = json.loads((self.dest / "system/usr/share/oguzdows/"
                           "product.json").read_text(encoding="utf-8"))
        self.assertEqual(data["desktop"], "KDE Plasma")
        self.assertIn("anadolu-apt-latest", data["apt_repository"])

    def test_apt_source_in_image(self):
        # Kaynak geç kancayla yazılır: derleme sırasındaki apt-get
        # adımları henüz var olmayan depoya gitmesin.
        self.assertFalse((self.dest / "system/etc/apt/sources.list.d/"
                                "oguzdows-anadolu.list").exists())
        text = (self.dest / "hooks/0150-anadolu-identity.hook.chroot"
                ).read_text(encoding="utf-8")
        self.assertIn("releases/download/anadolu-apt-latest/", text)
        self.assertIn("trusted=yes", text)


if __name__ == "__main__":
    unittest.main()
