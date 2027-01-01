"""Native desktop policy / migration tests, NOT physical sound/GPU evidence."""
import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from support import ROOT
import aero
import desktop_preferences as preferences
import desktop_appmenu
import desktop_runtime as runtime
import desktop_state as state
import mac_desktop
import profiles
from resource_policy import policy


class MacDesktopPreferences(unittest.TestCase):
    def test_exact_legacy_shape_migrates_read_only_and_enables_nothing(self):
        old = {key: value for key, value in state.DEFAULTS.items() if key in state.LEGACY_KEYS}
        old.update(schema=1, revision=41, accent='#AABBCC', motion='reduced', appearance='dark')
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / 'desktop.json'; path.write_text(json.dumps(old))
            before = path.read_bytes(); result = state.load(path)
            self.assertEqual(result['schema'], 2); self.assertEqual(result['revision'], 41)
            self.assertEqual(result['motion'], 'reduced'); self.assertEqual(result['accent'], '#aabbcc')
            self.assertTrue(all(result[key] is False for key in state.MAC_OPTIONS))
            self.assertEqual(path.read_bytes(), before)
            for change in ({'dynamic_island': True}, {'schema': True}, {'schema': 0}, {'feedback': 'yes'}):
                path.write_text(json.dumps({**old, **change}))
                with self.subTest(change=change), self.assertRaises(ValueError): state.load(path)

    def test_new_flags_are_strict_booleans_and_require_current_complete_schema(self):
        for key in state.MAC_OPTIONS:
            for invalid in (0, 1, 'true', None, [], {}):
                with self.subTest(key=key, invalid=invalid), self.assertRaises(ValueError):
                    state.merged(state.DEFAULTS, {key: invalid})
            self.assertTrue(state.merged(state.DEFAULTS, {key: True})[key])
        with self.assertRaises(ValueError): state.validate({**state.DEFAULTS, 'schema': 1})
        partial = dict(state.DEFAULTS); del partial['island_waveform']
        with self.assertRaises(ValueError): state.validate(partial)

    def test_native_worker_requires_xfce_x11_mac_opt_in_and_respects_restore_receipt(self):
        with tempfile.TemporaryDirectory() as temporary, patch.dict(os.environ,
                {'XDG_CURRENT_DESKTOP': 'XFCE', 'XDG_SESSION_TYPE': 'x11', 'DISPLAY': ':97'}), \
                patch.object(profiles, 'selection', return_value=('mac', 'dark')):
            directory = Path(temporary); prefs = dict(state.DEFAULTS, dynamic_island=True, revision=8)
            self.assertTrue(mac_desktop.wanted(prefs, directory))
            self.assertFalse(mac_desktop.wanted(state.DEFAULTS, directory))
            state.atomic_json(directory / 'xfce-applied.json', {'revision': 8, 'restored': True})
            self.assertFalse(mac_desktop.wanted(prefs, directory))
            self.assertTrue(mac_desktop.wanted(dict(prefs, revision=9), directory))
            for desktop in ('GNOME:XFCE', 'KDE:XFCE'):
                with patch.dict(os.environ, {'XDG_CURRENT_DESKTOP': desktop}):
                    self.assertFalse(mac_desktop.wanted(prefs, directory))
            with patch.object(profiles, 'selection', return_value=('windows11', 'dark')):
                self.assertFalse(mac_desktop.wanted(prefs, directory))
            with patch.dict(os.environ, {'XDG_SESSION_TYPE': 'wayland'}):
                self.assertFalse(mac_desktop.wanted(prefs, directory))

    def test_native_lifecycle_never_spawns_as_root_or_in_other_shell(self):
        for desktop, uid in (('XFCE', 0), ('GNOME', 1000), ('KDE', 0)):
            with patch.dict(os.environ, {'XDG_CURRENT_DESKTOP': desktop, 'DISPLAY': ':97', 'XDG_SESSION_TYPE': 'x11'}), \
                    patch.object(mac_desktop.os, 'getuid', return_value=uid), patch.object(mac_desktop, 'wanted') as wanted:
                self.assertFalse(mac_desktop.ensure(state.DEFAULTS)); wanted.assert_not_called()

    def test_failed_commit_never_notifies_optional_native_worker(self):
        with tempfile.TemporaryDirectory() as temporary, patch.dict(os.environ,
                {'XDG_CONFIG_HOME': temporary + '/config', 'XDG_STATE_HOME': temporary + '/state'}), \
                patch.object(runtime, 'normal_session'), patch.object(runtime, 'installation_busy', return_value=False), \
                patch.object(runtime, 'current', return_value='xfce'), \
                patch.object(preferences, 'apply_current', return_value={'message': 'fixture'}), \
                patch.object(preferences, 'wallpaper_accent', return_value='#123456'), \
                patch.object(mac_desktop, 'ensure') as notify:
            original = dict(state.DEFAULTS, accent_source='theme')
            state.atomic_json(state.config_path(), original)
            atomic = state.atomic_json
            def fail(path, value):
                if path == state.config_path() and value.get('revision') == 1: raise OSError('disk full')
                return atomic(path, value)
            with patch.object(state, 'atomic_json', side_effect=fail), self.assertRaises(OSError):
                preferences.update_and_apply({'dynamic_island': True}, policy(8388608))
            notify.assert_not_called(); self.assertEqual(state.load(), original)


class AppMenuModuleTests(unittest.TestCase):
    class Backend:
        name = 'gtk-appmenu'
        keys = {'modules'}
        validate = desktop_appmenu.Settings.validate

        def __init__(self, value):
            self.value = value

        def read(self, key):
            self.validate(key, None)
            return self.value

        def write(self, key, value):
            self.validate(key, value)
            self.value = value

    def test_appending_preserves_personal_modules_and_undo_restores_exact_value(self):
        backend = self.Backend('gail:personal-module')
        with tempfile.TemporaryDirectory() as temporary, patch.object(desktop_appmenu, 'normal_user', return_value=True), \
                patch.object(desktop_appmenu, 'available', return_value=True), patch.object(desktop_appmenu, 'Settings', return_value=backend):
            directory = Path(temporary); undo = []
            desktop_appmenu.apply('mac', directory, undo=undo)
            self.assertEqual(backend.value, 'gail:personal-module:appmenu-gtk-module')
            desktop_appmenu.apply('mac', directory)
            self.assertEqual(backend.value.count('appmenu-gtk-module'), 1)
            undo[0](); self.assertEqual(backend.value, 'gail:personal-module')
            self.assertEqual(state.read_json(directory / 'gtk-appmenu-settings.json'), {})

    def test_mode_switch_and_restore_preserve_preexisting_module_and_external_edits(self):
        for original in (None, 'personal:appmenu-gtk-module', 'personal'):
            backend = self.Backend(original)
            with self.subTest(original=original), tempfile.TemporaryDirectory() as temporary, \
                    patch.object(desktop_appmenu, 'normal_user', return_value=True), patch.object(desktop_appmenu, 'available', return_value=True), \
                    patch.object(desktop_appmenu, 'Settings', return_value=backend):
                directory = Path(temporary)
                desktop_appmenu.apply('mac', directory); desktop_appmenu.apply('windows11', directory)
                self.assertEqual(backend.value, original)
                desktop_appmenu.apply('mac', directory); backend.value += ':external-new-module'
                external = backend.value; desktop_appmenu.apply('gnome', directory)
                self.assertEqual(backend.value, external)
                self.assertEqual(desktop_appmenu.restore(directory), ['modules'])
                self.assertEqual(backend.value, external)

    def test_missing_package_and_root_never_write_runner_settings(self):
        with tempfile.TemporaryDirectory() as temporary, patch.object(desktop_appmenu, 'normal_user', return_value=True), \
                patch.object(desktop_appmenu, 'available', return_value=False), patch.object(desktop_appmenu.Settings, 'write') as write:
            self.assertTrue(desktop_appmenu.apply('mac', Path(temporary))); write.assert_not_called()
        with patch.object(desktop_appmenu, 'normal_user', return_value=False), patch.object(desktop_appmenu, 'Settings') as factory:
            self.assertEqual(desktop_appmenu.apply('mac', Path('/not-a-test-target')), []); factory.assert_not_called()

    def test_backend_rejects_control_data_and_never_has_hide_menubar_keys(self):
        backend = self.Backend(None)
        for bad in ('module\nnext', 'x' * 4097, [], True):
            with self.subTest(bad=bad), self.assertRaises(ValueError): backend.validate('modules', bad)
        with self.assertRaises(ValueError): backend.validate('ShellShowsMenubar', True)
        source = (ROOT / 'system/usr/lib/oguzdows/desktop_appmenu.py').read_text()
        self.assertNotIn("'/Gtk/ShellShowsMenubar'", source)
        self.assertNotIn("'/Gtk/ShellShowsAppMenu'", source)


class DockPlanTests(unittest.TestCase):
    def test_dock_pull_requires_mac_opt_in_aero_gpu_budget_and_picom12(self):
        prefs = dict(state.DEFAULTS, effects='aero', dock_minimize=True)
        good = {'major': 12, 'accelerated': True}
        for change, resources, capability, profile, expected in (
            ({}, policy(8388608), good, 'mac', 'dock.conf'),
            ({'blur': True}, policy(8388608), good, 'mac', 'dock-blur.conf'),
            ({'motion': 'spring', 'snap_animation': True}, policy(8388608), good, 'mac', 'dock-snap.conf'),
            ({'motion': 'spring', 'snap_animation': True, 'blur': True}, policy(8388608), good, 'mac', 'dock-blur-snap.conf'),
            ({'motion': 'reduced'}, policy(8388608), good, 'mac', 'still.conf'),
            ({}, policy(2097152), good, 'mac', 'picom.conf'),
            ({'effects': 'off'}, policy(8388608), good, 'mac', 'picom.conf'),
            ({}, policy(8388608), {'major': 11, 'accelerated': True}, 'mac', 'picom.conf'),
            ({}, policy(8388608), {'major': 12, 'accelerated': False}, 'mac', 'picom.conf'),
            ({}, policy(8388608), good, 'windows11', 'picom.conf')):
            with self.subTest(change=change, profile=profile, expected=expected):
                result = aero.plan({**prefs, **change}, resources, capability, profile=profile)
                self.assertEqual(result['config'].name, expected)
                self.assertEqual(result['dock_configured'], expected.startswith('dock'))
                self.assertIn(result['config'], aero.CONFIGS)

    def test_fixed_dock_recipes_have_distinct_hide_show_and_keep_exclusions(self):
        for name in ('dock', 'dock-blur', 'dock-snap', 'dock-blur-snap'):
            source = (ROOT / 'system/usr/share/oguzdows/compositor' / (name + '.conf')).read_text()
            self.assertIn('triggers = [ "hide" ]', source); self.assertIn('triggers = [ "show" ]', source)
            self.assertNotIn('"open", "show"', source); self.assertNotIn('"close", "hide"', source)
            self.assertIn('window-monitor-x', source); self.assertIn('window-monitor-y', source)
            self.assertIn('window-monitor-height - 42', source)
            self.assertIn("window_type = 'dock'\"; shadow = false; fade = false", source)
            self.assertEqual('triggers = [ "geometry" ]' in source, 'snap' in name)


class NativeIslandContracts(unittest.TestCase):
    def test_utf8_locale_is_initialized_before_headless_version_and_media_json(self):
        desktop = (ROOT / 'native/mac-desktop.c').read_text().split('int main(', 1)[1]
        self.assertLess(desktop.index('setlocale(LC_ALL'), desktop.index('--version'))
        probe = (ROOT / 'tests/native-mac-media.c').read_text().split('int main(', 1)[1]
        self.assertLess(probe.index('setlocale(LC_ALL'), probe.index('g_main_loop_run'))

    def test_audio_is_measured_output_only_with_explicit_playback_motion_and_resource_gate(self):
        audio = (ROOT / 'native/mac-audio.c').read_text(); desktop = (ROOT / 'native/mac-desktop.c').read_text()
        for value in ('info->monitor_source_name', 'PA_CONTEXT_NOAUTOSPAWN', 'PA_STREAM_DONT_MOVE',
                      'pa_stream_peek', 'pa_operation_cancel', 'isfinite', 'og_audio_rms'):
            self.assertIn(value, audio)
        for forbidden in ('default_source_name', 'get_source_info', 'g_timeout_add', 'rand(', 'sin(', 'fopen(', 'g_file_set_contents'):
            self.assertNotIn(forbidden, audio)
        self.assertIn('desktop->waveform_option && desktop->motion', desktop)
        self.assertIn('og_ui_motion_enabled() && state->playing', desktop)
        self.assertIn('g_file_monitor_cancel', desktop)
        self.assertIn('transaction_busy()', desktop)
        self.assertIn('g_application_quit', desktop)
        self.assertIn('GDK_WINDOW_TYPE_HINT_DESKTOP', desktop)
        self.assertIn('wnck_window_is_fullscreen', desktop)
        # The dedicated native popup reports actual root-space hit areas only
        # after GTK has allocated the child buttons.
        self.assertIn('gtk_widget_get_window(desktop->popover)', desktop)
        self.assertIn('gtk_widget_translate_coordinates(buttons[i], desktop->popover, 0, 0, &x, &y)', desktop)
        self.assertIn('gtk_widget_translate_coordinates(tab, desktop->popover, 0, 0, &x, &y)', desktop)
        self.assertIn('gdk_window_get_origin(native, &root_x, &root_y)', desktop)
        self.assertNotIn('allocation_offset(', desktop)
        self.assertIn('g_idle_add(publish_controls_later', desktop)
        self.assertIn('_OGUZDOWS_ISLAND_TAB_BOUNDS', desktop)
        self.assertIn('_OGUZDOWS_ISLAND_ACTIVE_TAB', desktop)
        self.assertIn('notify::visible-child-name', desktop)
        self.assertIn('"size-allocate", G_CALLBACK(controls_allocated)', desktop)
        self.assertIn('"unmap", G_CALLBACK(controls_unmapped)', desktop)
        self.assertIn('gtk_widget_show_all(desktop->popover)', desktop)
        self.assertIn('gtk_window_new(GTK_WINDOW_POPUP)', desktop)
        self.assertIn('GDK_WINDOW_TYPE_HINT_POPUP_MENU', desktop)
        self.assertIn('GDK_KEY_Escape', desktop)
        self.assertIn('gdk_seat_grab(seat, surface, GDK_SEAT_CAPABILITY_KEYBOARD', desktop)
        self.assertIn('gdk_seat_ungrab(seat)', desktop)
        self.assertIn('"focus-out-event", G_CALLBACK(popover_focus_out)', desktop)
        self.assertIn('position_popover(desktop)', desktop)
        smoke = (ROOT / 'tests/smoke-mac-desktop.py').read_text()
        self.assertIn('dedicated native popup', smoke)
        self.assertIn("controls[8] + controls[10] // 2", smoke)
        self.assertNotIn('Native media popover did not map an actionable X surface', smoke)
        self.assertNotIn('weather', (ROOT / 'native/mac-media.c').read_text())

    def test_mpris_and_menus_are_real_event_driven_and_bounded(self):
        media = (ROOT / 'native/mac-media.c').read_text(); menu = (ROOT / 'native/mac-appmenu.c').read_text()
        for marker in ('MAX_PLAYERS 16', 'NameOwnerChanged', 'g-properties-changed', 'g_cancellable_cancel',
                       'G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START', 'g_signal_handlers_disconnect_by_data'):
            self.assertIn(marker, media)
        self.assertNotIn('g_timeout_add', media)
        for marker in ('g_dbus_menu_model_get', 'g_dbus_action_group_get', 'g_dbus_is_unique_name',
                       '_GTK_MENUBAR_OBJECT_PATH', 'count > 16', 'gdk_window_remove_filter'):
            self.assertIn(marker, menu)
        for source in (media, menu):
            for forbidden in ('system(', 'popen(', 'https://', 'eval('): self.assertNotIn(forbidden, source)

    def test_all_target_build_paths_and_packages_include_new_worker(self):
        for name in ('hooks/0280-native-store.hook.chroot', 'raspberrypi/stage/00-desktop/files/configure-system.sh',
                     '.github/workflows/desktop.yml', '.github/workflows/portable.yml', 'scripts/smoke-portable.sh'):
            self.assertIn('mac-desktop', (ROOT / name).read_text(), name)
        self.assertIn('libpulse-dev', (ROOT / 'packages/common.list').read_text())
        self.assertIn('native/mac-appmenu.c', (ROOT / 'scripts/build-panel.sh').read_text())
        build = (ROOT / 'scripts/build-desktop.sh').read_text()
        self.assertIn('libpulse-mainloop-glib', build); self.assertIn('native/mac-audio.c', build)
        self.assertFalse(list((ROOT / 'system').rglob('oguzdows-mac-desktop-native')))


class MacIslandProductSurfaceTests(unittest.TestCase):
    def test_island_extends_real_local_desktop_state_without_remote_or_capture_shortcuts(self):
        desktop = (ROOT / 'native/mac-desktop.c').read_text()
        for marker in ('XkbGetIndicatorState', 'cpu_percent', 'ALTILI ODAK SAYACI',
                       'timer_names[] = {"1 dk", "5 dk", "10 dk", "25 dk", "45 dk", "60 dk"}',
                       'bridge-island.json', 'screenshot-launch.json', 'Aktarımları yönet', 'GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN',
                       'oguzdows-caps-hud', 'oguzdows-screenshot-hud', 'screenshot-thumbnail', 'refresh_huds',
                       'gtk_stack_add_titled', '"Oynatıcı"', '"Sistem"', '"Odak"', '"Paylaş"',
                       'gdk_display_beep', 'Caps Lock açıldı', 'Caps Lock kapandı', '"Kapat"', 'GDK_KEY_Escape'):
            self.assertIn(marker, desktop)
        self.assertNotIn('g_strdup_printf("CPU %u%%", cpu); gtk_label_set_text(GTK_LABEL(desktop->island_mode)', desktop)
        self.assertIn('g_timeout_add_seconds(1, update_status, desktop)', desktop)
        self.assertIn('g_source_remove(desktop->status_timer)', desktop)
        self.assertNotIn('https://', desktop)
        self.assertNotIn('default_source_name', desktop)
        css = (ROOT / 'system/usr/share/oguzdows/ui/mac-desktop.css').read_text()
        for marker in ('caps-on', 'island-shot', 'island-timer.timer-running', 'island-bridge'):
            self.assertIn(marker, css)

    def test_screenshot_and_bridge_receipts_are_private_bounded_aggregate_state(self):
        screenshot = (ROOT / 'system/usr/lib/oguzdows/screenshot.py').read_text()
        bridge = (ROOT / 'system/usr/lib/oguzdows/bridge.py').read_text()
        self.assertIn('atomic_json', screenshot)
        self.assertIn("'screenshot-launch.json'", screenshot)
        self.assertIn('not a claim that a capture was saved', screenshot)
        self.assertIn('publish_island_status', bridge)
        self.assertIn('bridge-island.json', bridge)
        self.assertIn('never receives file names, addresses, PINs, destinations', bridge)
        self.assertIn("'active': min(8, len(active))", bridge)

    def test_mac_identity_compact_dock_and_human_facing_launchers_are_original(self):
        values = {key: value for _channel, key, _kind, value in profiles.settings('mac')}
        self.assertEqual(values['/plugins/plugin-1/button-icon'], 'oguzdows-start')
        self.assertEqual(values['/panels/panel-90/size'], '62')
        self.assertEqual(values['/panels/panel-90/icon-size'], '32')
        tasks = (ROOT / 'native/tasks.c').read_text()
        self.assertIn('oguzdows-rifki.desktop', tasks)
        self.assertIn('downloads_drawer', tasks)
        self.assertIn('İndirilenler çekmecesi', tasks)
        self.assertIn('watch_downloads', tasks)
        self.assertIn('download_bounce', tasks)
        self.assertIn('G_FILE_MONITOR_EVENT_MOVED_IN', tasks)
        self.assertIn('36.0', tasks)
        self.assertIn('1.18', tasks)
        welcome = (ROOT / 'system/usr/share/applications/oguzdows-welcome.desktop').read_text()
        browser = (ROOT / 'system/usr/share/applications/oguzdows-browser.desktop').read_text()
        self.assertIn('Name=OğuzDows Karşılayıcı', welcome)
        self.assertIn('Name=Firefox', browser)
        menu = (ROOT / 'native/mac-menu.c').read_text()
        for marker in ('human_app_name', 'Firefox', 'OğuzDows Rehber', 'welcome.py', 'org.oguzdows.rehber'):
            self.assertIn(marker, menu)
        self.assertNotIn('firefox-esr.desktop', (ROOT / 'system/etc/skel/.config/xfce4/panel/whiskermenu-1.rc').read_text())


if __name__ == '__main__':
    unittest.main()
