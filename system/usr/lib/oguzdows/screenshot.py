#!/usr/bin/env python3
"""PrintScreen's short-lived, unprivileged native Xfce capture entry point."""
from __future__ import annotations

import argparse
import json
import os
import stat
import tempfile
import time
from pathlib import Path


def atomic_json(path, value):
    """Tiny isolated-mode-safe receipt writer for the executable shortcut.

    The launcher deliberately runs Python with -I, so it cannot import sibling
    product modules. Keep this narrow receipt implementation here rather than
    weakening that isolation just to acknowledge a user-opened dialog.
    """
    path = Path(path); directory = path.parent
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    details = directory.lstat()
    if (not stat.S_ISDIR(details.st_mode) or details.st_uid != os.getuid()
            or details.st_mode & 0o022 or path.is_symlink()
            or path.exists() and not path.is_file()):
        raise ValueError('Ekran yakalama kaydı güvenli bir özel dosya değil.')
    payload = json.dumps(value, ensure_ascii=False, separators=(',', ':')) + '\n'
    if len(payload.encode('utf-8')) > 512:
        raise ValueError('Ekran yakalama kaydı sınırı aşıyor.')
    descriptor, temporary = tempfile.mkstemp(prefix='.screenshot-', dir=directory)
    try:
        os.fchmod(descriptor, 0o600)
        with os.fdopen(descriptor, 'w', encoding='utf-8') as stream:
            stream.write(payload); stream.flush(); os.fsync(stream.fileno())
        Path(temporary).replace(path)
    finally:
        Path(temporary).unlink(missing_ok=True)

TOOL = Path('/usr/bin/xfce4-screenshooter')
MODES = {'fullscreen': '-f', 'region': '-r', 'window': '-w'}


def command(mode, tool=TOOL):
    if mode not in MODES:
        raise ValueError('Geçersiz ekran yakalama kipi.')
    if not tool.is_file() or not os.access(tool, os.X_OK):
        raise ValueError('Ekran yakalama aracı kurulu değil. Paket yöneticisinden xfce4-screenshooter kurun.\n\n'
                         'Terminal komutu: sudo apt install xfce4-screenshooter')
    # No shell, silent upload, automatic overwrite or clipboard interception.
    # Screenshooter shows its native save/copy dialog; Escape cancels selection.
    return [str(tool), MODES[mode]]


def notify_island(mode, now=time.time):
    """Record that the native save/copy dialog was opened by the user.

    This is intentionally not a claim that a capture was saved: the external
    dialog can still be cancelled. It lets the optional Mac-style island give a
    short, truthful launch acknowledgement without observing the screen.
    """
    state = Path(os.environ.get('XDG_STATE_HOME', str(Path.home() / '.local/state')))
    atomic_json(state / 'oguzdows' / 'screenshot-launch.json',
                {'schema': 1, 'created': int(now() * 1000), 'mode': mode})


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    for mode in MODES:
        modes.add_argument('--' + mode, dest='mode', action='store_const', const=mode)
    parser.set_defaults(mode='fullscreen')
    args = parser.parse_args(argv)
    try:
        if os.getuid() == 0 or not os.environ.get('DISPLAY'):
            raise ValueError('Ekran görüntüsü açık Xfce/X11 oturumunda normal kullanıcıyla alınır.')
        argv = command(args.mode)
        try:
            notify_island(args.mode)
        except (OSError, ValueError):
            # Capturing is more important than an optional desktop flourish.
            pass
        os.execv(argv[0], argv)
    except (OSError, ValueError) as error:
        import sys
        print('OğuzDows ekran görüntüsü: ' + str(error), file=sys.stderr)
        try:
            import gi
            gi.require_version('Gtk', '3.0')
            from gi.repository import Gtk
            if Gtk.init_check([])[0]:
                dialog = Gtk.MessageDialog(message_type=Gtk.MessageType.INFO, buttons=Gtk.ButtonsType.CLOSE,
                                           text='Ekran görüntüsü alınamadı')
                dialog.format_secondary_text(str(error))
                import ui_theme
                ui_theme.setup(dialog)
                dialog.run(); dialog.destroy()
        except ImportError:
            pass
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
