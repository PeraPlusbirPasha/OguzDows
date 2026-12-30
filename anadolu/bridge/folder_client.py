"""Anadolu Faz 2 (8. dilim) — klasör gönderim planı (gönderen tarafı saf mantık).

Plan = doğrulanmış manifesto (`folder_proto`) + manifesto girdisi başına
mevcut Köprü transfer teklifi. Sınırlar ana hat akışından aynen gelir:

- Gönderen tanımlayıcısı ana hattaki `descriptor` kurallarıyla birebir
  doğrulanır (id/isim/OS/tür); bu modül kendi gevşek biçimini uydurmaz.
- Her dosya tek dosyalık teklifle gider ve alıcı düz (klasörsüz) kaydeder;
  bu yüzden aynı dosya adı iki ayrı alt klasörde geçerse plan reddedilir
  (sessizce üst üste yazmak yerine). Dizin yapısının korunması mevcut
  akışın sınırıdır; bu modül onu gizlemez.
- Plan gönderim yapmaz: gerçek teklif/teslim, imajda ana hattın
  NearbyClient onay akışıyla ve (varsa) /v2/folders kaydıyla yapılır.
"""
from __future__ import annotations

import re
import unicodedata

from . import folder_proto as fp

_ID = re.compile(r"[a-f0-9]{32}")
_KINDS = {"pc", "pi", "android", "cardputer"}


def _text(value, maximum=80):
    """Ana hat `bridge_nearby.text` kuralının aynısı (kopya değil, aynı sınırlar)."""
    if (not isinstance(value, str) or not value.strip()
            or len(value) > maximum or len(value.encode("utf-8")) > maximum * 4
            or any(unicodedata.category(ch).startswith("C") for ch in value)):
        raise ValueError("Geçersiz cihaz adı / sürüm bilgisi")
    return value.strip()


def validate_sender(value) -> dict:
    if not isinstance(value, dict) or set(value) != {"id", "name", "os", "kind"}:
        raise ValueError("Cihaz bilgisi gerekli")
    if not isinstance(value["id"], str) or not _ID.fullmatch(value["id"]):
        raise ValueError("Cihaz türü / kimliği")
    if value["kind"] not in _KINDS:
        raise ValueError("Cihaz türü / kimliği")
    return {
        "id": value["id"],
        "name": _text(value["name"]),
        "os": _text(value["os"], 128),
        "kind": value["kind"],
    }


def build_plan(root, sender) -> dict:
    """Klasör ağacından manifesto + transfer teklifi planı üretir."""
    sender = validate_sender(sender)
    manifest = fp.build_manifest(root)
    offers = []
    seen_basenames = set()
    for entry in manifest["entries"]:
        basename = entry["path"].rsplit("/", 1)[-1]
        if basename in seen_basenames:
            raise ValueError(
                "Aynı dosya adı birden çok klasörde var; mevcut aktarım "
                "düz kaydeder, çakışmayı gizlemeyiz")
        seen_basenames.add(basename)
        offers.append({
            "path": entry["path"],
            "offer": {
                "sender": dict(sender),
                "file": {
                    "name": basename,
                    "bytes": entry["bytes"],
                    "sha256": entry["sha256"],
                },
            },
        })
    return {"manifest": manifest, "offers": offers}
