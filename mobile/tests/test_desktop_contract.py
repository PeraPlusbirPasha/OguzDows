"""Source contracts for the experimental DeX-style desktop mode. No device claim."""
from pathlib import Path
import re
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
ANDROID = ROOT / 'android/app/src/main'
JAVA = ANDROID / 'java/org/oguzdows/mobile'
NS = '{http://schemas.android.com/apk/res/android}'


class DesktopSourceContracts(unittest.TestCase):
    def test_manifest_declares_desktop_launcher_and_special_use_display_service(self):
        manifest = ET.parse(ANDROID / 'AndroidManifest.xml').getroot()
        permissions = {p.attrib[NS + 'name'].removeprefix('android.permission.')
                       for p in manifest.findall('uses-permission')}
        self.assertIn('FOREGROUND_SERVICE_SPECIAL_USE', permissions)
        for denied in ('RECORD_AUDIO', 'WRITE_SECURE_SETTINGS', 'WRITE_SETTINGS', 'MANAGE_EXTERNAL_STORAGE',
                       'SYSTEM_ALERT_WINDOW'):
            self.assertNotIn(denied, permissions)
        activity = manifest.find("application/activity[@android:name='.DesktopActivity']".replace(
            'android:name', NS + 'name'))
        self.assertIsNotNone(activity)
        self.assertEqual(activity.attrib[NS + 'exported'], 'true')
        categories = {c.attrib[NS + 'name'] for c in activity.iter('category')}
        self.assertIn('android.intent.category.LAUNCHER', categories)
        service = manifest.find("application/service[@android:name='.DesktopDisplayService']".replace(
            'android:name', NS + 'name'))
        self.assertIsNotNone(service)
        self.assertEqual(service.attrib[NS + 'exported'], 'false')
        self.assertEqual(service.attrib[NS + 'foregroundServiceType'], 'specialUse')
        self.assertIn('PROPERTY_SPECIAL_USE_FGS_SUBTYPE', ET.tostring(service, encoding='unicode'))

    def test_display_detection_targets_public_and_dex_displays_without_overlay_or_capture(self):
        rules = (JAVA / 'DesktopRules.kt').read_text()
        for token in ('FLAG_PRESENTATION = 32', 'FLAG_PRIVATE = 4', 'STATE_OFF = 1',
                      'displayId == DEFAULT_DISPLAY', 'flags and FLAG_PRESENTATION != 0',
                      'fun publicSecondaryDisplay(', 'fun hdmiAudio(', 'fun wirelessDisplay(', 'fun clampWindow('):
            self.assertIn(token, rules)
        topology = (JAVA / 'DesktopTopology.kt').read_text()
        for token in ('com.samsung.android.hardware.display.category.DESKTOP',
                      'getDisplays(DEX_DISPLAY_CATEGORY)', 'getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)',
                      'DesktopRules.publicSecondaryDisplay(', 'AudioManager.GET_DEVICES_OUTPUTS',
                      'DesktopRules.hdmiAudio(', 'semDesktopModeEnabled', 'getDesktopModeState'):
            self.assertIn(token, topology)
        self.assertNotIn('SystemProperties', topology)
        service = (JAVA / 'DesktopDisplayService.kt').read_text()
        for token in ('DisplayManager.DisplayListener', 'registerDisplayListener', 'onDisplayAdded',
                      'onDisplayRemoved', 'onDisplayChanged', 'unregisterDisplayListener',
                      'AudioDeviceCallback', 'registerAudioDeviceCallback', 'ENTER_KNOX_DESKTOP_MODE',
                      'HDMI_PLUGGED', 'START_STICKY', 'DesktopTopology.externalDisplays(',
                      'DesktopRules.externalDisplay(', 'DesktopPresentation(', 'mirrorFallback = fallback',
                      'launchDesktop(', 'DesktopActivity.EXTRA_DESKTOP_ON_DISPLAY'):
            self.assertIn(token, service)
        self.assertNotIn('createVirtualDisplay', service)
        self.assertNotIn('MediaProjection', service)
        self.assertNotIn('TYPE_APPLICATION_OVERLAY', service)
        launcher = (JAVA / 'LauncherActivity.kt').read_text()
        for token in ('DesktopDisplayService.addListener(desktopStateListener)', 'desktopMirror',
                      'DesktopScreen(0, "Telefon ekranı · yansıtma", wallpaper)',
                      'DesktopDisplayService.removeListener(desktopStateListener)', 'NativeLauncherScreen(state, model, widgets'):
            self.assertIn(token, launcher)
        self.assertNotIn('TYPE_APPLICATION_OVERLAY', launcher)
        self.assertNotIn('bringDesktopHome', service)
        self.assertNotIn('bringDesktopHome', launcher)
        display_activity = (JAVA / 'DesktopActivity.kt').read_text()
        for token in ('EXTRA_DESKTOP_ON_DISPLAY', 'DesktopDisplayService.activityOpened(',
                      'DesktopDisplayService.activityClosed(', 'DesktopScreen(desktopDisplayId, desktopLabel, wallpaper)',
                      'DesktopTopology.externalDisplays(', 'DesktopDisplayService.launchDesktop('):
            self.assertIn(token, display_activity)
        presentation = (JAVA / 'DesktopPresentation.kt').read_text()
        for token in ('FLAG_SHOW_WHEN_LOCKED', 'FLAG_TURN_SCREEN_ON', 'DesktopScreen(display.displayId'):
            self.assertIn(token, presentation)

    def test_desktop_has_all_twenty_apps_start_menu_windows_and_taskbar(self):
        screen = (JAVA / 'DesktopScreen.kt').read_text()
        for token in ('LauncherRules.destinations', 'DesktopRules.desktopShortcuts', 'OutlinedTextField',
                      'Başlat', 'Uygulamalar', 'detectDragGestures', 'DesktopRules.clampWindow',
                      'minimized = true', 'maximized = !it.maximized', 'copy(minimized = false)', 'KURULU UYGULAMALAR',
                      'DesktopWeb.create(', 'DesktopHost.launchEntry('):
            self.assertIn(token, screen)
        rules = (JAVA / 'DesktopRules.kt').read_text()
        self.assertIn('LauncherRules.destinations.take(10)', rules)
        launcher = (JAVA / 'LauncherActivity.kt').read_text()
        for token in ('DesktopHost.attach(this)', 'DesktopDisplayService.start(this)',
                      'fun desktopRequestRole(', 'fun desktopRequestPermissions(',
                      'fun desktopPlaceCall(', 'fun desktopSendSms(', 'fun desktopPickFile(',
                      'SmsController.confirmSend(this', 'createRequestRoleIntent(role)'):
            self.assertIn(token, launcher)

    def test_web_windows_keep_local_origin_csp_and_bridge_action_limits(self):
        web = (JAVA / 'DesktopWeb.kt').read_text()
        for token in ('WebViewAssetLoader', 'HomeActivity.isLocal(url)', 'Content-Security-Policy',
                      'javaScriptEnabled = true', 'allowFileAccess = false', 'addWebMessageListener',
                      'OguzPlatform', 'override fun onPermissionRequest(request: PermissionRequest) { request.deny() }',
                      'DesktopRules.route(screen)'):
            self.assertIn(token, web)
        self.assertNotIn('addJavascriptInterface', web)
        self.assertNotIn('MIXED_CONTENT_ALWAYS_ALLOW', web)
        bridge = (JAVA / 'DesktopBridge.kt').read_text()
        for token in ('raw.length > 16384', 'PlatformState.snapshot(context)',
                      'SmsController.messages(context)', 'SystemContacts.json(context)',
                      'DesktopHost.placeCall(', 'DesktopHost.sendSms(', 'DesktopHost.requestRole(',
                      'DesktopHost.requestPermissions(', '"device.volume"', '"device.theme"'):
            self.assertIn(token, bridge)
        self.assertNotIn('Runtime.getRuntime', bridge)
        self.assertNotIn('addJavascriptInterface', bridge)

    def test_rules_keep_window_bounds_and_routes_bounded(self):
        rules = (JAVA / 'DesktopRules.kt').read_text()
        self.assertRegex(rules, r'MIN_WINDOW_W = \d+f')
        self.assertRegex(rules, r'MIN_WINDOW_H = \d+f')
        self.assertIn('coerceIn(MIN_WINDOW_W', rules)
        self.assertIn('coerceIn(MIN_WINDOW_H', rules)
        routes = re.search(r'val webRoutes = listOf\((.*?)\)', rules, re.S)
        self.assertIsNotNone(routes)
        for route in ('store', 'workbench', 'news', 'culture', 'files', 'google', 'monitor', 'settings',
                      'rifki', 'phone', 'messages', 'contacts', 'calendar', 'clock', 'media', 'browser',
                      'gallery', 'calculator', 'notes', 'tasks'):
            self.assertIn('"' + route + '"', routes.group(1))


if __name__ == '__main__':
    unittest.main()
