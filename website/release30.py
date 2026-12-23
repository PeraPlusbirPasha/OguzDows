#!/usr/bin/env python3
"""OğuzDows 3.0 "Devrim" public-site renderer.

Activation is fail-closed. The site only switches from 2.3 to 3.0 when
docs/releases/v3.0-release.json exists, is bound by SHA-256 to the immutable
docs/releases/v2.3-release.json receipt, carries the honest source manifest of
the 3.0 working tree, and the Cardputer rc47 claim equals the firmware blob
embedded in the installer. 3.0 is a SOURCE release: no 3.0 PC/Pi/phone binaries
exist, so the download cards are the verified 2.3 "Akıncı" assets, unchanged
and labelled as such. Historical 2.0 / ARM / 2.1 / 2.2 / 2.3 receipts and their
renderers stay intact.
"""
from __future__ import annotations

import base64
import hashlib
import json
import re
import runpy
from html import escape
from pathlib import Path, PurePosixPath
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
APK = 'OguzDows-Mobile-2.3-Akinci-debug.apk'
WEB = 'OguzDows-Web-2.3-Akinci.tar.gz'
SCOPE = 'source-release-v3.0-devrim-inherits-verified-v2.3-binaries-no-v3.0-os-or-apk-assets'
V23_RECEIPT = 'docs/releases/v2.3-release.json'
REQUIRED_MANIFEST = (
    'website/build.py', 'website/release23.py', 'website/release30.py',
    'website/cardputer_install.py', 'website/site.json',
    'docs/releases/v3.0.md', 'cardputer/main/oguz_shell.c',
)
PAGES = {
    '': ('OğuzDows 3.0 Devrim — Türkçe masaüstü, telefon ve Cardputer',
         'OğuzDows 3.0 Devrim: Cardputer ADV rc47 firmware, Android API 21 uyumluluk çalışması ve 2.3 Akıncı doğrulanmış PC, Pi ve telefon ikilileri. Açık sınırlar, ücretsiz.'),
    'indir/': ('OğuzDows 3.0 Devrim indir — Kaynak sürümü ve doğrulanmış 2.3 ikilileri',
               'OğuzDows 3.0 Devrim kaynak sürümü; PC ISO, Pi imajı ve APK için 2.3 Akıncı’nın bağımsız denetlenmiş 26 dosyası değiştirilmeden sunulur. Boyut ve SHA-256 makbuzdan.'),
    'pc/': ('PC için OğuzDows 3.0 Devrim — Türkçe Linux ve OğuzKöprü 2',
            'Intel ve AMD bilgisayarlar için Türkçe Xfce. 3.0 sitesindeki PC ISO’ları 2.3 Akıncı’nın doğrulanmış derlemeleridir; mimari seçimi, canlı USB ve yerel ağda kolay dosya paylaşımı.'),
    'raspberry-pi/': ('Raspberry Pi için OğuzDows 3.0 Devrim — armhf ve arm64 imajları',
                      'OğuzDows 3.0 sitesindeki Pi imajları 2.3 Akıncı’nın doğrulanmış armhf ve arm64 derlemeleridir. Model, ilk hesap, korunan Türkçe Xfconf düzeltmesi ve açık donanım sınırları.'),
    'telefon/': ('OğuzDows Mobile 3.0 Devrim — API 21 uyumluluğu ve 2.3 debug APK',
                 'Android projesinde minSdk 21’e uyumluluk çalışması; indirilen APK 2.3 Akıncı debug launcher’dır. Native HOME, uygulamalar ve arka planda dosya aktarımı. Normal APK; ROM değil.'),
    'cardputer/': ('OğuzDows Cep rc47 — Cardputer ADV indir + kur',
                   'Cardputer ADV rc47: firmware siteye gömülü, tek adımda indir + kur. 26 HTTPS radyo, SD dosya yöneticisi, haber önbelleği, sade panel ve tek-görev oturumu. Fiziksel cihaz testi yapılmadı.'),
    'oguzkopru/': ('OğuzKöprü 2 — Cihazını seç, dosyanı gönder. Kod veya parola yok.',
                   'Aynı ağdaki OğuzDows cihazlarını kendi adları ve sürümleriyle gör. Cihazı ve dosyayı seç; alıcı bir kez kabul etsin. Otomatik aktarım ve kalıcı kayıt.'),
    'sss/': ('OğuzDows 3.0 Devrim hakkında sık sorulan sorular — Açık yanıtlar',
             'OğuzDows 3.0 Devrim kaynak sürümü, Cardputer rc47, Android API 21 uyumluluğu, 2.3 Akıncı ikilileri, güvenlik, güncelleme ve deneysel donanım sınırları hakkında açık yanıtlar.'),
}


def _safe_rel(path):
    if not isinstance(path, str) or not path or '\\' in path or any(ord(c) < 32 for c in path):
        return False
    p = PurePosixPath(path)
    return not p.is_absolute() and '..' not in p.parts and str(p) == path


def validate_receipt(receipt, repository, *, historical=None, root=None):
    """Fail closed. Returns the verified v2.3 receipt whose files 3.0 exposes."""
    root = Path(root) if root is not None else ROOT
    if not isinstance(receipt, dict):
        raise ValueError('3.0 receipt must be a JSON object.')
    inherited = receipt.get('inherited_downloads')
    manifest = receipt.get('source_manifest')
    components = receipt.get('v3_0_components')
    if (receipt.get('schema_version') != 1 or receipt.get('scope') != SCOPE
            or receipt.get('repository') != repository or receipt.get('tag') != 'v3.0'
            or receipt.get('product_version') != '3.0' or receipt.get('codename') != 'Devrim'
            or receipt.get('release_kind') != 'source' or receipt.get('published') is not False
            or receipt.get('v3_binary_assets_published') is not False or receipt.get('release_id') is not None
            or receipt.get('url') != repository + '/blob/main/docs/releases/v3.0.md'
            or not isinstance(inherited, dict) or not isinstance(manifest, dict) or not isinstance(components, dict)):
        raise ValueError('Only the reviewed 3.0 Devrim source receipt may activate the 3.0 site.')
    # The inherited downloads must be the real, independently audited v2.3 files.
    v23_path = root / V23_RECEIPT
    if not v23_path.is_file():
        raise ValueError('The v2.3 release receipt is required to expose verified downloads.')
    v23_bytes = v23_path.read_bytes()
    if (inherited.get('tag') != 'v2.3' or inherited.get('product_version') != '2.3'
            or inherited.get('codename') != 'Akıncı' or inherited.get('receipt') != V23_RECEIPT
            or inherited.get('receipt_sha256') != hashlib.sha256(v23_bytes).hexdigest()
            or inherited.get('asset_count') != 26 or type(inherited.get('release_id')) is not int
            or inherited['release_id'] <= 0
            or inherited.get('relabelled_as_3_0_binaries') is not False):
        raise ValueError('The 3.0 receipt must bind byte-for-byte to the published 2.3 Akıncı receipt.')
    v23 = json.loads(v23_bytes.decode('utf-8'))
    renderer23 = runpy.run_path(str(root / 'website/release23.py'))
    renderer23['validate_receipt'](v23, repository, historical=historical)
    if v23.get('release_id') != inherited['release_id'] or receipt.get('files') != v23.get('files'):
        raise ValueError('3.0 exposes only the unchanged audited 2.3 files; v3.0 OS/APK binaries are not published.')
    # Cardputer rc47 firmware: the claim must equal what the page actually embeds.
    firmware = components.get('cardputer_firmware')
    android = components.get('android')
    if not isinstance(firmware, dict) or not isinstance(android, dict):
        raise ValueError('3.0 component records are required.')
    page = (root / 'website/assets/rc41-installer.html').read_text(encoding='utf-8')
    blob = base64.b64decode(re.search(r'id="fw-b64">(.*?)</script>', page, re.S)[1])
    if (firmware.get('tag') != 'cardputer-v0.2.0-rc47'
            or firmware.get('asset') != 'oguzdows-cep-cardputer-adv.bin'
            or type(firmware.get('size')) is not int or len(blob) != firmware['size']
            or hashlib.sha256(blob).hexdigest() != firmware.get('sha256')
            or firmware.get('esp_idf_version') != 'ESP-IDF v5.4.2'
            or not re.fullmatch('[0-9a-f]{40}', str(firmware.get('source_revision', '')))
            or firmware.get('physical_device_tested') is not False):
        raise ValueError('Cardputer rc47 claim must equal the embedded installer firmware and its public build evidence.')
    if (android.get('minSdk') != 21 or android.get('minSdk_before') != 29
            or android.get('apk_rebuilt_for_3_0') is not False
            or android.get('emulator_api21_boot_tested') is not False):
        raise ValueError('Android record must state the real minSdk 21 compatibility work and its untested limits.')
    # Source manifest: every listed file must exist and hash to the recorded value.
    if len(manifest) < len(REQUIRED_MANIFEST):
        raise ValueError('The 3.0 source manifest is incomplete.')
    for required in REQUIRED_MANIFEST:
        if required not in manifest:
            raise ValueError('3.0 source manifest must cover: ' + required)
    for relative, item in manifest.items():
        if not _safe_rel(relative) or not isinstance(item, dict):
            raise ValueError('Unsafe or malformed source manifest entry: ' + str(relative))
        target = root / relative
        if not target.is_file():
            raise ValueError('Source manifest file is missing: ' + relative)
        data = target.read_bytes()
        if (type(item.get('size')) is not int or item['size'] != len(data)
                or not re.fullmatch('[0-9a-f]{64}', str(item.get('sha256', '')))
                or item['sha256'] != hashlib.sha256(data).hexdigest()):
            raise ValueError('Source manifest SHA-256/size differs from the working tree: ' + relative)
    return receipt


def outputs(root, source, config, receipt, tools):
    root = Path(root)
    if validate_receipt(receipt, config['repository'], historical=tools['FILES'], root=root) is None:
        raise ValueError('3.0 activation requires the verified 2.3 receipt.')
    v23 = json.loads((root / V23_RECEIPT).read_text(encoding='utf-8'))
    renderer23 = runpy.run_path(str(source / 'release23.py'))
    # Start from the frozen 2.3 renderer so every binary fact (URL, size,
    # SHA-256, limits) comes from the same audited receipt code path.
    result = renderer23['outputs'](root, source, config, v23, tools)
    base, repo = config['base_url'], config['repository']
    prefix = urlsplit(base).path
    route = lambda path='': prefix + path
    link, icon, actions = tools['link'], tools['icon'], tools['action_row']
    page_intro, callout = tools['page_intro'], tools['callout']
    branch = config.get('source_branch', 'main')
    v23_url = repo + '/releases/tag/v2.3'
    notes_url = repo + '/blob/' + branch + '/docs/releases/v3.0.md'
    receipt_url = repo + '/blob/' + branch + '/docs/releases/v3.0-release.json'
    rc47_url = repo + '/releases/tag/cardputer-v0.2.0-rc47'

    common = [
        ('<small>2.3 · AKINCI</small>', '<small>3.0 · DEVRİM</small>'),
        ('OğuzDows 2.3 Akıncı — PC, Pi ve native launcher', 'OğuzDows 3.0 Devrim — PC, Pi, telefon ve Cardputer'),
        ('href="' + v23_url + '">2.3 tam sürüm notları ↗</a>', 'href="' + notes_url + '">3.0 sürüm notları ↗</a>'),
        ('OğuzDows 2.3 Akıncı: Türkçe PC/Pi masaüstü ve native launcher. Aynı ağda cihazı seç, tek alıcı onayıyla dosyanı gönder: ',
         'OğuzDows 3.0 Devrim: Türkçe PC/Pi masaüstü, native launcher ve Cardputer. Aynı ağda cihazı seç, tek alıcı onayıyla dosyanı gönder: '),
    ]

    def retitle(html, path):
        title, desc = PAGES[path]
        html = re.sub(r'<title>.*?</title>', lambda m: '<title>' + escape(title) + '</title>', html, count=1, flags=re.S)
        html = re.sub(r'(<meta name="description" content=")[^"]*(")',
                      lambda m: m.group(1) + escape(desc, quote=True) + m.group(2), html, count=1)
        for attr in ('property="og:title"', 'name="twitter:title"'):
            html = re.sub(r'(<meta ' + attr + r' content=")[^"]*(")',
                          lambda m: m.group(1) + escape(title, quote=True) + m.group(2), html, count=1)
        for attr in ('property="og:description"', 'name="twitter:description"'):
            html = re.sub(r'(<meta ' + attr + r' content=")[^"]*(")',
                          lambda m: m.group(1) + escape(desc, quote=True) + m.group(2), html, count=1)
        match = re.search(r'<script type="application/ld\+json">(.*?)</script>', html, re.S)
        if match:
            graph = json.loads(match[1])
            for node in graph.get('@graph', []):
                if node.get('@type') == 'WebPage':
                    node['name'], node['description'] = title, desc
                elif node.get('@type') == 'SoftwareApplication':
                    if 'Mobile' in node.get('name', ''):
                        node['name'] = 'OğuzDows Mobile 2.3 Akıncı debug launcher (doğrulanmış 2.3 APK)'
                    else:
                        node['name'] = 'OğuzDows 2.3 Akıncı (doğrulanmış 2.3 ikilileri; site 3.0 Devrim)'
            ld = json.dumps(graph, ensure_ascii=False, separators=(',', ':')).replace('<', '\\u003c')
            digest = base64.b64encode(hashlib.sha256(ld.encode()).digest()).decode()
            html = html[:match.start(1)] + ld + html[match.end(1):]
            html = re.sub(r"sha256-[A-Za-z0-9+/=]+", 'sha256-' + digest, html, count=1)
        return html

    home = result['index.html'].decode('utf-8')
    old_body = re.search(r'<main id="icerik">(.*?)</main>', home, re.S)[1]
    figure = re.search(r'(<figure class="hero-visual device-showcase".*?</figure>)', old_body, re.S)[1]
    steps = re.search(r'(<section class="section wrap"><div class="section-heading"><div><p class="eyebrow">DAHA AZ ADIM.*?</section>)', old_body, re.S)[1]
    banner = re.search(r'(<section class="section wrap"><div class="community-banner">.*?</section>)', old_body, re.S)[1]
    features30 = [
        ('tools', 'Cardputer ADV · rc47',
         'ESP-IDF 5.4.2 ile esp32s3 hedefine derlenen firmware siteye gömülü; ayrı .bin gerekmez. Fiziksel Cardputer kabulü yapılmadı; kartta BLE açık değildir (<code>CONFIG_BT_ENABLED=n</code>) ve classic A2DP/HFP yoktur.'),
        ('phone', 'Android · API 21 uyumluluğu',
         'Android projesinde <code>minSdk</code> 29’dan 21’e indirildi; API 22–29 çağrıları sürüm kontrollü yedek yollarla sarıldı. Bu ortamda API 21 emülatör açılışı çalıştırılmadı; indirilen APK hâlâ 2.3 Akıncı debug derlemesidir.'),
        ('shield', 'Açık kaynak makbuzu',
         '3.0 makbuzu, değişen kaynak dosyalarının gerçek SHA-256 listesini ve 2.3 makbuzunun bayt bağını taşır. 3.0 ISO/Pi/APK ikilisi yoktur; indirmeler 2.3 Akıncı’dan değiştirilmeden gelir.'),
    ]
    feats30 = ''.join(f'<article class="feature"><span class="feature-icon">{icon(g)}</span><h3>{t}</h3><p>{d}</p></article>' for g, t, d in features30)
    home_body = (
        '\n<section class="hero hero-current wrap">\n'
        '  <div class="hero-copy"><p class="eyebrow"><span class="live-dot"></span>3.0 DEVRİM · OĞUZKÖPRÜ 2 · CARDPUTER</p><h1>Devrim.<br><em>Cihazların bir arada.</em></h1>'
        '<p class="lead">PC, Raspberry Pi, Android ve Cardputer. Cihazını kendi adıyla gör, dosyanı seç. Alıcı kabul etsin; gerisini OğuzKöprü tamamlasın.</p>'
        + actions(link(route('indir/'), '3.0 sürümünü gör ' + icon('arrow'), 'button primary'), link(route('oguzkopru/'), 'Yeni bağlantı akışı', 'button secondary'))
        + '<p class="fine-print">3.0 kaynak sürümü · Cardputer rc47 gömülü firmware · Android API 21 uyumluluğu<br>PC ISO, Pi imajı ve APK indirmeleri 2.3 Akıncı’nın doğrulanmış ikilileridir.</p></div>\n  '
        + figure + '\n</section>\n'
        '<section class="proof-strip wrap" aria-label="Sürüm kanıtı"><div><strong>3.0</strong><span>Devrim kaynak sürümü</span></div><div><strong>rc47</strong><span>Cardputer ADV gömülü firmware</span></div><div><strong>26 dosya</strong><span>2.3 Akıncı doğrulanmış indirme</span></div>'
        + link(v23_url, '2.3 kabul kaydı ↗', 'text-link') + '</section>\n'
        '<section class="section wrap"><div class="section-heading"><div><p class="eyebrow">3.0 DEVRİM’DE NE VAR?</p><h2>Kaynak, firmware<br>ve uyumluluk.</h2></div>'
        '<p>3.0 bir kaynak sürümüdür: yeni PC/Pi/telefon imajı bu yayında yoktur. Aşağıdaki üç başlık bu sürümde gerçekten değişenlerdir.</p></div>'
        '<div class="feature-grid">' + feats30 + '</div></section>\n'
        + steps + '\n' + banner + '\n'
    )
    home = re.sub(r'<main id="icerik">.*?</main>', lambda m: '<main id="icerik">' + home_body + '</main>', home, count=1, flags=re.S)
    result['index.html'] = home.encode('utf-8')

    indir = result['indir/index.html'].decode('utf-8')
    intro30 = page_intro('SÜRÜM 3.0 DEVRİM · KAYNAK SÜRÜMÜ + DOĞRULANMIŞ 2.3 İKİLİLERİ',
                         'Önce 3.0 kaynağı,<br><em>sonra 2.3 ikilileri.</em>',
                         '3.0 Devrim bu yayında kaynak sürümü olarak gelir: yeni PC ISO’su, Pi imajı ya da APK derlenip yüklenmedi. '
                         'Aşağıdaki indirme kartları 2.3 Akıncı’nın bağımsız denetlenmiş 26 dosyasını değiştirmeden gösterir; '
                         'boyut ve SHA-256 doğrudan yayın makbuzundan gelir.')
    indir_body = re.search(r'<main id="icerik">(.*?)</main>', indir, re.S)[1]
    indir_body = re.sub(r'<section class="page-intro wrap">.*?</section>', lambda m: intro30, indir_body, count=1, flags=re.S)
    source30 = (
        '<section class="section wrap"><div class="section-heading"><div><p class="eyebrow">3.0 DEVRİM KAYNAK SÜRÜMÜ</p><h2>İmzalı makbuz,<br>gerçek hash’ler.</h2></div>'
        '<p>Makbuz, 3.0 için değişen dosyaların SHA-256 listesini çalışma ağacındaki gerçek baytlarla doğrular; uyuşmazsa site 3.0’a geçmez.</p></div>'
        '<div class="feature-grid">'
        f'<article class="feature"><span class="feature-icon">{icon("tools")}</span><h3>Cardputer ADV · rc47</h3>'
        f'<p>ESP-IDF 5.4.2 ile esp32s3 hedefine derlenmiş <code>oguzdows-cep-cardputer-adv.bin</code> (1.560.720 bayt) siteye gömülüdür. '
        f'Kaynak <code>50c454c</code>; iki temiz derleme bayt-bayt aynı. {link(rc47_url, "rc47 yayın kaydı ↗")}</p></article>'
        f'<article class="feature"><span class="feature-icon">{icon("phone")}</span><h3>Android · API 21</h3>'
        '<p><code>minSdk</code> 29 → 21. API 22–29 çağrıları sürüm kontrollü yedek yollarla sarıldı. Fiziksel cihaz ve API 21 emülatör açılışı bu ortamda sınanmadı; yeni APK yayınlanmadı.</p></article>'
        f'<article class="feature"><span class="feature-icon">{icon("shield")}</span><h3>3.0 makbuzu</h3>'
        f'<p>{link(receipt_url, "docs/releases/v3.0-release.json ↗")} ve {link(notes_url, "3.0 sürüm notları ↗")} kaynak dosyalarının gerçek SHA-256 değerlerini taşır. '
        f'2.3 indirmeleri {link(v23_url, "v2.3 kabul kaydına ↗")} bayt-bayt bağlıdır.</p></article>'
        '</div>'
        + callout('3.0 ikilileri henüz yayınlanmadı.',
                  'Bu yüzden aşağıdaki PC ISO, Pi imajı ve APK kartları 2.3 Akıncı içindir ve öyle etiketlenir. '
                  '3.0 kaynağını ' + link(repo, 'GitHub deposunda ↗') + ' inceleyebilir, Cardputer rc47 firmware’ini bu siteden kurabilirsin.')
        + '</section>'
    )
    marker = '<div class="wrap"><aside class="callout warning">'
    if marker not in indir_body:
        raise ValueError('2.3 download layout changed; refusing to render 3.0 downloads.')
    indir_body = indir_body.replace(marker, source30 + marker, 1)
    indir_body = indir_body.replace('Dört imaj ve APK 2.3 için aynı kaynak <code>a61b72d</code> ile yeniden derlendi.',
                                    'Aşağıdaki kartlar 2.3 Akıncı içindir: dört imaj ve APK 2.3 için aynı kaynak <code>a61b72d</code> ile yeniden derlendi.', 1)
    indir = re.sub(r'<main id="icerik">.*?</main>', lambda m: '<main id="icerik">' + indir_body + '</main>', indir, count=1, flags=re.S)
    result['indir/index.html'] = indir.encode('utf-8')

    not_found = result['404.html'].decode('utf-8')
    not_found = not_found.replace('Bu sayfa bulunamadı. Güncel OğuzDows 2.3 indirmelerine veya ana sayfaya dön.',
                                  'Bu sayfa bulunamadı. Güncel OğuzDows 3.0 Devrim indirmelerine veya ana sayfaya dön.', 1)
    not_found = not_found.replace('Bu sayfa yok.<br><em>Akıncı burada.</em>', 'Bu sayfa yok.<br><em>Devrim burada.</em>', 1)
    for old, new in common:
        not_found = not_found.replace(old, new)
    result['404.html'] = not_found.encode('utf-8')

    for path in PAGES:
        name = path + 'index.html'
        html = result[name].decode('utf-8')
        for old, new in common:
            html = html.replace(old, new)
        html = retitle(html, path)
        result[name] = html.encode('utf-8')
    return result
