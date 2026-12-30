#!/usr/bin/env python3
"""OğuzDows Anadolu — Rıfkı rutinleri plan prototipi (Faz 4, deneysel).

Rutinler yalnızca PLANLANIR: bu sürüm hiçbir eylemi çalıştırmaz
(`applied: false`). Gerçek çalıştırma; eylem başına yetki kanıtı
(kurtarma kaydı için yazma alanı, bildirim için eşleme vb.) ister.
Şema sıkıdır: bilinmeyen eylem, bozuk saat ya da yinelenen kimlik
sessizce yutulmaz, açıkça reddedilir.

Dosya: ~/.local/state/oguzdows-anadolu/routines.json
  {"schema": 1, "routines": [
     {"id": "sabah-kaydi", "label": "Sabah kurtarma kaydı",
      "time": "09:00", "action": "recovery-create", "enabled": true}]}

Kullanım:
  anadolu-routines.py [--json] [--now 2026-12-30T09:00:00] [--file DOSYA]
"""
from __future__ import annotations

import argparse
import json
import re
import sys
import unicodedata
from datetime import datetime, timedelta
from pathlib import Path

SCHEMA = 1
ACTIONS = {"recovery-create", "legacy-report", "updater-check", "announce"}
MAX_ROUTINES = 32
_ID = re.compile(r"[a-z0-9][a-z0-9-]*")
_TIME = re.compile(r"([01][0-9]|2[0-3]):([0-5][0-9])")
DEFAULT_FILE = (Path.home() / ".local" / "state" / "oguzdows-anadolu"
                / "routines.json")


def _label(value) -> str:
    if (not isinstance(value, str) or not value.strip() or len(value) > 80
            or any(unicodedata.category(ch) == "Cc" for ch in value)):
        raise ValueError("Geçersiz rutin etiketi")
    return value.strip()


def validate_routine(value) -> dict:
    if not isinstance(value, dict) or set(value) != {"id", "label", "time",
                                                     "action", "enabled"}:
        raise ValueError("Rutin alanları uygun değil")
    if not isinstance(value["id"], str) or len(value["id"]) > 32 \
            or not _ID.fullmatch(value["id"]):
        raise ValueError("Geçersiz rutin kimliği")
    if not isinstance(value["time"], str) or not _TIME.fullmatch(value["time"]):
        raise ValueError("Rutin saati HH:MM olmalı (örn. 09:00)")
    if value["action"] not in ACTIONS:
        raise ValueError("Bilinmeyen rutin eylemi")
    if type(value["enabled"]) is not bool:
        raise ValueError("Rutin enabled alanı doğru/yanlış olmalı")
    return {"id": value["id"], "label": _label(value["label"]),
            "time": value["time"], "action": value["action"],
            "enabled": value["enabled"]}


def validate_routines(data) -> list:
    if not isinstance(data, dict) or data.get("schema") != SCHEMA:
        raise ValueError("Rutin şema sürümü 1 olmalı")
    routines = data.get("routines")
    if not isinstance(routines, list) or len(routines) > MAX_ROUTINES:
        raise ValueError("Rutin listesi uygun değil")
    validated = [validate_routine(r) for r in routines]
    ids = [r["id"] for r in validated]
    if len(ids) != len(set(ids)):
        raise ValueError("Yinelenen rutin kimliği")
    return validated


def parse_now(text: str) -> datetime:
    moment = datetime.fromisoformat(text)
    return moment.replace(tzinfo=None, microsecond=0)


def _at(moment: datetime, hhmm: str) -> datetime:
    hour, minute = (int(part) for part in hhmm.split(":"))
    return moment.replace(hour=hour, minute=minute, second=0, microsecond=0)


def due_routines(routines, now: datetime) -> list:
    stamp = now.strftime("%H:%M")
    return [r for r in routines if r["enabled"] and r["time"] == stamp]


def next_run(routine, now: datetime) -> datetime:
    candidate = _at(now, routine["time"])
    if candidate <= now:
        candidate += timedelta(days=1)
    return candidate


def build_report(routines, now: datetime, source: str) -> dict:
    upcoming = [
        {"id": r["id"], "at": next_run(r, now).isoformat(timespec="seconds")}
        for r in routines if r["enabled"]
    ]
    upcoming.sort(key=lambda item: item["at"])
    return {
        "now": now.isoformat(timespec="seconds"),
        "source": source,
        "due": due_routines(routines, now),
        "next": upcoming,
        "applied": False,
        "note": "Bu prototip eylem çalıştırmaz; yalnızca planı gösterir.",
    }


def load_routines(path) -> tuple[list, str]:
    target = Path(path)
    if not target.is_file():
        return [], "yok (dosya bulunamadı; boş liste)"
    try:
        data = json.loads(target.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        raise ValueError("Rutin dosyası okunamıyor") from exc
    return validate_routines(data), str(path)


def format_report(report: dict) -> str:
    lines = [
        "OğuzDows Anadolu — Rıfkı rutinleri (yalnız plan, eylem yok)",
        f"Şu an: {report['now']} · kaynak: {report['source']}",
    ]
    if report["due"]:
        lines.append("Vakti gelenler:")
        lines += [f"  - {r['id']} ({r['action']}): {r['label']}"
                  for r in report["due"]]
    else:
        lines.append("Vakti gelen rutin yok.")
    if report["next"]:
        lines.append("Sıradakiler:")
        lines += [f"  - {item['id']} -> {item['at']}" for item in report["next"]]
    return "\n".join(lines) + "\n"


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="OğuzDows Anadolu Rıfkı rutinleri plan prototipi")
    parser.add_argument("--file", default=str(DEFAULT_FILE),
                        help="rutin dosyası (varsayılan: ~/.local/state/...)")
    parser.add_argument("--now", help="değerlendirme zamanı (ISO; varsayılan: şimdi)")
    parser.add_argument("--json", action="store_true", help="JSON rapor bas")
    args = parser.parse_args(argv)

    try:
        routines, source = load_routines(args.file)
        now = parse_now(args.now) if args.now else datetime.now().replace(
            tzinfo=None, microsecond=0)
        report = build_report(routines, now, source)
    except (OSError, ValueError) as exc:
        print(f"anadolu-routines: {exc}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        sys.stdout.write(format_report(report))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
