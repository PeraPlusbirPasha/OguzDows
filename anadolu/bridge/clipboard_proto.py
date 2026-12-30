"""Anadolu Faz 2 — pano senkronu protokol mantığı (deneysel prototip).

Tasarım notları (ayrıntı: anadolu/bridge/README.md):
- Pano yalnızca METİN taşır; üst sınır 256 KiB UTF-8.
- Her mesaj köken cihaz kimliği + artan sıra numarası + SHA-256 taşır.
- Yankı baskılama: kendi gönderdiğinin geri dönüşü ve yinelenen içerik
  yeniden uygulanmaz; bayat sıra numaraları yok sayılır.
- Bu modül taşıma katmanına dokunmaz: çerçeveleme yardımcıları soket üstü
  test için vardır; gerçek dağıtımda mesajlar eşlenmiş cihaz kanalından gider.
"""
from __future__ import annotations

import hashlib
import json
import re
import secrets
import time
import unicodedata

KIND = "clipboard"
VERSION = 1
MAX_TEXT_BYTES = 256 * 1024
MAX_FRAME_BYTES = 1024 * 1024

_KEYS = {"kind", "version", "id", "origin", "seq", "ts", "bytes", "sha256", "text"}
_HEX32 = re.compile(r"[a-f0-9]{32}")
_HEX64 = re.compile(r"[a-f0-9]{64}")
_ALLOWED_CTRL = {"\t", "\n", "\r"}


def _no_duplicates(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("Yinelenen protokol alanı")
        result[key] = value
    return result


def digest_text(text: str) -> str:
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def validate_text(text) -> str:
    """Pano metni kuralları: metin tipi, boyut ve denetim karakteri denetimi."""
    if not isinstance(text, str):
        raise ValueError("Pano metni metin olmalı")
    try:
        raw = text.encode("utf-8")
    except UnicodeEncodeError:
        raise ValueError("Pano metni UTF-8'e çevrilemiyor") from None
    if len(raw) > MAX_TEXT_BYTES:
        raise ValueError("Pano metni üst sınırın üstünde")
    for ch in text:
        if unicodedata.category(ch) == "Cc" and ch not in _ALLOWED_CTRL:
            raise ValueError("Pano metni denetim karakteri içeriyor")
    return text


def make_message(origin: str, text: str, seq: int, ts: int | None = None) -> dict:
    if not isinstance(origin, str) or not _HEX32.fullmatch(origin):
        raise ValueError("Geçersiz köken cihaz kimliği")
    if type(seq) is not int or seq < 1:
        raise ValueError("Geçersiz sıra numarası")
    text = validate_text(text)
    raw = text.encode("utf-8")
    return {
        "kind": KIND,
        "version": VERSION,
        "id": secrets.token_hex(16),
        "origin": origin,
        "seq": seq,
        "ts": int(time.time()) if ts is None else int(ts),
        "bytes": len(raw),
        "sha256": hashlib.sha256(raw).hexdigest(),
        "text": text,
    }


def parse_message(value) -> dict:
    """Sıkı çözümleme: alan kümesi birebir, tipler ve özet doğrulanır."""
    if isinstance(value, (bytes, bytearray)):
        if len(value) > MAX_FRAME_BYTES:
            raise ValueError("Protokol boyut sınırı")
        value = json.loads(bytes(value).decode("utf-8"), object_pairs_hook=_no_duplicates)
    if not isinstance(value, dict) or set(value) != _KEYS:
        raise ValueError("Pano mesajı alanları uygun değil")
    if value["kind"] != KIND or value["version"] != VERSION:
        raise ValueError("Bilinmeyen pano mesajı sürümü")
    if not isinstance(value["id"], str) or not _HEX32.fullmatch(value["id"]):
        raise ValueError("Geçersiz mesaj kimliği")
    if not isinstance(value["origin"], str) or not _HEX32.fullmatch(value["origin"]):
        raise ValueError("Geçersiz köken cihaz kimliği")
    if type(value["seq"]) is not int or value["seq"] < 1:
        raise ValueError("Geçersiz sıra numarası")
    if type(value["ts"]) is not int or value["ts"] < 0:
        raise ValueError("Geçersiz zaman damgası")
    if type(value["bytes"]) is not int or value["bytes"] < 0:
        raise ValueError("Geçersiz boyut")
    if not isinstance(value["sha256"], str) or not _HEX64.fullmatch(value["sha256"]):
        raise ValueError("Geçersiz özet")
    text = validate_text(value["text"])
    raw = text.encode("utf-8")
    if len(raw) != value["bytes"] or hashlib.sha256(raw).hexdigest() != value["sha256"]:
        raise ValueError("Pano özeti/boyutu uyuşmuyor")
    return value


def encode_message(message: dict) -> bytes:
    return json.dumps(message, ensure_ascii=False, separators=(",", ":")).encode("utf-8")


def frame(payload: bytes) -> bytes:
    """4 bayt büyük-uçlu uzunluk zarfı (yerel test ve prototip taşıması için)."""
    if len(payload) > MAX_FRAME_BYTES:
        raise ValueError("Protokol boyut sınırı")
    return len(payload).to_bytes(4, "big") + payload


def read_exact(sock, count: int) -> bytes:
    chunks = []
    remaining = count
    while remaining:
        chunk = sock.recv(remaining)
        if not chunk:
            raise ConnectionError("Bağlantı erken kapandı")
        chunks.append(chunk)
        remaining -= len(chunk)
    return b"".join(chunks)


def read_frame(sock) -> bytes:
    header = read_exact(sock, 4)
    length = int.from_bytes(header, "big")
    if length > MAX_FRAME_BYTES:
        raise ValueError("Protokol boyut sınırı")
    return read_exact(sock, length) if length else b""


class ClipboardSync:
    """İki uçlu pano eşitleme durum makinesi (yankı/bayat bastırmalı)."""

    def __init__(self, own_id: str):
        if not isinstance(own_id, str) or not _HEX32.fullmatch(own_id):
            raise ValueError("Geçersiz kendi cihaz kimliği")
        self.own_id = own_id
        self._seq = 0
        self._last_sent_hash: str | None = None
        self._last_applied_hash: str | None = None
        self._origin_seq: dict[str, int] = {}

    def note_local(self, text: str) -> dict | None:
        """Yerel pano değiştiğinde çağrılır. Gönderilecek mesaj ya da None (yankı)."""
        text = validate_text(text)
        digest = digest_text(text)
        if digest in (self._last_sent_hash, self._last_applied_hash):
            return None
        self._seq += 1
        self._last_sent_hash = digest
        return make_message(self.own_id, text, self._seq)

    def receive(self, value) -> str | None:
        """Gelen mesajı işler. Yerel panoya uygulanacak metin ya da None döner."""
        message = parse_message(value)
        origin = message["origin"]
        if origin == self.own_id:
            return None
        digest = message["sha256"]
        if digest == self._last_sent_hash:
            # Kendi metnimiz bize geri döndü (çok uçlu dağıtımda olabilir):
            # uygula ama yeniden gönderme.
            self._last_applied_hash = digest
            self._origin_seq[origin] = max(self._origin_seq.get(origin, 0), message["seq"])
            return message["text"]
        if message["seq"] <= self._origin_seq.get(origin, 0):
            return None  # bayat ya da yinelenen sıra
        self._origin_seq[origin] = message["seq"]
        if digest == self._last_applied_hash:
            return None
        self._last_applied_hash = digest
        return message["text"]
