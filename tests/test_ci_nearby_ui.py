"""Read-only fixture relay source/scope tests; no runtime proof is synthesized."""
import copy
from pathlib import Path
import tempfile
import unittest

import yaml

from support import ROOT, load

relay = load('nearby_ui_read_only_tests', '.github/scripts/read-nearby-ui.py')
REVISION = 'a' * 40


class NearbyUiRelayTests(unittest.TestCase):
    def test_only_successful_same_branch_source_mobile_runs_can_expose_fixture_pixels(self):
        run = dict(id=123, status='completed', conclusion='success', head_sha=REVISION, head_branch='arena/test',
                   path='.github/workflows/mobile-emulator.yml', repository=dict(full_name='owner/project'),
                   head_repository=dict(full_name='owner/project'))
        relay.validate_run(run, 'owner/project', 'arena/test', REVISION, 123)
        for changes in ({'id': 124}, {'head_sha': 'b' * 40}, {'head_branch': 'main'}, {'conclusion': 'failure'},
                        {'status': 'in_progress'}, {'path': '.github/workflows/main.yml'},
                        {'head_repository': {'full_name': 'fork/project'}}):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                relay.validate_run({**run, **changes}, 'owner/project', 'arena/test', REVISION, 123)

    def test_no_preview_without_all_27_native_20_jvm_nearby_background_and_original_apk_acceptance(self):
        receipt = dict(passed=True, source_sha=REVISION, native_cases=27, jvm_cases=20, interop_files=4,
                       nearby_interop_files=2, nearby_protocol=2, nearby_native_and_background_accepted=True,
                       physical_devices_tested=False)
        package = dict(source_sha=REVISION, version_code=21, version='2.1.0-akinci', bridge_protocol=2,
                       apksigner_verified=True, production_signing=False)
        relay.validate_acceptance(receipt, package, REVISION)
        for name in receipt:
            bad = copy.deepcopy(receipt); bad.pop(name)
            with self.subTest(missing=name), self.assertRaises(ValueError):
                relay.validate_acceptance(bad, package, REVISION)
        for change in ({'version_code': 20}, {'version': '2.0.0-akinci'}, {'source_sha': 'b' * 40},
                       {'apksigner_verified': False}, {'production_signing': True}, {'bridge_protocol': 1}):
            with self.subTest(change=change), self.assertRaises(ValueError):
                relay.validate_acceptance(receipt, {**package, **change}, REVISION)

    def test_unknown_symlink_duplicate_empty_and_oversize_files_are_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            path = root / 'nearby-modern-ui.png'; path.write_bytes(b'synthetic path validator input, not a screenshot')
            self.assertEqual(relay.single(root, path.name, 100), path)
            with self.assertRaises(ValueError): relay.single(root, 'missing.png', 100)
            with self.assertRaises(ValueError): relay.single(root, path.name, 1)
            path.write_bytes(b'')
            with self.assertRaises(ValueError): relay.single(root, path.name, 100)
            path.unlink(); path.symlink_to(ROOT / 'README.md')
            with self.assertRaises(ValueError): relay.single(root, path.name, 100_000)
            path.unlink(); path.write_bytes(b'x')
            child = root / 'duplicate'; child.mkdir(); (child / path.name).write_bytes(b'x')
            with self.assertRaises(ValueError): relay.single(root, path.name, 100)
        workflow = yaml.safe_load((ROOT / '.github/workflows/report-read.yml').read_text())
        self.assertEqual(workflow['permissions'], {'contents': 'read', 'actions': 'read'})
        self.assertIn("github.event_name == 'workflow_dispatch'", workflow['jobs']['read']['if'])
        script = '\n'.join(step.get('run', '') for step in workflow['jobs']['read']['steps'])
        for forbidden in ('contents: write', 'gh release edit', 'gh release upload', 'git push'):
            self.assertNotIn(forbidden, script)


if __name__ == '__main__':
    unittest.main()
