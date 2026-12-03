#!/usr/bin/env python3
"""Real native island/cards, exported GTK menus, MPRIS and OUTPUT monitoring.

CI only, disposable non-root Xfce/Xvfb/session bus + private Pulse null sinks.
Production resource/GPU gates stay intact. A separate UNINSTALLED C probe
exercises the same media/audio modules with known generated PCM; never a
physical microphone, hardware audio/GPU, network or performance claim.
"""
from __future__ import annotations

import argparse
import array
import configparser
import json
import math
import os
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import traceback
from pathlib import Path

from support import ROOT


def child(directory, desktop, probe):
    if (os.getuid() == 0 or directory.parent != Path(tempfile.gettempdir())
            or not directory.name.startswith('oguzdows-island-ci-') or Path.home().resolve() != directory / 'home'
            or not os.environ.get('DBUS_SESSION_BUS_ADDRESS')):
        raise ValueError('Yalnız özel normal kullanıcı CI evi.')
    os.environ['DBUS_SYSTEM_BUS_ADDRESS'] = os.environ['DBUS_SESSION_BUS_ADDRESS']
    os.environ['PULSE_SERVER'] = 'unix:' + str(directory / 'pulse.sock')
    cookie = directory / 'pulse.cookie'
    cookie.write_bytes(os.urandom(256)); cookie.chmod(0o600)
    os.environ['PULSE_COOKIE'] = str(cookie)
    import gi
    gi.require_version('Gtk', '3.0'); gi.require_version('Gdk', '3.0'); gi.require_version('GdkX11', '3.0')
    from gi.repository import Gdk, GdkX11, Gio, GLib, Gtk
    from Xlib import X, XK, display, error as xerror
    from Xlib.ext import xtest
    import desktop_state as state
    import desktop_appmenu
    import profiles

    processes, events, calls = [], [], []
    registrations = []
    buffer = bytearray(); helper = None; fixture = None
    connection = display.Display(); root = connection.screen().root
    bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    report = {'scope': 'private-nonroot-Xvfb-Xfce-MPRIS-Pulse-null-sink',
              'physical_audio_verified': False, 'physical_gpu_verified': False, 'performance_benchmark': False,
              'production_resource_guard_bypassed': False, 'audio_probe_is_uninstalled_fixture': True,
              'system_bus_fixture': 'private-service-less-D-Bus'}

    def drain():
        if helper is None or helper.stdout is None: return
        try:
            while True:
                data = os.read(helper.stdout.fileno(), 65536)
                if not data: break
                buffer.extend(data)
                if len(buffer) > 1048576: raise AssertionError('Native probe output exceeded bound')
        except BlockingIOError: pass
        while b'\n' in buffer:
            line, _, rest = buffer.partition(b'\n'); buffer[:] = rest
            if line: events.append(json.loads(line))
        if len(events) > 4096: del events[:-2048]

    def pump(seconds=.05):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            for _ in range(100):
                if not Gtk.events_pending(): break
                Gtk.main_iteration_do(False)
            drain(); time.sleep(.008)

    def until(predicate, message, seconds=12):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            pump()
            if predicate(): return
        raise AssertionError(message + ' · last-events=' + json.dumps(events[-6:], ensure_ascii=False))

    def start(name, argv, *, pipe=False):
        log = (directory / (name + '.log')).open('w')
        try:
            process = subprocess.Popen(argv, stdin=subprocess.PIPE if pipe else subprocess.DEVNULL,
                                       stdout=subprocess.PIPE if pipe else log, stderr=log, start_new_session=True)
        finally: log.close()
        if pipe: os.set_blocking(process.stdout.fileno(), False)
        processes.append(process); return process

    def stop(process):
        if process.poll() is None:
            try: os.killpg(process.pid, signal.SIGTERM)
            except ProcessLookupError: pass
        try: process.wait(timeout=4)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL); process.wait(timeout=4)
        if process.stdin: process.stdin.close()
        if process.stdout: process.stdout.close()

    def command(text):
        helper.stdin.write((text + '\n').encode()); helper.stdin.flush(); pump(.1)

    def prop(window, name):
        try:
            value = window.get_full_property(connection.intern_atom(name), X.AnyPropertyType)
            return value.value if value is not None else None
        except xerror.XError: return None

    def clients():
        values = prop(root, '_NET_CLIENT_LIST')
        return [connection.create_resource_object('window', int(xid)) for xid in values] if values is not None else []

    def owned(pid, title):
        for window in clients():
            values = prop(window, '_NET_WM_PID'); name = prop(window, '_NET_WM_NAME')
            if values is not None and int(values[0]) == pid and name is not None and title in bytes(name).decode('utf-8', 'replace'):
                return window
        return None

    def panel_bounds(name):
        for window in clients():
            values = prop(window, name)
            if values is not None and len(values) >= 4 and values[2] > 0: return list(map(int, values))
        return None

    def pointer_target():
        child = root.query_pointer().child
        if child is None: return {'xid': 0}
        try:
            point = root.translate_coords(child, 0, 0); geometry = child.get_geometry()
            return {'xid': int(child.id), 'bounds': [int(point.x), int(point.y), int(geometry.width), int(geometry.height)]}
        except xerror.XError:
            return {'xid': int(child.id), 'bounds': None}

    def click(x, y):
        xtest.fake_input(connection, X.MotionNotify, x=int(x), y=int(y)); connection.sync()
        target = pointer_target()
        xtest.fake_input(connection, X.ButtonPress, 1); xtest.fake_input(connection, X.ButtonRelease, 1)
        connection.sync(); pump(.15); return target

    def key(name):
        code = connection.keysym_to_keycode(XK.string_to_keysym(name)); assert code
        xtest.fake_input(connection, X.KeyPress, code); xtest.fake_input(connection, X.KeyRelease, code); connection.sync(); pump(.1)

    def screenshot(name):
        screen = connection.screen(); image = Gdk.pixbuf_get_from_window(Gdk.get_default_root_window(), 0, 0, screen.width_in_pixels, screen.height_in_pixels)
        assert image is not None; image.savev(str(directory / name), 'png', [], [])

    def pactl(*args, check=True):
        result = subprocess.run(['/usr/bin/pactl', *args], capture_output=True, text=True, timeout=5, check=False)
        if check and result.returncode: raise AssertionError('Private Pulse command: ' + result.stderr)
        return result.stdout

    def outputs():
        return [line.split('\t') for line in pactl('list', 'short', 'source-outputs').splitlines() if line]

    def source_index(name):
        return next(row.split('\t')[0] for row in pactl('list', 'short', 'sources').splitlines() if row.split('\t')[1] == name)

    player_path = '/org/mpris/MediaPlayer2'; player_iface = 'org.mpris.MediaPlayer2.Player'
    name = 'org.mpris.MediaPlayer2.OguzDowsCIFixture'
    title = 'Deneme Şarkısı · yalnız CI'
    values = {'PlaybackStatus': GLib.Variant('s', 'Paused'),
              'Metadata': GLib.Variant('a{sv}', {'xesam:title': GLib.Variant('s', title), 'xesam:artist': GLib.Variant('as', ['Özgün test sesi'])}),
              **{key: GLib.Variant('b', True) for key in ('CanControl', 'CanGoPrevious', 'CanGoNext', 'CanPlay', 'CanPause')}}
    info = Gio.DBusNodeInfo.new_for_xml('''<node><interface name="org.mpris.MediaPlayer2.Player">
      <method name="Previous"/><method name="Next"/><method name="PlayPause"/>
      <property name="PlaybackStatus" type="s" access="read"/>
      <property name="Metadata" type="a{sv}" access="read"/>
      <property name="CanControl" type="b" access="read"/>
      <property name="CanGoPrevious" type="b" access="read"/>
      <property name="CanGoNext" type="b" access="read"/>
      <property name="CanPlay" type="b" access="read"/>
      <property name="CanPause" type="b" access="read"/>
      </interface></node>''')

    def emit(**changes):
        values.update(changes)
        bus.emit_signal(None, player_path, 'org.freedesktop.DBus.Properties', 'PropertiesChanged',
                        GLib.Variant('(sa{sv}as)', (player_iface, changes, [])))
        pump(.12)

    def method(_connection, _sender, _path, _interface, member, _parameters, invocation):
        calls.append(member); invocation.return_value(GLib.Variant('()', ()))
        if member == 'PlayPause': emit(PlaybackStatus=GLib.Variant('s', 'Paused' if values['PlaybackStatus'].unpack() == 'Playing' else 'Playing'))

    def name_call(method_name):
        parameters = GLib.Variant('(su)', (name, 0)) if method_name == 'RequestName' else GLib.Variant('(s)', (name,))
        return bus.call_sync('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', method_name,
                             parameters, None, Gio.DBusCallFlags.NONE, 2000, None).unpack()[0]

    current = dict(state.DEFAULTS, revision=1, appearance='dark', accent_source='theme', dynamic_island=True, desktop_cards=True)
    def settings(**changes):
        current.update(changes); current['revision'] += 1
        state.atomic_json(state.config_path(), state.validate(current)); pump(.2)

    def tone(sink, suffix):
        samples = array.array('f', (.15 * math.sin(2 * math.pi * 440 * n / 16000) for n in range(16000 * 10)))
        if sys.byteorder != 'little': samples.byteswap()
        path = directory / ('known-pcm-' + suffix + '.raw'); path.write_bytes(samples.tobytes())
        return start('tone-' + suffix, ['/usr/bin/pacat', '--playback', '--raw', '--format=float32le', '--rate=16000', '--channels=1', '--device=' + sink, str(path)])

    try:
        config = configparser.ConfigParser(interpolation=None); config.read('/usr/share/dbus-1/services/org.xfce.Xfconf.service')
        daemon = shlex.split(config['D-BUS Service']['Exec']); assert len(daemon) == 1
        start('xfconf', daemon); pump(.3)
        start('xfwm', ['/usr/bin/xfwm4', '--compositor=off']); pump(.5)
        start('xsettings', ['/usr/bin/xfsettingsd', '--no-daemon']); pump(.3)
        profiles.apply('mac', appearance='dark', manage_compositor=False)
        assert desktop_appmenu.available(), 'Target GTK menu export package missing'
        desktop_appmenu.apply('mac', state.state_directory())
        pump(.4)
        state.atomic_json(state.config_path(), current)
        pulse_config = directory / 'pulse.pa'
        pulse_config.write_text('load-module module-native-protocol-unix socket=' + str(directory / 'pulse.sock')
            + ' auth-cookie=' + str(cookie) + '\n'
            'load-module module-null-sink sink_name=oguz_fixture_sink\n'
            'load-module module-null-source source_name=oguz_fixture_mic\n'
            'set-default-sink oguz_fixture_sink\nset-default-source oguz_fixture_mic\n')
        pulse = start('pulse', ['/usr/bin/pulseaudio', '--daemonize=no', '--exit-idle-time=-1', '--disable-shm=true',
                                '--use-pid-file=false', '-n', '--file=' + str(pulse_config)])
        until(lambda: (directory / 'pulse.sock').exists() and pulse.poll() is None, 'Private null-sink Pulse server did not start')
        until(lambda: bool(pactl('info', check=False)), 'Private Pulse socket did not accept connection')
        start('panel', ['/usr/bin/xfce4-panel', '--disable-wm-check']); pump(.8)
        start('background', ['/usr/bin/xfdesktop']); pump(.8)
        registrations.append(bus.register_object(player_path, info.interfaces[0], method,
            lambda _bus, _sender, _path, _iface, key: values.get(key), None))
        assert name_call('RequestName') == 1
        helper = start('media-probe', [str(probe)], pipe=True)
        until(lambda: any(row.get('title') == title and row.get('available') for row in events), 'Real MPRIS proxy did not load metadata')
        report['mpris_real_session_metadata'] = True
        command('audio-on'); assert outputs() == []  # Paused means NO capture, even with opt-in.
        native = start('mac-desktop', [str(desktop)])
        until(lambda: owned(native.pid, 'Müzik adası') is not None and owned(native.pid, 'Masaüstü kartları') is not None,
              'Production native island/card windows did not map')
        island = owned(native.pid, 'Müzik adası'); cards = owned(native.pid, 'Masaüstü kartları')
        point = root.translate_coords(island, 0, 0); geometry = island.get_geometry()
        island_centre = point.x + geometry.width / 2
        screen_centre = connection.screen().width_in_pixels / 2
        assert abs(island_centre - screen_centre) <= 2, (
            'Native island is not centered: x=%s width=%s centre=%s screen-width=%s' % (
                point.x, geometry.width, island_centre, connection.screen().width_in_pixels))
        assert point.y < 10 and geometry.height <= 30
        report['native_capsule_exact_monitor_centre'] = True
        # A REAL ordinary GTK MenuBar exported by the packaged module. This
        # is the path used by Thunar, not hand-written fake panel menu labels.
        fixture = Gtk.Window(title='TEST · gerçek GTK menü eylem hedefi'); fixture.set_default_size(530, 220); fixture.move(65, 140)
        content = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        bar = Gtk.MenuBar(); activations = []
        for caption in ('Dosya · CI', 'Düzenle · CI'):
            item = Gtk.MenuItem(label=caption); submenu = Gtk.Menu()
            action = Gtk.MenuItem(label='Gerçek eylemi çalıştır')
            action.connect('activate', lambda *_args: activations.append(True)); submenu.append(action)
            item.set_submenu(submenu); bar.append(item)
        content.pack_start(bar, False, False, 0)
        content.pack_start(Gtk.Label(label='Yalnız CI: gerçek GTK menüsü ve özel ses çıkışı testi'), True, True, 0)
        fixture.add(content); fixture.show_all(); fixture.present(); pump(.4)
        xid = GdkX11.X11Window.get_xid(fixture.get_window()); client = connection.create_resource_object('window', xid)
        client.set_input_focus(X.RevertToParent, X.CurrentTime); connection.sync()
        until(lambda: panel_bounds('_OGUZDOWS_APP_MENU_BOUNDS') is not None and panel_bounds('_OGUZDOWS_APP_MENU_BOUNDS')[4] == xid,
              'Real exported app menu did not appear in native panel')
        bounds = panel_bounds('_OGUZDOWS_APP_MENU_BOUNDS'); click(bounds[0] + 22, bounds[1] + bounds[3] // 2); key('Down'); key('Return')
        until(lambda: bool(activations), 'Panel menu did not invoke the REAL exported GAction')
        report['actual_panel_exported_gmenu_action'] = True
        emit(PlaybackStatus=GLib.Variant('s', 'Playing'))
        until(lambda: any(row.get('event') == 'audio' and row.get('ready') for row in events), 'Monitor stream not ready')
        monitor = source_index('oguz_fixture_sink.monitor'); microphone = source_index('oguz_fixture_mic')
        assert outputs() and all(row[1] == monitor and row[1] != microphone for row in outputs())
        assert len(outputs()) == 1  # The production UI's waveform default remains OFF.
        first_tone = tone('oguz_fixture_sink', 'one')
        until(lambda: any(row.get('event') == 'audio' and row.get('peak', 0) > .1 for row in events), 'Measured PCM never changed waveform')
        report['measured_pcm_on_output_monitor_not_default_microphone'] = True
        until(lambda: prop(island, '_OGUZDOWS_ISLAND_STATUS') is not None and prop(island, '_OGUZDOWS_ISLAND_STATUS')[0] == 1,
              'Native island did not follow actual playback')
        assert title in bytes(prop(island, '_OGUZDOWS_ISLAND_TRACK')).decode()
        fixture.hide(); pump(.25); screenshot('native-mac-island-cards-dark.png'); fixture.show_all(); fixture.present(); pump(.3)
        point = root.translate_coords(island, 0, 0); geometry = island.get_geometry()
        def control_bounds():
            raw = prop(island, '_OGUZDOWS_ISLAND_CONTROL_BOUNDS')
            values = list(map(int, raw)) if raw is not None else []
            return values if len(values) == 12 and all(values[index + 2] >= 10 and values[index + 3] >= 10
                                                        for index in range(0, 12, 4)) else None
        def tab_bounds():
            raw = prop(island, '_OGUZDOWS_ISLAND_TAB_BOUNDS')
            values = list(map(int, raw)) if raw is not None else []
            return values if len(values) == 16 and all(values[index + 2] >= 10 and values[index + 3] >= 10
                                                        for index in range(0, 16, 4)) else None
        def active_tab():
            raw = prop(island, '_OGUZDOWS_ISLAND_ACTIVE_TAB')
            return bytes(raw).decode('utf-8', 'replace') if raw is not None else None
        def popover_diagnostics():
            root_geometry = root.get_geometry()
            return {'root': [int(root_geometry.width), int(root_geometry.height)],
                    'island_origin': [int(point.x), int(point.y)],
                    'island_size': [int(geometry.width), int(geometry.height)],
                    'control_bounds': control_bounds()}
        # The dedicated native popup publishes its mapped, allocated button
        # bounds. They—not a newly-created X child—drive the real XTEST hit.
        click(point.x + geometry.width // 2, point.y + geometry.height // 2)
        deadline = time.monotonic() + 12
        controls = None
        while time.monotonic() < deadline:
            pump()
            controls = control_bounds()
            if controls is not None: break
        if controls is None:
            raise AssertionError('Native media popover did not publish allocated controls · diagnostics='
                                 + json.dumps(popover_diagnostics(), ensure_ascii=False))
        # Keep the established real MPRIS hit first. Stack pages transition
        # asynchronously, so control and tab interactions are each verified in
        # the page state in which a user would first encounter them.
        next_x, next_y = controls[8] + controls[10] // 2, controls[9] + controls[11] // 2
        root_geometry = root.get_geometry()
        assert 0 <= next_x < root_geometry.width and 0 <= next_y < root_geometry.height
        report['native_popover_control_bounds'] = controls
        report['native_popover_diagnostics'] = popover_diagnostics()
        report['native_popover_next_click'] = {'point': [next_x, next_y], 'root_child': click(next_x, next_y),
                                               'controls_after_xtest_click': control_bounds()}
        until(lambda: 'Next' in calls, 'Actual native popover Next did not reach the MPRIS service · diagnostics='
              + json.dumps(report['native_popover_diagnostics'], ensure_ascii=False) + ' · click='
              + json.dumps(report['native_popover_next_click'], ensure_ascii=False))
        screenshot('native-mac-island-controls-dark.png')
        report['actual_native_popover_mpris_next'] = True
        tabs = None; deadline = time.monotonic() + 12
        while time.monotonic() < deadline:
            pump(); tabs = tab_bounds()
            if tabs is not None and active_tab() == 'player': break
        if tabs is None or active_tab() != 'player':
            raise AssertionError('Native popover did not publish clickable tab allocations · diagnostics='
                                 + json.dumps(popover_diagnostics(), ensure_ascii=False) + ' · active=' + repr(active_tab()))
        for index, tab_name in enumerate(('player', 'system', 'focus', 'share')):
            tab_x, tab_y = tabs[index * 4] + tabs[index * 4 + 2] // 2, tabs[index * 4 + 1] + tabs[index * 4 + 3] // 2
            click(tab_x, tab_y)
            until(lambda: active_tab() == tab_name, 'Island tab did not activate ' + tab_name)
        report['native_popup_tabs_clickable'] = True
        # Escape closes the dedicated popup independently of the capsule
        # toggle; the bounded keyboard grab covers popup-menu focus policies.
        key('Escape')
        until(lambda: control_bounds() is None, 'Escape did not dismiss the native island popup')
        report['native_popup_escape_dismissal'] = True
        command('Previous'); until(lambda: 'Previous' in calls, 'Previous action was not delivered')
        emit(CanControl=GLib.Variant('b', False)); before = len(calls); command('Next'); command('PlayPause')
        assert len(calls) == before; report['mpris_capabilities_reject_unsupported_actions'] = True
        emit(CanControl=GLib.Variant('b', True)); command('PlayPause')
        until(lambda: outputs() == [], 'Pause left an audio capture stream alive')
        report['pause_disconnects_capture'] = True
        stop(first_tone); events.clear(); command('PlayPause')
        until(lambda: bool(outputs()), 'Resume did not reconnect monitor')
        until(lambda: any(row.get('event') == 'audio' and row.get('ready') and row.get('peak') == 0 for row in events), 'Silence did not remain exactly zero')
        report['silence_is_zero_not_decorative_wave'] = True
        pactl('load-module', 'module-null-sink', 'sink_name=oguz_fixture_sink2'); pactl('set-default-sink', 'oguz_fixture_sink2')
        second_monitor = source_index('oguz_fixture_sink2.monitor')
        until(lambda: bool(outputs()) and all(row[1] == second_monitor for row in outputs()), 'Output-device change kept an old monitor stream')
        events.clear(); tone('oguz_fixture_sink2', 'two')
        until(lambda: any(row.get('peak', 0) > .1 for row in events), 'New output monitor did not measure PCM')
        report['default_output_switch_rebinds_monitor'] = True
        command('audio-off'); until(lambda: outputs() == [], 'Explicit opt-out left capture alive')
        # Focus fullscreen real window: island yields and does not block video.
        fixture.present(); fixture.fullscreen(); pump(.3)
        until(lambda: island.get_attributes().map_state != X.IsViewable, 'Island did not yield to fullscreen')
        fixture.unfullscreen(); pump(.3)
        until(lambda: island.get_attributes().map_state == X.IsViewable, 'Island did not return after fullscreen')
        report['fullscreen_yields_and_restores'] = True
        stacking = list(map(int, prop(root, '_NET_CLIENT_LIST_STACKING')))
        assert stacking.index(cards.id) < stacking.index(xid); report['cards_below_real_application'] = True
        # Appearance is live; reduced motion never opens production sampling.
        settings(appearance='light', motion='reduced', island_waveform=True)
        pump(.3); assert outputs() == []
        report['production_reduced_motion_never_samples'] = True
        fixture.hide(); pump(.2); screenshot('native-mac-island-cards-light.png')
        settings(dynamic_island=False); assert native.poll() is None
        until(lambda: island.get_attributes().map_state != X.IsViewable, 'Optional island switch did not apply live')
        settings(desktop_cards=False); until(lambda: native.poll() == 0, 'Disabled worker did not exit')
        # Restore/profile lifecycle and pending DBus teardown; never kill an
        # unrelated player/session or rewrite user settings outside this home.
        settings(dynamic_island=True, desktop_cards=True)
        native2 = start('mac-desktop-restore', [str(desktop)])
        until(lambda: owned(native2.pid, 'Müzik adası') is not None, 'Worker did not re-enable')
        state.atomic_json(state.state_directory() / 'xfce-applied.json', {'revision': current['revision'], 'restored': True})
        until(lambda: native2.poll() == 0, 'Restore receipt did not stop worker')
        settings(); native3 = start('mac-desktop-profile', [str(desktop)])
        until(lambda: owned(native3.pid, 'Müzik adası') is not None, 'New revision did not honor re-enable')
        profiles.atomic_text(profiles.state_directory() / 'selected', 'windows11\n')
        until(lambda: native3.poll() == 0, 'Leaving Mac profile did not stop worker')
        report['live_disable_restore_profile_and_reenable'] = True
        for _ in range(3): name_call('ReleaseName'); name_call('RequestName'); pump(.05)
        until(lambda: any(row.get('event') == 'media' and row.get('available') for row in events), 'MPRIS owner replacement did not recover')
        name_call('ReleaseName'); until(lambda: events[-1].get('event') == 'media' and not events[-1].get('available'), 'Vanished player remained available')
        command('quit'); helper.wait(timeout=6); assert helper.returncode == 0
        report['player_owner_replacement_and_async_teardown'] = True
    except Exception:
        screenshot('native-mac-island-failure.png')
        detail = traceback.format_exc()[-6000:].replace('%', '%25').replace('\n', '%0A')
        print('::error title=Mac desktop smoke assertion::' + detail, flush=True)
        for path in directory.glob('*.log'):
            print('::error title=Mac desktop ' + path.stem + '::' + path.read_text(errors='replace')[-1800:].replace('%', '%25').replace('\n', '%0A'), flush=True)
        raise
    finally:
        if fixture is not None: fixture.destroy()
        for number in registrations: bus.unregister_object(number)
        for process in reversed(processes): stop(process)
        connection.close()
        (directory / 'native-mac-desktop.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
    print('::notice title=Native island cards MPRIS output-monitor acceptance::' + json.dumps(report, ensure_ascii=False).replace('%', '%25'), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--desktop', type=Path, required=True); parser.add_argument('--probe', type=Path, required=True)
    parser.add_argument('--output', type=Path); parser.add_argument('--child', type=Path)
    args = parser.parse_args()
    if os.environ.get('CI') != 'true': parser.error('Yalnız CI / özel Xvfb ekranı.')
    if args.child: child(args.child, args.desktop.resolve(), args.probe.resolve()); return
    if args.output is None or not os.environ.get('XAUTHORITY'): parser.error('--output ve özel Xvfb Xauthority gerekli.')
    output = args.output.resolve(); output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='oguzdows-island-ci-') as temporary:
        directory = Path(temporary); home = directory / 'home'; shutil.copytree(ROOT / 'system/etc/skel', home)
        (directory / 'runtime').mkdir(mode=0o700); authority = directory / 'Xauthority'
        shutil.copy2(os.environ['XAUTHORITY'], authority); authority.chmod(0o600)
        env = {key: value for key, value in os.environ.items() if key not in ('DBUS_SESSION_BUS_ADDRESS', 'PULSE_SERVER')}
        env.update(HOME=str(home), XDG_CONFIG_HOME=str(home / '.config'), XDG_STATE_HOME=str(home / '.local/state'),
                   XDG_DATA_HOME=str(home / '.local/share'), XDG_CACHE_HOME=str(home / '.cache'), XDG_RUNTIME_DIR=str(directory / 'runtime'),
                   XAUTHORITY=str(authority), XDG_CURRENT_DESKTOP='XFCE', XDG_SESSION_TYPE='x11', GSETTINGS_BACKEND='memory', NO_AT_BRIDGE='1',
                   LIBGL_ALWAYS_SOFTWARE='1')
        command = ['/usr/bin/dbus-run-session', '--', sys.executable, str(Path(__file__).resolve()), '--child', str(directory),
                   '--desktop', str(args.desktop.resolve()), '--probe', str(args.probe.resolve())]
        if os.getuid() == 0:
            for path in [directory, *directory.rglob('*')]: os.chown(path, 65534, 65534, follow_symlinks=False)
            command = ['/usr/bin/setpriv', '--reuid=65534', '--regid=65534', '--clear-groups', *command]
        try:
            completed = subprocess.run(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                       text=True, errors='replace', timeout=150)
            if completed.stdout: print(completed.stdout, end='', flush=True)
            completed.check_returncode()
        except subprocess.TimeoutExpired as error:
            captured = (error.stdout or '')[-6000:]
            if isinstance(captured, bytes): captured = captured.decode('utf-8', 'replace')
            print('::error title=Mac desktop child timeout::' + captured.replace('%', '%25').replace('\n', '%0A'), flush=True)
            raise
        finally:
            for path in directory.iterdir():
                if path.is_file() and path.suffix in ('.log', '.json', '.png'): shutil.copy2(path, output / path.name)


if __name__ == '__main__':
    main()
