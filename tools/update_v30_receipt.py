#!/usr/bin/env python3
"""Recompute docs/releases/v3.0-release.json from the real working tree.

The 3.0 "Devrim" receipt is a SOURCE release receipt. It never invents a
GitHub release id or 3.0 binary assets: its `files` map is copied byte-for-byte
from the published, independently audited docs/releases/v2.3-release.json and
bound to that file by SHA-256. `source_manifest` records the real size and
SHA-256 of every source file that 3.0 changes or anchors; the website renderer
(website/release30.py) refuses to activate 3.0 unless every hash still matches.

Run from anywhere: python3 tools/update_v30_receipt.py
"""
from __future__ import annotations

import base64
import hashlib
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'docs/releases/v3.0-release.json'
V23 = ROOT / 'docs/releases/v2.3-release.json'
SCOPE = 'source-release-v3.0-devrim-inherits-verified-v2.3-binaries-no-v3.0-os-or-apk-assets'

# Files whose actual bytes are recorded in source_manifest. Directories are
# expanded recursively; generated docs HTML and this receipt itself are not
# listed (docs/ is rebuilt from website/ and the receipt would hash itself).
MANIFEST_PATHS = (
    '.github/workflows/website.yml',
    'README.md',
    'cardputer/main/oguz_lvgl.c',
    'cardputer/main/oguz_kopru.c',
    'cardputer/main/oguz_scene.c',
    'cardputer/main/oguz_games_v3.c',
    'cardputer/main/oguz_shell.c',
    'cardputer/main/include/oguz_games_v3.h',
    'cardputer/main/include/oguz_scene.h',
    'cardputer/main/include/oguz_shell.h',
    'cardputer/tests/host_tests_v3.c',
    'cardputer/tools/run_host_tests.sh',
    'docs/releases/v2.3-release.json',
    'docs/releases/v3.0.md',
    'mobile/android/app/build.gradle.kts',
    'mobile/android/app/src/main/java/org/oguzdows/mobile',
    'mobile/android/app/src/main/res/xml',
    'mobile/DEVRIM_3_0.md',
    'mobile/tests/test_native_contract.py',
    'tests/test_website_v22.py',
    'tests/test_website_v30.py',
    'tests/test_readme.py',
    'tools/update_v30_receipt.py',
    'website/assets/rc41-installer.html',
    'website/build.py',
    'website/cardputer_install.py',
    'website/release23.py',
    'website/release30.py',
    'website/site.json',
    'website/tests/browser.test.mjs',
)


def digest(path: Path):
    data = path.read_bytes()
    return {'sha256': hashlib.sha256(data).hexdigest(), 'size': len(data)}


def manifest():
    result = {}
    for item in MANIFEST_PATHS:
        path = ROOT / item
        if path.is_dir():
            for child in sorted(path.rglob('*')):
                if child.is_file() and '__pycache__' not in child.parts:
                    result[child.relative_to(ROOT).as_posix()] = digest(child)
        elif path.is_file():
            result[item] = digest(path)
        else:
            raise SystemExit('Manifest source is missing: ' + item)
    return dict(sorted(result.items()))


def main():
    v23_bytes = V23.read_bytes()
    v23 = json.loads(v23_bytes.decode('utf-8'))
    page = (ROOT / 'website/assets/rc41-installer.html').read_text(encoding='utf-8')
    blob = base64.b64decode(re.search(r'id="fw-b64">(.*?)</script>', page, re.S)[1])
    firmware_sha = hashlib.sha256(blob).hexdigest()
    if firmware_sha != '13cebc2bbe367992031d0bc10dc1655b4e7083ddf2519405c04bb013f376fe22' or len(blob) != 1560720:
        raise SystemExit('Embedded Cardputer firmware is not the published rc47 image; refusing to write a receipt.')
    receipt = {
        'schema_version': 1,
        'scope': SCOPE,
        'repository': 'https://github.com/PeraPlusbirPasha/OguzDows',
        'tag': 'v3.0',
        'product_version': '3.0',
        'codename': 'Devrim',
        'release_kind': 'source',
        'published': False,
        'v3_binary_assets_published': False,
        'release_id': None,
        'url': 'https://github.com/PeraPlusbirPasha/OguzDows/blob/main/docs/releases/v3.0.md',
        'generated_by': 'tools/update_v30_receipt.py',
        'generated_at': '2026-12-23',
        'honesty': (
            '3.0 Devrim bu makbuzda bir KAYNAK sürümüdür. GitHub’da v3.0 etiketli bir yayın, 3.0 PC ISO’su, '
            'Pi imajı veya APK’sı yoktur ve bu makbuz onları varmış gibi göstermez. `files` haritası, '
            'bağımsız denetlenmiş 2.3 Akıncı yayınının 26 dosyasını değiştirmeden taşır; site bu dosyaları '
            '2.3 Akıncı olarak etiketler. Kaynak dosyaların hash’leri bu makbuz yazılırken çalışma ağacındaki '
            'gerçek baytlardan hesaplanmıştır.'
        ),
        'inherited_downloads': {
            'tag': 'v2.3',
            'product_version': '2.3',
            'codename': 'Akıncı',
            'release_id': v23['release_id'],
            'url': v23['url'],
            'source_revision': v23['source_revision'],
            'receipt': 'docs/releases/v2.3-release.json',
            'receipt_sha256': hashlib.sha256(v23_bytes).hexdigest(),
            'asset_count': v23['asset_count'],
            'relabelled_as_3_0_binaries': False,
            'note': '26 dosya 2.3 Akıncı ikilileridir; 3.0 derlemesi değildir ve yeniden etiketlenmez.',
        },
        'v3_0_components': {
            'cardputer_firmware': {
                'tag': 'cardputer-v0.2.0-rc47',
                'source_revision': '50c454ccc91ea07627fd65f7d99268479b578ead',
                'asset': 'oguzdows-cep-cardputer-adv.bin',
                'size': len(blob),
                'sha256': firmware_sha,
                'chip': 'esp32s3',
                'board': 'm5stack-cardputer-adv',
                'esp_idf_version': 'ESP-IDF v5.4.2',
                'embedded_in_site': True,
                'physical_device_tested': False,
                'note': 'rc47, GitHub’da yayınlanmış test ön sürümüdür; siteye gömülü bayt bu hash ile doğrulanır.',
            },
            'android': {
                'minSdk': 21,
                'minSdk_before': 29,
                'targetSdk': 35,
                'apk_rebuilt_for_3_0': False,
                'emulator_api21_boot_tested': False,
                'physical_device_tested': False,
                'note': 'minSdk 29 → 21 uyumluluk çalışması kaynakta; yayınlanan APK hâlâ 2.3 Akıncı debug derlemesidir.',
            },
            'desktop_pi': {
                'rebuilt_for_3_0': False,
                'note': 'PC ISO ve Pi imajları 3.0 için yeniden derlenmedi; 2.3 Akıncı ikilileri kullanılabilir.',
            },
        },
        'files': v23['files'],
        'source_manifest': manifest(),
    }
    OUT.write_text(json.dumps(receipt, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(f'{OUT.relative_to(ROOT)}: {len(receipt["files"])} inherited files, {len(receipt["source_manifest"])} manifest files')


if __name__ == '__main__':
    main()
