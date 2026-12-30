#!/usr/bin/env python3
"""OğuzDows Anadolu — Kurtarma Noktası kayıt prototipi (Faz 3, deneysel).

Bu sürüm GERİ YÜKLEME YAPMAZ (bilerek): yalnızca sistem durumunun
özetlenebilir kaydını tutar (kurulu paket sürümleri + izlenen yapılandırma
dosyalarının SHA-256 özetleri). Geri alma; kök yetkisi, önyükleme
bütünlüğü ve Timeshift-benzeri güvenli yazma ister — sonraki dilimlerin
işidir, sessizce taklit edilmez.

Kayıtlar: ~/.local/state/oguzdows-anadolu/recovery-points/<zaman>.json

Kullanım:
  anadolu-recovery.py --create [--label "deneme öncesi"]
  anadolu-recovery.py --list
  anadolu-recovery.py --show <kayıt>
  anadolu-recovery.py --diff <eski> <yeni>
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import socket
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

SCHEMA = 1
STATE_DIR = Path.home() / ".local" / "state" / "oguzdows-anadolu" / "recovery-points"
MAX_HASH_BYTES = 16 * 1024 * 1024
WATCH_FILES = (
    "/etc/hostname",
    "/etc/fstab",
    "/etc/os-release",
    "~/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-desktop.xml",
    "~/.config/oguzdows-anadolu/paired.json",
)


def sha256_stream(path: Path) -> str:
    digest = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 64), b""):
            digest.update(chunk)
    return digest.hexdigest()


def describe_file(path) -> dict:
    """Dosyanın varlık/boyut/özet bilgisi; okunamaz ya da büyükse açıkça işaretli."""
    target = Path(os.path.expanduser(str(path)))
    shown = str(path)
    if not target.is_file():
        return {"path": shown, "exists": False, "bytes": None, "sha256": None}
    size = target.stat().st_size
    if size > MAX_HASH_BYTES:
        return {"path": shown, "exists": True, "bytes": size, "sha256": None,
                "skipped": "büyük dosya"}
    try:
        return {"path": shown, "exists": True, "bytes": size,
                "sha256": sha256_stream(target)}
    except OSError:
        return {"path": shown, "exists": True, "bytes": size, "sha256": None,
                "skipped": "okunamadı"}


def parse_packages(text: str) -> dict:
    """`dpkg-query` satırları (ad=sürüm) -> sözlük; bozuk satır atlanır."""
    packages = {}
    for line in text.splitlines():
        name, sep, version = line.partition("=")
        name = name.strip()
        if sep and name:
            packages[name] = version.strip()
    return packages


def read_packages() -> tuple[dict, str]:
    try:
        result = subprocess.run(
            ["dpkg-query", "-W", "-f=${Package}=${Version}\n"],
            capture_output=True, text=True, timeout=20, check=False)
        if result.returncode == 0:
            return parse_packages(result.stdout), "dpkg-query"
    except (OSError, subprocess.SubprocessError):
        pass
    return {}, "unavailable"


def build_record(created_at: str, packages: dict, files: dict,
                 host: str, label: str | None = None,
                 packages_source: str = "dpkg-query") -> dict:
    return {
        "schema": SCHEMA,
        "created_at": created_at,
        "host": host,
        "label": label,
        "packages_source": packages_source,
        "packages": dict(packages),
        "files": {str(k): dict(v) for k, v in files.items()},
    }


def record_name(record: dict) -> str:
    stamp = re.sub(r"[^0-9A-Za-z]+", "-", str(record.get("created_at", "kayit")))
    return stamp.strip("-")


def save_record(record: dict, state_dir=STATE_DIR) -> Path:
    state_dir = Path(state_dir)
    state_dir.mkdir(parents=True, exist_ok=True)
    path = state_dir / (record_name(record) + ".json")
    tmp = path.with_suffix(".json.tmp")
    tmp.write_text(json.dumps(record, ensure_ascii=False, indent=2) + "\n",
                   encoding="utf-8")
    os.replace(tmp, path)
    return path


def list_records(state_dir=STATE_DIR) -> list[str]:
    state_dir = Path(state_dir)
    if not state_dir.is_dir():
        return []
    return sorted(p.name for p in state_dir.glob("*.json"))


def resolve_record(name: str, state_dir=STATE_DIR) -> Path:
    """Üst dizin kaçışını reddeder; yalnızca kayıt adı kabul eder."""
    base = Path(state_dir).resolve()
    candidate = (base / Path(str(name)).name).resolve()
    if candidate.parent != base:
        raise ValueError("Geçersiz kurtarma noktası adı")
    if not candidate.is_file():
        raise ValueError(f"Kurtarma noktası bulunamadı: {name}")
    return candidate


def load_record(path) -> dict:
    try:
        data = json.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        raise ValueError("Kurtarma kaydı okunamıyor") from exc
    if (not isinstance(data, dict) or data.get("schema") != SCHEMA
            or not isinstance(data.get("packages"), dict)
            or not isinstance(data.get("files"), dict)):
        raise ValueError("Kurtarma kaydı biçimi bozuk")
    return data


def diff_records(old: dict, new: dict) -> dict:
    def package_changes(key_old, key_new):
        return {
            "added": sorted(set(key_new) - set(key_old)),
            "removed": sorted(set(key_old) - set(key_new)),
            "changed": sorted(k for k in set(key_old) & set(key_new)
                               if key_old[k] != key_new[k]),
        }

    old_files = old.get("files", {})
    new_files = new.get("files", {})
    file_changes = package_changes(old_files, new_files)
    file_changes["changed"] = [
        path for path in file_changes["changed"]
        if old_files[path].get("sha256") != new_files[path].get("sha256")
        or old_files[path].get("exists") != new_files[path].get("exists")
    ]
    return {
        "packages": package_changes(old.get("packages", {}), new.get("packages", {})),
        "files": file_changes,
    }


def format_diff(diff: dict) -> str:
    lines = []
    for section in ("packages", "files"):
        part = diff[section]
        lines.append(f"{section}: +{len(part['added'])} -{len(part['removed'])} "
                     f"~{len(part['changed'])}")
        for label in ("added", "removed", "changed"):
            for item in part[label]:
                mark = {"added": "+", "removed": "-", "changed": "~"}[label]
                lines.append(f"  {mark} {item}")
    return "\n".join(lines) + "\n"


def create_record(label=None, state_dir=STATE_DIR) -> Path:
    packages, source = read_packages()
    files = {shown: describe_file(shown) for shown in WATCH_FILES}
    record = build_record(
        datetime.now(timezone.utc).isoformat(timespec="seconds"),
        packages, files, socket.gethostname(), label=label,
        packages_source=source)
    return save_record(record, state_dir)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="OğuzDows Anadolu Kurtarma Noktası (kayıt prototipi)")
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--create", action="store_true", help="yeni kayıt oluştur")
    group.add_argument("--list", action="store_true", help="kayıtları listele")
    group.add_argument("--show", metavar="KAYIT", help="kaydı göster")
    group.add_argument("--diff", nargs=2, metavar=("ESKI", "YENI"),
                       help="iki kayıt arasındaki farkı göster")
    parser.add_argument("--label", help="--create için kısa etiket")
    args = parser.parse_args(argv)

    try:
        if args.create:
            path = create_record(label=args.label)
            print(f"Kurtarma noktası kaydedildi: {path.name}")
            return 0
        if args.list:
            names = list_records()
            print("\n".join(names) if names else "Kurtarma noktası yok.")
            return 0
        if args.show:
            record = load_record(resolve_record(args.show))
            print(json.dumps(record, ensure_ascii=False, indent=2))
            return 0
        old = load_record(resolve_record(args.diff[0]))
        new = load_record(resolve_record(args.diff[1]))
        sys.stdout.write(format_diff(diff_records(old, new)))
        return 0
    except (OSError, ValueError) as exc:
        print(f"anadolu-recovery: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
