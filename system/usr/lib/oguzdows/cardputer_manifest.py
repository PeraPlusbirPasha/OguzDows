"""Fail-closed contracts for OğuzDows Cep firmware manifests and local flash plans.

The desktop front end never trusts an arbitrary JSON checksum list. A release
manifest has an adjacent raw Ed25519 signature and must verify with the
root-owned publisher public key installed by an audited OğuzDows release. No
such key is shipped while Cardputer firmware is unpublished, so the release
flow deliberately rejects every candidate rather than pretending a download is
trusted. This module neither downloads firmware nor runs esptool.
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import stat
import subprocess
import tempfile
from datetime import datetime, timezone
from pathlib import Path

from local_tools import LocalToolError, open_regular

MANIFEST_MAX_BYTES = 256 * 1024
SIGNATURE_MAX_BYTES = 512
FIRMWARE_MAX_BYTES = 8 * 1024 * 1024
FLASH_SIZE_BYTES = 8 * 1024 * 1024
CHIP = 'esp32s3'
BOARD = 'm5stack-cardputer-adv'
PRODUCT = 'oguzdows-cep'
OPENSSL = '/usr/bin/openssl'
TRUSTED_RELEASE_KEY = '/usr/share/oguzdows/keys/cardputer-release-ed25519.pub'
SHA256_RE = re.compile(r'^[0-9a-f]{64}$')
NAME_RE = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]{0,127}$')
VERSION_RE = re.compile(r'^[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9.-]+)?$')
SERIAL_RE = re.compile(r'^/dev/(?:tty(?:ACM|USB)[0-9]+|serial/by-id/[A-Za-z0-9._+:-]+)$')


class FirmwareManifestError(LocalToolError):
    """Manifest, signature, selected artifact or port violates the narrow contract."""


def _read_bounded_regular(path, maximum, label):
    descriptor, details = open_regular(path, maximum)
    try:
        raw = bytearray()
        while len(raw) <= maximum:
            piece = os.read(descriptor, min(65536, maximum + 1 - len(raw)))
            if not piece:
                break
            raw.extend(piece)
        if len(raw) > maximum:
            raise FirmwareManifestError(label + ' desteklenen boyuttan büyük.')
        return bytes(raw), details
    finally:
        os.close(descriptor)


def _read_json(path):
    raw, details = _read_bounded_regular(path, MANIFEST_MAX_BYTES, 'Firmware manifesti')
    try:
        return json.loads(raw.decode('utf-8')), details, raw
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise FirmwareManifestError('Firmware manifesti geçerli UTF-8 JSON değil.') from error


def _required_string(data, key, pattern=None):
    value = data.get(key)
    if not isinstance(value, str) or not value or (pattern and not pattern.fullmatch(value)):
        raise FirmwareManifestError('Manifest alanı geçersiz: ' + key)
    return value


def _published_at(value):
    try:
        moment = datetime.fromisoformat(value.replace('Z', '+00:00'))
    except ValueError as error:
        raise FirmwareManifestError('Manifest yayın zamanı ISO 8601 olmalı.') from error
    if moment.tzinfo is None or moment.astimezone(timezone.utc).year < 2025:
        raise FirmwareManifestError('Manifest yayın zamanı güvenilir değil.')
    return value


def signature_path(manifest_path):
    return os.fspath(manifest_path) + '.sig'


def _trusted_public_key(path):
    """Read a key only from a sealed root-owned regular file, never a user path."""
    try:
        descriptor = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC)
    except OSError as error:
        raise FirmwareManifestError('Yayın doğrulama anahtarı pakette yok; Cardputer firmware henüz yayınlanmış değil.') from error
    try:
        details = os.fstat(descriptor)
        if (not stat.S_ISREG(details.st_mode) or details.st_uid != 0 or details.st_mode & (stat.S_IWGRP | stat.S_IWOTH)
                or details.st_size < 64 or details.st_size > 8192):
            raise FirmwareManifestError('Yayın doğrulama anahtarı güvenilir dosya özelliklerinde değil.')
        raw = os.read(descriptor, details.st_size + 1)
        if len(raw) != details.st_size or b'BEGIN PUBLIC KEY' not in raw:
            raise FirmwareManifestError('Yayın doğrulama anahtarı geçerli PEM değil.')
        return raw
    finally:
        os.close(descriptor)


def verify_manifest_signature(manifest_path, raw_manifest, trusted_key=TRUSTED_RELEASE_KEY):
    """Verify the raw signed bytes in private temporary files without TOCTOU paths."""
    signature, _details = _read_bounded_regular(signature_path(manifest_path), SIGNATURE_MAX_BYTES, 'Manifest imzası')
    if not 64 <= len(signature) <= SIGNATURE_MAX_BYTES:
        raise FirmwareManifestError('Manifest imzası beklenen boyutta değil.')
    key = _trusted_public_key(trusted_key)
    if not os.path.isfile(OPENSSL):
        raise FirmwareManifestError('OpenSSL yok; yayın imzası doğrulanamadı.')
    with tempfile.TemporaryDirectory(prefix='oguzdows-cep-') as directory:
        root = Path(directory)
        manifest_copy, signature_copy, key_copy = root / 'manifest.json', root / 'manifest.sig', root / 'release.pub'
        for path, payload in ((manifest_copy, raw_manifest), (signature_copy, signature), (key_copy, key)):
            path.write_bytes(payload); os.chmod(path, 0o600)
        result = subprocess.run([OPENSSL, 'pkeyutl', '-verify', '-pubin', '-inkey', str(key_copy), '-rawin',
                                 '-in', str(manifest_copy), '-sigfile', str(signature_copy)],
                                stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                text=True, errors='replace', timeout=15, check=False)
    if result.returncode:
        raise FirmwareManifestError('Manifest imzası OğuzDows yayın anahtarıyla doğrulanamadı.')
    return True


def load_manifest(path, *, require_signature=False, trusted_key=TRUSTED_RELEASE_KEY):
    """Parse a Cardputer ADV manifest; released plans additionally require a signature."""
    data, details, raw = _read_json(path)
    if require_signature:
        verify_manifest_signature(path, raw, trusted_key)
    if not isinstance(data, dict) or set(data) != {
            'schema_version', 'product', 'version', 'published_at', 'board', 'chip',
            'flash_size_bytes', 'source_revision', 'artifacts', 'recovery'}:
        raise FirmwareManifestError('Manifest alanları beklenen yayın sözleşmesiyle aynı değil.')
    if data['schema_version'] != 1 or data['product'] != PRODUCT or data['board'] != BOARD or data['chip'] != CHIP:
        raise FirmwareManifestError('Bu manifest OğuzDows Cep Cardputer ADV için değil.')
    _required_string(data, 'version', VERSION_RE)
    _published_at(_required_string(data, 'published_at'))
    _required_string(data, 'source_revision', re.compile(r'^[0-9a-f]{40}$'))
    if data['flash_size_bytes'] != FLASH_SIZE_BYTES:
        raise FirmwareManifestError('Manifestin flash boyutu Cardputer ADV profiliyle uyuşmuyor.')
    recovery = data['recovery']
    if not isinstance(recovery, dict) or set(recovery) != {'documentation_url', 'command_template'}:
        raise FirmwareManifestError('Kurtarma bilgisi eksik veya beklenmeyen alan içeriyor.')
    if not isinstance(recovery['documentation_url'], str) or not recovery['documentation_url'].startswith('https://'):
        raise FirmwareManifestError('Kurtarma belgesi HTTPS olmalı.')
    if not isinstance(recovery['command_template'], str) or not 1 <= len(recovery['command_template']) <= 1200:
        raise FirmwareManifestError('Kurtarma komut şablonu geçersiz.')
    rows = data['artifacts']
    if not isinstance(rows, list) or not 1 <= len(rows) <= 8:
        raise FirmwareManifestError('Manifest bir ila sekiz flash kesimi içermeli.')
    offsets, names, validated = set(), set(), []
    for row in rows:
        if not isinstance(row, dict) or set(row) != {'name', 'offset', 'size', 'sha256'}:
            raise FirmwareManifestError('Firmware kesimi beklenmeyen alan içeriyor.')
        name = row.get('name')
        offset, size, digest = row.get('offset'), row.get('size'), row.get('sha256')
        if not isinstance(name, str) or not NAME_RE.fullmatch(name) or name in names:
            raise FirmwareManifestError('Firmware kesim adı güvenli değil veya yinelenmiş.')
        if not isinstance(offset, int) or isinstance(offset, bool) or not 0 <= offset < FLASH_SIZE_BYTES:
            raise FirmwareManifestError('Firmware kesim ofseti geçersiz.')
        if not isinstance(size, int) or isinstance(size, bool) or not 0 < size <= FIRMWARE_MAX_BYTES:
            raise FirmwareManifestError('Firmware kesim boyutu geçersiz.')
        if offset + size > FLASH_SIZE_BYTES or offset in offsets:
            raise FirmwareManifestError('Firmware kesimi flash alanını aşıyor veya yineleniyor.')
        if not isinstance(digest, str) or not SHA256_RE.fullmatch(digest):
            raise FirmwareManifestError('Firmware SHA-256 değeri geçersiz.')
        names.add(name); offsets.add(offset); validated.append({'name': name, 'offset': offset, 'size': size, 'sha256': digest})
    ordered = sorted(validated, key=lambda row: row['offset'])
    for earlier, later in zip(ordered, ordered[1:]):
        if earlier['offset'] + earlier['size'] > later['offset']:
            raise FirmwareManifestError('Firmware kesimleri flash alanında çakışıyor.')
    return {'path': str(Path(path)), 'size': details.st_size, **data, 'artifacts': ordered,
            'signature_verified': require_signature}


def artifact_path(manifest, artifact):
    root = Path(manifest['path']).resolve().parent
    candidate = (root / artifact['name']).resolve()
    if candidate.parent != root:
        raise FirmwareManifestError('Firmware dosyası manifest klasörünün dışında olamaz.')
    return str(candidate)


def _private_staging_directory(path):
    try:
        details = os.stat(path)
    except OSError as error:
        raise FirmwareManifestError('Doğrulanmış firmware için özel hazırlık klasörü yok.') from error
    if (not stat.S_ISDIR(details.st_mode) or details.st_uid != os.geteuid()
            or details.st_mode & (stat.S_IRWXG | stat.S_IRWXO)):
        raise FirmwareManifestError('Firmware hazırlık klasörü özel ve yalnız kullanıcıya ait olmalı.')
    return os.fspath(path)


def hash_artifact(path, expected_size, expected_sha256, *, staging_directory=None, staged_name=None):
    """Hash accepted bytes and optionally copy them to a private immutable flash plan.

    The copy removes the path-replacement gap between checksum validation and
    esptool opening the file. The GTK process owns and removes the 0700 staging
    directory when its flash attempt ends.
    """
    descriptor, details = open_regular(path, FIRMWARE_MAX_BYTES)
    staged_path, staged_descriptor = None, None
    try:
        if details.st_size != expected_size:
            raise FirmwareManifestError('Firmware dosya boyutu manifestle eşleşmiyor.')
        if staging_directory is not None:
            staging_directory = _private_staging_directory(staging_directory)
            if not isinstance(staged_name, str) or not NAME_RE.fullmatch(staged_name):
                raise FirmwareManifestError('Hazırlanmış firmware adı güvenli değil.')
            staged_path = os.path.join(staging_directory, staged_name)
            staged_descriptor = os.open(staged_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_CLOEXEC, 0o600)
        digest = hashlib.sha256()
        remaining = details.st_size
        while remaining:
            block = os.read(descriptor, min(131072, remaining))
            if not block:
                raise FirmwareManifestError('Firmware dosyası okunurken beklenmedik son.')
            digest.update(block)
            if staged_descriptor is not None:
                view = memoryview(block)
                while view:
                    wrote = os.write(staged_descriptor, view)
                    if wrote <= 0:
                        raise FirmwareManifestError('Doğrulanmış firmware özel klasöre yazılamadı.')
                    view = view[wrote:]
            remaining -= len(block)
        actual = digest.hexdigest()
        if staged_descriptor is not None:
            os.fsync(staged_descriptor)
    except Exception:
        if staged_path:
            try: os.unlink(staged_path)
            except OSError: pass
        raise
    finally:
        if staged_descriptor is not None: os.close(staged_descriptor)
        os.close(descriptor)
    if actual != expected_sha256:
        if staged_path:
            try: os.unlink(staged_path)
            except OSError: pass
        raise FirmwareManifestError('Firmware SHA-256 değeri manifestle eşleşmiyor.')
    return {'path': staged_path or path, 'size': details.st_size, 'sha256': actual}


def verified_flash_plan(manifest_path, *, trusted_key=TRUSTED_RELEASE_KEY, staging_directory=None):
    manifest = load_manifest(manifest_path, require_signature=True, trusted_key=trusted_key)
    artifacts = []
    for artifact in manifest['artifacts']:
        artifacts.append({**artifact, **hash_artifact(artifact_path(manifest, artifact), artifact['size'], artifact['sha256'],
                                                                      staging_directory=staging_directory, staged_name=artifact['name'])})
    return {**manifest, 'artifacts': artifacts, 'staging_directory': staging_directory}


def serial_port(path):
    if not isinstance(path, (str, os.PathLike)):
        raise FirmwareManifestError('Seri port geçersiz.')
    value = os.fspath(path)
    if not SERIAL_RE.fullmatch(value):
        raise FirmwareManifestError('Yalnız /dev/ttyACM*, /dev/ttyUSB* veya /dev/serial/by-id/* seçilebilir.')
    try:
        details = os.stat(value)
    except OSError as error:
        raise FirmwareManifestError('Seçilen seri port açılamıyor: ' + str(error)) from error
    if not stat.S_ISCHR(details.st_mode):
        raise FirmwareManifestError('Seçilen yol karakter aygıtı değil.')
    return value


def esptool_command(port, plan, esptool='/usr/bin/esptool.py'):
    """Return argv—not a shell string. esptool rechecks chip identity at run time."""
    port = serial_port(port)
    if not isinstance(esptool, str) or not esptool.startswith('/'):
        raise FirmwareManifestError('esptool yolu mutlak olmalı.')
    command = [esptool, '--chip', CHIP, '--port', port, '--baud', '460800', 'write_flash', '--verify', '-z']
    for artifact in plan['artifacts']:
        command.extend([hex(artifact['offset']), artifact['path']])
    return command
