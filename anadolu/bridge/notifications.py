"""Anadolu Faz 2 — bildirim köprüsü olay şeması ve kapısı (deneysel prototip).

Şema bilinçli olarak küçüktür: uygulama adı, başlık, gövde, zaman damgası.
Kapı (gate) aynı bildirimin yinelenmesini ve uygulama başına taşkını engeller;
içerik denetimi yapmaz. Gerçek dağıtımda olaylar Dexora köprüsünden beslenir.
"""
from __future__ import annotations

import hashlib
import time
import unicodedata
from collections import deque

MAX_APP = 64
MAX_TITLE = 120
MAX_BODY = 480
_KEYS = {"app", "title", "body", "ts"}


def _clean(value, maximum, *, allow_newline=False, label="alan"):
    if not isinstance(value, str) or len(value) > maximum:
        raise ValueError(f"Bildirim {label} uygun değil")
    for ch in value:
        if unicodedata.category(ch) == "Cc" and not (allow_newline and ch == "\n"):
            raise ValueError(f"Bildirim {label} denetim karakteri içeriyor")
    return value


def validate_notification(value) -> dict:
    if not isinstance(value, dict) or set(value) != _KEYS:
        raise ValueError("Bildirim alanları uygun değil")
    if type(value["ts"]) is not int or value["ts"] < 0:
        raise ValueError("Bildirim zaman damgası uygun değil")
    return {
        "app": _clean(value["app"], MAX_APP, label="uygulama adı"),
        "title": _clean(value["title"], MAX_TITLE, label="başlığı"),
        "body": _clean(value["body"], MAX_BODY, allow_newline=True, label="gövdesi"),
        "ts": value["ts"],
    }


def fingerprint(event: dict) -> str:
    raw = f"{event['app']}\x00{event['title']}\x00{event['body']}".encode("utf-8")
    return hashlib.sha256(raw).hexdigest()


class NotificationGate:
    """Yinelenen bildirimleri bastırır; uygulama başına en az aralığı uygular."""

    def __init__(self, *, window=60.0, min_interval=2.0, clock=time.monotonic, max_recent=256):
        self.window = float(window)
        self.min_interval = float(min_interval)
        self.clock = clock
        self.max_recent = int(max_recent)
        self._recent = deque()          # (zaman, parmak izi)
        self._last_by_app: dict[str, float] = {}

    def allow(self, value) -> bool:
        event = validate_notification(value)
        now = self.clock()
        while self._recent and now - self._recent[0][0] > self.window:
            self._recent.popleft()
        fp = fingerprint(event)
        if any(fp == old for _t, old in self._recent):
            return False
        last = self._last_by_app.get(event["app"])
        if last is not None and now - last < self.min_interval:
            return False
        self._recent.append((now, fp))
        while len(self._recent) > self.max_recent:
            self._recent.popleft()
        self._last_by_app[event["app"]] = now
        return True
