"""Tüm sürümlerde ortak kimlik varsayılanları (renk düzenleri, GNOME, paketler)."""
import unittest

from support import ROOT, load

configure = load('identity_defaults_configure', 'scripts/configure.py')


class IdentityDefaultsTests(unittest.TestCase):
    def test_kde_color_schemes_ship_in_overlay(self):
        base = ROOT / 'system/usr/share/color-schemes'
        for name in ('OguzDows.colors', 'OguzDowsDark.colors'):
            text = (base / name).read_text(encoding='utf-8')
            self.assertIn('[Colors:Window]', text, name)
            self.assertIn('[Colors:Selection]', text, name)
            self.assertIn('[Colors:View]', text, name)

    def test_gnome_override_points_at_shipped_wallpaper_and_theme(self):
        text = (ROOT / 'system/usr/share/glib-2.0/schemas/99-oguzdows.gschema.override').read_text(encoding='utf-8')
        self.assertIn("picture-uri='file:///usr/share/backgrounds/oguzdows/bogaz-sabahi.jpg'", text)
        self.assertIn("gtk-theme='OguzDowsGnome'", text)
        self.assertIn("icon-theme='OguzDows'", text)
        self.assertTrue((ROOT / 'system/usr/share/backgrounds/oguzdows/bogaz-sabahi.jpg').is_file())
        self.assertTrue((ROOT / 'system/usr/share/themes/OguzDowsGnome').is_dir())

    def test_fwupd_and_earlyoom_in_all_editions(self):
        for arch, edition in (('amd64', 'xfce'), ('i386', 'xfce'), ('amd64', 'plasma'), ('amd64', 'gnome')):
            pkgs = configure.packages_for(arch, edition)
            self.assertIn('fwupd', pkgs, (arch, edition))
            self.assertIn('earlyoom', pkgs, (arch, edition))


if __name__ == '__main__':
    unittest.main()
