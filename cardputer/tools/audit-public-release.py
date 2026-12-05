#!/usr/bin/env python3
"""Audit the immutable public Cardputer ADV release before enabling Web Serial.

The workflow downloads every release asset again, verifies the detached Ed25519
manifest, checks the released firmware bytes, and refuses an asset set that
changed while it was being read.  It writes the narrow web release receipt only
when the separately recorded physical-acceptance scope is complete.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import re
import subprocess
import sys
from datetime import datetime
from pathlib import Path

PRODUCT = 'oguzdows-cep'
BOARD = 'm5stack-cardputer-adv'
CHIP = 'esp32s3'
FLASH_SIZE_BYTES = 8 * 1024 * 1024
TAG_RE = re.compile(r'^cardputer-v([0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9.-]+)?)$')
REVISION_RE = re.compile(r'^[0-9a-f]{40}$')
SHA256_RE = re.compile(r'^[0-9a-f]{64}$')
PUBLIC_SPKI_PREFIX = bytes.fromhex('302a300506032b6570032100')
HARDWARE_FIELDS = {
    'physical_cardputer_adv', 'usb_serial', 'display', 'keyboard',
    'web_serial_flash', 'recovery_documented',
}
BASE_SCOPE_FIELDS = (
    'display_orientation_and_offsets', 'tca8418_navigation_and_fn_mapping',
    'nvs_theme_persistence', 'usb_serial_installation', 'web_serial_installation',
    'recovery_flow',
)
# Releases >= 0.2.0 enable real peripherals; every added subsystem must carry
# its own physical-hardware acceptance before Web Serial can be activated.
V020_SCOPE_FIELDS = (
    'tca8418_full_56_key_turkish_text',
    'sdspi_media_and_notes',
    'es8311_playback_and_opt_in_mic',
    'bmi270_imu',
    'nec_ir_transmit',
    'wifi_https_rss_and_mp3',
    'battery_adc_and_idle_dim',
    'ab_ota_rollback_confirmation',
)


def fail(message: str) -> None:
    raise SystemExit('RED: ' + message)


def load_json(path: Path, label: str):
    try:
        return json.loads(path.read_text(encoding='utf-8'))
    except (OSError, json.JSONDecodeError) as error:
        fail(label + ' okunamadı: ' + str(error))


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def release_asset_url(repository: str, tag: str, name: str) -> str:
    return repository + '/releases/download/' + tag + '/' + name


def validate_release_metadata(metadata, *, repository: str, tag: str, revision: str, names: set[str]):
    """Return a stable snapshot plus the release's uploaded-asset metadata."""
    if not isinstance(metadata, dict):
        fail('GitHub Release metadatası nesne değil.')
    if (metadata.get('tag_name') != tag or metadata.get('target_commitish') != revision
            or metadata.get('draft') is not False or metadata.get('prerelease') is not False
            or metadata.get('html_url') != repository + '/releases/tag/' + tag):
        fail('GitHub Release etiketi, commit hedefi veya yayın durumu beklenenle eşleşmiyor.')
    rows = metadata.get('assets')
    if not isinstance(rows, list) or len(rows) != len(names):
        fail('GitHub Release varlık sayısı beklenenle eşleşmiyor.')
    assets = {}
    for row in rows:
        if not isinstance(row, dict):
            fail('GitHub Release varlık kaydı geçersiz.')
        name = row.get('name')
        size = row.get('size')
        url = row.get('browser_download_url')
        if (not isinstance(name, str) or name in assets or name not in names
                or not isinstance(size, int) or isinstance(size, bool) or size <= 0
                or row.get('state') != 'uploaded'
                or url != release_asset_url(repository, tag, name)):
            fail('GitHub Release varlık adı, boyutu veya URL’si geçersiz.')
        assets[name] = {'name': name, 'url': url, 'size': size, 'sha256': None}
    snapshot = {
        'id': metadata.get('id'),
        'tag_name': metadata.get('tag_name'),
        'target_commitish': metadata.get('target_commitish'),
        'draft': metadata.get('draft'),
        'prerelease': metadata.get('prerelease'),
        'html_url': metadata.get('html_url'),
        'assets': [(item['name'], item['size'], item['url']) for item in sorted(assets.values(), key=lambda value: value['name'])],
    }
    if not isinstance(snapshot['id'], int) or isinstance(snapshot['id'], bool) or snapshot['id'] <= 0:
        fail('GitHub Release kimliği geçersiz.')
    return snapshot, assets


def publisher_jwk(public_key: Path):
    try:
        der = subprocess.check_output(
            ['openssl', 'pkey', '-pubin', '-in', str(public_key), '-pubout', '-outform', 'DER'],
            text=False,
        )
    except (OSError, subprocess.CalledProcessError) as error:
        fail('Yayın açık anahtarı okunamadı: ' + str(error))
    if len(der) != 44 or not der.startswith(PUBLIC_SPKI_PREFIX):
        fail('Yayın açık anahtarı Ed25519 SPKI değil.')
    return {'kty': 'OKP', 'crv': 'Ed25519', 'x': base64.urlsafe_b64encode(der[-32:]).rstrip(b'=').decode('ascii')}


def verify_signature(public_key: Path, manifest: Path, signature: Path) -> None:
    try:
        subprocess.run(
            ['openssl', 'pkeyutl', '-verify', '-pubin', '-inkey', str(public_key), '-rawin',
             '-in', str(manifest), '-sigfile', str(signature)],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        )
    except (OSError, subprocess.CalledProcessError) as error:
        fail('Ed25519 manifest imzası doğrulanamadı: ' + str(error))


def validate_manifest(manifest_path: Path, firmware: Path, *, version: str, revision: str, recovery_url: str):
    raw = manifest_path.read_bytes()
    try:
        manifest = json.loads(raw.decode('utf-8'))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        fail('Firmware manifesti geçerli UTF-8 JSON değil: ' + str(error))
    expected = {
        'schema_version', 'product', 'version', 'published_at', 'board', 'chip',
        'flash_size_bytes', 'source_revision', 'artifacts', 'recovery',
    }
    if not isinstance(manifest, dict) or set(manifest) != expected:
        fail('Firmware manifest alanları dar yayın sözleşmesiyle eşleşmiyor.')
    if (manifest.get('schema_version') != 1 or manifest.get('product') != PRODUCT
            or manifest.get('version') != version or manifest.get('board') != BOARD
            or manifest.get('chip') != CHIP or manifest.get('flash_size_bytes') != FLASH_SIZE_BYTES
            or manifest.get('source_revision') != revision):
        fail('Firmware manifest hedef/sürüm/kaynak sözleşmesiyle eşleşmiyor.')
    try:
        stamp = datetime.fromisoformat(str(manifest['published_at']).replace('Z', '+00:00'))
    except ValueError:
        fail('Firmware manifest yayın zamanı geçersiz.')
    if stamp.tzinfo is None:
        fail('Firmware manifest yayın zamanında zaman dilimi yok.')
    recovery = manifest.get('recovery')
    if (not isinstance(recovery, dict) or set(recovery) != {'documentation_url', 'command_template'}
            or recovery.get('documentation_url') != recovery_url
            or not isinstance(recovery.get('command_template'), str)
            or not recovery['command_template'].startswith('esptool.py --chip esp32s3 ')):
        fail('Firmware manifest kurtarma sözleşmesiyle eşleşmiyor.')
    rows = manifest.get('artifacts')
    if not isinstance(rows, list) or len(rows) != 1:
        fail('Firmware manifest tam olarak bir ham flash kesimi içermeli.')
    artifact = rows[0]
    if not isinstance(artifact, dict) or set(artifact) != {'name', 'offset', 'size', 'sha256'}:
        fail('Firmware manifest kesimi geçersiz.')
    if (artifact.get('name') != firmware.name or artifact.get('offset') != 0
            or not isinstance(artifact.get('size'), int) or isinstance(artifact.get('size'), bool)
            or artifact['size'] != firmware.stat().st_size
            or not isinstance(artifact.get('sha256'), str) or not SHA256_RE.fullmatch(artifact['sha256'])
            or artifact['sha256'] != digest(firmware)):
        fail('Firmware manifest kesimi indirilen dosyayla eşleşmiyor.')
    return manifest, artifact


def validate_hardware_acceptance(path: Path, *, version: str, revision: str):
    record = load_json(path, 'Donanım kabul kaydı')
    expected = {
        'schema_version', 'product', 'board', 'version', 'source_revision',
        'accepted_at', 'hardware_acceptance', 'scope', 'not_accepted',
    }
    if not isinstance(record, dict) or set(record) != expected:
        fail('Donanım kabul kaydı beklenen şemayla eşleşmiyor.')
    if (record.get('schema_version') != 1 or record.get('product') != PRODUCT
            or record.get('board') != BOARD or record.get('version') != version
            or record.get('source_revision') != revision
            or not isinstance(record.get('accepted_at'), str)):
        fail('Donanım kabul kaydı hedef/sürüm/kaynak sözleşmesiyle eşleşmiyor.')
    hardware = record.get('hardware_acceptance')
    if not isinstance(hardware, dict) or set(hardware) != HARDWARE_FIELDS or any(hardware.get(key) is not True for key in HARDWARE_FIELDS):
        fail('Donanım kabul kaydı Web Serial yayın kapısını açmıyor.')
    version_parts = tuple(int(part) for part in version.split('-')[0].split('.'))
    required_scope = BASE_SCOPE_FIELDS + (V020_SCOPE_FIELDS if version_parts >= (0, 2, 0) else ())
    scope = record.get('scope')
    if not isinstance(scope, dict) or any(scope.get(key) is not True for key in required_scope):
        fail('Donanım kabul kaydının doğrulanan kapsamı eksik.')
    if not isinstance(record.get('not_accepted'), list) or not record['not_accepted']:
        fail('Donanım kabul kaydı doğrulanmamış alanları açıkça ayırmalı.')
    return hardware


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--directory', required=True, type=Path, help='GitHub Release varlıklarının indirildiği dizin')
    parser.add_argument('--release-before', required=True, type=Path)
    parser.add_argument('--release-after', required=True, type=Path)
    parser.add_argument('--public-key', required=True, type=Path)
    parser.add_argument('--hardware-acceptance', required=True, type=Path)
    parser.add_argument('--repository', required=True)
    parser.add_argument('--tag', required=True)
    parser.add_argument('--source-revision', required=True)
    parser.add_argument('--recovery-url', required=True)
    parser.add_argument('--run-id', required=True, type=int)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()

    tag_match = TAG_RE.fullmatch(args.tag)
    if not tag_match or not REVISION_RE.fullmatch(args.source_revision) or args.run_id <= 0:
        fail('Yayın etiketi, kaynak commit’i veya denetim koşu kimliği geçersiz.')
    version = tag_match.group(1)
    if not args.repository.startswith('https://github.com/') or not args.recovery_url.startswith('https://'):
        fail('Yayın veya kurtarma URL’si HTTPS GitHub sözleşmesiyle eşleşmiyor.')

    firmware_name = 'oguzdows-cep-cardputer-adv.bin'
    manifest_name = 'firmware-manifest.json'
    signature_name = manifest_name + '.sig'
    evidence_name = 'reproducibility.json'
    names = {firmware_name, manifest_name, signature_name, evidence_name}
    before, assets = validate_release_metadata(
        load_json(args.release_before, 'Ön yayın metadatası'), repository=args.repository,
        tag=args.tag, revision=args.source_revision, names=names,
    )
    after, _assets_after = validate_release_metadata(
        load_json(args.release_after, 'Son yayın metadatası'), repository=args.repository,
        tag=args.tag, revision=args.source_revision, names=names,
    )
    if before != after:
        fail('Varlıklar yeniden indirilirken GitHub Release değişti.')

    directory = args.directory.resolve()
    if not directory.is_dir():
        fail('İndirilen yayın dizini yok.')
    entries = {item.name for item in directory.iterdir() if item.is_file() and not item.is_symlink()}
    if entries != names:
        fail('İndirilen yayın varlık kümesi beklenenle eşleşmiyor.')
    for name, asset in assets.items():
        path = directory / name
        if path.stat().st_size != asset['size']:
            fail(name + ' GitHub metadatasındaki boyutla eşleşmiyor.')
        asset['sha256'] = digest(path)

    manifest_path = directory / manifest_name
    signature_path = directory / signature_name
    firmware_path = directory / firmware_name
    if signature_path.stat().st_size != 64:
        fail('Ed25519 manifest imzası 64 bayt değil.')
    key = publisher_jwk(args.public_key)
    verify_signature(args.public_key, manifest_path, signature_path)
    _manifest, artifact = validate_manifest(
        manifest_path, firmware_path, version=version, revision=args.source_revision,
        recovery_url=args.recovery_url,
    )
    evidence = load_json(directory / evidence_name, 'Tekrar üretim kanıtı')
    expected_evidence = {
        'schema_version', 'product', 'board', 'version', 'source_revision',
        'artifact', 'first_build_sha256', 'second_build_sha256', 'byte_identical',
    }
    if (not isinstance(evidence, dict) or set(evidence) != expected_evidence
            or evidence.get('schema_version') != 1 or evidence.get('product') != PRODUCT
            or evidence.get('board') != BOARD or evidence.get('version') != version
            or evidence.get('source_revision') != args.source_revision
            or evidence.get('artifact') != artifact or evidence.get('byte_identical') is not True
            or evidence.get('first_build_sha256') != artifact['sha256']
            or evidence.get('second_build_sha256') != artifact['sha256']):
        fail('Tekrar üretim kanıtı indirilen firmware ile eşleşmiyor.')
    hardware = validate_hardware_acceptance(
        args.hardware_acceptance, version=version, revision=args.source_revision,
    )

    receipt = {
        'schema_version': 1,
        'published': True,
        'draft': False,
        'prerelease': False,
        'tag': args.tag,
        'version': version,
        'product': PRODUCT,
        'board': BOARD,
        'chip': CHIP,
        'flash_size_bytes': FLASH_SIZE_BYTES,
        'source_revision': args.source_revision,
        'tag_target': args.source_revision,
        'release_url': args.repository + '/releases/tag/' + args.tag,
        'publisher_key': key,
        'manifest': assets[manifest_name],
        'signature': assets[signature_name],
        'artifacts': [{**assets[firmware_name], 'offset': artifact['offset']}],
        'recovery_url': args.recovery_url,
        'hardware_acceptance': hardware,
        'release_download_audit': {
            'conclusion': 'success',
            'source_revision': args.source_revision,
            'run_id': args.run_id,
            'manifest_signature_verified': True,
            'all_assets_redownloaded_and_hashed': True,
            'browser_web_serial_reviewed': True,
            'release_modified': False,
        },
    }
    if args.output.exists():
        fail('Yayın makbuzu zaten var; değiştirilemez.')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(receipt, ensure_ascii=False, sort_keys=True, indent=2) + '\n', encoding='utf-8')
    print('AUDIT OK:', args.output)
    print('firmware sha256:', artifact['sha256'])


if __name__ == '__main__':
    main()
