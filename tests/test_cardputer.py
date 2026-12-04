"""Non-hardware contracts for the isolated Cardputer ADV source and flasher."""
import hashlib
import json
import os
import shutil
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from support import ROOT, load

manifest = load('cardputer_manifest_test', 'system/usr/lib/oguzdows/cardputer_manifest.py')


class CardputerSourceTests(unittest.TestCase):
    def test_firmware_lives_in_a_separate_idf_project_with_a_board_profile(self):
        root = ROOT / 'cardputer'
        self.assertIn('project(oguzdows_cep)', (root / 'CMakeLists.txt').read_text())
        self.assertIn('CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y', (root / 'sdkconfig.defaults').read_text())
        self.assertIn('factory', (root / 'partitions.csv').read_text())
        module = ROOT / '.gitmodules'
        submodule = module.read_text()
        self.assertIn('cardputer/components/lvgl', submodule)
        self.assertIn('https://github.com/lvgl/lvgl.git', submodule)
        # General PC/Pi workflows do not fetch firmware submodules. The dedicated
        # Cardputer job does; this source-level test must stay runnable there too.
        self.assertIn('`v9.2.2`', (root / 'THIRD_PARTY.md').read_text())
        self.assertIn('lv_display_create', (root / 'main/oguz_lvgl.c').read_text())
        lv_conf = (root / 'components/lv_conf.h').read_text()
        self.assertIn('LV_COLOR_DEPTH 16', lv_conf)
        self.assertIn('LV_USE_OS LV_OS_FREERTOS', lv_conf)
        pins = (root / 'main/include/oguz_cardputer_adv.h').read_text()
        for item in ('OGUZ_LCD_SPI_HOST SPI3_HOST', 'OGUZ_LCD_OFFSET_X 52', 'OGUZ_KEYBOARD_I2C_ADDRESS 0x34', 'OGUZ_AUDIO_I2S_MIC_IN 46'):
            self.assertIn(item, pins)
        main = (root / 'main/app_main.c').read_text()
        self.assertIn('No radio, feed, media, recording, emulator or Bluetooth session starts at boot.', main)
        self.assertIn('TEMEL KABUL TAMAM', main)

    def test_shell_navigation_is_host_testable_and_keeps_unsafe_features_closed(self):
        compiler = shutil.which('cc')
        if not compiler:
            self.skipTest('C compiler is not available for the hardware-independent shell contract.')
        program = r'''
#include <string.h>
#include "oguz_shell.h"
int main(void) {
    oguz_shell_state_t state;
    oguz_shell_init(&state, OGUZ_THEME_PARCHMENT);
    if (state.page != OGUZ_SHELL_HOME || state.theme != OGUZ_THEME_PARCHMENT) return 1;
    oguz_shell_handle_key(&state, OGUZ_SHELL_KEY_RIGHT);
    if (strcmp(oguz_shell_home_item(state.home_selection), "RADYO") != 0) return 2;
    oguz_shell_handle_key(&state, OGUZ_SHELL_KEY_ENTER);
    if (state.page != OGUZ_SHELL_RADIO || !strstr(oguz_shell_page_detail(&state), "kaynak sahibi")) return 3;
    oguz_shell_handle_key(&state, OGUZ_SHELL_KEY_BACK);
    state.home_selection = 3;
    oguz_shell_handle_key(&state, OGUZ_SHELL_KEY_ENTER);
    if (state.page != OGUZ_SHELL_SETTINGS) return 4;
    oguz_shell_handle_key(&state, OGUZ_SHELL_KEY_LEFT);
    if (state.theme != OGUZ_THEME_NIGHT) return 5;
    if (!strstr(oguz_shell_page_detail(&state), "NVS")) return 6;
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / 'shell-contract.c'; source.write_text(program)
            executable = root / 'shell-contract'
            command = [compiler, '-std=c11', '-Wall', '-Wextra', '-Werror',
                       '-I', str(ROOT / 'cardputer/main/include'),
                       str(ROOT / 'cardputer/main/oguz_shell.c'), str(source),
                       '-o', str(executable)]
            build = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(executable)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)
        input_source = (ROOT / 'cardputer/main/oguz_input.c').read_text()
        self.assertIn('TCA8418_REG_KEY_EVENT_A', input_source)
        self.assertIn('i2c_master_probe', input_source)
        self.assertIn('physical key/Fn acceptance recorded', input_source)
        self.assertIn('ADV key/Fn acceptance recorded for 0.1.0', input_source)
        self.assertNotIn('Bluetooth', input_source)

    def test_turkey_first_catalog_keeps_only_provenanced_non_playable_candidates_until_device_checks_exist(self):
        radio = json.loads((ROOT / 'cardputer/catalog/radios.tr.json').read_text())
        news = json.loads((ROOT / 'cardputer/catalog/news.tr.json').read_text())
        for data in (radio, news):
            self.assertEqual(data['schema_version'], 1)
            self.assertTrue(data['policy']['remove_when'])
            self.assertTrue(data['policy']['report_url'].startswith('https://github.com/'))
        self.assertEqual([item['id'] for item in radio['stations']], ['trt-radyo-1', 'trt-fm'])
        for item in radio['stations']:
            self.assertEqual(item['status'], 'pending_direct_stream_validation')
            self.assertIsNone(item['stream_url'])
            self.assertIsNone(item['codec'])
            self.assertEqual(item['device_compatibility'], 'unverified')
            self.assertTrue(item['publisher_page_url'].startswith('https://www.trtdinle.com/'))
        self.assertEqual(news['feeds'][0]['id'], 'trt-haber-son-dakika')
        self.assertEqual(news['feeds'][0]['status'], 'pending_device_tls_parser_acceptance')
        self.assertEqual(news['feeds'][0]['feed_format'], 'rss')
        self.assertTrue(news['feeds'][0]['publisher_page_url'].startswith('https://www.trthaber.com/'))
        check = subprocess.run([str(ROOT / 'cardputer/tools/validate_catalog.py')], capture_output=True, text=True)
        self.assertEqual(check.returncode, 0, check.stderr)

    def test_desktop_flasher_is_dedicated_normal_user_serial_flow(self):
        source = (ROOT / 'system/usr/lib/oguzdows/cardputer_flasher.py').read_text()
        contract = (ROOT / 'system/usr/lib/oguzdows/cardputer_manifest.py').read_text()
        launcher = (ROOT / 'system/usr/local/bin/oguzdows-cardputer-flasher').read_text()
        self.assertIn('verified_flash_plan', source)
        self.assertIn("'--verify'", contract)
        self.assertIn('recovery', source)
        self.assertNotIn('pkexec', source)
        self.assertNotIn('oguzdows-image-helper', source)
        self.assertIn('cardputer_flasher.py', launcher)
        self.assertIn('esptool', (ROOT / 'packages/common.list').read_text())


class ReleasePipelineTests(unittest.TestCase):
    def test_candidate_evidence_can_make_an_unsigned_manifest_but_cannot_publish(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            firmware = root / 'oguzdows-cep-cardputer-adv.bin'; firmware.write_bytes(b'candidate firmware')
            evidence = {
                'schema_version': 1, 'candidate_only': True, 'product': 'oguzdows-cep',
                'board': 'm5stack-cardputer-adv', 'chip': 'esp32s3', 'flash_size_bytes': 8388608,
                'source_revision': 'b' * 40, 'source_date_epoch': 1794873600,
                'esp_idf_version': 'ESP-IDF v5.4.2', 'lvgl_commit': '7f07a129e8d77f4984fff8e623fd5be18ff42e74',
                'artifact': {'name': firmware.name, 'offset': 0, 'size': firmware.stat().st_size,
                             'sha256': hashlib.sha256(firmware.read_bytes()).hexdigest()},
            }
            proof = root / 'build-evidence.json'; proof.write_text(json.dumps(evidence))
            output = root / 'firmware-manifest.json'
            subprocess.run([str(ROOT / 'cardputer/tools/create-release-manifest.py'), '--evidence', str(proof),
                            '--version', '0.1.0', '--published-at', '2026-11-17T00:00:00Z',
                            '--recovery-url', 'https://example.invalid/recovery', '--output', str(output)],
                           check=True, capture_output=True, text=True)
            generated = manifest.load_manifest(output)
            self.assertFalse(generated['signature_verified'])
            self.assertEqual(generated['artifacts'][0]['sha256'], evidence['artifact']['sha256'])
            self.assertFalse(Path(str(output) + '.sig').exists())
        workflow = (ROOT / '.github/workflows/cardputer.yml').read_text()
        self.assertIn('workflow_dispatch:', workflow)
        self.assertIn("if: github.event_name == 'workflow_dispatch'", workflow)
        self.assertNotIn('gh release', workflow)
        self.assertNotIn('releases/create', workflow)

    def test_public_release_and_audit_workflows_are_manual_narrow_and_signed(self):
        publisher = (ROOT / '.github/workflows/cardputer-release.yml').read_text()
        auditor = (ROOT / '.github/workflows/cardputer-release-audit.yml').read_text()
        key = ROOT / 'system/usr/share/oguzdows/keys/cardputer-release-ed25519.pub'
        self.assertIn('workflow_dispatch:', publisher)
        self.assertIn('SOURCE_REVISION: b316e93242f93e84830bf4ea6959dfabc4838ff4', publisher)
        self.assertIn('CARDPUTER_RELEASE_ED25519_PRIVATE_KEY', publisher)
        self.assertIn('cmp -s', publisher)
        self.assertIn('gh release create', publisher)
        self.assertIn('firmware-manifest.json.sig', publisher)
        self.assertIn('workflow_dispatch:', auditor)
        self.assertIn('gh release download', auditor)
        self.assertIn('audit-public-release.py', auditor)
        self.assertIn('docs/releases/cardputer-adv-release.json', auditor)
        self.assertIn('git push origin', auditor)
        self.assertTrue(key.is_file())
        self.assertIn('BEGIN PUBLIC KEY', key.read_text())

    def test_public_release_audit_requires_a_stable_signed_asset_set(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            release = root / 'release'; release.mkdir()
            revision = 'b' * 40
            repository = 'https://github.com/PeraPlusbirPasha/OguzDows'
            tag = 'cardputer-v0.1.0'
            recovery = repository + '/blob/main/docs/CARDPUTER-ADV.md'
            firmware = release / 'oguzdows-cep-cardputer-adv.bin'; firmware.write_bytes(b'firmware release bytes')
            artifact = {'name': firmware.name, 'offset': 0, 'size': firmware.stat().st_size,
                        'sha256': hashlib.sha256(firmware.read_bytes()).hexdigest()}
            manifest_path = release / 'firmware-manifest.json'
            manifest_path.write_text(json.dumps({
                'schema_version': 1, 'product': 'oguzdows-cep', 'version': '0.1.0',
                'published_at': '2026-11-17T00:00:00Z', 'board': 'm5stack-cardputer-adv',
                'chip': 'esp32s3', 'flash_size_bytes': 8388608, 'source_revision': revision,
                'artifacts': [artifact],
                'recovery': {'documentation_url': recovery,
                             'command_template': 'esptool.py --chip esp32s3 --port /dev/serial/by-id/CARDPUTER --baud 460800 write_flash --verify -z 0x0 ' + firmware.name},
            }, sort_keys=True, indent=2) + '\n')
            private, public = root / 'private.pem', root / 'public.pem'
            subprocess.run(['/usr/bin/openssl', 'genpkey', '-algorithm', 'ED25519', '-out', str(private)],
                           check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            subprocess.run(['/usr/bin/openssl', 'pkey', '-in', str(private), '-pubout', '-out', str(public)],
                           check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            subprocess.run(['/usr/bin/openssl', 'pkeyutl', '-sign', '-inkey', str(private), '-rawin',
                            '-in', str(manifest_path), '-out', str(manifest_path) + '.sig'],
                           check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            (release / 'reproducibility.json').write_text(json.dumps({
                'schema_version': 1, 'product': 'oguzdows-cep', 'board': 'm5stack-cardputer-adv',
                'version': '0.1.0', 'source_revision': revision, 'artifact': artifact,
                'first_build_sha256': artifact['sha256'], 'second_build_sha256': artifact['sha256'],
                'byte_identical': True,
            }, sort_keys=True, indent=2) + '\n')
            names = sorted(item.name for item in release.iterdir())
            assets = [{
                'name': name, 'size': (release / name).stat().st_size, 'state': 'uploaded',
                'browser_download_url': repository + '/releases/download/' + tag + '/' + name,
            } for name in names]
            metadata = {'id': 1, 'tag_name': tag, 'target_commitish': revision, 'draft': False,
                        'prerelease': False, 'html_url': repository + '/releases/tag/' + tag, 'assets': assets}
            before, after = root / 'before.json', root / 'after.json'
            before.write_text(json.dumps(metadata)); after.write_text(json.dumps(metadata))
            hardware = root / 'hardware.json'; hardware.write_text(json.dumps({
                'schema_version': 1, 'product': 'oguzdows-cep', 'board': 'm5stack-cardputer-adv',
                'version': '0.1.0', 'source_revision': revision, 'accepted_at': '2026-11-17',
                'hardware_acceptance': {'physical_cardputer_adv': True, 'usb_serial': True,
                                        'display': True, 'keyboard': True, 'web_serial_flash': True,
                                        'recovery_documented': True},
                'scope': {'display_orientation_and_offsets': True,
                          'tca8418_navigation_and_fn_mapping': True, 'nvs_theme_persistence': True,
                          'usb_serial_installation': True, 'web_serial_installation': True, 'recovery_flow': True},
                'not_accepted': ['Bluetooth'],
            }))
            output = root / 'receipt.json'
            command = [str(ROOT / 'cardputer/tools/audit-public-release.py'), '--directory', str(release),
                       '--release-before', str(before), '--release-after', str(after), '--public-key', str(public),
                       '--hardware-acceptance', str(hardware), '--repository', repository, '--tag', tag,
                       '--source-revision', revision, '--recovery-url', recovery, '--run-id', '17', '--output', str(output)]
            check = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(check.returncode, 0, check.stderr)
            receipt = json.loads(output.read_text())
            self.assertEqual(receipt['artifacts'][0]['sha256'], artifact['sha256'])
            self.assertTrue(receipt['release_download_audit']['manifest_signature_verified'])
            changed = json.loads(after.read_text()); changed['assets'][0]['size'] += 1; after.write_text(json.dumps(changed))
            rejected = subprocess.run(command[:-1] + [str(root / 'second-receipt.json')], capture_output=True, text=True)
            self.assertNotEqual(rejected.returncode, 0)


class ManifestTests(unittest.TestCase):
    def valid_manifest(self, root):
        artifact = root / 'firmware.bin'; artifact.write_bytes(b'firmware')
        data = {
            'schema_version': 1, 'product': 'oguzdows-cep', 'version': '0.1.0',
            'published_at': '2026-11-17T00:00:00Z', 'board': 'm5stack-cardputer-adv',
            'chip': 'esp32s3', 'flash_size_bytes': 8388608, 'source_revision': 'a' * 40,
            'artifacts': [{'name': artifact.name, 'offset': 0, 'size': artifact.stat().st_size,
                           'sha256': hashlib.sha256(artifact.read_bytes()).hexdigest()}],
            'recovery': {'documentation_url': 'https://example.invalid/recovery',
                         'command_template': 'esptool.py --chip esp32s3 --port PORT write_flash 0x0 firmware.bin'},
        }
        path = root / 'firmware-manifest.json'; path.write_text(json.dumps(data)); return path, data

    def signed_manifest(self, root):
        path, data = self.valid_manifest(root)
        private, public = root / 'release-private.pem', root / 'release-public.pem'
        subprocess.run(['/usr/bin/openssl', 'genpkey', '-algorithm', 'ED25519', '-out', str(private)],
                       check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        subprocess.run(['/usr/bin/openssl', 'pkey', '-in', str(private), '-pubout', '-out', str(public)],
                       check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        subprocess.run(['/usr/bin/openssl', 'pkeyutl', '-sign', '-inkey', str(private), '-rawin',
                        '-in', str(path), '-out', str(path) + '.sig'],
                       check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        return path, data, public.read_bytes()

    def test_valid_signed_local_manifest_and_matching_artifact_make_a_safe_flash_plan(self):
        with tempfile.TemporaryDirectory() as directory:
            path, data, public = self.signed_manifest(Path(directory))
            staging = Path(directory) / 'private-staging'; staging.mkdir(mode=0o700)
            with patch.object(manifest, '_trusted_public_key', return_value=public):
                plan = manifest.verified_flash_plan(path, staging_directory=staging)
            self.assertTrue(plan['signature_verified'])
            self.assertEqual(plan['version'], '0.1.0')
            self.assertEqual(plan['artifacts'][0]['offset'], 0)
            self.assertEqual(plan['artifacts'][0]['sha256'], data['artifacts'][0]['sha256'])
            self.assertEqual(Path(plan['artifacts'][0]['path']).parent, staging)
            self.assertEqual(Path(plan['artifacts'][0]['path']).read_bytes(), b'firmware')

    def test_manifest_rejects_wrong_board_unknown_fields_overlaps_invalid_signature_and_tampered_bytes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path, data, public = self.signed_manifest(root)
            for mutate in (
                lambda item: item.update(board='not-cardputer'),
                lambda item: item.update(untrusted='no'),
                lambda item: item.update(artifacts=[*item['artifacts'], {**item['artifacts'][0], 'name': 'again.bin', 'offset': 2}]),
            ):
                item = json.loads(json.dumps(data)); mutate(item); path.write_text(json.dumps(item))
                with self.subTest(item=item), self.assertRaises(manifest.FirmwareManifestError): manifest.load_manifest(path)
            path.write_text(json.dumps(data)); (root / 'firmware.bin').write_bytes(b'tampered')
            with patch.object(manifest, '_trusted_public_key', return_value=public):
                with self.assertRaises(manifest.FirmwareManifestError): manifest.verified_flash_plan(path)
            path.write_text(json.dumps(data))
            (Path(str(path) + '.sig')).write_bytes(b'bad signature')
            with patch.object(manifest, '_trusted_public_key', return_value=public):
                with self.assertRaises(manifest.FirmwareManifestError): manifest.verified_flash_plan(path)

    def test_missing_trusted_key_fails_closed_before_any_artifact_is_accepted(self):
        with tempfile.TemporaryDirectory() as directory:
            path, _data, _public = self.signed_manifest(Path(directory))
            with self.assertRaisesRegex(manifest.FirmwareManifestError, 'henüz yayınlanmış değil'):
                manifest.verified_flash_plan(path, trusted_key='/absent/cep-publisher.pub')

    def test_serial_ports_are_tightly_allowlisted_and_esptool_is_argv_not_a_shell(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory); path, _data = self.valid_manifest(root)
            plan = {'artifacts': [{'offset': 0, 'path': str(root / 'firmware.bin')}]}
            details = os.stat_result((stat.S_IFCHR, 0, 0, 0, 0, 0, 0, 0, 0, 0))
            with patch.object(manifest.os, 'stat', return_value=details):
                command = manifest.esptool_command('/dev/ttyACM0', plan, '/usr/bin/esptool.py')
            self.assertEqual(command[:8], ['/usr/bin/esptool.py', '--chip', 'esp32s3', '--port', '/dev/ttyACM0', '--baud', '460800', 'write_flash'])
            self.assertIn('--verify', command)
            for bad in ('/dev/sda', '/dev/ttyACM0;rm', 'ttyACM0', '/dev/serial/by-id/../bad'):
                with self.subTest(bad=bad), self.assertRaises(manifest.FirmwareManifestError): manifest.serial_port(bad)


if __name__ == '__main__':
    unittest.main()
