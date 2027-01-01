#!/usr/bin/env bash
# OğuzDows Anadolu — deneysel kardeş sürüm derleme sarıcısı.
#
# Ana repo dosyalarına DOKUNMAZ: kaynağı geçici bir kopyaya aktarır,
# anadolu/overlay ağacını kopyanın üstüne yazar, kopya içinde küçük kimlik
# düzenlemeleri yapar ve mevcut build.sh'i kopya içinden koşar.
#
# Anadolu tamamen KDE Plasma sürümüdür (OGUZDESKTOP=plasma zorlanır);
# Xfce isteyen 3.1 Devrim ana sürümünü indirir. Pi imajı da Plasma oturumu
# açar (scripts/configure-pi.py); bu sarıcı PC/amd64 ISO'sunu derler.
#
# Kullanım: anadolu/build-anadolu.sh [amd64|i386] [--assemble-only] [--dest DIR]
#   --assemble-only  yalnızca kopya + overlay kurulumu (ISO yok, root gerekmez)
#   --dest DIR       kopyanın yazılacağı dizin (varsayılan: geçici dizin)
set -euo pipefail

ARCH=amd64
ASSEMBLE_ONLY=false
DEST=""
while [ $# -gt 0 ]; do
  case "$1" in
    amd64|i386) ARCH="$1" ;;
    --assemble-only) ASSEMBLE_ONLY=true ;;
    --dest)
      [ $# -ge 2 ] || { echo '--dest değer bekliyor' >&2; exit 2; }
      DEST="$2"; shift ;;
    -h|--help)
      printf 'Kullanım: %s [amd64|i386] [--assemble-only] [--dest DIR]\n' "$0"
      exit 0 ;;
    *) echo "Bilinmeyen seçenek: $1" >&2; exit 2 ;;
  esac
  shift
done

# Masaüstü: Anadolu her zaman KDE Plasma. Başka değer verilirse sessizce
# geçme; kullanıcıyı doğru ürüne (3.1 Devrim) yönlendir.
if [ -n "${OGUZDESKTOP:-}" ] && [ "$OGUZDESKTOP" != plasma ]; then
  echo 'hata: Anadolu yalnız KDE Plasma derler (OGUZDESKTOP=plasma).' >&2
  echo 'Xfce sürümü için 3.1 Devrim ana sürümünü indir: https://peraplusbirpasha.github.io/OguzDows/indir/' >&2
  exit 2
fi
OGUZDESKTOP=plasma
export OGUZDESKTOP
# Plasma 32 bit (i386/bookworm) de derlenir; kwin-x11 paketiyle X11 oturumu açılır.
case "$ARCH" in
  amd64|i386) ;;
  *) echo 'hata: Anadolu (KDE Plasma) yalnız amd64 veya i386 derler.' >&2; exit 2 ;;
esac

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
SRC_ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"
OVERLAY="$SCRIPT_DIR/overlay"
[ -d "$OVERLAY" ] || { echo "overlay bulunamadı: $OVERLAY" >&2; exit 1; }

if [ -z "$DEST" ]; then
  DEST="$(mktemp -d "${TMPDIR:-/tmp}/oguzdows-anadolu.XXXXXX")"
fi
mkdir -p "$DEST"
case "$DEST" in
  "$SRC_ROOT"|"$SRC_ROOT"/*)
    echo 'hata: --dest kaynak ağacın içinde olamaz' >&2; exit 1 ;;
esac

# 1) Kaynağı kopyala (git geçmişi ve eski derleme çıktıları hariç)
(cd "$SRC_ROOT" && tar --exclude=.git --exclude='./build-*' \
  --exclude='./*.iso' --exclude='./*.iso.sha256' --exclude='__pycache__' \
  -cf - .) | (cd "$DEST" && tar -xf -)

# 2) Overlay'i kopyanın üstüne yaz (ana repo çalışma ağacı değişmez)
cp -a "$OVERLAY/." "$DEST/"

# 2b) Anadolu köprü paketi tek kaynaktan (anadolu/bridge) imaj ağacına girer
mkdir -p "$DEST/system/usr/lib/oguzdows/anadolu_bridge"
cp "$SCRIPT_DIR/bridge/"*.py "$DEST/system/usr/lib/oguzdows/anadolu_bridge/"

# 3) Kopya içinde kimlik düzenlemeleri (yalnız kopyadaki dosyalar)
python3 - "$DEST" <<'PY'
import pathlib, shutil, sys
root = pathlib.Path(sys.argv[1])

def mutate(path, subs):
    t = path.read_text(encoding='utf-8')
    for a, b in subs:
        assert a in t, f'beklenen kalıp yok ({path.name}): {a}'
        t = t.replace(a, b)
    path.write_text(t, encoding='utf-8')

mutate(root / 'build.sh', [
    ('--iso-volume OGUZDOWS', '--iso-volume OGUZDOWS-ANADOLU'),
    ('--iso-application OguzDows', '--iso-application OguzDows-Anadolu'),
    ('--iso-publisher OguzDows', '--iso-publisher OguzDows-Anadolu'),
    ('OguzDows-$ARCH.iso', 'OguzDows-Anadolu-$ARCH.iso'),
])
# Açılış (Plymouth) ve kurulum karşılama görsellerindeki ürün yazısı:
mutate(root / 'scripts' / 'configure.py', [
    ('write(overlay / "etc/hostname", "oguzdows\\n")',
     'write(overlay / "etc/hostname", "oguzdows-anadolu\\n")'),
])
mutate(root / 'scripts' / 'render-assets.py', [
    ('text_image("OğuzDows", 42, BOOT_INK, True)',
     'text_image("OğuzDows Anadolu", 42, BOOT_INK, True)'),
    ('"wordmark": text_image("OğuzDows", 48, BOOT_INK, True)',
     '"wordmark": text_image("OğuzDows Anadolu", 48, BOOT_INK, True)'),
    ('.crop((80, 20, 560, 210))', '.crop((40, 20, 600, 210))'),
])
# Faz 2: köprü daemon'una Anadolu uçlarını bağla (kopyada, korumalı kanca).
# Kanca hata verirse ana hat rotasına düşülür; daemon ayakta kalır.
mutate(root / 'system' / 'usr' / 'lib' / 'oguzdows' / 'bridge_nearby.py', [
    ('import bridge_core as core',
     'import bridge_core as core\n\n'
     '_anadolu_routes_obj = None\n\n\n'
     'def _anadolu_notify(event, _device_id):\n'
     '    try:\n'
     '        if shutil.which("notify-send") is None:\n'
     '            return\n'
     '        _summary = event["app"] + ": " + event["title"]\n'
     '        subprocess.run(["notify-send", "-a", "OğuzDows Anadolu", _summary, event["body"]],\n'
     '                       timeout=3, stdout=subprocess.DEVNULL,\n'
     '                       stderr=subprocess.DEVNULL, check=False)\n'
     '    except Exception:\n'
     '        return\n\n\n'
     'def _anadolu_clipboard(text, _device_id):\n'
     '    try:\n'
     '        from gi.repository import Gdk, GLib, Gtk\n'
     '        def _apply_pano():\n'
     '            try:\n'
     '                Gtk.Clipboard.get(Gdk.SELECTION_CLIPBOARD).set_text(text, -1)\n'
     '            except Exception:\n'
     '                pass\n'
     '            return False\n'
     '        GLib.idle_add(_apply_pano)\n'
     '    except Exception:\n'
     '        return\n\n\n'
     'def _anadolu_ext():\n'
     '    global _anadolu_routes_obj\n'
     '    if _anadolu_routes_obj is None:\n'
     '        from anadolu_bridge.daemon_ext import AnadoluRoutes\n'
     '        _anadolu_routes_obj = AnadoluRoutes(notification_apply=_anadolu_notify, clipboard_apply=_anadolu_clipboard)\n'
     '    return _anadolu_routes_obj'),
    ("""    def route(self, method, path, headers, body):
        length = int(headers.get('content-length', '0'))""",
     """    def route(self, method, path, headers, body):
        try:
            _handled = _anadolu_ext().handle(method, path, headers, body)
        except Exception:
            _handled = None
        if _handled is not None:
            return _handled
        length = int(headers.get('content-length', '0'))"""),
])
# Plasma ilk açılışı: Xfce araçlarına çağrı yok. session_start.py her
# durumda Plasma'yı exec'ler; profiles.session() (xfconf) yalnız Xfce
# oturumunda ve xfconf-query varsa koşar. Öncesinde Plasma ISO'da
# xfconf-query bulunamadığı için her ilk açılışta hata basılıyordu.
mutate(root / 'system/usr/lib/oguzdows/session_start.py', [
    ('import subprocess\nimport sys', 'import shutil\nimport subprocess\nimport sys'),
    ('        import profiles\n        profiles.session(resources=resources)',
     '        import profiles\n'
     "        if os.environ.get('XDG_CURRENT_DESKTOP', '').upper() == 'XFCE' and shutil.which('xfconf-query'):\n"
     '            profiles.session(resources=resources)'),
])
# Kurucu yeniden başlat düğmesi: xfce4-session-logout Plasma ISO'da yoktur.
mutate(root / 'system/usr/lib/oguzdows/install_launcher.py', [
    ("subprocess.Popen(['/usr/bin/xfce4-session-logout','--reboot'])",
     "subprocess.Popen(['/usr/bin/loginctl','reboot'])"),
])
# Pencere boyutları: ekranın tamamı yerine Plasma panel payı bırakılır;
# başlık/kapat düğmesi panel altında ya da ekran dışında kalmaz.
import re as _re
for _name in ('bridge.py', 'bridge_legacy.py', 'compatibility.py', 'desktop_center.py',
              'devices.py', 'narration.py', 'rifki.py', 'welcome.py', 'welcome_start.py'):
    _path = root / 'system/usr/lib/oguzdows' / _name
    _text = _path.read_text(encoding='utf-8')
    _changed = 0
    for _a, _b in (('get_height() - 24', 'get_height() - 120'),
                   ('get_height() - 48', 'get_height() - 144'),
                   ('get_height()-24', 'get_height() - 120'),
                   ('get_height()-80', 'get_height() - 144'),
                   ('get_width() - 24', 'get_width() - 64'),
                   ('get_width() - 20', 'get_width() - 56'),
                   ('get_width()-24', 'get_width() - 64')):
        _changed += _text.count(_a)
        _text = _text.replace(_a, _b)
    assert _changed, f'pencere payı kalıbı yok: {_name}'
    _path.write_text(_text, encoding='utf-8')
# Sabit boyutlu pencereler de çalışma alanına sığdırılır.
for _name in ('culture.py', 'desktops.py', 'image_flasher.py', 'package_installer.py',
              'cardputer_flasher.py', 'updater.py', 'store.py', 'install_launcher.py'):
    _path = root / 'system/usr/lib/oguzdows' / _name
    _text = _path.read_text(encoding='utf-8')
    _text, _n = _re.subn(r'set_default_size\((\d+),\s*(\d+)\)',
                         r'set_default_size(min(\1, self.window.get_screen().get_width() - 64), '
                         r'min(\2, self.window.get_screen().get_height() - 120))', _text)
    assert _n, f'sabit pencere boyutu yok: {_name}'
    _path.write_text(_text, encoding='utf-8')
# İlk açılış zinciri koyu Plasma paletine çevrilir: GRUB menüsü, Plymouth
# açılış ekranı, giriş ekranı ve GTK uygulamaları ana sürümün açık krem
# değerlerini kullanıyordu; canlıda aşırı parlak beyaz görünüyordu.
mutate(root / 'scripts' / 'render-assets.py', [
    ('CREAM = "#FAF6EE"', 'CREAM = "#0B1220"'),
    ('fill="#F0E5CC"', 'fill="#14233B"'),
    ('text_image("OğuzDows Anadolu", 42, BOOT_INK, True)',
     'text_image("OğuzDows Anadolu", 42, "#F3EFE6", True)'),
    ('text_image("KÖKLERİNDEN GÜÇ ALIR.", 11, TEAL_DEEP, True)',
     'text_image("KÖKLERİNDEN GÜÇ ALIR.", 11, "#67C7DC", True)'),
    ('"wordmark": text_image("OğuzDows Anadolu", 48, BOOT_INK, True)',
     '"wordmark": text_image("OğuzDows Anadolu", 48, "#F3EFE6", True)'),
    ('"tagline": text_image("KÖKLERİNDEN GÜÇ ALIR.", 15, TEAL_DEEP)',
     '"tagline": text_image("KÖKLERİNDEN GÜÇ ALIR.", 15, "#67C7DC")'),
    ('"track": Image.new("RGBA", (280, 4), "#E3D7BC")',
     '"track": Image.new("RGBA", (280, 4), "#2A3B57")'),
    ('"dot": Image.new("RGBA", (4, 4), TEAL_DEEP)',
     '"dot": Image.new("RGBA", (4, 4), "#67C7DC")'),
])
mutate(root / 'scripts' / 'configure-boot.py', [
    ('item_color = "#3A342A"', 'item_color = "#E8E4D8"'),
    ('color = "#6F6759"', 'color = "#9AA3B2"'),
    ('text_color = "#262019"', 'text_color = "#E8E4D8"'),
    ('bg_color = "#FAF6EE"', 'bg_color = "#0B1220"'),
    ('border_color = "#E3DAC8"', 'border_color = "#2A3B57"'),
])
mutate(root / 'boot' / 'oguzdows.script', [
    ('Window.SetBackgroundTopColor(0.984, 0.965, 0.933);',
     'Window.SetBackgroundTopColor(0.043, 0.071, 0.125);'),
    ('Window.SetBackgroundBottomColor(0.945, 0.918, 0.867);',
     'Window.SetBackgroundBottomColor(0.012, 0.027, 0.075);'),
    ('Image.Text(text, 0.15, 0.13, 0.10)',
     'Image.Text(text, 0.95, 0.97, 1.0)'),
])
mutate(root / 'boot' / 'oguzdows.plymouth', [
    ('Name=OğuzDows · Devrim', 'Name=OğuzDows Anadolu'),
])
mutate(root / 'system/etc/lightdm/lightdm-gtk-greeter.conf', [
    ('background=/usr/share/backgrounds/oguzdows/wallpaper.png',
     'background=/usr/share/backgrounds/oguzdows/anadolu-gecesi.jpg'),
    ('theme-name=OguzDows\n', 'theme-name=OguzDowsAeroDark\n'),
])
mutate(root / 'system/etc/skel/.config/gtk-3.0/settings.ini', [
    ('gtk-theme-name=OguzDowsXP', 'gtk-theme-name=OguzDowsXPDark'),
    ('gtk-application-prefer-dark-theme=0',
     'gtk-application-prefer-dark-theme=1'),
])
# Paneldeki bluetooth applet'i ve görev çubuğundaki Kate başlatıcısı gerçek
# paketlere bağlanır; paketsiz applet/başlatıcı ilk açılışta hata verir.
_plasma_list = root / 'packages' / 'plasma.list'
_plasma_text = _plasma_list.read_text(encoding='utf-8')
assert 'bluedevil' not in _plasma_text.split()
assert 'kate' not in _plasma_text.split()
_plasma_list.write_text(_plasma_text.rstrip('\n') + '\nbluedevil\nkate\n',
                        encoding='utf-8')
# Xfce iskeleti Plasma kullanıcısına taşınmaz.
_skel_xfce = root / 'system/etc/skel/.config/xfce4'
if _skel_xfce.is_dir():
    shutil.rmtree(_skel_xfce)
# QR resmi için qrencode yalnızca Anadolu imajına girer (ana paket listesi değişmez).
_packages = root / 'packages' / 'common.list'
_packages_text = _packages.read_text(encoding='utf-8')
assert 'qrencode' not in _packages_text.split()
_packages.write_text(_packages_text.rstrip('\n') + '\nqrencode\n', encoding='utf-8')
assert (root / 'system/usr/lib/oguzdows/anadolu_bridge/daemon_ext.py').is_file()
print('kopya kimliği: Anadolu')
PY

printf 'Anadolu kaynağı hazır: %s (mimari: %s)\n' "$DEST" "$ARCH"
if [ "$ASSEMBLE_ONLY" = true ]; then
  exit 0
fi

# 4) Tam derleme (build.sh root ister; gerekirse sudo ile yeniden koş)
if [ "$(id -u)" -ne 0 ]; then
  exec sudo -- "$SCRIPT_DIR/build-anadolu.sh" "$ARCH" --dest "$DEST"
fi
cd "$DEST"
bash ./build.sh "$ARCH"
ISO="$DEST/OguzDows-Anadolu-$ARCH.iso"
[ -f "$ISO" ] || { echo "ISO bulunamadı: $ISO" >&2; exit 1; }
(cd "$DEST" && sha256sum "OguzDows-Anadolu-$ARCH.iso" > SHA256SUMS)
bash "$SCRIPT_DIR/scripts/sign-sums.sh" "$DEST/SHA256SUMS"
printf 'Anadolu ISO hazır: %s\n' "$ISO"
