"""Anadolu Faz 2 — klasör manifestosu (deneysel prototip).

Bir klasör gönderimi = bir manifesto + manifesto girdisi başına tek dosya
aktarımı. Manifesto sıkı doğrulanır: göreli POSIX yollar, kaçış yok,
yinelenen yol yok, toplamlar sınırlar içinde ve özetler gerçek.
Gerçek dağıtımda her dosya mevcut Köprü PUT akışıyla ayrıca gider;
bu modül yalnızca manifesto üretimi/doğrulaması ve güvenli hedef yolunu sağlar.
"""
from __future__ import annotations

import hashlib
import os
import re
import unicodedata

VERSION = 1
MAX_ENTRIES = 256
MAX_FILE_BYTES = 512 * 1024 * 1024
MAX_TOTAL_BYTES = 2 * 1024 * 1024 * 1024
MAX_PATH_BYTES = 200

_KEYS = {"version", "entries", "total_bytes"}
_ENTRY_KEYS = {"path", "bytes", "sha256"}
_SHA = re.compile(r"[a-f0-9]{64}")


def safe_relpath(value) -> str:
    """Gönderilebilir göreli yol kuralları (manifesto ve hedef yolu için ortak)."""
    if not isinstance(value, str) or not value or value in (".", ".."):
        raise ValueError("Geçersiz göreli yol")
    if "\\" in value or value.startswith("/"):
        raise ValueError("Yol yalnızca göreli POSIX olabilir")
    if len(value.encode("utf-8")) > MAX_PATH_BYTES:
        raise ValueError("Yol çok uzun")
    if any(unicodedata.category(ch) == "Cc" for ch in value):
        raise ValueError("Yol denetim karakteri içeriyor")
    parts = value.split("/")
    if any(part in ("", ".", "..") for part in parts):
        raise ValueError("Yol kaçış bileşeni içeriyor")
    return value


def _sha256_file(path) -> str:
    digest = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def build_manifest(root, *, max_entries=MAX_ENTRIES,
                   max_file_bytes=MAX_FILE_BYTES,
                   max_total_bytes=MAX_TOTAL_BYTES) -> dict:
    """Klasör ağacından manifesto üretir. Sembolik bağlar ve boş dizinler atlanır."""
    root = os.path.abspath(os.fspath(root))
    if not os.path.isdir(root):
        raise ValueError("Klasör bulunamadı")
    entries = []
    total = 0
    for dirpath, dirnames, filenames in os.walk(root, followlinks=False):
        dirnames[:] = sorted(d for d in dirnames
                             if not os.path.islink(os.path.join(dirpath, d)))
        for name in sorted(filenames):
            full = os.path.join(dirpath, name)
            if os.path.islink(full) or not os.path.isfile(full):
                continue
            rel = os.path.relpath(full, root).replace(os.sep, "/")
            safe_relpath(rel)
            size = os.path.getsize(full)
            if size > max_file_bytes:
                raise ValueError("Dosya klasör sınırının üstünde")
            total += size
            if total > max_total_bytes:
                raise ValueError("Klasör toplamı sınırın üstünde")
            entries.append({"path": rel, "bytes": size, "sha256": _sha256_file(full)})
            if len(entries) > max_entries:
                raise ValueError("Klasör girdi sayısı sınırın üstünde")
    entries.sort(key=lambda e: e["path"])
    return {"version": VERSION, "entries": entries, "total_bytes": total}


def validate_manifest(value) -> dict:
    """Sıkı manifesto doğrulaması. Geçerse normalize edilmiş manifesto döner."""
    if not isinstance(value, dict) or set(value) != _KEYS:
        raise ValueError("Manifesto alanları uygun değil")
    if value["version"] != VERSION:
        raise ValueError("Bilinmeyen manifesto sürümü")
    entries = value["entries"]
    total = value["total_bytes"]
    if not isinstance(entries, list) or len(entries) > MAX_ENTRIES:
        raise ValueError("Manifesto girdileri uygun değil")
    if type(total) is not int or total < 0 or total > MAX_TOTAL_BYTES:
        raise ValueError("Manifesto toplamı sınır dışında")
    seen = set()
    running = 0
    clean = []
    for entry in entries:
        if not isinstance(entry, dict) or set(entry) != _ENTRY_KEYS:
            raise ValueError("Manifesto girdisi alanları uygun değil")
        path = safe_relpath(entry["path"])
        if path in seen:
            raise ValueError("Yinelenen yol")
        seen.add(path)
        size, digest = entry["bytes"], entry["sha256"]
        if type(size) is not int or not 0 <= size <= MAX_FILE_BYTES:
            raise ValueError("Dosya boyutu sınır dışında")
        if not isinstance(digest, str) or not _SHA.fullmatch(digest):
            raise ValueError("Dosya özeti uygun değil")
        running += size
        if running > MAX_TOTAL_BYTES:
            raise ValueError("Manifesto toplamı sınırın üstünde")
        clean.append({"path": path, "bytes": size, "sha256": digest})
    if running != total:
        raise ValueError("Manifesto toplamı girdilerle uyuşmuyor")
    clean.sort(key=lambda e: e["path"])
    return {"version": VERSION, "entries": clean, "total_bytes": total}


def safe_target(destination, relpath):
    """Hedef yolunun varış dizini içinde kaldığını resolve ile doğrular."""
    from pathlib import Path
    rel = safe_relpath(relpath)
    base = Path(destination).resolve()
    target = (base / rel).resolve()
    if not target.is_relative_to(base):
        raise ValueError("Hedef yol varış dizininden kaçıyor")
    return target
