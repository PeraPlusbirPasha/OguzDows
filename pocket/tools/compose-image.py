#!/usr/bin/env python3
"""Compose a pi-gen tree for the OğuzDows Cep (Pocket) kiosk image.

This only writes files; it never needs root and never builds an image. The
output is a ``configuration`` directory with a ``config`` and a ready
``stage-pocket`` tree that ``build-image.sh`` copies into a pinned pi-gen.
"""
from __future__ import annotations

import argparse
import json
import secrets
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
POCKET = ROOT / "pocket"
LOCK = ROOT / "raspberrypi" / "pi-gen.lock.json"


def compose(arch: str, work: Path, password: str | None) -> dict:
    if arch not in ("armhf", "arm64"):
        raise SystemExit("Mimari armhf veya arm64 olmalı.")
    lock = json.loads(LOCK.read_text(encoding="utf-8"))
    entry = lock[arch]

    source_stage = POCKET / "pi-gen" / "stage-pocket"
    if not (source_stage / "prerun.sh").is_file():
        raise SystemExit("stage-pocket/prerun.sh eksik.")
    if not (source_stage / "00-shell" / "01-run.sh").is_file():
        raise SystemExit("stage-pocket/00-shell/01-run.sh eksik.")
    if not (source_stage / "00-shell" / "00-packages").is_file():
        raise SystemExit("stage-pocket/00-shell/00-packages eksik.")
    if not (source_stage / "EXPORT_IMAGE").is_file():
        raise SystemExit("stage-pocket/EXPORT_IMAGE eksik; imaj dışa aktarılmaz.")
    for name in ("app.py", "core.py", "VERSION", "run-pocket.sh"):
        if not (POCKET / name).is_file():
            raise SystemExit(f"pocket/{name} eksik.")
    if not (POCKET / "systemd" / "oguzdows-pocket.service.in").is_file():
        raise SystemExit("pocket/systemd/oguzdows-pocket.service.in eksik.")

    configuration = work / "configuration"
    if configuration.exists():
        shutil.rmtree(configuration)
    configuration.mkdir(parents=True)

    stage = configuration / "stage-pocket"
    shutil.copytree(source_stage, stage)
    runtime = stage / "00-shell" / "files" / "pocket"
    runtime.mkdir(parents=True, exist_ok=True)
    for name in ("app.py", "core.py", "VERSION", "run-pocket.sh"):
        shutil.copy2(POCKET / name, runtime / name)
    shutil.copy2(POCKET / "systemd" / "oguzdows-pocket.service.in", runtime / "oguzdows-pocket.service.in")

    password = password or secrets.token_urlsafe(24)
    config = f"""IMG_NAME=OguzDows-Pocket-{arch}
IMG_FILENAME=OguzDows-Pocket-{arch}
ARCHIVE_FILENAME=OguzDows-Pocket-{arch}
RELEASE=bookworm
FIRST_USER_NAME=oguz
FIRST_USER_PASS={password}
DISABLE_FIRST_BOOT_USER_RENAME=1
ENABLE_SSH=0
USE_QEMU=0
LOCALE_DEFAULT=tr_TR.UTF-8
KEYBOARD_KEYMAP=tr
KEYBOARD_LAYOUT=Turkish
TIMEZONE_DEFAULT=Europe/Istanbul
WPA_COUNTRY=TR
DEPLOY_COMPRESSION=xz
COMPRESSION_LEVEL=6
PI_GEN_RELEASE="OğuzDows Pocket"
STAGE_LIST="${{BASE_DIR}}/stage0 ${{BASE_DIR}}/stage1 ${{BASE_DIR}}/stage2 ${{BASE_DIR}}/stage-pocket"
"""
    (configuration / "config").write_text(config, encoding="utf-8")
    (configuration / "pi-gen.lock.json").write_text(
        json.dumps(
            {
                "repository": lock.get("repository"),
                "suite": lock.get("suite"),
                "arch": arch,
                "commit": entry["commit"],
                "archive_sha256": entry["archive_sha256"],
            },
            ensure_ascii=False,
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )
    return {
        "work": str(work),
        "configuration": str(configuration),
        "arch": arch,
        "commit": entry["commit"],
        "archive_sha256": entry["archive_sha256"],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", default="armhf", choices=("armhf", "arm64"))
    parser.add_argument("--work", required=True, type=Path)
    parser.add_argument("--user-pass", default=None, help="pi-gen build account password (random by default)")
    args = parser.parse_args()
    result = compose(args.arch, args.work.resolve(), args.user_pass)
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
