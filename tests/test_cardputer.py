"""Non-hardware contracts for the isolated Cardputer ADV source and flasher."""
import hashlib
import json
import os
import re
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
        defaults = (root / 'sdkconfig.defaults').read_text()
        self.assertIn('CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y', defaults)
        self.assertIn('CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y', defaults)
        self.assertIn('CONFIG_BT_ENABLED=n', defaults)
        self.assertIn('CONFIG_MBEDTLS_DYNAMIC_BUFFER=y', defaults)
        partitions = (root / 'partitions.csv').read_text()
        for name in ('factory', 'otadata', 'ota_0', 'ota_1'):
            self.assertIn(name, partitions)
        self.assertNotIn('ostate', partitions)  # 0.1.0 table had a single OTA slot + typo
        module = ROOT / '.gitmodules'
        submodule = module.read_text()
        self.assertIn('cardputer/components/lvgl', submodule)
        self.assertIn('https://github.com/lvgl/lvgl.git', submodule)
        notices = (root / 'THIRD_PARTY.md').read_text()
        for notice in ('`v9.2.2`', 'BSD-3-Clause', 'CC0-1.0', 'SIL Open Font License 1.1',
                       '41129fcfe39c583ee5462d79195741945d51c1fe', '48e3a085f0e1a99446b34614e1e7f17f09dc2e82',
                       '555facfb2a18c72c3c0380f0d9c0f060453a9058'):
            self.assertIn(notice, notices)
        lvgl_source = (root / 'main/oguz_lvgl.c').read_text()
        self.assertIn('lv_display_create', lvgl_source)
        self.assertIn('&oguz_font_tr_14', lvgl_source)
        self.assertNotIn('TEMEL KABUL TAMAM', lvgl_source)
        lv_conf = (root / 'components/lv_conf.h').read_text()
        self.assertIn('LV_COLOR_DEPTH 16', lv_conf)
        self.assertIn('LV_USE_OS LV_OS_FREERTOS', lv_conf)
        pins = (root / 'main/include/oguz_cardputer_adv.h').read_text()
        for item in ('OGUZ_LCD_SPI_HOST SPI3_HOST', 'OGUZ_LCD_OFFSET_X 40', 'OGUZ_LCD_OFFSET_Y 53', 'OGUZ_KEYBOARD_I2C_ADDRESS 0x34',
                     'OGUZ_AUDIO_I2S_MIC_IN 46', 'OGUZ_IMU_I2C_ADDRESS 0x68', 'OGUZ_IR_PIN_TX 44',
                     'OGUZ_BATTERY_PIN 10', 'OGUZ_BATTERY_ADC_CHANNEL ADC_CHANNEL_9'):
            self.assertIn(item, pins)
        main = (root / 'main/app_main.c').read_text()
        self.assertIn('No radio, feed, media, recording, emulator or Bluetooth session starts at boot.', main)
        self.assertIn('oguz_board_confirm_ota()', main)
        self.assertNotIn('TEMEL KABUL TAMAM', main)

    def test_rc89_radio_packet_loss_fix_keeps_every_memory_size_unchanged(self):
        # rc89: radyo paketi kaybı yalnız gönderim mantığıyla giderilir;
        # halka baytları, tamponlar ve görev yığınları birebir korunur.
        main = ROOT / 'cardputer/main'
        net = (main / 'oguz_net.c').read_text()
        audio = (main / 'oguz_audio.c').read_text()
        for unchanged in (
                '#define RADIO_RING_BYTES (16u * 1024u)',
                'xRingbufferCreate(12u * 1024u, RINGBUF_TYPE_BYTEBUF)',
                'xRingbufferCreate(8u * 1024u, RINGBUF_TYPE_BYTEBUF)',
                'static uint8_t s_io_buf[4096];',
                'uint8_t buf[1536];',
                'xTaskCreatePinnedToCore(net_task, "oguz_net", 12288',
                'deadline=started+5000000'):
            self.assertIn(unchanged, net)
        for unchanged in (
                '#define MP3_BUF_BYTES 8192',
                '#define AAC_ARENA_BYTES 21000',
                '"oguz_audio", 12288'):
            self.assertIn(unchanged, audio)
        # Yeni davranış: önce bütün parça, baskıda 512 B dilim, süre dolarsa
        # bağlantı kopmadan düşüş; durdurma yolları katı kalır.
        for expected in (
                '#define RADIO_EMIT_SLICE_BYTES 512u',
                'ring_emit_slice(size-sent,pressure)',
                's_radio_dropped_bytes+=dropped',
                'dropping %u bytes (episode %u) to keep stream alive',
                'if (s_radio_abort || session->abort || session->consumer_done) return false;',
                'dropped=%uB/%u'):
            self.assertIn(expected, net)
        self.assertNotIn('if (esp_timer_get_time()>deadline) return false;', net)  # eski kopuş davranışı yok

    def test_hardware_safety_and_consent_boundaries_hold_in_source(self):
        main = ROOT / 'cardputer/main'
        net = (main / 'oguz_net.c').read_text()
        without_comments = re.sub(r'/\*.*?\*/', '', net, flags=re.S)
        init_body = without_comments.split('esp_err_t oguz_net_init(')[1].split('\n}')[0]
        self.assertNotIn('esp_wifi_start(', init_body)
        self.assertNotIn('esp_wifi_connect(', init_body)
        self.assertNotIn('esp_wifi_scan_start(', init_body)
        self.assertIn('esp_crt_bundle_attach', net)
        self.assertIn('strncmp(next, "https://", 8) != 0', net)  # refuse HTTPS->HTTP downgrade
        storage = (main / 'oguz_storage.c').read_text()
        self.assertIn('.format_if_mount_failed = false', storage)
        audio = (main / 'oguz_audio.c').read_text()
        self.assertIn('codec_write(ES8311_REG_SYSTEM, 0x01)', audio)  # post-I2S-clock re-arm
        self.assertIn('OGUZ_AUDIO_RECORDING', audio)
        i2c = (main / 'oguz_i2c.c').read_text()
        self.assertIn('i2c_master_probe', i2c)
        # Shared bus lock must protect TCA8418, ES8311 and BMI270 multi-register traffic.
        self.assertIn('xSemaphoreCreateRecursiveMutex', i2c)
        # v0.2.0 template must never satisfy the release gate by itself.
        template = json.loads((ROOT / 'docs/releases/cardputer-adv-0.2.0-hardware-acceptance.template.json').read_text())
        self.assertFalse(any(template['hardware_acceptance'].values()))
        self.assertFalse(any(template['scope'].values()))
        self.assertFalse((ROOT / 'docs/releases/cardputer-adv-0.2.0-hardware-acceptance.json').exists())
        self.assertFalse((ROOT / 'docs/releases/cardputer-adv-release.json').exists())

    def test_shell_navigation_and_all_pure_c_modules_pass_host_suite(self):
        if not shutil.which('cc'):
            self.skipTest('C compiler is not available for the hardware-independent C11 suite.')
        run = subprocess.run(['sh', str(ROOT / 'cardputer/tools/run_host_tests.sh')],
                             capture_output=True, text=True, env={**os.environ, 'CC': shutil.which('cc')})
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn('PASS:', run.stdout)
        input_source = (ROOT / 'cardputer/main/oguz_input.c').read_text()
        self.assertIn('REG_KEY_EVENT_A', input_source)
        self.assertIn('physical key/Fn acceptance recorded', input_source)
        self.assertIn('REPEAT_DELAY_MS 420', input_source)
        self.assertIn('G0_LONG_PRESS_MS 900', input_source)
        self.assertIn('vTaskNotifyGiveFromISR', input_source)
        self.assertNotIn('Bluetooth', input_source)

    def test_third_party_local_sha256_digests_match_vendored_files(self):
        notices = (ROOT / 'cardputer/THIRD_PARTY.md').read_text()
        expected = {
            'cardputer/tools/fonts/Montserrat-Medium.ttf': 'dae47428bb041f9716604e0e07b5b0c8585b3bdd8183362f75c69fe7bb3cfaf4',
            'cardputer/tools/fonts/OFL.txt': None,
            'cardputer/components/minimp3/minimp3.h': '7e9fb173e6091307e2738e7dc782e8262e4fa1cdda24ad34f54d61ef71f37ccf',
            'cardputer/components/bmi270/bmi2.c': '046dfcead51507071ab9e97333ec67caa0bd9e5433ff4de0d293e4862b4e024d',
            'cardputer/components/bmi270/bmi270.c': '69ef54827569de27ac76ca2f0cf532ee658f4da3d91eaa9546a96c233da330d8',
            'cardputer/components/bmi270/LICENSE': '56df116398e0b72a12ae353d93002d29175583590283ced2c2510e3d8075546f',
        }
        for rel, known in expected.items():
            digest = hashlib.sha256((ROOT / rel).read_bytes()).hexdigest()
            if known is not None:
                self.assertEqual(digest, known, rel)
            self.assertIn(digest, notices, rel + ' digest missing or stale in THIRD_PARTY.md')

    def test_turkish_font_generator_is_reproducible_when_pillow_fonttools_exist(self):
        probe = subprocess.run(['python3', '-c', 'import PIL, fontTools'], capture_output=True)
        if probe.returncode != 0:
            self.skipTest('Pillow/fontTools not installed on host (CI installs them in an isolated venv).')
        check = subprocess.run(['python3', str(ROOT / 'cardputer/tools/generate_tr_font.py'), '--check'],
                               capture_output=True, text=True)
        self.assertEqual(check.returncode, 0, check.stdout + check.stderr)

    def test_turkey_first_catalog_keeps_only_host_verified_direct_https_streams_until_device_checks_exist(self):
        radio = json.loads((ROOT / 'cardputer/catalog/radios.tr.json').read_text())
        news = json.loads((ROOT / 'cardputer/catalog/news.tr.json').read_text())
        for data in (radio, news):
            self.assertEqual(data['schema_version'], 1)
            self.assertTrue(data['policy']['remove_when'])
            self.assertTrue(data['policy']['report_url'].startswith('https://github.com/'))
        # rc41: 37 adaydan 6 HLS + 5 duz HTTP cikarildi; 26 dogrudan HTTPS akis kaldi.
        self.assertEqual(len(radio['stations']), 26)
        self.assertEqual(len({item['id'] for item in radio['stations']}), 26)
        for item in radio['stations']:
            self.assertEqual(item['status'], 'host_verified_pending_device')
            self.assertTrue(item['stream_url'].startswith('https://'))
            self.assertNotIn('.m3u8', item['stream_url'])
            self.assertIn(item['codec'], ('MP3 (MPEG Layer III)', 'AAC-LC'))
            self.assertEqual(item['device_compatibility'], 'host_verified')
            self.assertEqual(item['observed_delivery']['protocol'], 'https-direct')
            self.assertIn(item['observed_delivery']['http_status'], (200, 206))
            self.assertEqual(item['last_checked_at'], '2026-12-10T22:53:00Z')
        self.assertEqual([feed['id'] for feed in news['feeds']],
                         ['trt-haber-gundem', 'trt-haber-ekonomi', 'trt-haber-spor', 'trt-haber-teknoloji'])
        for feed in news['feeds']:
            self.assertEqual(feed['status'], 'host_verified_pending_device')
            self.assertEqual(feed['feed_format'], 'rss')
            self.assertTrue(feed['feed_url'].startswith('https://www.trthaber.com/'))
            self.assertEqual(feed['last_checked_at'], '2026-12-10T22:53:00Z')
        self.assertIn('sondakika_articles.rss', news['policy']['fallback'])
        self.assertIn('/sdcard/oguz/haber.onbellek', news['policy']['offline_cache'])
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
        # esptool is a trixie-only Debian package; bookworm (i386 / Pi) images
        # must not list it or their chroot install fails.
        self.assertIn('esptool', (ROOT / 'packages/trixie.list').read_text())
        self.assertNotIn('esptool', (ROOT / 'packages/common.list').read_text())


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

    def test_v020_workflows_are_separate_fail_closed_and_require_extended_hardware_scope(self):
        workflows = ROOT / '.github/workflows'
        publisher = (workflows / 'cardputer-release-0.2.0.yml').read_text()
        auditor = (workflows / 'cardputer-release-audit-0.2.0.yml').read_text()
        self.assertIn('PENDING_HARDWARE_ACCEPTANCE_SET_40_HEX_SHA', publisher)
        self.assertIn('PENDING_HARDWARE_ACCEPTANCE_SET_40_HEX_SHA', auditor)
        self.assertIn('git mv docs/releases/cardputer-adv-release.json "$archive"', auditor)
        self.assertIn('parts >= (0, 2, 0)', auditor)
        self.assertIn('workflow_dispatch:', publisher)
        self.assertNotIn('pull_request:', publisher)
        self.assertNotIn('push:', publisher)
        self.assertIn('cardputer-adv-0.2.0-hardware-acceptance.json', publisher)
        self.assertIn('cmp -s', publisher)
        self.assertIn('PUBLISHER_JWK_X: ganf0EITgFmkbh3nuTHuDRP76OPQzsnLHDuViyP-Now', publisher)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            base = json.loads((ROOT / 'docs/releases/cardputer-adv-0.2.0-hardware-acceptance.json'.replace(
                'cardputer-adv-0.2.0-hardware-acceptance.json',
                'cardputer-adv-0.2.0-hardware-acceptance.template.json')).read_text())
            base.pop('_comment', None)
            base['source_revision'] = 'c' * 40
            base['accepted_at'] = '2026-12-06'
            record = root / 'hw.json'
            for key in base['hardware_acceptance']:
                base['hardware_acceptance'][key] = True
            for key in base['scope']:
                base['scope'][key] = True
            record.write_text(json.dumps(base))
            audit = load('audit_public_release_test', 'cardputer/tools/audit-public-release.py')
            self.assertEqual(audit.validate_hardware_acceptance(record, version='0.2.0', revision='c' * 40),
                             base['hardware_acceptance'])
            # Dropping any new 0.2.0 peripheral acceptance must close the gate.
            base['scope']['es8311_playback_and_opt_in_mic'] = False
            record.write_text(json.dumps(base))
            with self.assertRaises(SystemExit):
                audit.validate_hardware_acceptance(record, version='0.2.0', revision='c' * 40)

    def test_prerelease_workflow_is_unsigned_rc_only_and_never_activates_site_receipt(self):
        workflow = (ROOT / '.github/workflows/cardputer-prerelease.yml').read_text()
        self.assertIn('--prerelease', workflow)
        self.assertIn('-rc[0-9]+$', workflow)
        self.assertIn('cmp -s', workflow)
        self.assertNotIn('CARDPUTER_RELEASE_ED25519_PRIVATE_KEY', workflow)
        self.assertNotIn('cardputer-adv-release.json', workflow)
        self.assertNotIn('firmware-manifest.json.sig', workflow)
        self.assertNotIn('git push', workflow)
        # espressif/idf containers do not ship GitHub CLI (gh): publishing must
        # run on the hosted runner after downloading the verified build artifact.
        build_job, _, publish_job = workflow.partition('  publish:\n')
        self.assertIn('gh release create', publish_job)
        self.assertNotIn('gh release', build_job)
        self.assertNotIn('container:', publish_job)
        self.assertNotIn('actions/checkout', publish_job)
        self.assertIn('GH_REPO: ${{ github.repository }}', publish_job)
        self.assertIn('actions/upload-artifact@v4', build_job)
        self.assertIn('actions/download-artifact@v4', publish_job)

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
