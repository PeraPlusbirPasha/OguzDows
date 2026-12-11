#!/usr/bin/env python3
"""Update rc41 site/installer sources for a freshly built firmware image.

Called by publish-rc41-memory-fix.sh after the ESP-IDF candidate artifact has
been downloaded and verified. It never talks to the network.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import re
from pathlib import Path

OLD_SHA = "5fb7665ad0a6887339ba35fe9deb47febb5da767c83a3c1aeb2586d134e62f63"
OLD_SIZE_TEXT = "1.529.024 bayt"

ROOT = Path(__file__).resolve().parents[2]


def replace(path: str, old: str, new: str, count: int = 1) -> None:
    p = ROOT / path
    s = p.read_text(encoding="utf-8")
    n = s.count(old)
    if n < count:
        raise SystemExit(f"{path}: expected at least {count} occurrence(s) of {old!r}, got {n}")
    p.write_text(s.replace(old, new), encoding="utf-8")


def replace_all(path: str, old: str, new: str) -> None:
    p = ROOT / path
    s = p.read_text(encoding="utf-8")
    if old not in s:
        return
    p.write_text(s.replace(old, new), encoding="utf-8")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", required=True)
    ap.add_argument("--run-url", required=True)
    ap.add_argument("--commit", required=True)
    args = ap.parse_args()

    binary = Path(args.bin)
    data = binary.read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    size = len(data)
    size_text = f"{size:,}".replace(",", ".") + " bayt"
    b64 = base64.b64encode(data).decode("ascii")

    # 1. Embedded installer: replace the firmware blob, SHA and visible size.
    p = ROOT / "website/assets/rc41-installer.html"
    s = p.read_text(encoding="utf-8")
    s, n = re.subn(
        r'(<script type="application/octet-stream" id="fw-b64">).*?(</script>)',
        lambda m: m.group(1) + b64 + m.group(2),
        s,
        count=1,
        flags=re.S,
    )
    if n != 1:
        raise SystemExit("fw-b64 blob not found in rc41 installer")
    s = s.replace(OLD_SHA, sha).replace(OLD_SIZE_TEXT, size_text)
    p.write_text(s, encoding="utf-8")

    # 2. Every checked-in page / test that pins the old digest or byte count.
    for rel in (
        "docs/cardputer/index.html",
        "docs/cardputer/rc41/rehber.html",
        "docs/cardputer/rc41/RELEASE-NOTES.md",
        "docs/web/rc41-integrated.js",
        "tests/test_website_rc29.py",
    ):
        replace_all(rel, OLD_SHA, sha)
        replace_all(rel, OLD_SIZE_TEXT, size_text)

    (ROOT / "docs/cardputer/rc41/SHA256SUMS").write_text(
        f"{sha}  oguzdows-cep-cardputer-adv.bin\n", encoding="utf-8"
    )

    # 3. Explain the memory fix in the generated page's source and rc41 notes.
    replace_all(
        "website/cardputer_install.py",
        "26 doğrudan HTTPS radyo, SD dosya yöneticisi, haber önbelleği ve tek-görev oturum yöneticisi.",
        "26 doğrudan HTTPS radyo, SD dosya yöneticisi, haber önbelleği, düzeltilmiş bellek kapısı, hafif tema ve tek-görev oturum yöneticisi.",
    )
    replace_all(
        "website/cardputer_install.py",
        "cihazda açılış/ses/radyo testi yoktur.",
        "cihazda açılış/ses/radyo testi yoktur. Bu imaj yanlış bellek kapısı regresyonunu ve hafif tema düzeltmesini içerir.",
    )

    notes = ROOT / "docs/cardputer/rc41/RELEASE-NOTES.md"
    text = notes.read_text(encoding="utf-8")
    marker = "## Açık sınırlar"
    if "## rc41 bellek kapısı düzeltmesi" not in text:
        section = f"""## rc41 bellek kapısı düzeltmesi

İlk rc41 imajında `oguz_session` iş bütçeleri (radyo 45 KiB, haber/Köprü 40 KiB) yanlışlıkla **tek bitişik heap bloğu** olarak isteniyordu; Wi-Fi/LVGL/FATFS/mbedTLS açıldıktan sonra hiçbir işlem açılamıyordu. Bu imajda bütçeler azaltılmadı; üstüne 8 KiB sistem rezervi ve ayrı bir bitişik-blok kontrolü eklendi. ~9 KiB kalıcı BSS geri alındı, tema hafifletildi. 60 KiB statik DIRAM CI kapısı korundu.

- Kaynak commit: `{args.commit}`
- ESP-IDF CI: {args.run_url}
- Yeni SHA-256: `{sha}`
- İmaj boyutu: {size_text}

"""
        if marker not in text:
            raise SystemExit("RELEASE-NOTES.md: '## Açık sınırlar' marker missing")
        text = text.replace(marker, section + marker, 1)
        notes.write_text(text, encoding="utf-8")

    # 4. Local release/notes docs: no longer "unpublished".
    release = ROOT / "cardputer/RELEASE_RC41.md"
    rtext = release.read_text(encoding="utf-8")
    start = rtext.find("## 6. Bellek regresyonu kaynak düzeltmesi")
    if start >= 0:
        rtext = rtext[:start] + f"""## 6. Bellek regresyonu düzeltmesi (yayınlandı)

`6f1b608` ile `oguz_session` çift bellek kapısı, ~9 KiB BSS küçültmesi ve hafif/akıcı tema düzeltmeleri `main`'e, `cardputer-v0.2.0-rc41` etiketine, GitHub Pre-release varlıklarına ve `/cardputer/` tek adımlık yükleyiciye yayınlandı. 60 KiB CI kapısı ve orijinal bütçeler korundu.

- Kaynak commit: `{args.commit}`
- ESP-IDF CI: {args.run_url}
- Yeni `.bin` SHA-256: `{sha}` ({size_text})
- Fiziksel Cardputer ADV kabulü ve imzalı kararlı yayın hâlâ açıktır.
"""
        release.write_text(rtext, encoding="utf-8")

    replace_all(
        "cardputer/RC41_NOTLAR.md",
        "ESP-IDF/CI derlemesi ve fiziksel cihaz kabulü bu kaynak düzeltmesi için henüz yapılmadı.",
        f"ESP-IDF/CI derlemesi bu kaynak düzeltmesi için geçti ({args.run_url}); fiziksel cihaz kabulü hâlâ yapılmadı. Yeni imaj SHA-256 `{sha}`.",
    )

    # 5. Small machine-readable receipt for the Release assets.
    (ROOT / "docs/cardputer/rc41/BUILD-NOTES.md").write_text(
        f"""# rc41 yeniden derleme kanıtı

- Kaynak commit: `{args.commit}`
- ESP-IDF 5.4.2 CI: {args.run_url}
- `.bin`: {size_text}
- SHA-256: `{sha}`
- 60 KiB statik DIRAM kapısı ve `oguz_session` bütçeleri korundu; yanlış tek-blok ölçüsü çift kapıya çevrildi.
- Fiziksel Cardputer ADV kabulü yapılmadı; imzasız test ön sürümüdür.
""",
        encoding="utf-8",
    )

    print(f"rc41 site sources updated: sha={sha} size={size} bytes")


if __name__ == "__main__":
    main()
