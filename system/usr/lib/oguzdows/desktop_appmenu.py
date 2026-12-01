"""Reversible OğuzDows Mac-only menu exporting with the packaged GTK module.

This helper never sets ShellShowsMenubar / ShellShowsAppMenu or hides local
menus itself. Existing GTK module tokens and external edits survive.
Only the optional native Mac panel consumes the real exported GMenu actions.
"""
from __future__ import annotations

import os
from pathlib import Path

import desktop_state as state
import profiles

MODULE = 'appmenu-gtk-module'


class Settings:
    name = 'gtk-appmenu'
    keys = {'modules'}

    def validate(self, key, value):
        if key not in self.keys or value is not None and (not isinstance(value, str) or len(value) > 4096
                or any(char in value for char in '\x00\r\n')):
            raise ValueError('GTK menü modülü tercihi geçersiz.')

    def read(self, key):
        self.validate(key, None)
        return profiles.read_property('xsettings', '/Gtk/Modules', 'string', profiles.run)

    def write(self, key, value):
        self.validate(key, value)
        profiles.set_property('xsettings', '/Gtk/Modules', 'string', value, profiles.run)


def available():
    # Trusted system module, not a downloaded library or user-selected path.
    for base in (Path('/usr/lib'), Path('/usr/lib64')):
        candidates = list(base.glob('gtk-3.0/modules/libappmenu-gtk-module.so'))
        candidates += list(base.glob('*/gtk-3.0/modules/libappmenu-gtk-module.so'))
        for path in candidates:
            try:
                info = path.stat()
                if path.is_file() and info.st_uid == 0 and not info.st_mode & 0o022:
                    return True
            except OSError:
                pass
    return False


def normal_user():
    return os.getuid() != 0


def apply(profile, directory, undo=None):
    # Normal-session entry points reject root already; unit-test backend
    # fixtures must not reach the runner's real xfconf service either.
    if not normal_user():
        return []
    backend = Settings(); journal = state.Journal(backend, directory)
    if profile == 'mac':
        if not available():
            return ['GTK menü aktarma modülü yok; yalnız zaten GMenu aktaran uygulamalar üst menüye bağlanır.']
        current = backend.read('modules')
        tokens = (current or '').split(':')
        merged = current if MODULE in tokens else (current + ':' if current else '') + MODULE
        journal.apply({'modules': merged}, undo=undo)
    elif 'modules' in journal.rows:
        row = journal.rows['modules']
        if backend.read('modules') == row['applied']:
            journal.apply({'modules': row['before']}, undo=undo)
    return []


def restore(directory):
    return state.Journal(Settings(), directory).restore()
