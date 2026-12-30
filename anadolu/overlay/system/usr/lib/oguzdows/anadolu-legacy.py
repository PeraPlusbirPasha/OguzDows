#!/usr/bin/env python3
"""OğuzDows Anadolu — Eski Donanım Modu ölçüm+plan prototipi (Faz 3, deneysel).

Bu araç sistemi DEĞİŞTİRMEZ: yalnızca bellek ölçümüne (kendi beyanına
değil, /proc/meminfo değerlerine) dayanan bir profil ve uygulanacak
adımlar planı üretir. Adımların gerçekten uygulanması (xfconf/systemd
değişiklikleri) geri alma yolu kanıtlanmadan yapılmaz.

Kullanım:
  anadolu-legacy.py            insan-okunur rapor
  anadolu-legacy.py --json     makine-okunur rapor
  anadolu-legacy.py --meminfo DOSYA   (destek kaydı/donanım taklidi için)
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

PROC_MEMINFO = "/proc/meminfo"
_GIB_KIB = 1024 * 1024


def parse_meminfo(text: str) -> dict:
    """`MemTotal:  123 kB` satırlarını KiB tamsayılarına çevirir."""
    values = {}
    for line in text.splitlines():
        key, sep, rest = line.partition(":")
        if not sep:
            continue
        parts = rest.split()
        if not parts:
            continue
        try:
            values[key.strip()] = int(parts[0])
        except ValueError:
            continue
    return values


def memory_summary(meminfo: dict) -> dict:
    def mb(key):
        value = meminfo.get(key)
        return None if value is None else int(value) // 1024

    return {
        "total_mb": mb("MemTotal"),
        "available_mb": mb("MemAvailable"),
        "swap_total_mb": mb("SwapTotal"),
        "swap_free_mb": mb("SwapFree"),
    }


def recommend_profile(total_kib) -> dict:
    """Toplam belleğe göre profil; eşikler KiB cinsinden net ve testlidir."""
    if not isinstance(total_kib, int) or isinstance(total_kib, bool) or total_kib <= 0:
        raise ValueError("MemTotal bulunamadı ya da geçersiz")
    if total_kib <= 2 * _GIB_KIB:
        return {"profile": "ciddi", "total_kib": total_kib,
                "reason": "2 GiB ve altı bellek: canlı sistem ve tarayıcı aynı anda zorlanır"}
    if total_kib <= 4 * _GIB_KIB:
        return {"profile": "hafif", "total_kib": total_kib,
                "reason": "4 GiB ve altı bellek: efektler ve arka plan hizmetleri kısılmalı"}
    return {"profile": "standart", "total_kib": total_kib,
            "reason": "4 GiB üstü bellek: kısıt önerilmez"}


def build_plan(profile: str) -> list:
    """Uygulanacak adımların planı (veri). Bu prototip hiçbirini uygulamaz."""
    if profile == "ciddi":
        return [
            {"id": "compositor-off",
             "label": "Pencere efektlerini kapat",
             "detail": "xfwm4 birleşik oluşturucu ve gölge/animasyonlar kapatılır"},
            {"id": "autostart-slim",
             "label": "İsteğe bağlı başlangıçları durdur",
             "detail": "Pano dinleyicisi/tur gibi Anadolu yardımcıları oturumda başlatılmaz"},
            {"id": "swap-check",
             "label": "Takas alanını denetle",
             "detail": "Swap yoksa kurulumda takas/zram önerisi gösterilir"},
        ]
    if profile == "hafif":
        return [
            {"id": "effects-reduce",
             "label": "Efektleri azalt",
             "detail": "Animasyonlar kapatılır, oluşturucu açık kalabilir"},
            {"id": "autostart-slim",
             "label": "İsteğe bağlı başlangıçları durdur",
             "detail": "Pano dinleyicisi/tur gibi Anadolu yardımcıları oturumda başlatılmaz"},
        ]
    return []


def build_report(meminfo: dict) -> dict:
    recommendation = recommend_profile(meminfo.get("MemTotal"))
    return {
        "memory": memory_summary(meminfo),
        "recommendation": recommendation,
        "plan": build_plan(recommendation["profile"]),
        "applied": False,
        "note": "Bu prototip sistemi değiştirmez; yalnızca ölçüm ve plan üretir.",
    }


def format_report(report: dict) -> str:
    memory = report["memory"]
    rec = report["recommendation"]
    lines = [
        "OğuzDows Anadolu — Eski Donanım raporu (yalnız ölçüm, değişiklik yok)",
        f"Bellek: toplam {memory['total_mb']} MB · kullanılabilir {memory['available_mb']} MB · "
        f"takas {memory['swap_free_mb']}/{memory['swap_total_mb']} MB boş",
        f"Önerilen profil: {rec['profile']} — {rec['reason']}",
    ]
    if report["plan"]:
        lines.append("Planlanan adımlar (uygulanmadı):")
        lines += [f"  - {step['label']}: {step['detail']}" for step in report["plan"]]
    else:
        lines.append("Planlanan adım yok.")
    return "\n".join(lines) + "\n"


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="OğuzDows Anadolu Eski Donanım ölçüm+plan prototipi")
    parser.add_argument("--json", action="store_true", help="JSON rapor bas")
    parser.add_argument("--meminfo", default=PROC_MEMINFO,
                        help="okunacak meminfo dosyası (varsayılan: /proc/meminfo)")
    args = parser.parse_args(argv)

    try:
        report = build_report(parse_meminfo(Path(args.meminfo).read_text(
            encoding="utf-8", errors="replace")))
    except (OSError, ValueError) as exc:
        print(f"anadolu-legacy: {exc}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        sys.stdout.write(format_report(report))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
