"""Anadolu Faz 2 — QR eşleme yükü (deneysel prototip).

Kodsuz akış korunur: QR, keşif (multicast) yerine hızlı başlangıçtır;
keşif ilanındaki cihaz seçilince aynı bilgiler kullanılabilir.
Yük: ogzpair1:<base64url(json)> — ana hattaki oguzkopru1 davet biçimiyle akraba,
ancak alanları Faz 2 'es eşleme anlatımına özeldir (cihaz kimliği/parmak izi).

Güvenlik notu: QR bir "tanışma" anıdır; parmak izi (fp) eşlemenin doğruluğunu
kullanıcı iki ekranda karşılaştırır. Bu modül yalnızca yük üretir/çözer;
ağ oturumu açmaz.
"""
from __future__ import annotations

import base64
import ipaddress
import json
import re
import unicodedata

PREFIX = "ogzpair1:"
VERSION = 1
MAX_PAYLOAD_CHARS = 1200

_KEYS = {"v", "id", "name", "host", "port", "secret", "fp"}
_ID = re.compile(r"[a-f0-9]{32}")
_HEX64 = re.compile(r"[a-f0-9]{64}")
_LOCAL_NETS = tuple(ipaddress.IPv4Network(n) for n in
                    ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16",
                     "169.254.0.0/16", "127.0.0.0/8"))


def _no_duplicates(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("Yinelenen protokol alanı")
        result[key] = value
    return result


def _name(value) -> str:
    if (not isinstance(value, str) or not value.strip() or len(value) > 80
            or len(value.encode("utf-8")) > 320
            or any(unicodedata.category(ch).startswith("C") for ch in value)):
        raise ValueError("Geçersiz cihaz adı")
    return value.strip()


def _local_host(value) -> str:
    try:
        ip = ipaddress.IPv4Address(value)
    except (ValueError, TypeError):
        raise ValueError("Yalnız sayısal yerel IPv4 adresi kullan") from None
    if not any(ip in net for net in _LOCAL_NETS):
        raise ValueError("Yalnız yerel ağ adresi kabul edilir")
    return str(ip)


def _validate(data: dict) -> dict:
    if set(data) != _KEYS:
        raise ValueError("Eşleme yükü alanları uygun değil")
    if data["v"] != VERSION:
        raise ValueError("Bilinmeyen eşleme sürümü")
    if not isinstance(data["id"], str) or not _ID.fullmatch(data["id"]):
        raise ValueError("Geçersiz cihaz kimliği")
    if not isinstance(data["secret"], str) or not _HEX64.fullmatch(data["secret"]):
        raise ValueError("Geçersiz eşleme sırrı")
    if not isinstance(data["fp"], str) or not _HEX64.fullmatch(data["fp"]):
        raise ValueError("Geçersiz parmak izi")
    if type(data["port"]) is not int or not 1024 <= data["port"] <= 65535:
        raise ValueError("Geçersiz bağlantı noktası")
    return {
        "v": VERSION,
        "id": data["id"],
        "name": _name(data["name"]),
        "host": _local_host(data["host"]),
        "port": data["port"],
        "secret": data["secret"],
        "fp": data["fp"],
    }


def make_payload(device_id, name, host, port, secret, fingerprint) -> str:
    data = _validate({
        "v": VERSION, "id": device_id, "name": name, "host": host,
        "port": port, "secret": secret, "fp": fingerprint,
    })
    raw = json.dumps(data, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    return PREFIX + base64.urlsafe_b64encode(raw).decode().rstrip("=")


def parse_payload(text) -> dict:
    if not isinstance(text, str) or len(text) > MAX_PAYLOAD_CHARS or not text.startswith(PREFIX):
        raise ValueError("Anadolu eşleme yükü gerekli")
    body = text[len(PREFIX):]
    padding = "=" * (-len(body) % 4)
    try:
        raw = base64.urlsafe_b64decode(body + padding)
        data = json.loads(raw.decode("utf-8"), object_pairs_hook=_no_duplicates)
    except (ValueError, UnicodeDecodeError) as exc:
        raise ValueError("Eşleme yükü çözülemiyor") from exc
    if not isinstance(data, dict):
        raise ValueError("Eşleme yükü nesne olmalı")
    return _validate(data)
