"""Reviewed source bytes for the independently implemented Mac-style desktop.

Build/release-time data only, never imported from a downloaded/mounted image.
This is not an upstream WacOS port, an ELF build receipt or physical-GPU proof.
Existing published 2.1 / ARM2 evidence keeps its original 77 / 75-file scope.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAC_SHELL_SCHEMA = 1
MAC_DESKTOP_SCHEMA = 1
MAC_SHELL_CONTENT = {relative: ROOT / 'system' / relative for relative in (
    'usr/lib/oguzdows/profiles.py',
    'usr/lib/oguzdows/desktop_center.py',
    'usr/lib/oguzdows/desktop_ui.py',
    'usr/lib/oguzdows/desktop_preferences.py',
    'usr/lib/oguzdows/desktop_material.py',
    'usr/lib/oguzdows/desktop_state.py',
    'usr/lib/oguzdows/desktop_shortcuts.py',
    'usr/lib/oguzdows/ui_theme.py',
    'usr/lib/oguzdows/mac_desktop.py',
    'usr/lib/oguzdows/desktop_appmenu.py',
    'usr/lib/oguzdows/aero.py',
    'usr/lib/oguzdows/effects.py',
    'usr/lib/oguzdows/session.sh',
    'usr/local/bin/oguzdows-desktop',
    'usr/local/bin/oguzdows-hub',
    'usr/share/oguzdows/ui/modern.css',
    'usr/share/oguzdows/ui/mac-shell.css',
    'usr/share/oguzdows/ui/mac-desktop.css',
    'usr/share/themes/OguzDowsMac/gtk-3.0/gtk.css',
    'usr/share/themes/OguzDowsMacDark/gtk-3.0/gtk.css',
    'usr/share/xfce4/panel/plugins/oguzdows-tasks.desktop',
    'usr/share/xfce4/panel/plugins/oguzdows-mac-menu.desktop',
)}
MAC_SHELL_CONTENT.update({'usr/share/oguzdows/native/' + name: ROOT / 'native' / name for name in (
    'hub.c', 'mac-shell.c', 'mac-shell.h', 'mac-menu.c', 'tasks.c', 'ui.c', 'ui.h',
    'mac-desktop.c', 'mac-media.c', 'mac-media.h', 'mac-audio.c', 'mac-audio.h', 'mac-appmenu.c', 'mac-appmenu.h')})
MAC_SHELL_CONTENT.update({'usr/share/oguzdows/scripts/' + name: ROOT / 'scripts' / name for name in (
    'build-desktop.sh', 'build-panel.sh')})
MAC_SHELL_CONTENT.update({'usr/share/doc/oguzdows/' + name: ROOT / 'docs' / name for name in (
    'MODLAR-VE-OTOMATIK-RENK.md', 'MAC-GORUNUM-VE-WACOS.md')})

MAC_SHELL_CONTENT.update({'usr/share/oguzdows/compositor/' + name + '.conf': ROOT / 'system/usr/share/oguzdows/compositor' / (name + '.conf')
                          for name in ('dock', 'dock-blur', 'dock-snap', 'dock-blur-snap')})
