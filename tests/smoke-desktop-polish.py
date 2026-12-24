#!/usr/bin/env python3
"""Real GTK3 + open libadwaita color sync, Print key, Start and Thunar.

Only a disposable non-root CI home, private Xvfb and session bus. No network,
package changes, host settings, physical-GPU or latency/performance claim.
"""
from __future__ import annotations

import argparse
import configparser
import json
import os
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from support import ROOT


def private_child(directory):
    if (os.getuid() == 0 or not os.environ.get('DBUS_SESSION_BUS_ADDRESS')
            or directory.parent != Path(tempfile.gettempdir())
            or not directory.name.startswith('oguzdows-polish-ci-')
            or Path.home().resolve() != directory / 'home' or (directory / 'home').is_symlink()):
        raise ValueError('Yalnız tek kullanımlık normal kullanıcı CI evi.')


def adwaita_probe(directory):
    private_child(directory)
    import gi
    gi.require_version('Gtk', '4.0'); gi.require_version('Adw', '1')
    from gi.repository import Adw, GLib, Gtk
    Adw.init()
    manager = Adw.StyleManager.get_default()
    window = Adw.Window(title='TEST · standard libadwaita client')
    window.set_default_size(380, 220)
    content = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10)
    content.append(Adw.HeaderBar())
    content.append(Gtk.Label(label='Standard libadwaita · no OğuzDows CSS'))
    window.set_content(content); window.present()
    def report(*_args):
        path = directory / 'adwaita.json'
        temporary = directory / 'adwaita.tmp'
        temporary.write_text(json.dumps({'dark': manager.get_dark(),
                                        'system_supports_color_schemes': manager.get_system_supports_color_schemes()}))
        temporary.replace(path)
    manager.connect('notify::dark', report)
    manager.connect('notify::system-supports-color-schemes', report)
    report()
    loop = GLib.MainLoop()
    GLib.timeout_add_seconds(100, lambda: (loop.quit(), False)[1])
    loop.run()


def child(directory, hub):
    private_child(directory)
    # This fixture has no system bus/UPower daemon. A disconnected host address
    # can make Bookworm's external power plugin dereference a failed UpClient
    # and show its modal restart dialog. Keep the REAL panel modules, but connect
    # system-bus clients only to our private, service-less bus. This verifies
    # unavailable-service handling, never live battery/network hardware.
    os.environ['DBUS_SYSTEM_BUS_ADDRESS'] = os.environ['DBUS_SESSION_BUS_ADDRESS']
    import gi
    gi.require_version('Gtk', '3.0'); gi.require_version('Gdk', '3.0')
    from gi.repository import Gdk, Gio, GLib, Gtk
    from Xlib import X, XK, display, error as xerror
    from Xlib.ext import xtest
    import desktop_preferences as preferences
    import desktop_shortcuts as shortcuts
    import desktop_state as state
    import profiles
    from resource_policy import policy

    processes = []
    connection = display.Display()
    root = connection.screen().root
    report = {'scope': 'private-nonroot-Xvfb-real-Xfce-GTK3-libadwaita',
              'physical_gpu_verified': False, 'performance_benchmark': False,
              'system_bus_fixture': 'private-D-Bus-without-UPower-or-NetworkManager',
              'real_hardware_status_verified': False}
    sample = None
    bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    portal_values = []

    def portal_matches(expected):
        try:
            reply = bus.call_sync('org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop',
                                  'org.freedesktop.portal.Settings', 'Read',
                                  GLib.Variant('(ss)', ('org.freedesktop.appearance', 'color-scheme')),
                                  None, Gio.DBusCallFlags.NONE, 2000, None).unpack()[0]
            return type(reply) is int and reply == (1 if expected else 2)
        except GLib.Error:
            return False

    def pump(seconds=.03):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            for _ in range(60):
                if not Gtk.events_pending(): break
                Gtk.main_iteration_do(False)
            time.sleep(.008)

    def until(predicate, message, seconds=15):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            if predicate(): return
            pump()
        snapshot = []
        for client in clients():
            try:
                pid = client.get_full_property(connection.intern_atom('_NET_WM_PID'), X.AnyPropertyType)
                snapshot.append({'title': window_title(client), 'pid': list(pid.value) if pid is not None else []})
            except xerror.XError: pass
        raise AssertionError(message + ' · clients=' + json.dumps(snapshot, ensure_ascii=False))

    def start(label, argv, *, env=None):
        with (directory / (label + '.log')).open('w') as log:
            process = subprocess.Popen(argv, stdout=log, stderr=subprocess.STDOUT, start_new_session=True, env=env)
        processes.append(process); return process

    def stop(process):
        if process is None: return
        try: os.killpg(process.pid, signal.SIGTERM)
        except ProcessLookupError: pass
        try: process.wait(timeout=4)
        except subprocess.TimeoutExpired:
            try: os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError: pass
            process.wait(timeout=4)

    def clients():
        prop = root.get_full_property(connection.intern_atom('_NET_CLIENT_LIST'), X.AnyPropertyType)
        return [connection.create_resource_object('window', int(xid)) for xid in prop.value] if prop is not None else []

    def owned_window(pid):
        for window in clients():
            try:
                value = window.get_full_property(connection.intern_atom('_NET_WM_PID'), X.AnyPropertyType)
                if value is not None and len(value.value) == 1 and int(value.value[0]) == pid:
                    return window
            except xerror.XError:
                continue  # A replaced surface can leave the WM client list asynchronously.
        return None

    def window_title(window):
        if window is None: return ''
        try:
            prop = window.get_full_property(connection.intern_atom('_NET_WM_NAME'), X.AnyPropertyType)
            if prop is not None and isinstance(prop.value, bytes): return prop.value.decode('utf-8', errors='replace')
            return window.get_wm_name() or ''
        except xerror.XError:
            return ''

    def owned_title(pid, title):
        # Read the snapshot once; two lookups can legitimately straddle unmap.
        return title in window_title(owned_window(pid))

    def screenshot(name):
        pump(.15)
        image = Gdk.pixbuf_get_from_window(Gdk.get_default_root_window(), 0, 0, 1024, 768)
        assert image is not None
        image.savev(str(directory / name), 'png', [], [])

    def key(name):
        code = connection.keysym_to_keycode(XK.string_to_keysym(name))
        assert code
        xtest.fake_input(connection, X.KeyPress, code)
        xtest.fake_input(connection, X.KeyRelease, code)
        connection.sync()

    def adwaita_dark(expected):
        path = directory / 'adwaita.json'
        return path.is_file() and json.loads(path.read_text())['dark'] is expected

    try:
        config = configparser.ConfigParser(interpolation=None)
        config.read('/usr/share/dbus-1/services/org.xfce.Xfconf.service')
        daemon = shlex.split(config['D-BUS Service']['Exec'])
        assert len(daemon) == 1 and Path(daemon[0]).name == 'xfconfd'
        start('xfconf', daemon); pump(.3)
        start('xfwm', ['/usr/bin/xfwm4', '--compositor=off']); pump(.4)
        xsettings = start('xsettings', ['/usr/bin/xfsettingsd', '--no-daemon']); pump(.4)
        assert all(process.poll() is None for process in processes)
        state.atomic_json(state.config_path(), {**state.DEFAULTS, 'accent_source': 'theme'})
        sample = Gtk.Window(title='TEST · already open standard GTK3 application')
        sample.set_default_size(470, 300); sample.move(30, 40)
        data = Gtk.ListStore(str)
        for text in ('Ordinary GTK3 client · no custom application theme', 'Açık / koyu changes an already open application', 'PrintScreen opens the native capture dialog'):
            data.append([text])
        tree = Gtk.TreeView(model=data); tree.append_column(Gtk.TreeViewColumn('Application content', Gtk.CellRendererText(), text=0))
        sample.add(tree); sample.show_all()
        adwaita = start('adwaita', [sys.executable, str(Path(__file__).resolve()), '--adwaita-probe', str(directory)])
        until(lambda: (directory / 'adwaita.json').is_file(), 'Standard libadwaita client did not start')
        dark_theme = ''
        for mode in ('dark', 'light', 'dark'):
            preferences.update_and_apply({'appearance': mode, 'effects': 'off', 'accent_source': 'theme'},
                                         resources=policy(1048576), profile='windows11' if not dark_theme else None)
            expected = mode == 'dark'
            until(lambda: ('Dark' in Gtk.Settings.get_default().get_property('gtk-theme-name')) is expected,
                  'Already open standard GTK3 application did not change theme')
            until(lambda: adwaita_dark(expected), 'Already open libadwaita application did not follow the standard color preference')
            until(lambda: portal_matches(expected), 'Standard Settings portal did not expose the selected color-scheme')
            portal_values.append(1 if expected else 2)
            def _base_ready():
                found, base = tree.get_style_context().lookup_color('theme_base_color')
                return found and (max(base.red, base.green, base.blue) < .4 if expected else min(base.red, base.green, base.blue) > .7)
            until(_base_ready, f'GTK3 TreeView theme_base_color did not settle for {mode}')
            dark_theme = Gtk.Settings.get_default().get_property('gtk-theme-name')
            screenshot('application-theme-' + mode + '.png')
        assert adwaita.poll() is None
        report['already_open_standard_gtk3_dark_light_dark'] = True
        report['already_open_standard_libadwaita_dark_light_dark'] = True
        report['portal_color_scheme_dark_light_dark'] = portal_values
        report['color_scheme_transport'] = json.loads((directory / 'adwaita.json').read_text())
        # A blank home cannot reveal missing icon/text rendering. These are
        # explicitly synthetic files in the already-guarded disposable home.
        for folder in ('Belgeler', 'Görseller'): (Path.home() / folder).mkdir()
        (Path.home() / 'Beni oku.txt').write_text('TEST · yalnız CI görsel denetimi; gerçek kullanıcı dosyası değildir.\n', encoding='utf-8')
        shutil.copy2('/usr/share/oguzdows/ui/store-work.png', Path.home() / 'Görsel örneği.png')
        thunar = start('thunar', ['/usr/bin/thunar', str(Path.home())])
        until(lambda: owned_window(thunar.pid) is not None, 'Real Thunar did not open')
        owned_window(thunar.pid).configure(x=70, y=85, width=870, height=580)
        connection.sync(); pump(.2)
        screenshot('thunar-dark.png')
        report['real_thunar_opened'] = True
        # A real Print key goes through xfsettingsd, xfconf and the installed
        # production wrapper, not a stubbed command or an auto-written image.
        profiles.set_property('xfce4-keyboard-shortcuts', '/commands/custom/override', 'bool', 'true', profiles.run)
        profiles.set_property('xfce4-keyboard-shortcuts', '/commands/custom/Print', 'string', 'xfce4-screenshooter -f', profiles.run)
        profiles.set_property('xfce4-keyboard-shortcuts', '/commands/custom/<Shift>Print', 'string', 'true', profiles.run)
        migrated = shortcuts.install()
        assert 'Print' in migrated['changed'] and '<Shift>Print' in migrated['personal_bindings_preserved'], migrated
        assert not shortcuts.install()['changed']
        # The product writes these keys during Xfce session setup. Recreate that
        # ordering with the real daemon: a live xfconf write is not a reliable
        # shortcut-regrab signal on every supported Xfce release.
        stop(xsettings)
        xsettings = start('xsettings-shortcuts', ['/usr/bin/xfsettingsd', '--no-daemon'])
        pump(.5); assert xsettings.poll() is None
        key('Print')
        def screenshot_dialog():
            for window in clients():
                value = window.get_wm_class()
                if value and any('screenshooter' in part.lower() for part in value): return window
            return None
        until(lambda: screenshot_dialog() is not None, 'Print did not open the real native screenshot capture dialog')
        screenshot('printscreen-native-dialog.png')
        capture_window = screenshot_dialog()
        pid = capture_window.get_full_property(connection.intern_atom('_NET_WM_PID'), X.AnyPropertyType)
        assert pid is not None
        capture_pid = int(pid.value[0])
        assert b'xfce4-screenshooter' in Path(f'/proc/{capture_pid}/cmdline').read_bytes()
        # Normal close through the WM, preserving the no-save/no-upload default
        # of this disposable test. Product saving is left to the user's dialog.
        capture_window.set_input_focus(X.RevertToParent, X.CurrentTime); connection.sync(); key('Escape')
        until(lambda: screenshot_dialog() is None, 'Screenshot dialog did not close with Escape')
        report['real_Print_key_to_native_capture_dialog'] = True
        report['custom_shortcut_preserved_and_migration_idempotent'] = True
        # Toggle is also exercised with a real window manager / work area.
        hub_process = start('hub-toggle', [str(hub), '--toggle'])
        until(lambda: owned_window(hub_process.pid) is not None, 'Start did not open')
        screenshot('hub-dark.png')
        subprocess.run([str(hub), '--toggle'], check=True, timeout=8)
        hub_process.wait(timeout=8); assert hub_process.returncode == 0
        report['real_start_toggle'] = True
        hub_process = start('hub-escape', [str(hub), '--toggle'])
        until(lambda: owned_window(hub_process.pid) is not None, 'Start did not reopen')
        surface = owned_window(hub_process.pid)
        surface.set_input_focus(X.RevertToParent, X.CurrentTime); connection.sync(); key('Escape')
        hub_process.wait(timeout=8); assert hub_process.returncode == 0
        report['real_start_escape'] = True
        # Exercise the actual native modes, not a browser mock or a CSS name.
        # A safe disposable .desktop launches exactly one fixed fixture.
        preferences.update_and_apply({'appearance': 'dark', 'effects': 'off'},
                                     resources=policy(1048576), profile='mac')
        until(lambda: Gtk.Settings.get_default().get_property('gtk-theme-name').startswith('OguzDowsMac'),
              'Mac profile did not reach an already open GTK client')
        start('mac-panel', ['/usr/bin/xfce4-panel', '--disable-wm-check'])
        def mac_panel_property(name):
            for client in clients():
                prop = client.get_full_property(connection.intern_atom(name), X.AnyPropertyType)
                if prop is not None: return prop.value
            return None
        until(lambda: mac_panel_property('_OGUZDOWS_MAC_CONTROL_BOUNDS') is not None and
              mac_panel_property('_OGUZDOWS_MAC_ACTIVE_BOUNDS') is not None,
              'The actual Mac strip modules did not load')
        thunar_window = owned_window(thunar.pid)
        thunar_window.configure(stack_mode=X.Above)
        thunar_window.set_input_focus(X.RevertToParent, X.CurrentTime); connection.sync()
        until(lambda: mac_panel_property('_OGUZDOWS_MAC_ACTIVE_APP') == 'Dosyalar'.encode(),
              'The actual active-app menu did not follow real Thunar')
        screenshot('thunar-mac-dark.png')
        menu_types = {connection.intern_atom('_NET_WM_WINDOW_TYPE_' + kind)
                      for kind in ('POPUP_MENU', 'DROPDOWN_MENU', 'MENU')}
        def visible_action_menu():
            for client in root.query_tree().children:
                try:
                    prop = client.get_full_property(connection.intern_atom('_NET_WM_WINDOW_TYPE'), X.AnyPropertyType)
                    if (prop is not None and menu_types.intersection(map(int, prop.value))
                            and client.get_attributes().map_state == X.IsViewable):
                        return client
                except xerror.XError: pass
            return None
        for attempt in range(3):
            # Repeatedly create/dismiss the real Wnck window-action menu. It
            # must not close/minimize Thunar or retain a destroyed menu pointer.
            bounds = mac_panel_property('_OGUZDOWS_MAC_ACTIVE_BOUNDS')
            assert bounds is not None and len(bounds) == 4
            x, y, width, height = map(int, bounds)
            xtest.fake_input(connection, X.MotionNotify, x=x + width // 2, y=y + height // 2)
            xtest.fake_input(connection, X.ButtonPress, 1); xtest.fake_input(connection, X.ButtonRelease, 1)
            connection.sync()
            until(lambda: visible_action_menu() is not None, 'Actual active-app window-action menu did not open')
            if attempt == 0: screenshot('mac-active-window-menu.png')
            key('Escape')
            until(lambda: visible_action_menu() is None, 'Actual active-app window-action menu did not dismiss')
            assert thunar.poll() is None
        report['real_active_app_window_action_menu_and_escape'] = True
        preferences.update_and_apply({'appearance': 'light', 'effects': 'off'}, resources=policy(1048576))
        until(lambda: 'Dark' not in Gtk.Settings.get_default().get_property('gtk-theme-name'),
              'Already open Mac GTK client did not follow light preference')
        screenshot('thunar-mac-light.png')
        preferences.update_and_apply({'appearance': 'dark', 'effects': 'off'}, resources=policy(1048576))
        until(lambda: 'Dark' in Gtk.Settings.get_default().get_property('gtk-theme-name'),
              'Already open Mac GTK client did not return to dark preference')
        appdir = Path(os.environ['XDG_DATA_HOME']) / 'applications'; appdir.mkdir(parents=True, exist_ok=True)
        fixture = directory / 'fixed-launch.py'
        fixture.write_text('from pathlib import Path\nimport sys\nPath(sys.argv[1]).write_text(sys.argv[2])\n')
        marker = directory / 'palette-launched.txt'
        (appdir / 'oguzdows-palette-probe.desktop').write_text(
            '[Desktop Entry]\nType=Application\nName=OguzPaletteProbe\n'
            f'Exec=/usr/bin/python3 {fixture} {marker} fixed-argument\nIcon=utilities-terminal\n')
        palette = start('mac-palettes', [str(hub), '--search'],
                        env={**os.environ, 'G_MESSAGES_DEBUG': 'OguzDows-Hub', 'G_DEBUG': 'fatal-warnings'})
        until(lambda: owned_window(palette.pid) is not None, 'Native quick search did not open')
        screenshot('mac-search-dark.png')
        for option in ('--controls', '--commands', '--search', '--controls'):
            subprocess.run([str(hub), option], check=True, timeout=8)
            expected = 'Denetim Merkezi' if option == '--controls' else 'Hızlı Arama' if option == '--search' else 'Başlat'
            until(lambda: owned_title(palette.pid, expected),
                  'Native mode switch reused a stale widget tree: ' + option)
            pump(.2)  # Allow cancelled async status callbacks to finish too.
        screenshot('mac-controls-dark.png')
        surface = owned_window(palette.pid)
        surface.set_input_focus(X.RevertToParent, X.CurrentTime); connection.sync(); key('Escape')
        palette.wait(timeout=8); assert palette.returncode == 0
        # Real Xfce shortcut, then type into the real native search entry.
        super_code = connection.keysym_to_keycode(XK.string_to_keysym('Super_L'))
        xtest.fake_input(connection, X.KeyPress, super_code); key('space')
        xtest.fake_input(connection, X.KeyRelease, super_code); connection.sync()
        def search_window():
            return next((client for client in clients() if 'Hızlı Arama' in window_title(client)), None)
        until(lambda: search_window() is not None, 'Super+Space did not open native search')
        for char in 'oguzpaletteprobe': key(char)
        pump(.4); key('Return')
        until(marker.is_file, 'Enter did not launch the matching real GAppInfo')
        assert marker.read_text() == 'fixed-argument'
        until(lambda: search_window() is None, 'Successful native launch did not close search')
        # Click both actual top-panel buttons through XTest; no command stub.
        for fraction, title in ((.25, 'Hızlı Arama'), (.75, 'Denetim Merkezi')):
            bounds = mac_panel_property('_OGUZDOWS_MAC_CONTROL_BOUNDS')
            assert bounds is not None and len(bounds) == 4
            x, y, width, height = map(int, bounds)
            xtest.fake_input(connection, X.MotionNotify, x=int(x + width * fraction), y=y + height // 2)
            xtest.fake_input(connection, X.ButtonPress, 1); xtest.fake_input(connection, X.ButtonRelease, 1)
            connection.sync()
            def actual_surface():
                return next((client for client in clients() if title in window_title(client)), None)
            until(lambda: actual_surface() is not None, 'Real panel button did not open ' + title)
            screenshot('mac-panel-' + ('search' if fraction < .5 else 'controls') + '.png')
            actual_surface().set_input_focus(X.RevertToParent, X.CurrentTime); connection.sync(); key('Escape')
            until(lambda: actual_surface() is None, 'Real panel surface did not close with Escape')
        report['both_actual_mac_panel_buttons_launched_native_surfaces'] = True
        report['active_app_strip_followed_real_Thunar'] = True
        report['mac_dark_light_dark_with_real_panel_and_Thunar'] = True
        report['native_mac_search_controls_start_switch_and_escape'] = True
        report['real_Super_space_local_GAppInfo_launch'] = True
        report['mac_profile_low_resource_opaque'] = True
    except BaseException:
        try: screenshot('desktop-polish-failure.png')
        except Exception: pass  # Never replace the original failure.
        # Artifact hosting can be unreachable. Preserve bounded private-child
        # diagnostics in ci-run's annotation too, never a real user's log.
        for name in ('mac-palettes', 'mac-panel', 'hub-escape', 'hub-toggle'):
            path = directory / (name + '.log')
            if path.is_file():
                text = path.read_text(errors='replace')
                excerpt = text if len(text) <= 1500 else text[:900] + '\n… bounded private log …\n' + text[-500:]
                print(name + ':\n' + excerpt, file=sys.stderr)
        raise
    finally:
        if sample: sample.destroy()
        for process in reversed(processes): stop(process)
        connection.close()
        (directory / 'desktop-polish.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
    print('::notice title=Application themes PrintScreen and Start::' + json.dumps(report, ensure_ascii=False), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--hub', type=Path)
    parser.add_argument('--child', type=Path)
    parser.add_argument('--adwaita-probe', type=Path)
    args = parser.parse_args()
    if os.environ.get('CI') != 'true': parser.error('Only a disposable CI Xvfb session.')
    if args.adwaita_probe: adwaita_probe(args.adwaita_probe); return
    if args.child:
        if args.hub is None: parser.error('--hub required')
        child(args.child, args.hub); return
    if args.output is None or args.hub is None or not os.environ.get('XAUTHORITY'):
        parser.error('--output, --hub and private xvfb-run Xauthority required')
    output = args.output.resolve(); output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='oguzdows-polish-ci-') as temporary:
        directory = Path(temporary); home = directory / 'home'
        shutil.copytree(ROOT / 'system/etc/skel', home)
        (directory / 'runtime').mkdir(mode=0o700)
        authority = directory / 'Xauthority'; shutil.copy2(os.environ['XAUTHORITY'], authority); authority.chmod(0o600)
        env = {key: value for key, value in os.environ.items() if key not in ('DBUS_SESSION_BUS_ADDRESS', 'GTK_THEME')}
        env.update(HOME=str(home), XDG_CONFIG_HOME=str(home / '.config'), XDG_STATE_HOME=str(home / '.local/state'),
                   XDG_CACHE_HOME=str(home / '.cache'), XDG_DATA_HOME=str(home / '.local/share'),
                   XDG_RUNTIME_DIR=str(directory / 'runtime'), XAUTHORITY=str(authority), XDG_CURRENT_DESKTOP='XFCE',
                   XDG_SESSION_TYPE='x11', GSETTINGS_BACKEND='dconf', NO_AT_BRIDGE='1', GIO_USE_VFS='local',
                   GSK_RENDERER='cairo', LC_ALL='C.UTF-8')
        command = ['/usr/bin/dbus-run-session', '--', sys.executable, str(Path(__file__).resolve()),
                   '--child', str(directory), '--hub', str(args.hub.resolve())]
        if os.getuid() == 0:
            for path in [directory, *directory.rglob('*')]: os.chown(path, 65534, 65534, follow_symlinks=False)
            command = ['/usr/bin/setpriv', '--reuid=65534', '--regid=65534', '--clear-groups', *command]
        try: subprocess.run(command, env=env, check=True, timeout=100)
        finally:
            for path in directory.iterdir():
                if path.is_file() and path.suffix in ('.log', '.json', '.png'): shutil.copy2(path, output / path.name)


if __name__ == '__main__':
    main()
