#!/usr/bin/env python3
"""Anadolu cihaz matrisini doğrular (Faz 4): veri + sayfa senkronu.

Kaynak: anadolu/devices.json. Sayfa (docs/anadolu/index.html) her kayıt
adını içermek zorundadır; aksi hâlde matris ile sayfa ayrı gerçekler
söyler. Bu denetim CI testlerinde de koşulur.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

SCRIPT = Path(__file__).resolve()
ANADOLU = SCRIPT.parents[1]
ROOT = ANADOLU.parent
DEFAULT_DEVICES = ANADOLU / "devices.json"
DEFAULT_PAGE = ROOT / "docs" / "anadolu" / "index.html"

_ARCHES = {"amd64", "arm64", "armhf", "i386"}
_BUILDS = {"pass", "fail", "not-built", "n-a"}
_BOOTS = {"pass", "fail", "untested", "planned", "n-a"}
_ID = re.compile(r"[a-z0-9][a-z0-9-]*")


def validate(data, page_text=None) -> list:
    errors = []
    if not isinstance(data, dict) or data.get("schema") != 1:
        return ["şema sürümü 1 olmalı"]
    devices = data.get("devices")
    if not isinstance(devices, list) or not devices or len(devices) > 64:
        return ["devices listesi boş olamaz (en çok 64 kayıt)"]
    seen = set()
    for index, device in enumerate(devices):
        where = f"kayıt[{index}]"
        if not isinstance(device, dict):
            errors.append(f"{where}: nesne olmalı")
            continue
        dev_id = device.get("id")
        if not isinstance(dev_id, str) or not _ID.fullmatch(dev_id):
            errors.append(f"{where}: geçersiz id")
            continue
        where = f"{dev_id}"
        if dev_id in seen:
            errors.append(f"{where}: yinelenen id")
        seen.add(dev_id)
        name = device.get("name")
        if not isinstance(name, str) or not name.strip() or len(name) > 80:
            errors.append(f"{where}: geçersiz ad")
        if device.get("arch") not in _ARCHES:
            errors.append(f"{where}: geçersiz mimari")
        if device.get("build") not in _BUILDS:
            errors.append(f"{where}: geçersiz build durumu")
        if device.get("boot") not in _BOOTS:
            errors.append(f"{where}: geçersiz boot durumu")
        notes = device.get("notes", "")
        if not isinstance(notes, str) or len(notes) > 200:
            errors.append(f"{where}: not 200 karakteri aşıyor")
        if page_text is not None and isinstance(name, str) and name not in page_text:
            errors.append(f"{where}: sayfada yok ({name})")
    return errors


def load_devices(path) -> dict:
    return json.loads(Path(path).read_text(encoding="utf-8"))


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Anadolu cihaz matrisini doğrular")
    parser.add_argument("--devices", default=str(DEFAULT_DEVICES))
    parser.add_argument("--page", default=str(DEFAULT_PAGE))
    args = parser.parse_args(argv)

    try:
        data = load_devices(args.devices)
        page_text = Path(args.page).read_text(encoding="utf-8")
    except (OSError, ValueError) as exc:
        print(f"check-devices: {exc}", file=sys.stderr)
        return 2
    errors = validate(data, page_text)
    if errors:
        for error in errors:
            print(f"check-devices: {error}", file=sys.stderr)
        return 2
    print(f"Cihaz matrisi OK ({len(data['devices'])} kayıt, sayfa senkron)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
