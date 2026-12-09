#!/usr/bin/env python3
"""Relay only the accepted disposable-emulator nearby screenshot, GET-only.

No downloaded code is executed. Never accepts arbitrary artifact/file names or
screens from a personal device. Original pixels remain in the source artifact.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]


def api(path):
    return json.loads(subprocess.check_output(['gh', 'api', path], text=True))


def validate_run(run, repository, branch, revision, run_id):
    if (run.get('id') != run_id or run.get('status') != 'completed' or run.get('conclusion') != 'success'
            or run.get('path') != '.github/workflows/mobile-emulator.yml'
            or run.get('repository', {}).get('full_name') != repository
            or run.get('head_repository', {}).get('full_name') != repository
            or run.get('head_branch') != branch or run.get('head_sha') != revision):
        raise ValueError('A successful same-repository/branch/exact-source mobile run is required.')


def validate_acceptance(receipt, package, revision):
    if (receipt.get('passed') is not True or receipt.get('source_sha') != revision
            or receipt.get('native_cases') != 27 or receipt.get('jvm_cases') != 20
            or receipt.get('interop_files') != 4 or receipt.get('nearby_interop_files') != 2
            or receipt.get('nearby_protocol') != 2 or receipt.get('nearby_native_and_background_accepted') is not True
            or receipt.get('physical_devices_tested') is not False
            or package.get('source_sha') != revision or package.get('version_code') != 23
            or package.get('version') != '2.3.0-akinci' or package.get('bridge_protocol') != 2
            or package.get('apksigner_verified') is not True or package.get('production_signing') is not False):
        raise ValueError('Complete native 2.2 emulator acceptance must precede its UI preview.')


def single(directory, name, limit):
    paths = list(directory.rglob(name))
    if (len(paths) != 1 or not paths[0].is_file() or paths[0].is_symlink()
            or not paths[0].resolve().is_relative_to(directory.resolve()) or not 0 < paths[0].stat().st_size <= limit):
        raise ValueError('One bounded regular fixture file is required: ' + name)
    return paths[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', type=int, required=True)
    parser.add_argument('--source', required=True)
    args = parser.parse_args()
    repository, branch = os.environ['GITHUB_REPOSITORY'], os.environ['GITHUB_REF_NAME']
    if (os.environ.get('CI') != 'true' or args.run <= 0 or not re.fullmatch('[0-9a-f]{40}', args.source)
            or not re.fullmatch('[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+', repository)):
        parser.error('Disposable CI, exact source and numeric run required.')
    prefix = 'repos/' + repository + '/'
    validate_run(api(prefix + f'actions/runs/{args.run}'), repository, branch, args.source, args.run)
    name = 'oguzdows-mobile-emulator-' + str(args.run)
    artifacts = api(prefix + f'actions/runs/{args.run}/artifacts?per_page=100')['artifacts']
    selected = [item for item in artifacts if item.get('name') == name]
    if len(selected) != 1:
        raise ValueError('Exactly one original mobile evidence artifact is required.')
    artifact = selected[0]
    if (artifact.get('expired') is not False or artifact.get('workflow_run', {}).get('id') != args.run
            or artifact['workflow_run'].get('head_sha') != args.source
            or not re.fullmatch('sha256:[a-f0-9]{64}', artifact.get('digest', ''))):
        raise ValueError('Original artifact source/expiry/digest differs.')
    directory = ROOT / '.cache/native-nearby-ui'
    if directory.exists():
        raise ValueError('Never merge a previous artifact extraction.')
    subprocess.run(['gh', 'run', 'download', str(args.run), '--repo', repository,
                    '--name', name, '--dir', str(directory)], check=True)
    receipt = json.loads(single(directory, 'acceptance.json', 64 * 1024).read_text())
    package = json.loads(single(directory, 'release-package.json', 64 * 1024).read_text())
    validate_acceptance(receipt, package, args.source)
    original = single(directory, 'nearby-modern-ui.png', 4 * 1024**2)
    output = ROOT / 'test-results/native-nearby-ui/nearby-modern-ui.png'
    output.parent.mkdir(parents=True, exist_ok=False)
    shutil.copyfile(original, output)
    provenance = dict(source_run=args.run, source_revision=args.source, artifact_id=artifact['id'],
                      artifact_digest=artifact['digest'], original_sha256=hashlib.sha256(output.read_bytes()).hexdigest(),
                      original_bytes=output.stat().st_size, filename=original.name, emulator_only=True,
                      physical_device=False, generated_or_mock_image=False, release_modified=False)
    print('::notice title=Native nearby UI fixture provenance::' + json.dumps(provenance), flush=True)
    subprocess.run([sys.executable, str(ROOT / 'scripts/ci-preview.py'), str(output)], check=True)


if __name__ == '__main__':
    main()
