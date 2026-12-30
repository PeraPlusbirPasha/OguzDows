"""Fail-closed 2.3 source/auditor regressions, not image or device acceptance."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import yaml

from support import ROOT, load
import test_release_all_assets as all_tests

REVISION = all_tests.REVISION
release = load('release_v21_checks', 'scripts/release-assets.py')


class NearbyReleaseTests(unittest.TestCase):
    def test_full_download_allowlist_has_26_specific_files_and_native_v22_apk(self):
        names = release.release_asset_names(release.CURRENT_RELEASE_TAG, mobile=True)
        self.assertEqual(len(names), 26)
        self.assertIn('OguzDows-Mobile-3.1-Devrim-debug.apk', names)
        self.assertIn('release-manifest.json', names)
        self.assertFalse(any('/' in name or '2.0' in name for name in names))
        for arch in release.ARCHES:
            self.assertIn(f'OguzDows-{arch}.iso', names)
        for arch in release.PI_ARCHES:
            self.assertIn(f'OguzDows-rpi-{arch}.img.xz', names)
        self.assertTrue(set(release.NEARBY_CONTENT).issuperset({
            'usr/lib/oguzdows/bridge.py', 'usr/lib/oguzdows/bridge_nearby.py',
            'usr/lib/oguzdows/bridge_legacy.py', 'usr/share/oguzdows/product.json',
            'usr/share/doc/oguzdows/AKINCI-BAGLANTI.md'}))

    def test_current_iso_reads_actual_nearby_and_mac_bytes_not_just_version_labels(self):
        build = dict(arch='amd64', source_revision=REVISION, source_dirty=None)
        lsb = 'DISTRIB_ID=OguzDows\nDISTRIB_RELEASE=3.1\n'
        content = {**release.NEARBY_CONTENT, **release.MAC_SHELL_CONTENT}
        for tamper in (None, 'bridge_nearby.py', 'mac-shell.c', 'mac-shell.css', 'oguzdows-mac-menu.desktop'):
            with self.subTest(tamper=tamper), tempfile.TemporaryDirectory() as tmp:
                work = Path(tmp)
                def payload(*args):
                    self.assertEqual(args[:2], ('unsquashfs', '-cat'))
                    source = content[args[-1]].read_bytes()
                    return source + b'changed' if tamper and args[-1].endswith('/' + tamper) else source
                with patch.object(release, 'command', side_effect=['', json.dumps(build), lsb]), \
                        patch.object(release, 'command_bytes', side_effect=payload) as reader:
                    if tamper:
                        with self.assertRaisesRegex(ValueError, 'differs from the reviewed source'):
                            release.inspect_pc(work / 'fixture.iso', 'amd64', REVISION, '3.1', work)
                    else:
                        report = release.inspect_pc(work / 'fixture.iso', 'amd64', REVISION, '3.1', work)
                        for key, sources in (('nearby_content_sha256', release.NEARBY_CONTENT),
                                             ('mac_shell_content_sha256', release.MAC_SHELL_CONTENT)):
                            self.assertEqual(report[key], {name: release.sha256(path) for name, path in sources.items()})
                        self.assertEqual(reader.call_count, len(content))
                self.assertFalse((work / 'amd64.squashfs').exists())

    def test_current_pi_contract_binds_114_sources_including_all_44_mac_paths_for_both_abis(self):
        for arch in release.PI_ARCHES:
            with self.subTest(arch=arch), tempfile.TemporaryDirectory() as tmp:
                expected = release.pi_source_contract(arch, REVISION, Path(tmp) / 'config')
                self.assertEqual(expected['source_revision'], REVISION)
                self.assertEqual(expected['arch'], arch)
                self.assertEqual(expected['suite'], 'bookworm')
                self.assertEqual(release.PI_SOURCE_ASSET_COUNT, 114)
                self.assertEqual(len(expected['asset_hashes']), 114)
                self.assertEqual(expected['mac_shell_schema'], 1)
                self.assertEqual(expected['appearance_runtime_schema'], 1)
                self.assertEqual(expected['xfconf_locale_runtime_schema'], 1)
                for name, source in {**release.NEARBY_CONTENT, **release.MAC_SHELL_CONTENT}.items():
                    self.assertEqual(expected['asset_hashes'][name], release.sha256(source), name)

    def test_current_pi_gate_rejects_a_missing_mac_source_legacy_count_or_bool_marker(self):
        config = load('current_release_pi_config', 'scripts/configure-pi.py')
        for tamper in ('missing', 'substituted', 'bool-marker', 'legacy-count'):
            with self.subTest(tamper=tamper), tempfile.TemporaryDirectory() as tmp:
                def changed_recipe(arch, output):
                    config.configure(arch, output)
                    path = output / 'stage-oguzdows/00-desktop/files/overlay/usr/share/oguzdows/pi-contract.json'
                    contract = json.loads(path.read_text())
                    if tamper == 'bool-marker': contract['mac_shell_schema'] = True
                    elif tamper == 'legacy-count':
                        for name in list(contract['asset_hashes'])[77:]: del contract['asset_hashes'][name]
                    else:
                        del contract['asset_hashes']['usr/share/oguzdows/native/mac-shell.c']
                        if tamper == 'substituted': contract['asset_hashes']['usr/share/pretend.c'] = '0' * 64
                    path.write_text(json.dumps(contract))
                # Only substitute the trusted recipe entry point. Keep its
                # nested contract reader real, with all three schemas intact.
                original_run = release.runpy.run_path
                def run_path(path):
                    if Path(path).name == 'configure-pi.py': return {'configure': changed_recipe}
                    return original_run(path)
                with patch.object(release.runpy, 'run_path', side_effect=run_path), self.assertRaisesRegex(ValueError, '114 exact sources'):
                    release.pi_source_contract('armhf', REVISION, Path(tmp) / 'config')

    def test_auditor_reopens_each_downloaded_image_and_revalidates_boot_and_low_ram_evidence(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            fixture = all_tests.AllReleaseAssetsTests()
            inputs = fixture.fixture(root)
            identities = fixture.identities(inputs)
            evidence = root / 'evidence'; evidence.mkdir()
            for arch in release.ARCHES:
                source = inputs / 'evidence' / ('OguzDows-ISO-hedef-test-' + arch)
                shutil.copyfile(source / 'target-os-result.json', evidence / f'target-os-result-{arch}.json')
                shutil.copyfile(source / 'desktop-idle.json', evidence / f'desktop-idle-{arch}.json')
                for ram in (512, 1024):
                    shutil.copyfile(source / f'ram-{ram}/low-ram-idle.json', evidence / f'low-ram-idle-{arch}-{ram}.json')
            for arch in release.PI_ARCHES:
                source = inputs / 'evidence' / ('OguzDows-Pi-gunluk-' + arch) / 'pi-runtime-report.json'
                shutil.copyfile(source, evidence / f'pi-runtime-report-{arch}.json')
            with patch.object(release, 'inspect_pc', side_effect=lambda _, arch, *rest: identities[arch]) as pc, \
                    patch.object(release, 'inspect_pi', side_effect=lambda _, arch, *rest, **kw: identities['rpi-' + arch]) as pi, \
                    patch.object(release, 'pi_source_contract', side_effect=lambda arch, *_: {'arch': arch, 'synthetic': True}) as recipe:
                self.assertEqual(release.reinspect_downloaded_images(root / 'download', REVISION, release.CURRENT_RELEASE_TAG, evidence, root), identities)
                self.assertEqual(pc.call_count, 2)
                self.assertEqual(pi.call_count, 2)
                self.assertEqual(recipe.call_count, 2)
                for call in pc.call_args_list + pi.call_args_list:
                    self.assertEqual(call.args[0].parent, root / 'download')
                    self.assertEqual(call.args[2:4], (REVISION, '3.1'))
                for call in pi.call_args_list:
                    self.assertEqual(call.kwargs['expected_contract'], {'arch': call.args[1], 'synthetic': True})
                self.assertFalse((root / 'read-only-image-reinspection').exists())
                target = evidence / 'target-os-result-amd64.json'
                data = json.loads(target.read_text()); data['modes'] = ['bios']; target.write_text(json.dumps(data))
                with self.assertRaisesRegex(ValueError, 'Redownloaded target boot evidence'):
                    release.reinspect_downloaded_images(root / 'download', REVISION, release.CURRENT_RELEASE_TAG, evidence, root)

    def test_get_grant_and_independent_auditor_have_separate_permissions_no_publish_and_valid_shell(self):
        workflow = yaml.safe_load((ROOT / '.github/workflows/main.yml').read_text())
        jobs = workflow['jobs']
        grant, audit = jobs['full-release-audit-access'], jobs['full-release-audit']
        self.assertIn('release_audit_only != true', jobs['release']['if'])
        self.assertEqual(grant['permissions'], {'contents': 'write', 'actions': 'read'})
        self.assertEqual(audit['permissions'], {'contents': 'read', 'actions': 'read'})
        self.assertEqual(audit['needs'], 'full-release-audit-access')
        for job in (grant, audit):
            self.assertIn("inputs.target == 'pc-release'", job['if'])
            self.assertIn('inputs.release_audit_only == true', job['if'])
        access_script = '\n'.join(s.get('run', '') for s in grant['steps'])
        audit_script = '\n'.join(s.get('run', '') for s in audit['steps'])
        self.assertIn('--create-read-grant', access_script)
        self.assertIn('--audit --read-grant', audit_script)
        self.assertNotIn('release-assets.py --audit', access_script)
        for script in (access_script, audit_script):
            for forbidden in ('gh release edit', 'gh release create', 'gh release upload', 'git push', '--clobber'):
                self.assertNotIn(forbidden, script)
        for job in jobs.values():
            for step in job.get('steps', []):
                if script := step.get('run'):
                    self.assertNotIn('\\n            ', script)
                    result = subprocess.run(['bash', '-n'], input=script, text=True, capture_output=True)
                    self.assertEqual(result.returncode, 0, (step.get('name'), result.stderr))
        upload, = [s for s in grant['steps'] if s.get('uses') == 'actions/upload-artifact@v4']
        self.assertEqual(upload['with']['retention-days'], 1)
        self.assertEqual(upload['with']['path'], '.cache/full-read-access/grant.json')
        self.assertEqual((ROOT / 'build.yml').read_bytes(), (ROOT / '.github/workflows/main.yml').read_bytes())


if __name__ == '__main__':
    unittest.main()
