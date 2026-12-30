"""Anadolu Faz 2 (2. dilim) — eşlenmiş cihaz deposu.

QR eşleme (`pairing.py`) ile tanışan cihazlar burada saklanır.
Güvenlik ilkesi: eşleme sırrının kendisi ASLA saklanmaz; yalnızca
cihaz kimliği + sırrı + parmak izinden türetilen SHA-256 özeti tutulur.
Kimlik doğrulama sabit zamanlı karşılaştırmayla yapılır.
Dosya atomik yazılır (geçici dosya + rename) ve 0600 izinle bırakılır.
"""
from __future__ import annotations

import hashlib
import hmac
import json
import os
import platform
import secrets
import time
from pathlib import Path

from . import pairing

VERSION = 1


def _digest(device_id: str, secret: str, fingerprint: str) -> str:
    raw = f"{device_id}|{secret}|{fingerprint}".encode("utf-8")
    return hashlib.sha256(raw).hexdigest()


class PairedStore:
    def __init__(self, path):
        self.path = Path(path)
        self.devices: dict[str, dict] = {}
        self.self_record: dict | None = None
        if self.path.exists():
            try:
                data = json.loads(self.path.read_text(encoding="utf-8"))
            except (OSError, ValueError) as exc:
                raise ValueError("Eşleme deposu okunamıyor") from exc
            if (not isinstance(data, dict) or data.get("version") != VERSION
                    or not isinstance(data.get("devices"), dict)):
                raise ValueError("Eşleme deposu biçimi bozuk")
            self.devices = data["devices"]
            saved_self = data.get("self")
            if saved_self is not None:
                if not isinstance(saved_self, dict) or set(saved_self) != {"id", "name", "secret", "fp"}:
                    raise ValueError("Eşleme deposu öz kimliği bozuk")
                self.self_record = saved_self

    def _save(self) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        tmp = self.path.with_suffix(self.path.suffix + ".tmp")
        payload = json.dumps(
            {"version": VERSION, "devices": self.devices, "self": self.self_record},
            ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        with open(tmp, "wb") as fh:
            fh.write(payload)
        os.chmod(tmp, 0o600)
        os.replace(tmp, self.path)

    def ensure_self(self, name: str | None = None) -> dict:
        """Bu cihazın kendi kimliğini üretir ve saklar (bir kez).

        Kendi sırrı dosyada 0600 izinle tutulur (bu dosya zaten yalnızca
        sahibine açık). Parmak izi şimdilik kimlik+sırdan türetilir;
        ileride TLS pin'ine bağlanacaktır (Faz 2 notu).
        """
        if self.self_record is not None:
            return dict(self.self_record)
        device_id = secrets.token_hex(16)
        secret = secrets.token_hex(32)
        fingerprint = hashlib.sha256(f"{device_id}|{secret}".encode("utf-8")).hexdigest()
        self.self_record = {
            "id": device_id,
            "name": name or platform.node() or "OğuzDows cihazı",
            "secret": secret,
            "fp": fingerprint,
        }
        self._save()
        return dict(self.self_record)

    def own_pairing_payload(self, host: str, port: int) -> str:
        """Bu cihazın QR yükünü üretir (pairing.make_payload ile)."""
        own = self.ensure_self()
        return pairing.make_payload(own["id"], own["name"], host, port,
                                    own["secret"], own["fp"])

    def pair(self, payload: dict) -> dict:
        """QR yükünden (parse_payload çıktısı) bir cihazı eşler ve saklar."""
        data = pairing._validate(payload)
        record = {
            "name": data["name"],
            "host": data["host"],
            "port": data["port"],
            "fp": data["fp"],
            "secret_digest": _digest(data["id"], data["secret"], data["fp"]),
            "paired_at": int(time.time()),
        }
        self.devices[data["id"]] = record
        self._save()
        return dict(record)

    def revoke(self, device_id: str) -> bool:
        if device_id not in self.devices:
            return False
        del self.devices[device_id]
        self._save()
        return True

    def authenticate(self, device_id: str, secret: str) -> bool:
        record = self.devices.get(device_id)
        if record is None or not isinstance(secret, str):
            return False
        expected = _digest(device_id, secret, record["fp"])
        return hmac.compare_digest(record["secret_digest"], expected)

    def list_devices(self) -> list[dict]:
        """Özet içermeyen liste görünümü (UI için güvenli)."""
        return [
            {"id": device_id, "name": r["name"], "host": r["host"],
             "port": r["port"], "fp": r["fp"], "paired_at": r["paired_at"]}
            for device_id, r in sorted(self.devices.items())
        ]
