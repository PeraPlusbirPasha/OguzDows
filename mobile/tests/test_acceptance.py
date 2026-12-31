"""Synthetic rule tests only, never Android/runtime or physical interoperability evidence."""
import contextlib
import copy
import importlib.util
import io
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
SCRIPTS = ROOT / 'mobile/scripts'
sys.path.insert(0, str(SCRIPTS))
import acceptance


def synthetic_build():
    return {'source_sha': 'a' * 40, 'java_test_classes': dict(acceptance.UNIT_CLASSES),
            'java_unit_tests': dict(tests=20, failures=0, errors=0, skipped=0), 'lint': {'Warning': 47},
            'assembled': [{'file': path, 'bytes': 1, 'sha256': 'b' * 64} for path in acceptance.APK_PATHS]}


def synthetic_device():
    # Real, preexisting JPEG bytes are just the hash/format fixture for this pure rule test.
    frame = (ROOT / 'mobile/screenshots/launcher-native-emulator.jpg').read_bytes()
    peer = dict(protocol=1, native_host_python_client=True, python_host_native_client=True,
                pinned_tls=True, sha256_verified=True, physical_devices=False, files_verified=4,
                file_sha256={name: acceptance.sha256(data) for name, data in acceptance.INTEROP_PAYLOADS.items()})
    nearby = dict(protocol=2, python_to_native=True, native_to_python=True, one_recipient_accept=True,
                  automatic_upload_and_persistent_save=True, pinned_tls=True, sha256_verified=True,
                  files_verified=2, physical_devices=False,
                  file_sha256={name: acceptance.sha256(data) for name,data in acceptance.NEARBY_PAYLOADS.items()})
    return {'nearby_device_bridge': copy.deepcopy(nearby), 'nearby_native_device_bridge': copy.deepcopy(nearby),
            'nearby_native': dict(protocol=2, real_udp_discovery=True, device_name_and_os=True, pinned_tls=True,
                wrong_pin_rejected_before_metadata=True, one_recipient_accept=True, automatic_upload_and_persistent_save=True, physical_devices=False),
            'nearby_background': dict(protocol=2, real_accept_button=True, real_activity_stop=True, foreground_notification=True,
                transfer_continues_in_background=True, explicit_stop_tested=True, permanent_file_survives_stop=True, physical_devices=False),
            'source_sha': 'a' * 40, 'sdk': '35', 'abi': 'x86_64', 'emulator_only': True,
            'physical_sim_tested': False, 'emergency_calls_tested': False, 'gms_certification_tested': False,
            'mms_rcs_supported': False, 'product_anr_detected': False, 'product_crash_detected': False,
            'tests': [dict(name=name, passed=True, test_cases=cases, seconds=1.25) for name, cases in acceptance.SELECTIONS.items()],
            'device_bridge': copy.deepcopy(peer), 'native_device_bridge': copy.deepcopy(peer),
            'screen_capture': dict(media_projection_consent=True, cancel_tested=True, foreground_service=True,
                                   fixture_only=True, remote_input=False, stop_tested=True,
                                   frame_bytes=len(frame), sha256=acceptance.sha256(frame)),
            'live_repository': dict(apps=1, compatible=1, source='https://f-droid.org/repo'),
            'live_apk_review': 'APK_REVIEW inert.fixture sha256=' + 'c' * 64 + ' installed=false'}, frame


class AcceptanceRulesTests(unittest.TestCase):
    def test_complete_synthetic_reports_exercise_the_rules_not_a_device(self):
        report, frame = synthetic_device()
        acceptance.validate_build(synthetic_build(), 'a' * 40)
        acceptance.validate_emulator(report, 'a' * 40, frame)
        self.assertEqual((len(acceptance.SELECTIONS), sum(acceptance.SELECTIONS.values())), (18, 27))
        self.assertEqual(sum(acceptance.UNIT_CLASSES.values()), 20)

    def test_assembly_and_previous_17_case_baseline_cannot_pass_connected_gate(self):
        report, frame = synthetic_device()
        report['tests'] = [test for test in report['tests'] if not test['name'].startswith(('ConnectedDeviceTest.', 'BridgeDeviceTest.'))]
        with self.assertRaisesRegex(ValueError, '18 unique'):
            acceptance.validate_emulator(report, 'a' * 40, frame)
        build = synthetic_build(); build['java_test_classes'].pop('org.oguzdows.mobile.ConnectedRulesTest')
        with self.assertRaises(ValueError): acceptance.validate_build(build, 'a' * 40)

    def test_duplicate_missing_failed_skipped_or_zero_case_native_selections_fail_closed(self):
        for mutate in (lambda tests: tests.append(tests[0]), lambda tests: tests.pop(),
                       lambda tests: tests.__setitem__(0, dict(tests[1])),
                       lambda tests: tests[0].update(passed=False), lambda tests: tests[0].update(test_cases=0),
                       lambda tests: tests[0].update(test_cases=True), lambda tests: tests[0].update(error='fixture failed')):
            report, frame = synthetic_device(); mutate(report['tests'])
            with self.subTest(mutation=mutate), self.assertRaises(ValueError):
                acceptance.validate_emulator(report, 'a' * 40, frame)

    def test_missing_capture_consent_cancel_stop_or_actual_file_cannot_pass(self):
        for field in ('screen_capture', 'media_projection_consent', 'cancel_tested', 'stop_tested', 'foreground_service', 'fixture_only'):
            report, frame = synthetic_device()
            if field == 'screen_capture': report.pop(field)
            else: report['screen_capture'].pop(field)
            with self.subTest(field=field), self.assertRaises(ValueError):
                acceptance.validate_emulator(report, 'a' * 40, frame)
        report, frame = synthetic_device()
        for actual in (None, b'', b'not an image', frame[:-1], b'\xff\xd8\xff' + b'x' * (512 * 1024)):
            with self.subTest(size=len(actual) if actual is not None else None), self.assertRaises(ValueError):
                acceptance.validate_emulator(report, 'a' * 40, actual)

    def test_both_peer_implementations_must_report_four_real_matching_fixture_hashes(self):
        for key in ('device_bridge', 'native_device_bridge'):
            for field in ('pinned_tls', 'sha256_verified', 'native_host_python_client', 'python_host_native_client', 'files_verified', 'file_sha256'):
                report, frame = synthetic_device(); report[key].pop(field)
                with self.subTest(peer=key, field=field), self.assertRaises(ValueError):
                    acceptance.validate_emulator(report, 'a' * 40, frame)
            report, frame = synthetic_device()
            report[key]['file_sha256']['native-upload.txt'] = '0' * 64
            with self.assertRaises(ValueError): acceptance.validate_emulator(report, 'a' * 40, frame)

    def test_nearby_v2_two_independent_hashes_udp_consent_and_actual_background_cannot_be_waived(self):
        for key in ('nearby_device_bridge', 'nearby_native_device_bridge', 'nearby_native', 'nearby_background'):
            report, frame = synthetic_device()
            for field in tuple(report[key]):
                broken = copy.deepcopy(report); broken[key].pop(field)
                with self.subTest(receipt=key, field=field), self.assertRaises(ValueError):
                    acceptance.validate_emulator(broken, 'a'*40, frame)
            for field in ('protocol', 'physical_devices'):
                broken = copy.deepcopy(report); broken[key][field] = 1 if field == 'protocol' else True
                with self.assertRaises(ValueError): acceptance.validate_emulator(broken, 'a'*40, frame)
        for key in ('nearby_device_bridge', 'nearby_native_device_bridge'):
            report, frame = synthetic_device(); report[key]['file_sha256']['nearby-native-to-python.txt'] = '0'*64
            with self.assertRaises(ValueError): acceptance.validate_emulator(report, 'a'*40, frame)

    def test_app_crash_anr_physical_claims_and_wrong_commit_are_not_waived(self):
        for field in ('product_anr_detected', 'product_crash_detected', 'physical_sim_tested', 'gms_certification_tested', 'emergency_calls_tested'):
            report, frame = synthetic_device(); report[field] = True
            with self.subTest(field=field), self.assertRaises(ValueError):
                acceptance.validate_emulator(report, 'a' * 40, frame)
        report, frame = synthetic_device()
        with self.assertRaises(ValueError): acceptance.validate_emulator(report, 'd' * 40, frame)
        with self.assertRaises(ValueError): acceptance.validate_build(synthetic_build(), 'd' * 40)

    def test_jvm_failures_skips_missing_apks_and_lint_errors_prevent_packaging(self):
        for mutate in (lambda r: r['java_unit_tests'].update(skipped=1), lambda r: r['java_unit_tests'].update(tests=19),
                       lambda r: r['lint'].update(Error=1), lambda r: r['assembled'].pop(),
                       lambda r: r['assembled'][0].update(sha256='not a hash')):
            report = synthetic_build(); mutate(report)
            with self.assertRaises(ValueError): acceptance.validate_build(report, 'a' * 40)
        workflow = (ROOT / '.github/workflows/mobile-emulator.yml').read_text()
        self.assertLess(workflow.index('python3 mobile/scripts/acceptance.py'), workflow.index('python3 mobile/scripts/package-mobile.py'))

    def test_disposable_preflight_does_not_invent_a_sms_line_or_default_network(self):
        from emulator_preflight import snapshot
        network = 'Networks:\nActive default network: 100\nOther network details'
        observed = snapshot('LOADED\n', '1\n', network)
        self.assertTrue(observed['ready'])
        self.assertEqual(observed['default_sms_subscription_setting'], 1)
        self.assertEqual(observed['active_default_network'], 100)
        # Android 15 can omit the legacy settings mirror while the actual
        # SubscriptionManager API has a valid default. Do not treat that
        # implementation detail as a reason to write/fabricate a SIM line.
        self.assertTrue(snapshot('LOADED', 'null', network)['ready'])
        for sim, sms, route in (('NOT_READY', '1', network),
                                ('LOADED', '1', 'Active default network: none'),
                                ('LOADED', '1', 'NetworkRequest capabilities INTERNET')):
            with self.subTest(sim=sim, sms=sms, network=route):
                self.assertFalse(snapshot(sim, sms, route)['ready'])
        harness = (SCRIPTS / 'emulator-smoke.py').read_text()
        self.assertLess(harness.index("'ro.kernel.qemu'"), harness.index("'svc', 'wifi', 'enable'"))
        self.assertIn("'settings', 'get', 'global', 'multi_sim_sms'", harness)
        self.assertNotIn("'settings', 'put', 'global', 'multi_sim_sms'", harness)
        self.assertNotIn('setDefaultSmsSub', harness)
        # The emulator can only pass the actual radio gate when the product
        # validates SubscriptionManager and receives the virtual modem callback.
        native = (ROOT / 'mobile/android/app/src/main/java/org/oguzdows/mobile/SmsController.java').read_text()
        self.assertIn('SubscriptionManager.isValidSubscriptionId(subscription)', native)
        self.assertLess(harness.index("run_test('outgoingSmsWaitsForActualSentCallback')"),
                        harness.index("run_test('', klass='LauncherDeviceTest'"))

    def test_anr_attribution_never_uses_the_first_stock_or_a_different_process_trace(self):
        from android_diagnostics import anr_threads
        package = 'org.oguzdows.mobile'
        def record(owner, pid, main):
            return (f'========================================\nProcess: {owner}\n'
                    f'----- pid {pid} at synthetic -----\nCmd line: {owner}\n'
                    f'"main" prio=5\n  at {main}\n\n'
                    f'"RenderThread" prio=7\n  at render_{main}\n\n')
        old = record(package, 4, 'old_product')
        stock = record('com.google.android.apps.nexuslauncher', 1, 'stock_boot')
        newest = record(package, 8, 'new_product')
        other_snapshot = ('----- pid 9 at synthetic -----\nCmd line: unrelated.app\n'
                          '"main" prio=5\n  at unrelated_main\n\n')
        result = anr_threads(old + stock + newest + other_snapshot + stock, package)
        self.assertEqual(result['pid'], 8)
        self.assertIn('at new_product', result['threads']['main'])
        self.assertIn('render_new_product', result['threads']['RenderThread'])
        self.assertNotIn('unrelated', result['threads']['RenderThread'])
        self.assertEqual(anr_threads(stock, package), {})
        self.assertEqual(anr_threads(record(package + '.lookalike', 9, 'not_ours'), package), {})
        # A different ANR owner cannot borrow an app snapshot from its full-system dump.
        self.assertEqual(anr_threads(stock + newest.split('Process: ' + package + '\n', 1)[1], package), {})
        # The pre-ANR Java sample is not a borrowed DropBox/native stack.
        from android_diagnostics import main_stall
        sample = dict(process=package, pid=8, phase='first review', main_delay_ms=2200, main='at synthetic_main')
        prefix = 'INSTRUMENTATION_STATUS: stream=\nNATIVE_MAIN_STALL '
        self.assertEqual(main_stall(prefix + json.dumps(sample), package), sample)
        self.assertEqual(main_stall(prefix + '{incomplete', package), {})
        for change in (dict(process=package + '.lookalike'), dict(pid=True), dict(pid=0),
                       dict(main_delay_ms=1000), dict(main='x' * 2801), dict(phase=None)):
            self.assertEqual(main_stall(prefix + json.dumps(dict(sample, **change)), package), {})

    def test_completed_interop_marker_is_checked_before_a_fast_process_exit(self):
        import bridge_fixture
        class Finished:
            def poll(self): return 0
        self.assertEqual(bridge_fixture.wait_for(Finished(), 'synthetic final marker', lambda: 'verified'), 'verified')
        with self.assertRaisesRegex(RuntimeError, 'exited before'):
            bridge_fixture.wait_for(Finished(), 'missing final marker', lambda: False)

    def test_full_success_and_failure_notices_keep_valid_bounded_json(self):
        spec = importlib.util.spec_from_file_location('emulator_smoke_notice_test', SCRIPTS / 'emulator-smoke.py')
        harness = importlib.util.module_from_spec(spec); spec.loader.exec_module(harness)
        report, _ = synthetic_device()
        report['image_fingerprint'] = 'google/sdk_gphone64_x86_64/emu64xa:15/AE3A.240806.043/12960925:userdebug/dev-keys'
        report['tests'][0]['main_thread_stall'] = {'main': 'bounded synthetic stack ' * 100}
        for failed in (False, True):
            if failed:
                for item in report['tests']: item.update(passed=False, error='An intentionally long synthetic error ' * 15, visible_ui='fixture' * 100)
            output = io.StringIO()
            with contextlib.redirect_stdout(output): harness.evidence_notice(report)
            detail = output.getvalue().strip().split('::', 2)[2]
            decoded = json.loads(detail.replace('%0A', '\n').replace('%0D', '\r').replace('%25', '%'))
            self.assertEqual(len(decoded['tests']), 18)
            self.assertLessEqual(len(detail.encode()), 3500)
        bloated = json.loads(json.dumps(report))
        bloated['preflight'] = {'blob': 'x' * 5000}
        for item in bloated['tests']: item['extra_diagnostic'] = 'y' * 500
        output = io.StringIO()
        with contextlib.redirect_stdout(output): harness.evidence_notice(bloated)
        detail = output.getvalue().strip().split('::', 2)[2]
        decoded = json.loads(detail.replace('%0A', '\n').replace('%0D', '\r').replace('%25', '%'))
        self.assertLessEqual(len(detail.encode()), 3500)
        self.assertEqual(decoded.get('passed'), bloated.get('passed'))
        self.assertEqual(bloated['preflight']['blob'], 'x' * 5000, 'Summary cannot mutate the complete evidence')
        self.assertEqual(len(report['device_bridge']['file_sha256']), 4, 'Summary cannot mutate the complete receipt')
        self.assertIn('main_thread_stall', report['tests'][0], 'Complete diagnostic remains in the artifact')


if __name__ == '__main__':
    unittest.main()
