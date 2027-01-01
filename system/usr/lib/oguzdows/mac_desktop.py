"""Optional native Mac desktop lifecycle, not a Python drawing / audio loop.

Called after committed preferences and at session startup. GApplication owns
one native instance per display; it watches committed settings/profile/restore
receipts and exits on disable. Nothing captures a microphone, starts a media
player, queries weather or contacts a server.
"""
from __future__ import annotations

import os
from pathlib import Path

import desktop_runtime as runtime
import desktop_state as state

BINARY = Path('/usr/lib/oguzdows/oguzdows-mac-desktop-native')


def wanted(preferences, directory=None):
    import profiles
    if (runtime.current() not in ('xfce', 'kde') or os.environ.get('XDG_SESSION_TYPE') != 'x11'
            or not os.environ.get('DISPLAY') or profiles.selection()[0] != 'mac'):
        return False
    directory = state.state_directory() if directory is None else Path(directory)
    receipt = state.read_json(directory / 'xfce-applied.json', {})
    if not isinstance(receipt, dict):
        raise ValueError('Mac masaüstü geri alma kaydı geçersiz.')
    return not (receipt.get('revision') == preferences['revision'] and receipt.get('restored') is True) and bool(
        preferences['dynamic_island'] or preferences['desktop_cards'])


def ensure(preferences=None):
    preferences = state.load() if preferences is None else state.validate(preferences)
    # Never touch another desktop/display or run a GUI as root. A profile
    # change within Xfce is delivered to the existing instance as --quit.
    if (runtime.current() not in ('xfce', 'kde') or os.environ.get('XDG_SESSION_TYPE') != 'x11'
            or not os.environ.get('DISPLAY') or os.getuid() == 0):
        return False
    active = wanted(preferences)
    if not BINARY.is_file() or not os.access(BINARY, os.X_OK):
        if active:
            raise RuntimeError('Yerel Mac masaüstü bileşeni kurulu değil; oturumda derleme yapılmaz.')
        return False
    from gi.repository import GLib
    # GLib double-forks/reaps without a Python waiter or leaked Popen object.
    GLib.spawn_async([str(BINARY), '--reload' if active else '--quit'],
                     flags=GLib.SpawnFlags.STDOUT_TO_DEV_NULL | GLib.SpawnFlags.STDERR_TO_DEV_NULL)
    return active


if __name__ == '__main__':
    import sys
    if sys.argv[1:] != ['--session']:
        raise SystemExit('Kullanım: mac_desktop.py --session')
    try:
        ensure()
    except (OSError, ValueError, RuntimeError) as failure:
        print('İsteğe bağlı Mac masaüstü başlatılamadı: ' + str(failure), file=sys.stderr)
        raise SystemExit(1)
