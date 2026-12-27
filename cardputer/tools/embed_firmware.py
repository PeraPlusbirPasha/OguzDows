#!/usr/bin/env python3
"""Embed a built Cardputer .bin into the website installer (rc54).

Replaces the fw-b64 blob + FW_SHA in website/assets/rc41-installer.html,
the current-firmware hash/labels in tests/test_website_rc29.py (the frozen
rc29 hash 55f519... is never touched) and rc53 labels in
website/cardputer_install.py. Run by the cardputer-rc54-embed workflow in
CI (where release assets are downloadable), or locally with a local .bin.
"""
import base64
import hashlib
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OLD_SHA = "291307244c1943c87dc7539056c8a7ff2ddd7ed43850263bc203f0c592441ef0"
FROZEN_RC29_SHA = "55f519fd63eedd219000c82a4fc04d8313838ad82459a0ab888eae84d9bb6b56"


def replace_required(text, old, new, label):
    if old not in text:
        raise SystemExit(f"embed: beklenen metin bulunamadı: {label}")
    return text.replace(old, new)


def main() -> int:
    if len(sys.argv) != 2:
        print("kullanim: embed_firmware.py <firmware.bin>")
        return 2
    data = Path(sys.argv[1]).read_bytes()
    if len(data) < 100_000:
        raise SystemExit("embed: .bin cok kucuk gorunuyor, durduruluyor")
    sha = hashlib.sha256(data).hexdigest()
    blob = base64.b64encode(data).decode("ascii")
    print(f"firmware bytes={len(data)} sha256={sha}")

    installer = ROOT / "website/assets/rc41-installer.html"
    html = installer.read_text(encoding="utf-8")
    html, n = re.subn(
        r'id="fw-b64">.*?</script>',
        f'id="fw-b64">{blob}</script>',
        html,
        count=1,
        flags=re.S,
    )
    if n != 1:
        raise SystemExit("embed: fw-b64 bulunamadı")
    html = replace_required(html, f'const FW_SHA = "{OLD_SHA}"',
                            f'const FW_SHA = "{sha}"', "FW_SHA")
    html = html.replace("cardputer-v0.2.0-rc53", "cardputer-v0.2.0-rc54")
    html = html.replace("Gömülü rc53 imajının", "Gömülü rc54 imajının")
    installer.write_text(html, encoding="utf-8")

    test_file = ROOT / "tests/test_website_rc29.py"
    test = test_file.read_text(encoding="utf-8")
    test = replace_required(test, OLD_SHA, sha, "test guncel hash")
    test = test.replace("rc53 yükle", "rc54 yükle")
    if FROZEN_RC29_SHA not in test:
        raise SystemExit("embed: dondurulmuş rc29 hash kayboldu; geri alınıyor")
    test_file.write_text(test, encoding="utf-8")

    install_py = ROOT / "website/cardputer_install.py"
    py = install_py.read_text(encoding="utf-8")
    py = py.replace("rc53 yükle", "rc54 yükle")
    py = py.replace("rc53 deneysel ön sürüm", "rc54 deneysel ön sürüm")
    py = py.replace("cardputer-v0.2.0-rc53", "cardputer-v0.2.0-rc54")
    install_py.write_text(py, encoding="utf-8")
    print("embed tamam: installer + test_website_rc29 + cardputer_install guncellendi")
    print(f"FW_SHA={sha}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
