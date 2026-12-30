"""Anadolu Faz 2 (3. dilim) — köprü daemon'una eklenen Anadolu uçları.

Bu modül ana hattaki `bridge_nearby` rotasının önüne takılır: yalnızca
Anadolu yollarını işler, diğer her isteği None ile ana hatta bırakır.
İmzası ana hat `route(method, path, headers, body)` ile aynıdır ve
(code, content_type, body_bytes) üçlüsü döner.

Uçlar:
- POST /v2/pair           QR yükü + tarayıcı kaydı ile eşleme kurar (oran sınırlı)
- POST /v2/clipboard      Eşli cihazdan pano mesajı (çerçeveli gövde)
- POST /v2/folders        Klasör manifestosu doğrular, kayıt batch'i açar
- POST /v2/notifications  Eşli cihazdan bildirim olayı (şema + kapı denetimli)
- GET  /v2/paired         Eşli cihaz listesi (kimlik doğrulamalı)

Kimlik doğrulama: X-Oguz-Device / X-Oguz-Secret başlıkları; eşleme deposu
sabit zamanlı karşılaştırma yapar. Dosyalar mevcut /v2/transfers akışıyla
ayrıca gönderilir (klasör batch'i yalnızca manifesto onayı ve kaydıdır).
"""
from __future__ import annotations

import json
import secrets
import time
from collections import deque
from pathlib import Path

from . import clipboard_proto as cp
from . import folder_proto as fp
from . import notifications as nt
from . import pairing as pairing_mod
from .channel import PairedChannel
from .pairing_store import PairedStore

PAIR_BODY_LIMIT = 8192
FOLDER_BODY_LIMIT = 64 * 1024
NOTIFICATION_BODY_LIMIT = 16 * 1024
PAIR_RATE = 20
PAIR_WINDOW = 60.0


class _HttpError(Exception):
    def __init__(self, code: int, text: str):
        super().__init__(text)
        self.code = code
        self.text = text


def _reply(value, code=200):
    body = json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    return code, "application/json", body


def _deny(code: int, text: str):
    return _reply({"error": text}, code)


def default_store_path() -> Path:
    return Path.home() / ".config" / "oguzdows-anadolu" / "paired.json"


class AnadoluRoutes:
    def __init__(self, store_path=None, *, clipboard_apply=None, clock=time.monotonic,
                 notification_apply=None, notification_gate=None):
        self.store = PairedStore(store_path or default_store_path())
        self.self_record = self.store.ensure_self()
        self.channel = PairedChannel(self.store, self.self_record["id"])
        self.clipboard_apply = clipboard_apply
        self.clock = clock
        self._pair_attempts = deque()
        self.batches: dict[str, dict] = {}
        self.notification_apply = notification_apply
        self.notification_gate = (notification_gate if notification_gate is not None
                                  else nt.NotificationGate(clock=clock))
        self.notifications = deque(maxlen=32)

    # -- yardımcılar -----------------------------------------------------
    @staticmethod
    def _headers(headers) -> dict:
        return {str(k).lower(): v for k, v in dict(headers).items()}

    def _auth(self, headers) -> str | None:
        device_id = headers.get("x-oguz-device", "")
        secret = headers.get("x-oguz-secret", "")
        if self.store.authenticate(device_id, secret):
            return device_id
        return None

    @staticmethod
    def _read(body, headers, limit: int) -> bytes:
        raw_length = headers.get("content-length", "0")
        try:
            length = int(raw_length)
        except (TypeError, ValueError):
            raise _HttpError(400, "Geçersiz içerik uzunluğu") from None
        if length < 0 or length > limit:
            raise _HttpError(413, "İstek gövdesi sınırın üstünde")
        data = body.read(length) if length else b""
        if len(data) != length:
            raise _HttpError(400, "Eksik istek gövdesi")
        return data

    @staticmethod
    def _json(data: bytes) -> dict:
        try:
            value = json.loads(data.decode("utf-8"),
                               object_pairs_hook=pairing_mod._no_duplicates)
        except ValueError:
            raise _HttpError(400, "Geçersiz JSON isteği") from None
        if not isinstance(value, dict):
            raise _HttpError(400, "İstek nesne olmalı")
        return value

    # -- ana yönlendirici -------------------------------------------------
    def handle(self, method, path, headers, body):
        """Anadolu yolu değilse None (ana hat devam eder)."""
        h = self._headers(headers)
        try:
            if path == "/v2/pair" and method == "POST":
                return self._pair(h, body)
            if path == "/v2/clipboard" and method == "POST":
                return self._clipboard(h, body)
            if path == "/v2/folders" and method == "POST":
                return self._folders(h, body)
            if path == "/v2/notifications" and method == "POST":
                return self._notifications(h, body)
            if path == "/v2/paired" and method == "GET":
                return self._paired(h)
        except _HttpError as exc:
            return _deny(exc.code, exc.text)
        return None

    # -- uçlar ------------------------------------------------------------
    def _pair(self, headers, body):
        now = self.clock()
        while self._pair_attempts and now - self._pair_attempts[0] > PAIR_WINDOW:
            self._pair_attempts.popleft()
        if len(self._pair_attempts) >= PAIR_RATE:
            raise _HttpError(429, "Çok sık eşleme denemesi")
        self._pair_attempts.append(now)
        value = self._json(self._read(body, headers, PAIR_BODY_LIMIT))
        if set(value) != {"payload", "scanner"}:
            raise _HttpError(400, "Eşleme isteği alanları uygun değil")
        try:
            offered = pairing_mod.parse_payload(value["payload"])
        except ValueError as exc:
            raise _HttpError(400, str(exc)) from None
        # Yük bu cihazın kendi QR'ından gelmek zorunda (sırrı eşleşmeli):
        if (offered["id"] != self.self_record["id"]
                or offered["secret"] != self.self_record["secret"]):
            raise _HttpError(403, "Eşleme yükü bu cihaz için değil")
        scanner = value["scanner"]
        if not isinstance(scanner, dict):
            raise _HttpError(400, "Tarayıcı kaydı uygun değil")
        record = {
            "v": 1,
            "id": scanner.get("id"), "name": scanner.get("name"),
            "host": scanner.get("host"), "port": scanner.get("port"),
            "secret": scanner.get("secret"), "fp": scanner.get("fp"),
        }
        try:
            stored = self.store.pair(record, pin=scanner.get("pin"))
        except ValueError as exc:
            raise _HttpError(400, str(exc)) from None
        return _reply({"paired": stored["name"], "id": scanner["id"]}, 201)

    def _clipboard(self, headers, body):
        device_id = self._auth(headers)
        if device_id is None:
            raise _HttpError(401, "Eşli cihaz doğrulanamadı")
        framed = self._read(body, headers, cp.MAX_FRAME_BYTES)
        if len(framed) < 4 or int.from_bytes(framed[:4], "big") != len(framed) - 4:
            raise _HttpError(400, "Pano çerçevesi bozuk")
        try:
            applied = self.channel.receive_payload(framed[4:], device_id,
                                                   headers.get("x-oguz-secret", ""))
        except PermissionError as exc:
            raise _HttpError(403, str(exc)) from None
        except ValueError as exc:
            raise _HttpError(400, str(exc)) from None
        if applied is not None and self.clipboard_apply is not None:
            try:
                self.clipboard_apply(applied, device_id)
            except Exception:
                raise _HttpError(500, "Pano uygulanamadı") from None
        return _reply({"applied": applied is not None, "origin": device_id})

    def _folders(self, headers, body):
        device_id = self._auth(headers)
        if device_id is None:
            raise _HttpError(401, "Eşli cihaz doğrulanamadı")
        value = self._json(self._read(body, headers, FOLDER_BODY_LIMIT))
        if set(value) != {"manifest"}:
            raise _HttpError(400, "Klasör isteği alanları uygun değil")
        try:
            manifest = fp.validate_manifest(value["manifest"])
        except ValueError as exc:
            raise _HttpError(400, f"Manifesto geçersiz: {exc}") from None
        batch_id = secrets.token_hex(16)
        self.batches[batch_id] = {
            "sender": device_id, "manifest": manifest, "created": int(time.time()),
        }
        return _reply({
            "batch_id": batch_id,
            "file_count": len(manifest["entries"]),
            "total_bytes": manifest["total_bytes"],
            "note": "Her dosya mevcut /v2/transfers akışıyla ayrıca gönderilir.",
        }, 201)

    def _notifications(self, headers, body):
        device_id = self._auth(headers)
        if device_id is None:
            raise _HttpError(401, "Eşli cihaz doğrulanamadı")
        value = self._json(self._read(body, headers, NOTIFICATION_BODY_LIMIT))
        try:
            event = nt.validate_notification(value)
        except ValueError as exc:
            raise _HttpError(400, f"Bildirim geçersiz: {exc}") from None
        fingerprint = nt.fingerprint(event)
        if not self.notification_gate.allow(event):
            return _reply({"shown": False, "reason": "duplicate_or_throttled",
                           "fingerprint": fingerprint})
        if self.notification_apply is not None:
            try:
                self.notification_apply(dict(event), device_id)
            except Exception:
                raise _HttpError(500, "Bildirim gösterilemedi") from None
        self.notifications.append({
            **event, "device": device_id, "received_at": int(time.time()),
        })
        return _reply({"shown": True, "fingerprint": fingerprint}, 201)

    def _paired(self, headers):
        if self._auth(headers) is None:
            raise _HttpError(401, "Eşli cihaz doğrulanamadı")
        return _reply({
            "devices": self.store.list_devices(),
            "self": {"id": self.self_record["id"], "name": self.self_record["name"]},
        })
