#!/usr/bin/env python3
"""Embed a built Cardputer .bin into the website installer (rc88).

Replaces the fw-b64 blob + FW_SHA in website/assets/rc41-installer.html,
the current-firmware hash/labels in tests/test_website_rc29.py (the frozen
rc29 hash 55f519... is never touched) and rc87 labels in
website/cardputer_install.py. Run by the cardputer-rc88-embed workflow in
CI (where release assets are downloadable), or locally with a local .bin.
"""
import base64
import hashlib
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OLD_SHA = "02360a9538eb17bc9ec6c74a2b0358bfefba809398b9dc24d272dfc5eb2b969e"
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
    html = html.replace("cardputer-v0.2.0-rc87", "cardputer-v0.2.0-rc88")
    html = html.replace("Gömülü rc87 imajının", "Gömülü rc88 imajının")
    installer.write_text(html, encoding="utf-8")

    # rc88: test-log sayfasi da ayni imaji tasimali (blob + fwmeta metni)
    testlog = ROOT / "docs/cardputer/test-log/index.html"
    tl = testlog.read_text(encoding="utf-8")
    tl, n = re.subn(
        r'id="fw-b64">.*?</script>',
        f'id="fw-b64">{blob}</script>',
        tl,
        count=1,
        flags=re.S,
    )
    if n != 1:
        raise SystemExit("embed: test-log fw-b64 bulunamadı")
    size_tr = f"{len(data):,}".replace(",", ".")
    tl = re.sub(
        r'<div class="meta" id="fwmeta">.*?</div>',
        f'<div class="meta" id="fwmeta">oguzdows-cep-cardputer-adv.bin · {size_tr} bayt · '
        f'0x0 birleşik imaj<br>SHA-256: {sha}</div>',
        tl,
        count=1,
        flags=re.S,
    )
    testlog.write_text(tl, encoding="utf-8")
    tl = re.sub(
        r'const FW_SHA = "[0-9a-f]{64}";',
        f'const FW_SHA = "{sha}";',
        tl,
        count=1,
    )
    # test-log aciklayici metinlerindeki surum etiketleri de guncellenmeli
    # (rc86 dongusunde canli sayfada rc84 etiketi kalintisi goruldu; bir daha olmasin)
    tl = tl.replace("cardputer-v0.2.0-rc87", "cardputer-v0.2.0-rc88")
    tl = tl.replace("Gömülü rc87 imajının", "Gömülü rc88 imajının")
    tl = tl.replace("rc87 sürekli log terminali", "rc88 sürekli log terminali")
    tl = tl.replace("rc87 kaynak kodu", "rc88 kaynak kodu")
    testlog.write_text(tl, encoding="utf-8")

    test_file = ROOT / "tests/test_website_rc29.py"
    test = test_file.read_text(encoding="utf-8")
    test = replace_required(test, OLD_SHA, sha, "test guncel hash")
    test = test.replace("rc87 yükle", "rc88 yükle")
    if FROZEN_RC29_SHA not in test:
        raise SystemExit("embed: dondurulmuş rc29 hash kayboldu; geri alınıyor")
    test_file.write_text(test, encoding="utf-8")

    install_py = ROOT / "website/cardputer_install.py"
    py = install_py.read_text(encoding="utf-8")
    py = py.replace("rc87 yükle", "rc88 yükle")
    py = py.replace("rc87 deneysel ön sürüm", "rc88 deneysel ön sürüm")
    py = py.replace("cardputer-v0.2.0-rc87", "cardputer-v0.2.0-rc88")
    install_py.write_text(py, encoding="utf-8")
    print("embed tamam: installer + test_website_rc29 + cardputer_install guncellendi")
    print(f"FW_SHA={sha}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
