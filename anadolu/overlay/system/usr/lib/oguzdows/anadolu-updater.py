#!/usr/bin/env python3
"""OğuzDows Anadolu — Yükseltici kontrol prototipi (Faz 3, deneysel).

Bu araç İNDİRMEZ ve UYGULAMAZ: yalnızca geçerli ürün kaydı ile bir aday
ürün kaydını (product.json) sürümce karşılaştırır. Gerçek yükseltme;
imzalı özet doğrulaması, yedek noktası ve geri alma kanıtı ister —
sonraki dilimlerin işidir. Ağ erişimi yoktur.

Kullanım:
  anadolu-updater.py [--candidate product.json] [--current product.json]
  anadolu-updater.py --json ...
  anadolu-updater.py --apt-plan

--apt-plan, kurulu apt kaynağından (GitHub düz deposu) oguzdows-anadolu
paketi için apt-get simülasyonu gösterir; kendisi indirmez ya da
uygulamaz. Gerçek güncelleme: sudo apt update && sudo apt upgrade.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


def default_product_path() -> Path:
    """Kurulu düzende ../../share/oguzdows/product.json (repo overlay'inde de aynı)."""
    return (Path(__file__).resolve().parent.parent.parent
            / "share" / "oguzdows" / "product.json")


_REQUIRED = ("product", "version", "release_tag")


def candidate_from_product(value) -> dict:
    if not isinstance(value, dict):
        raise ValueError("Ürün kaydı nesne olmalı")
    for key in _REQUIRED:
        if not isinstance(value.get(key), str) or not value[key].strip():
            raise ValueError(f"Ürün kaydında geçersiz alan: {key}")
    url = value.get("release_url", "")
    if url and not str(url).startswith("https://"):
        raise ValueError("Sürüm adresi https olmalı")
    candidate = {key: value[key] for key in _REQUIRED}
    candidate["release_url"] = url or None
    return candidate


def parse_product(text: str) -> dict:
    try:
        value = json.loads(text)
    except ValueError as exc:
        raise ValueError("Ürün kaydı okunamıyor") from exc
    return candidate_from_product(value)


def _version_parts(version: str) -> list:
    parts = []
    for chunk in str(version).split("."):
        digits = ""
        for ch in chunk:
            if ch.isdigit():
                digits += ch
            else:
                break
        parts.append(int(digits) if digits else 0)
    return parts


def compare_versions(left: str, right: str) -> int:
    """-1/0/1: soldaki sağdakinden küçük/eşit/büyük (noktalı sayısal sürüm)."""
    a, b = _version_parts(left), _version_parts(right)
    width = max(len(a), len(b))
    a += [0] * (width - len(a))
    b += [0] * (width - len(b))
    return (a > b) - (a < b)


def check_update(current: dict, candidate: dict) -> dict:
    current = candidate_from_product(current)
    candidate = candidate_from_product(candidate)
    order = compare_versions(candidate["version"], current["version"])
    status = "available" if order > 0 else "current" if order == 0 else "ahead"
    return {
        "current": current,
        "candidate": candidate,
        "status": status,
        "applied": False,
        "note": "Bu prototip indirmez ve uygulamaz; yalnızca sürüm karşılaştırır.",
    }


def format_report(report: dict) -> str:
    cur, cand = report["current"], report["candidate"]
    lines = [
        "OğuzDows Anadolu — Yükseltici kontrolü (yalnız karşılaştırma, değişiklik yok)",
        f"Geçerli: {cur['product']} {cur['version']} ({cur['release_tag']})",
        f"Aday:    {cand['product']} {cand['version']} ({cand['release_tag']})",
        f"Durum:   {report['status']}",
    ]
    if report["status"] == "available" and cand.get("release_url"):
        lines.append(f"Sürüm adresi: {cand['release_url']}")
    return "\n".join(lines) + "\n"


def _read_product(path: Path) -> dict:
    return parse_product(Path(path).read_text(encoding="utf-8"))


def apt_plan() -> int:
    """apt-get üzerinden oguzdows-anadolu yükseltme simülasyonu.

    İndirmez ve uygulamaz; ağ işini apt yapar. apt-get yoksa 1 döner.
    """
    import shutil
    import subprocess

    if shutil.which("apt-get") is None:
        print("anadolu-updater: apt-get bulunamadı", file=sys.stderr)
        return 1
    res = subprocess.run(["apt-get", "-s", "upgrade", "oguzdows-anadolu"],
                         capture_output=True, text=True)
    sys.stdout.write(res.stdout)
    if res.stderr:
        sys.stderr.write(res.stderr)
    return 0 if res.returncode == 0 else 1


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="OğuzDows Anadolu Yükseltici kontrol prototipi")
    parser.add_argument("--current", help="geçerli product.json (varsayılan: kurulu kayıt)")
    parser.add_argument("--candidate", help="aday product.json (varsayılan: geçerli kayıt)")
    parser.add_argument("--json", action="store_true", help="JSON rapor bas")
    parser.add_argument("--apt-plan", action="store_true",
                         help="apt yükseltme simülasyonu göster (uygulamaz)")
    args = parser.parse_args(argv)
    if args.apt_plan:
        return apt_plan()

    try:
        current = _read_product(Path(args.current) if args.current
                                else default_product_path())
        candidate = (_read_product(Path(args.candidate)) if args.candidate
                     else current)
        report = check_update(current, candidate)
    except (OSError, ValueError) as exc:
        print(f"anadolu-updater: {exc}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        sys.stdout.write(format_report(report))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
