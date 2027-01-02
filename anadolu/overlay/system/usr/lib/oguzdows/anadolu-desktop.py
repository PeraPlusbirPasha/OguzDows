#!/usr/bin/env python3
"""OğuzDows Anadolu masaüstü profili — Plasma için "Windows 11" ve "macOS"
esintili pencere/panel düzeni.

Kullanıcı ilk açılışta (ya da Anadolu Ayarları'ndan) bir düzen seçer;
betik yalnız kullanıcının kendi ~/.config dosyalarını yazar, root
gerektirmez, başka oturumlara dokunmaz. Düzenler:

  windows11  alt ortada görev çubuğu, solda logo, sağda tepsi
  mac        üstte ince menü çubuğu, altta dock, sol trafik ışıkları

Kullanım:
  anadolu-desktop.py --list
  anadolu-desktop.py --apply windows11 [--refresh]
  anadolu-desktop.py --status
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

SCHEMA = 1
PROFILES = {
    'windows11': {
        'name': 'Windows 11 esintisi',
        'description': 'Alt ortada görev çubuğu, solda OğuzDows logosu, sağda tepsi ve saat.',
        'panel': {'position': 'bottom', 'height': 44, 'alignment': 'center',
                  'visibility': 0, 'opacity': 2},
        'decoration': {'library': 'org.kde.breeze', 'theme': 'Breeze', 'ButtonsOnLeft': 'M', 'ButtonsOnRight': 'IAX', 'BorderSize': 'Normal'},
        'effects': {'blurEnabled': 'true', 'contrastEnabled': 'true',
                    'magiclampEnabled': 'true', 'dimInactiveEnabled': 'true',
                    'wobblywindowsEnabled': 'false', 'scaleEnabled': 'false'},
    },
    'mac': {
        'name': 'macOS esintisi',
        'description': 'Üstte ince menü çubuğu, altta dock, sol tarafta trafik ışıkları.',
        'panel': {'position': 'top', 'height': 32, 'alignment': 'left',
                  'visibility': 0, 'opacity': 2},
        'decoration': {'library': 'org.kde.breeze', 'theme': 'Breeze', 'ButtonsOnLeft': 'IAX', 'ButtonsOnRight': 'M', 'BorderSize': 'Tiny'},
        'effects': {'blurEnabled': 'true', 'contrastEnabled': 'true',
                    'magiclampEnabled': 'true', 'dimInactiveEnabled': 'true',
                    'wobblywindowsEnabled': 'false', 'scaleEnabled': 'false'},
    },
    'anadolu': {
        'name': 'Anadolu (varsayılan)',
        'description': 'Alt görev çubuğu, cam efektleri, OğuzDows renk şeması.',
        'panel': {'position': 'bottom', 'height': 44, 'alignment': 'center',
                  'visibility': 0, 'opacity': 2},
        'decoration': {'library': 'org.kde.breeze', 'theme': 'Breeze', 'ButtonsOnLeft': 'M', 'ButtonsOnRight': 'IAX', 'BorderSize': 'Normal'},
        'effects': {'blurEnabled': 'true', 'contrastEnabled': 'true',
                    'magiclampEnabled': 'true', 'dimInactiveEnabled': 'true',
                    'wobblywindowsEnabled': 'false', 'scaleEnabled': 'false'},
    },
}

PANEL_SECTION = '[Containments][1][General]'
APPLETS = '[Containments][1][Applets]'
COLOR_SCHEME = 'OguzDowsDark'
WALLPAPER = 'file:///usr/share/backgrounds/oguzdows/anadolu-gecesi.jpg'


def config_home():
    return Path(os.environ.get('XDG_CONFIG_HOME') or (Path.home() / '.config'))


def _read(path):
    if not path.is_file():
        return {}
    data = {}
    section = None
    for line in path.read_text(encoding='utf-8').splitlines():
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        if line.startswith('[') and line.endswith(']'):
            section = line[1:-1]
            data.setdefault(section, {})
        elif '=' in line and section is not None:
            key, value = line.split('=', 1)
            data[section][key.strip()] = value.strip()
    return data


def _write(path, data):
    """Bölümleri koruyarak INI yazar; atomik replace ile."""
    import tempfile
    lines = []
    for section, items in data.items():
        lines.append(f'[{section}]')
        for key, value in items.items():
            lines.append(f'{key}={value}')
        lines.append('')
    path.parent.mkdir(parents=True, exist_ok=True)
    handle, temporary = tempfile.mkstemp(dir=str(path.parent), prefix='.anadolu-')
    try:
        with os.fdopen(handle, 'w', encoding='utf-8', newline='\n') as stream:
            stream.write('\n'.join(lines))
        os.replace(temporary, path)
    except BaseException:
        if os.path.exists(temporary):
            os.unlink(temporary)
        raise


def _set(data, section, key, value):
    data.setdefault(section, {})[key] = str(value)


def apply_profile(identifier, directory=None):
    if identifier not in PROFILES:
        raise ValueError('Bilinmeyen masaüstü düzeni: ' + str(identifier))
    profile = PROFILES[identifier]
    directory = config_home() if directory is None else Path(directory)
    appletsrc = directory / 'plasma-org.kde.plasma.desktop-appletsrc'
    kwinrc = directory / 'kwinrc'
    panel = _read(appletsrc)
    _set(panel, 'Containments][1][General', 'position', 4 if profile['panel']['position'] == 'bottom' else 3)
    _set(panel, 'Containments][1', 'location', 4 if profile['panel']['position'] == 'bottom' else 3)
    _set(panel, 'Containments][1][General', 'thickness', profile['panel']['height'])
    _set(panel, 'Containments][1][General', 'alignment', 'center' if profile['panel']['alignment'] == 'center' else 'left')
    _set(panel, 'Containments][1][General', 'panelVisibility', profile['panel']['visibility'])
    _set(panel, 'Containments][1][General', 'opacityMode', profile['panel']['opacity'])
    _set(panel, 'Containments][1][General', 'panelOpacity', profile['panel']['opacity'])
    # Koyu kimlik: renk şeması ve gece duvar kâğıdı her düzende aynıdır.
    _set(panel, 'Containments][2][Wallpaper][org.kde.image][General', 'Image', WALLPAPER)
    _set(panel, 'Containments][2][Wallpaper][org.kde.image][General', 'FillMode', 2)
    _write(appletsrc, panel)
    win = _read(kwinrc)
    for key, value in profile['decoration'].items():
        _set(win, 'org.kde.kdecoration2', key, value)
    for key, value in profile['effects'].items():
        _set(win, 'Plugins', key, value)
    _write(kwinrc, win)
    kdeglobals = _read(directory / 'kdeglobals')
    _set(kdeglobals, 'General', 'ColorScheme', COLOR_SCHEME)
    _set(kdeglobals, 'Icons', 'Theme', 'breeze-dark')
    _write(directory / 'kdeglobals', kdeglobals)
    return {'profile': identifier, 'name': profile['name'],
            'appletsrc': str(appletsrc), 'kwinrc': str(kwinrc),
            'kdeglobals': str(directory / 'kdeglobals')}


def current(directory=None):
    directory = config_home() if directory is None else Path(directory)
    panel = _read(directory / 'plasma-org.kde.plasma.desktop-appletsrc')
    section = panel.get('Containments][1][General', {})
    position = section.get('position', '3')
    left = _read(directory / 'kwinrc').get('org.kde.kdecoration2', {}).get('ButtonsOnLeft', 'M')
    if position == '1' and left == 'IAX':
        return 'mac'
    return 'windows11'


def _dbus_call(arguments):
    if not arguments or not shutil.which(arguments[0]):
        return False
    try:
        return subprocess.run(arguments, capture_output=True, text=True, timeout=10).returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False


def refresh():
    """Plasma kabuğunu ve KWin'i ayarları yeniden okumaya zorlar.

    Plasma 6'da tekil /usr/bin/qdbus yoktur (qdbus6 vardır); qdbus6,
    qdbus ve gdbus kanalları denenir. Hiçbiri yoksa sessizce False
    döner; ayar dosyaları yine de geçerlidir ve sonraki açılışta okunur.
    """
    qdbus = shutil.which('qdbus6') or shutil.which('qdbus')
    gdbus = shutil.which('gdbus')

    def call(destination, path, method, arg=None):
        if qdbus:
            argv = [qdbus, destination, path, method]
            return _dbus_call(argv + ([arg] if arg is not None else []))
        if gdbus:
            argv = [gdbus, 'call', '--session', '--dest', destination,
                    '--object-path', path, '--method', method]
            return _dbus_call(argv + ([arg] if arg is not None else []))
        return False

    kwin = call('org.kde.KWin', '/KWin', 'org.kde.KWin.reconfigure')
    shell = call('org.kde.plasmashell', '/PlasmaShell',
                 'org.kde.PlasmaShell.evaluateScript',
                 'print("oguzdows panel reload")')
    return {'kwin': kwin, 'plasmashell': shell}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--list', action='store_true')
    parser.add_argument('--apply', choices=sorted(PROFILES))
    parser.add_argument('--once', action='store_true',
                        help='işaret dosyası varsa uygulama (otomatik başlatma)')
    parser.add_argument('--status', action='store_true')
    parser.add_argument('--refresh', action='store_true')
    args = parser.parse_args()
    if args.list:
        print(json.dumps({key: {'name': value['name'], 'description': value['description']}
                          for key, value in PROFILES.items()}, ensure_ascii=False, indent=2))
        return 0
    if args.status:
        print(json.dumps({'schema': SCHEMA, 'current': current()}, ensure_ascii=False))
        return 0
    if args.apply:
        # Otomatik başlatma yalnız ilk açılışta uygular; sonra kullanıcının
        # Plasma ayarlarında yaptığı kişisel değişiklikler her açılışta
        # profilin üstüne yazılmaz. Elle --apply (işaretsiz) her zaman uygular.
        marker = config_home() / 'oguzdows-anadolu' / 'desktop-profile.done'
        if args.once and marker.is_file():
            print(json.dumps({'skipped': True,
                              'reason': 'Anadolu masaüstü profili daha önce uygulandı; kişisel değişiklikler korunuyor.'},
                             ensure_ascii=False, indent=2))
            return 0
        result = apply_profile(args.apply)
        try:
            marker.parent.mkdir(parents=True, exist_ok=True)
            marker.write_text(args.apply + '\n', encoding='utf-8')
        except OSError:
            pass
        if args.refresh:
            result['refresh'] = refresh()
        print(json.dumps(result, ensure_ascii=False, indent=2))
        return 0
    parser.print_help()
    return 2


if __name__ == '__main__':
    raise SystemExit(main())
