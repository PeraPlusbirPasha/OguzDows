#!/usr/bin/env python3
"""Real nearby GTK + UDP discovery + pinned TLS + one-click accept and permanent save.

Private nonroot Xvfb only. File paths are inert temporary fixtures; no physical Wi-Fi/Pi proof.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from unittest.mock import patch
from support import ROOT


def pump(condition, timeout=20):
    from gi.repository import GLib
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        while GLib.MainContext.default().iteration(False):
            pass
        if condition():
            return
        time.sleep(.015)
    raise AssertionError('Nearby real GTK/UDP/TLS action timed out')


def child(directory):
    if os.getuid() == 0 or Path.home() != directory/'home' or not directory.name.startswith('oguzdows-nearby-ci-'):
        raise RuntimeError('Disposable nonroot private home only')
    revision = os.environ.get('OGUZDOWS_NEARBY_TEST_SOURCE', '')
    if not re.fullmatch('[a-f0-9]{40}', revision):
        raise RuntimeError('Parent-verified CI source revision required')
    sys.path.insert(0, str(ROOT/'system/usr/lib/oguzdows'))
    import gi
    gi.require_version('Gtk', '3.0'); gi.require_version('Gdk', '3.0')
    from gi.repository import Gdk, Gtk
    import bridge
    import bridge_core as core
    import bridge_nearby as near
    import ui_theme
    ui_theme.CSS = ROOT/'system/usr/share/oguzdows/ui/modern.css'
    errors = []
    original_hook = sys.excepthook
    def hook(kind, value, trace):
        errors.append(str(value)); original_hook(kind, value, trace)
    sys.excepthook = hook
    app = bridge.application()
    assert app.register(None)
    app.activate(); pump(lambda: app.server is not None and app.discovery is not None)
    app.session.destination = directory/'received-in-gtk'
    device = dict(id=os.urandom(16).hex(), name='Çalışma telefonu', os='OğuzDows Mobile 2.2 · Android test peer', kind='android')
    remote_session = near.NearbySession(device, directory/'received-at-peer')
    remote_server = core.Server(remote_session, host='0.0.0.0').start()
    discovery = near.Discovery(device, remote_server.port, remote_server.pin).start()
    try:
        pump(lambda: bool(app.discovery.directory.snapshot()) and bool(discovery.directory.snapshot()))
        app.tick()
        def descendants(widget):
            yield widget
            if isinstance(widget, Gtk.Container):
                for item in widget.get_children():
                    yield from descendants(item)
        def click(label):
            next(w for w in descendants(app.window) if isinstance(w, Gtk.Button) and w.get_label() == label).clicked()
        all_labels = [w.get_text() for w in descendants(app.window) if isinstance(w, Gtk.Label)]
        assert device['name'] in all_labels and device['os'] in all_labels
        assert not any('Davetle eşleşme iste' == label or 'Kod aynı' in label or 'Gönderim öner' == label for label in all_labels)
        peer = next(row for row in app.discovery.directory.snapshot() if row['id'] == device['id'])
        app.select(peer)
        source = directory/'Türkçe-deneme.txt'; source.write_bytes(b'real GTK sender protocol 2\n')
        # Only the chooser's human selection is supplied by this isolated test, not TLS/discovery/consent/hash.
        with patch.object(Gtk.FileChooserDialog, 'run', return_value=Gtk.ResponseType.OK), patch.object(Gtk.FileChooserDialog, 'get_filenames', return_value=[str(source)]):
            click('Dosya seç ve gönder')
        pump(lambda: bool(remote_session.snapshot()))
        request, = remote_session.snapshot(); assert request['status'] == 'pending'
        remote_session.approve(request['id'], True)
        pump(lambda: all(row['done'] for row in app.jobs.values()))
        assert (remote_session.destination/source.name).read_bytes() == source.read_bytes()
        result = []; failure = []
        incoming_source = directory/'Gerçek-alım.txt'; incoming_source.write_bytes(b'real GTK receiver protocol 2\n')
        target = next(row for row in discovery.directory.snapshot() if row['id'] == app.device['id'])
        def send():
            try:
                with near.StagedFile(incoming_source) as staged:
                    result.append(near.NearbyClient(target).send(device, staged))
            except Exception as error:
                failure.append(str(error))
        thread = threading.Thread(target=send); thread.start()
        pump(lambda: bool(app.session.snapshot()))
        app.tick(); click('Kabul et')
        pump(lambda: not thread.is_alive())
        assert not failure and result[0]['status'] == 'completed', failure
        saved = app.session.destination/incoming_source.name
        assert saved.read_bytes() == incoming_source.read_bytes()
        app.tick()
        pump(lambda: app.window.get_realized())
        screen = app.window.get_screen(); width, height = app.window.get_size()
        assert width <= screen.get_width() and height <= screen.get_height()
        native = app.window.get_window()
        image = Gdk.pixbuf_get_from_window(native, 0, 0, native.get_width(), native.get_height())
        assert image is not None
        image.savev(str(directory/'nearby-gtk.png'), 'png', [], [])
        app.visible.set_active(False)
        pump(lambda: remote_session is not None and app.server is None)
        assert saved.read_bytes() == incoming_source.read_bytes()
        report = dict(schema=1, protocol=2, source_revision=revision,
                      runtime_sha256={name: core.digest((ROOT/'system/usr/lib/oguzdows'/name).read_bytes()) for name in ('bridge.py', 'bridge_core.py', 'bridge_nearby.py', 'bridge_legacy.py')},
                      real_gtk_buttons=True, real_udp_discovery=True, device_name_and_os_visible=True,
                      no_manual_invitation_or_code=True, one_recipient_accept=True, automatic_send_and_persistent_save=True,
                      two_direction_sha256_verified=True, saved_file_survives_visibility_stop=True,
                      screen=[screen.get_width(), screen.get_height()], window=[width, height], errors=errors,
                      physical_devices_or_wifi_tested=False)
        assert not errors, errors
        (directory/'nearby-gtk.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n')
        print('::notice title=OğuzKöprü 2 real GTK::'+json.dumps(report, ensure_ascii=True), flush=True)
    finally:
        discovery.close(); remote_server.close(); app.window.destroy()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path); parser.add_argument('--child', type=Path)
    args = parser.parse_args()
    if os.environ.get('CI') != 'true': parser.error('Disposable CI/private Xvfb only')
    if args.child:
        child(args.child); return
    if not args.output or not os.environ.get('XAUTHORITY'): parser.error('--output and private Xauthority required')
    output = args.output.resolve(); output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='oguzdows-nearby-ci-') as tmp:
        directory = Path(tmp); home = directory/'home'; home.mkdir(mode=0o700)
        (directory/'runtime').mkdir(mode=0o700)
        authority = directory/'Xauthority'; shutil.copy2(os.environ['XAUTHORITY'], authority); authority.chmod(0o600)
        env = {key:value for key,value in os.environ.items() if key != 'DBUS_SESSION_BUS_ADDRESS'}
        revision = os.environ.get('GITHUB_SHA', '')
        if not re.fullmatch('[a-f0-9]{40}', revision):
            revision = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
        env.update(OGUZDOWS_NEARBY_TEST_SOURCE=revision, HOME=str(home), XDG_CONFIG_HOME=str(home/'.config'), XDG_CACHE_HOME=str(home/'.cache'),
                   XDG_RUNTIME_DIR=str(directory/'runtime'), XAUTHORITY=str(authority), GSETTINGS_BACKEND='memory', NO_AT_BRIDGE='1')
        command = ['/usr/bin/dbus-run-session', '--', sys.executable, str(Path(__file__).resolve()), '--child', str(directory)]
        if os.getuid() == 0:
            for path in [directory, *directory.rglob('*')]: os.chown(path, 65534, 65534, follow_symlinks=False)
            command = ['/usr/bin/setpriv', '--reuid=65534', '--regid=65534', '--clear-groups', *command]
        try: subprocess.run(command, env=env, check=True, timeout=120)
        finally:
            for path in directory.iterdir():
                if path.suffix in ('.png', '.json'): shutil.copy2(path, output/path.name)


if __name__ == '__main__':
    main()
