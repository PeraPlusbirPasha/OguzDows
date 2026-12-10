#!/usr/bin/env python3
"""Validate the small, reviewable OğuzDows Cep content-catalog contract."""
import json
import re
import sys
from datetime import datetime
from pathlib import Path
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
TIME = re.compile(r'^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$')


def error(message):
    raise ValueError(message)


def https(value, name):
    if not isinstance(value, str) or urlsplit(value).scheme != 'https' or not urlsplit(value).netloc:
        error(name + ' HTTPS URL olmalı')


def timestamp(value, name):
    if not isinstance(value, str) or not TIME.fullmatch(value): error(name + ' UTC ISO 8601 olmalı')
    datetime.fromisoformat(value.replace('Z', '+00:00'))


def base(data, key):
    if data.get('schema_version') != 1 or not isinstance(data.get(key), list): error('katalog şeması geçersiz')
    policy = data.get('policy')
    if not isinstance(policy, dict) or not policy.get('remove_when') or not policy.get('report_url'): error('çıkarma politikası eksik')
    https(policy['report_url'], 'report_url')


def radio():
    data = json.loads((ROOT / 'catalog/radios.tr.json').read_text(encoding='utf-8')); base(data, 'stations')
    seen = set()
    for item in data['stations']:
        if not isinstance(item, dict) or item.get('id') in seen: error('radyo kimliği yok veya yinelenmiş')
        seen.add(item['id']); https(item.get('publisher_page_url'), 'publisher_page_url'); timestamp(item.get('last_checked_at'), 'last_checked_at')
        status = item.get('status')
        if status == 'ready':
            https(item.get('stream_url'), 'stream_url')
            if not isinstance(item.get('format'), str) or not isinstance(item.get('codec'), str): error('ready radyo format/codec ister')
            if item.get('device_compatibility') != 'accepted': error('ready radyo fiziksel kabul ister')
        elif status == 'host_verified_pending_device':
            # rc41: host ağ + codec zinciri doğrulandı, fiziksel kabul açık.
            https(item.get('stream_url'), 'stream_url')
            if not isinstance(item.get('format'), str) or not isinstance(item.get('codec'), str): error('doğrulanmış radyo format/codec ister')
            if item.get('device_compatibility') != 'host_verified': error('host doğrulaması bekleniyor')
            if item.get('observed_delivery', {}).get('protocol') != 'https-direct': error('doğrudan HTTPS akışı bekleniyor')
        elif status == 'pending_direct_stream_validation':
            if item.get('stream_url') is not None or item.get('format') is not None or item.get('codec') is not None:
                error('bekleyen radyonun tahmini akış/codec bilgisi olamaz')
            if item.get('device_compatibility') != 'unverified': error('bekleyen radyo uyumluluğu doğrulanmamış olmalı')
        else: error('bilinmeyen radyo durumu')


def news():
    data = json.loads((ROOT / 'catalog/news.tr.json').read_text(encoding='utf-8')); base(data, 'feeds')
    seen = set()
    for item in data['feeds']:
        if not isinstance(item, dict) or item.get('id') in seen: error('haber kimliği yok veya yinelenmiş')
        seen.add(item['id']); https(item.get('publisher_page_url'), 'publisher_page_url'); https(item.get('feed_url'), 'feed_url'); timestamp(item.get('last_checked_at'), 'last_checked_at')
        if item.get('feed_format') not in ('rss', 'atom'): error('haber feed biçimi rss veya atom olmalı')
        if item.get('status') not in ('pending_device_tls_parser_acceptance', 'ready',
                                      'host_verified_pending_device'): error('bilinmeyen haber durumu')


if __name__ == '__main__':
    try:
        radio(); news()
    except (OSError, json.JSONDecodeError, ValueError) as exc:
        print('RED:', exc, file=sys.stderr); raise SystemExit(2)
    print('Cardputer Türkiye radyo/haber katalog sözleşmesi geçti.')
