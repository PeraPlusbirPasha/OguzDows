#!/usr/bin/env python3
"""Create an unsigned release manifest from repeat-build evidence.

This deliberately does not possess a publisher private key and cannot publish
any file. The release manager must compare independent candidate builds, obtain
an audit, then sign the exact output bytes with an offline Ed25519 key.
"""
import argparse
import hashlib
import json
import re
import sys
from datetime import datetime
from pathlib import Path

NAME = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]{0,127}$')
VERSION = re.compile(r'^[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9.-]+)?$')


def fail(message):
    raise SystemExit('RED: ' + message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--evidence', required=True, type=Path)
    parser.add_argument('--version', required=True)
    parser.add_argument('--published-at', required=True, help='ISO 8601 UTC, e.g. 2027-01-01T12:00:00Z')
    parser.add_argument('--recovery-url', required=True)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    if not VERSION.fullmatch(args.version): fail('sürüm biçimi geçersiz')
    try:
        if datetime.fromisoformat(args.published_at.replace('Z', '+00:00')).tzinfo is None: raise ValueError
    except ValueError: fail('yayın zamanı zaman dilimli ISO 8601 olmalı')
    if not args.recovery_url.startswith('https://'): fail('kurtarma URL’si HTTPS olmalı')
    try: evidence = json.loads(args.evidence.read_text(encoding='utf-8'))
    except (OSError, json.JSONDecodeError) as error: fail('aday kanıtı okunamadı: ' + str(error))
    required = {'schema_version', 'candidate_only', 'product', 'board', 'chip', 'flash_size_bytes',
                'source_revision', 'source_date_epoch', 'esp_idf_version', 'lvgl_commit', 'artifact'}
    if set(evidence) != required or evidence.get('candidate_only') is not True:
        fail('aday kanıtı yayın öncesi sözleşmeyle uyuşmuyor')
    artifact = evidence['artifact']
    if not isinstance(artifact, dict) or set(artifact) != {'name', 'offset', 'size', 'sha256'}:
        fail('aday kesimi geçersiz')
    source = args.evidence.parent / artifact['name']
    if not NAME.fullmatch(artifact['name']) or not source.is_file(): fail('aday firmware dosyası yok')
    bytes_ = source.read_bytes()
    if (len(bytes_) != artifact['size'] or hashlib.sha256(bytes_).hexdigest() != artifact['sha256']
            or not 0 < len(bytes_) <= 8 * 1024 * 1024):
        fail('aday firmware hash/boyut eşleşmiyor')
    manifest = {
        'schema_version': 1,
        'product': 'oguzdows-cep',
        'version': args.version,
        'published_at': args.published_at,
        'board': evidence['board'],
        'chip': evidence['chip'],
        'flash_size_bytes': evidence['flash_size_bytes'],
        'source_revision': evidence['source_revision'],
        'artifacts': [artifact],
        'recovery': {
            'documentation_url': args.recovery_url,
            'command_template': 'esptool.py --chip esp32s3 --port /dev/serial/by-id/CARDPUTER --baud 460800 write_flash --verify -z 0x0 ' + artifact['name'],
        },
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    # Stable, newline-terminated UTF-8 is the exact byte sequence to sign.
    args.output.write_bytes((json.dumps(manifest, ensure_ascii=False, sort_keys=True, indent=2) + '\n').encode('utf-8'))
    print('UNSIGNED manifest written:', args.output)
    print('Sign these exact bytes beside it as', args.output.name + '.sig', file=sys.stderr)


if __name__ == '__main__':
    main()
