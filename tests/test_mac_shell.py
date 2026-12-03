"""Mac-style integration contracts; real GTK/Xfce is tested by CI smokes.

No WacOS binaries/source, physical Pi, compositor or performance claim here.
"""
from __future__ import annotations

import copy
from pathlib import Path
import tempfile
import unittest
from types import SimpleNamespace

from support import ROOT, load
from xfconf_fixture import Xfconf

profiles = load('mac_shell_profiles', 'system/usr/lib/oguzdows/profiles.py')
shortcuts = load('mac_shell_shortcuts', 'system/usr/lib/oguzdows/desktop_shortcuts.py')


class MacLayoutTests(unittest.TestCase):
    def test_real_top_strip_modules_and_two_independent_roles_are_mac_only(self):
        for profile in profiles.PROFILES:
            values = {(channel, key): value for channel, key, _kind, value in profiles.settings(profile)}
            for plugin, role in (('97', 'active'), ('98', 'controls')):
                self.assertEqual(values['xfce4-panel', '/plugins/plugin-' + plugin],
                                 'oguzdows-mac-menu' if profile == 'mac' else None)
                self.assertEqual(values['xfce4-panel', '/plugins/plugin-' + plugin + '/role'],
                                 role if profile == 'mac' else None)
                self.assertEqual(plugin in values['xfce4-panel', '/panels/panel-1/plugin-ids'], profile == 'mac')
            if profile == 'mac':
                self.assertEqual(values['xfce4-panel', '/panels'], ['1', '90'])
                self.assertEqual(values['xfce4-panel', '/panels/panel-1/enter-opacity'], '100')
                self.assertEqual(values['xfwm4', '/general/use_compositing'], 'false')

    def test_new_plugin_collision_is_rejected_even_with_legacy_owned_marker(self):
        for marker in (False, True):
            for collision in ('97', '98'):
                with self.subTest(marker=marker, slot=collision), tempfile.TemporaryDirectory() as temporary:
                    directory = Path(temporary)
                    if marker: (directory / 'layout-v2').write_text('owned\n')
                    backend = Xfconf(profiles.settings('oguzdows'))
                    backend.values['xfce4-panel', '/plugins/plugin-' + collision] = 'personal-notes'
                    backend.values['xfce4-panel', '/panels/panel-1/plugin-ids'].insert(1, collision)
                    before = copy.deepcopy(backend.values)
                    with self.assertRaisesRegex(ValueError, '97–98'):
                        profiles.apply('mac', directory, backend)
                    self.assertEqual(backend.values, before)
                    self.assertFalse((directory / 'before-first-change.json').exists())

    def test_classic_and_windows_styles_preserve_foreign_new_slots(self):
        for profile in ('xfce', 'windows11', 'gnome'):
            with self.subTest(profile=profile), tempfile.TemporaryDirectory() as temporary:
                backend = Xfconf(profiles.settings('oguzdows'))
                backend.values['xfce4-panel', '/plugins/plugin-98'] = 'personal-clock'
                backend.values['xfce4-panel', '/panels/panel-1/plugin-ids'].insert(1, '98')
                profiles.apply(profile, Path(temporary), backend)
                self.assertIn('98', backend.values['xfce4-panel', '/panels/panel-1/plugin-ids'])
                self.assertEqual(backend.values['xfce4-panel', '/plugins/plugin-98'], 'personal-clock')

    def test_upgrade_reapply_switch_and_restore_are_typed_and_reversible(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary); backend = Xfconf(profiles.settings('oguzdows'))
            original = copy.deepcopy(backend.values)
            (directory / 'layout-v2').write_text('owned\n')  # valid pre-upgrade ownership
            profiles.apply('mac', directory, backend)
            self.assertEqual((directory / 'mac-shell-v1').read_text(), 'owned\n')
            after = copy.deepcopy(backend.values)
            profiles.apply('mac', directory, backend)
            self.assertEqual(backend.values, after)
            profiles.apply('windows11', directory, backend)
            self.assertFalse((directory / 'mac-shell-v1').exists())
            self.assertNotIn(('xfce4-panel', '/plugins/plugin-97'), backend.values)
            profiles.apply('mac', directory, backend)
            profiles.restore(directory, backend)
            self.assertEqual(backend.values, original)
            self.assertFalse((directory / 'mac-shell-v1').exists())

    def test_failure_at_final_panel_array_rolls_back_new_roles_and_marker(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary); backend = Xfconf(profiles.settings('oguzdows'))
            before = copy.deepcopy(backend.values)
            def run(argv):
                if argv[4] == '/panels' and '-s' in argv and '90' in argv:
                    return SimpleNamespace(returncode=1)
                return backend(argv)
            with self.assertRaises(RuntimeError): profiles.apply('mac', directory, run)
            self.assertEqual(backend.values, before)
            self.assertFalse((directory / 'mac-shell-v1').exists())


class MacNativeContracts(unittest.TestCase):
    def test_no_foreign_source_assets_hooks_or_network_search_are_bundled(self):
        for name in ('mac-shell.c', 'mac-menu.c'):
            source = (ROOT / 'native' / name).read_text()
            self.assertIn('SPDX-License-Identifier: GPL-3.0-or-later', source)
            for forbidden in ('system(', 'popen(', 'ShellExecute', 'DirectComposition', 'https://', 'eval(', 'clipboard_get'):
                self.assertNotIn(forbidden, source)
        shell = (ROOT / 'native/mac-shell.c').read_text()
        for marker in ('g_app_info_get_all', 'g_app_info_should_show', '4096', 'surface->shown < 24',
                       'gtk_entry_set_max_length', 'G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START',
                       'g_cancellable_cancel', 'g_subprocess_force_exit', 'gtk_widget_set_sensitive(surface->volume, FALSE)'):
            self.assertIn(marker, shell)
        menu = (ROOT / 'native/mac-menu.c').read_text()
        self.assertIn('wnck_action_menu_new', menu)
        self.assertIn('active-window-changed', menu)
        self.assertNotIn('g_timeout_add', menu)
        self.assertFalse(list((ROOT / 'system').rglob('*.exe')))
        self.assertFalse(list((ROOT / 'system').rglob('*.dll')))

    def test_dock_places_only_open_and_never_delete_or_force_compositing(self):
        source = (ROOT / 'native/tasks.c').read_text()
        for marker in ('G_USER_DIRECTORY_DOWNLOAD', 'g_filename_to_uri', 'trash:///', 'g_app_info_launch_default_for_uri_async',
                       'area.width - 24', 'oguzdows-solid-dock', 'notify::gtk-enable-animations'):
            self.assertIn(marker, source)
        for forbidden in ('g_file_delete', 'g_file_trash', 'g_mkdir', 'gtk_widget_set_opacity'):
            # Existing pins-monitor setup creates its private config directory,
            # not Downloads; it is unrelated to the dock-place helper.
            place = source[source.index('static void add_place('):source.index('static gchar *window_id(')]
            self.assertNotIn(forbidden, place)

    def test_shortcuts_are_missing_only_and_do_not_overwrite_custom_search(self):
        values = {'<Super>space': 'personal-launcher --private', '<Super>comma': '/usr/local/bin/oguzdows-hub --controls'}
        def run(argv):
            key = argv[4].rsplit('/', 1)[-1]
            if '-s' in argv: values[key] = argv[-1]
            return SimpleNamespace(returncode=0 if key in values else 1, stdout=values.get(key, '') + '\n')
        result = shortcuts.install(run)
        self.assertIn('<Super>space', result['personal_bindings_preserved'])
        self.assertEqual(values['<Super>space'], 'personal-launcher --private')
        self.assertEqual(values['<Super>comma'], '/usr/local/bin/oguzdows-hub --controls')
        self.assertFalse(shortcuts.install(run)['changed'])
        del values['<Super>space']; shortcuts.install(run)
        self.assertEqual(values['<Super>space'], '/usr/local/bin/oguzdows-hub --search')

    def test_common_build_links_original_sources_and_never_compiles_at_login(self):
        self.assertIn('native/mac-shell.c', (ROOT / 'scripts/build-desktop.sh').read_text())
        panel = (ROOT / 'scripts/build-panel.sh').read_text()
        self.assertIn('for component in tasks mac-menu', panel)
        for name in ('oguzdows-tasks', 'oguzdows-mac-menu'):
            self.assertTrue((ROOT / 'system/usr/share/xfce4/panel/plugins' / (name + '.desktop')).is_file())
        for recipe in ('configure.py', 'configure-pi.py', 'configure-arm.py'):
            self.assertIn("ROOT / 'native'", (ROOT / 'scripts' / recipe).read_text())
        session = (ROOT / 'system/usr/lib/oguzdows/session.sh').read_text()
        self.assertNotIn('build-desktop', session); self.assertNotIn('build-panel', session)

    def test_async_windows_are_disconnected_at_destroy_not_only_finalization(self):
        hub = (ROOT / 'native/hub.c').read_text()
        commands = hub[hub.index('static int command_line('):hub.index('int main(')]
        self.assertIn('g_application_hold(application)', commands)
        self.assertIn('g_application_release(application)', commands)
        self.assertIn('if (window == closed) window = NULL', hub)
        self.assertNotIn('G_CALLBACK(gtk_widget_destroyed), &window', hub)
        surface = (ROOT / 'native/mac-shell.c').read_text()
        for proxy in ('network_proxy', 'battery_proxy'):
            disconnect = f'g_signal_handlers_disconnect_by_data(surface->{proxy}, surface)'
            self.assertIn(disconnect, surface)
            self.assertLess(surface.index(disconnect), surface.index(f'g_clear_object(&surface->{proxy})'))
        self.assertIn('if (surface->closing) return;', surface)
        shared = (ROOT / 'native/ui.c').read_text()
        self.assertIn('G_CALLBACK(ui_destroy)', shared)
        self.assertIn('g_file_monitor_cancel(monitor)', shared)
        menu = (ROOT / 'native/mac-menu.c').read_text()
        self.assertIn('if (menu->menu == closed) menu->menu = NULL', menu)
        self.assertIn('g_signal_handlers_disconnect_by_data(closed, menu)', menu)

    def test_polish_bus_is_private_and_does_not_pretend_to_test_real_hardware(self):
        source = (ROOT / 'tests/smoke-desktop-polish.py').read_text()
        self.assertIn("os.environ['DBUS_SYSTEM_BUS_ADDRESS'] = os.environ['DBUS_SESSION_BUS_ADDRESS']", source)
        self.assertIn("'real_hardware_status_verified': False", source)
        self.assertIn("'system_bus_fixture': 'private-D-Bus-without-UPower-or-NetworkManager'", source)
        self.assertNotIn("'/plugins/plugin-5', 'string', 'separator'", source)

    def test_direct_panel_ui_dependency_is_declared_on_both_portable_paths(self):
        # Trixie's panel-dev .pc requires this, without a transitive apt Depends.
        for name in ('.github/workflows/portable.yml', 'scripts/smoke-portable.sh', 'packages/common.list'):
            with self.subTest(recipe=name):
                source = (ROOT / name).read_text()
                self.assertIn('libxfce4panel-2.0-dev', source)
                self.assertIn('libxfce4ui-2-dev', source)

    def test_mac_only_stylesheet_is_packaged_and_hardware_gates_remain_explicit(self):
        source = (ROOT / 'system/usr/share/oguzdows/ui/mac-shell.css').read_text()
        self.assertIn('oguzdows-solid-dock', source)
        self.assertNotIn('opacity:', source)
        for name in ('OguzDowsMac', 'OguzDowsMacDark'):
            self.assertIn('mac-shell.css', (ROOT / 'system/usr/share/themes' / name / 'gtk-3.0/gtk.css').read_text())
        self.assertIn('mac-shell.css', (ROOT / 'scripts/render-assets.py').read_text())
        shared = (ROOT / 'native/ui.c').read_text()
        self.assertIn('confirmed_blur(window)', shared)
        self.assertIn('resource_budget()', shared)
        self.assertIn('GDK_IS_X11_DISPLAY', shared)
        self.assertIn('!strcmp(string(prefs, "effects"), "aero")', shared)


if __name__ == '__main__':
    unittest.main()
