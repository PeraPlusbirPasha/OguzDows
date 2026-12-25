#!/usr/bin/env python3
"""Full-release site renderer. A missing receipt never exposes candidate downloads.

This reads publication evidence only. It cannot build, upload, publish, or claim
physical acceptance. Historical 2.0/ARM receipts and their renderer stay intact.
"""
import base64
import hashlib
from html import escape
import json
import re
import runpy
from urllib.parse import urlsplit
from xml.sax.saxutils import escape as xml_escape

APK = 'OguzDows-Mobile-2.3-Akinci-debug.apk'
WEB = 'OguzDows-Web-2.3-Akinci.tar.gz'
IMAGES = {'OguzDows-amd64.iso', 'OguzDows-i386.iso', 'OguzDows-rpi-armhf.img.xz', 'OguzDows-rpi-arm64.img.xz'}
NAMES = IMAGES | {name + '.sha256' for name in IMAGES} | {
    'INDIRME-REHBERI.md', 'SHA256SUMS', 'test-evidence.tar.gz', 'pi-gen.lock.json',
    'desktop-idle-amd64.json', 'desktop-idle-i386.json', 'release-manifest.json',
    'OguzDows-rpi-armhf.packages.txt', 'OguzDows-rpi-arm64.packages.txt',
    APK, APK + '.sha256', WEB, WEB + '.sha256', 'OguzDows-Mobile-2.3-Akinci-tests.apk',
    'OguzDows-inert-install-fixture.apk', 'APK-SIGNATURE.txt', 'MOBILE-BUILD.txt', 'BAGLANTI-REHBERI.md'}
PAGES = {
    '': ('OğuzDows 3.1 Devrim — Türkçe masaüstü, Cardputer ADV ve kolay dosya paylaşımı',
         'OğuzDows 3.1 Devrim: PC, Raspberry Pi, Android launcher ve Cardputer ADV (36 radyo, 7 pixel-art oyun, Wi-Fi dosya sunucusu). Ücretsiz indir.'),
    'indir/': ('OğuzDows 2.3 indir — Güncel PC ISO, Pi imajı ve launcher APK',
               'Aynı kaynaktan yeniden derlenmiş OğuzDows 2.3 paketleri: amd64/i386 ISO, Pi armhf/arm64 ve native launcher APK. Doğrulanmış boyutlar ve SHA-256.'),
    'pc/': ('PC için OğuzDows 2.3 Akıncı — Türkçe Linux ve OğuzKöprü 2',
            'Intel ve AMD bilgisayarlar için Türkçe Xfce. Güncel OğuzDows 2.3 PC ISO’ları, mimari seçimi, canlı USB ve yerel ağda kolay dosya paylaşımı.'),
    'raspberry-pi/': ('Raspberry Pi için OğuzDows 2.3 — armhf ve arm64 imajları',
                     'OğuzDows 2.3 Pi imajları: ARMv6 armhf ve ARM64, yeni OğuzKöprü, korunan Türkçe Xfconf düzeltmesi. Model, ilk hesap ve açık donanım sınırları.'),
    'telefon/': ('OğuzDows Mobile 2.3 — Native launcher ve kolay dosya aktarımı',
                 'Android için OğuzDows Mobile 2.3 debug launcher: native HOME, uygulamalar ve arka planda dosya aktarımı. Normal APK; ROM değil. Önce emülatörde dene.'),
    'cardputer/': ('OğuzDows Cep rc41 — Cardputer ADV indir + kur',
                   'Cardputer ADV rc41: firmware siteye gömülü, tek adımda indir + kur. 26 HTTPS radyo, SD dosya yöneticisi, haber önbelleği, sade panel ve tek-görev oturumu. Fiziksel cihaz testi yapılmadı.'),
    'oguzkopru/': ('OğuzKöprü 2 — Cihazını seç, dosyanı gönder. Kod veya parola yok.',
                   'Aynı ağdaki OğuzDows cihazlarını kendi adları ve sürümleriyle gör. Cihazı ve dosyayı seç; alıcı bir kez kabul etsin. Otomatik aktarım ve kalıcı kayıt.'),
    'sss/': ('OğuzDows 2.3 hakkında sık sorulan sorular — Açık yanıtlar',
             'OğuzDows 2.3, PC/Pi imajları, launcher APK, kodsuz OğuzKöprü, güvenlik, güncelleme ve deneysel donanım sınırları hakkında açık yanıtlar.'),
}


def validate_receipt(receipt, repository, *, historical=None):
    """Fail closed; never fall back to unaccepted URLs in a malformed receipt."""
    audit = receipt.get('release_download_audit', {})
    mobile = receipt.get('mobile_acceptance', {})
    revision = receipt.get('source_revision', '')
    if (receipt.get('schema_version') != 1 or receipt.get('tag') != 'v2.3'
            or receipt.get('product_version') != '2.3' or receipt.get('published') is not True
            or receipt.get('draft') is not False or receipt.get('prerelease') is not False
            or receipt.get('latest_at_publication') is not True
            or receipt.get('images_or_apks_repacked_or_rebuilt_during_transfer') is not False
            or type(receipt.get('release_id')) is not int or receipt['release_id'] <= 0
            or not re.fullmatch('[0-9a-f]{40}', revision) or receipt.get('tag_target') != revision
            or receipt.get('all_four_images_and_mobile_rebuilt') is not True
            or receipt.get('historical_release_assets_modified') is not False
            or receipt.get('asset_count') != 26 or set(receipt.get('files', {})) != NAMES
            or audit.get('conclusion') != 'success' or audit.get('source_revision') != revision
            or type(audit.get('run_id')) is not int or audit['run_id'] <= 0
            or audit.get('auditor_permissions') != {'contents': 'read', 'actions': 'read'}
            or audit.get('release_modified') is not False or audit.get('draft') is not True
            or audit.get('metadata_rechecked_live_by_auditor') is not False
            or audit.get('publication_collector_must_recheck_live_metadata') is not True
            or audit.get('pi_exact_source_asset_hashes') != 114
            or not re.fullmatch('[0-9a-f]{64}', audit.get('metadata_snapshot_sha256', ''))
            or any(audit.get(key) is not True for key in (
                'all_release_assets_redownloaded_and_hashed', 'all_four_images_reinspected_read_only',
                'nearby_and_mac_source_bytes_matched', 'mobile_nearby_and_background_acceptance_revalidated',
                'metadata_snapshot_matched_immediately_before_publish', 'postpublish_remote_metadata_matches'))
            or mobile.get('source_sha') != revision or mobile.get('passed') is not True
            or mobile.get('native_cases') != 27 or mobile.get('jvm_cases') != 20
            or mobile.get('interop_files') != 4 or mobile.get('nearby_interop_files') != 2
            or mobile.get('nearby_protocol') != 2 or mobile.get('nearby_native_and_background_accepted') is not True
            or mobile.get('physical_devices_tested') is not False):
        raise ValueError('Only a complete, independently audited, public same-source 2.3 release may replace downloads.')
    paths = {'pc': {'.github/workflows/main.yml'},
             # v2.3's two-architecture Pi build is a reusable job dispatched by main.yml.
             'pi': {'.github/workflows/main.yml', '.github/workflows/raspberrypi.yml'},
             'mobile': {'.github/workflows/mobile-emulator.yml'},
             'desktop': {'.github/workflows/desktop.yml'},
             'portable': {'.github/workflows/portable.yml'}}
    runs = receipt.get('source_runs', {})
    if set(runs) != set(paths):
        raise ValueError('PC/Pi/native mobile and compatibility acceptance runs are all required.')
    for name, allowed_paths in paths.items():
        run = runs[name]
        if (type(run.get('run_id')) is not int or run['run_id'] <= 0 or run.get('source_revision') != revision
                or run.get('conclusion') != 'success' or run.get('path') not in allowed_paths):
            raise ValueError('Published source-run evidence differs: ' + name)
    ids = set()
    for name, item in receipt['files'].items():
        if (type(item.get('id')) is not int or item['id'] <= 0 or item['id'] in ids
                or type(item.get('size')) is not int or not 0 < item['size'] < 2 * 1024**3
                or item.get('state') != 'uploaded' or not re.fullmatch('[0-9a-f]{64}', item.get('sha256', ''))
                or item.get('url') != repository + '/releases/download/v2.3/' + name):
            raise ValueError('Full-release asset identity/URL/hash/size differs: ' + name)
        ids.add(item['id'])
    if historical is not None:
        previous = {item['sha256'] for item in historical.values()}
        if any(receipt['files'][name]['sha256'] in previous for name in IMAGES | {APK}):
            raise ValueError('Historical image/APK bytes cannot be relabelled as a full 2.3 rebuild.')
    return receipt


def outputs(root, source, config, receipt, tools):
    validate_receipt(receipt, config['repository'], historical=tools['FILES'])
    base, repo = config['base_url'], config['repository']
    parsed = urlsplit(base)
    if (parsed.scheme != 'https' or not parsed.hostname or not base.endswith('/') or parsed.query or parsed.fragment
            or parsed.username or parsed.password):
        raise ValueError('A canonical HTTPS project URL is required.')
    verification = config.get('google_site_verification', '')
    if verification and not re.fullmatch('[A-Za-z0-9_-]{10,256}', verification):
        raise ValueError('Only an actual Search Console verification value is accepted.')
    files, revision = receipt['files'], receipt['source_revision']
    atmosphere = runpy.run_path(str(source / 'atmosphere.py'))
    cardputer = runpy.run_path(str(source / 'cardputer.py'))
    cardputer_release = config.get('cardputer_release')
    if cardputer_release is not None:
        # build.py validates it before this renderer is called; repeat the
        # fail-closed contract here for direct renderer callers and tests.
        cardputer_release = cardputer['validate_release'](cardputer_release, repo)
    observation = receipt.get('mobile_observed_main_thread_stall')
    phone_performance = ''
    if observation is not None:
        delay = observation.get('main_delay_ms')
        if type(delay) is not int or not 0 < delay <= 60_000:
            raise ValueError('An actual bounded mobile main-thread observation is required.')
        phone_performance = (f'<p><strong>Performans sınırı:</strong> kabul koşusunda {delay} ms HWUI ana iş parçacığı beklemesi gözlendi. '
                             'Bu, ANR/çökme olmamasıyla birlikte kaydedilir; kalıcı kararlılık veya fiziksel akıcılık/pil/RAM/FPS garantisi değildir.</p>')
    release_url = repo + '/releases/tag/v2.3'
    route = lambda path='': parsed.path + path
    asset_versions = {name: hashlib.sha256((source / 'assets' / name).read_bytes()).hexdigest()[:12]
                      for name in ('site.css', 'site.js', 'atmosphere.js', 'cardputer-installer.js', 'cep-local-flasher.js')}
    web_asset = lambda name: route('web/' + name) + '?v=' + asset_versions[name]
    link, icon = tools['link'], tools['icon']
    callout, intro, actions = tools['callout'], tools['page_intro'], tools['action_row']
    doc = lambda path, text: link(repo + '/blob/' + config['source_branch'] + '/' + path, text)
    get = lambda name, text, cls='button primary': link(files[name]['url'], text, cls)
    entries = [('indir/', 'İndir'), ('pc/', 'PC'), ('raspberry-pi/', 'Raspberry Pi'), ('telefon/', 'Telefon'), ('dexora/', 'Dexora'), ('cardputer/', 'Cep'), ('oguzkopru/', 'OğuzKöprü'), ('sss/', 'SSS')]
    limits = callout('Önce yedek, sonra deneme.', 'USB/SD/hedef diske imaj yazmak verileri siler. Fiziksel PC/Pi/telefon kabulü yoktur. Pi imajı evrensel ARM/telefon ROM’u değildir; Zero siyah ekran bildirimi açıktır.', 'warning')
    proof = (f'<p class="release-note">Dört imaj ve APK 2.3 için aynı kaynak <code>{revision[:7]}</code> ile yeniden derlendi. '
             + link(release_url, '26 dosyanın yayın / kabul kaydı ↗') + '. Tarihsel 2.0 / ARM düzeltmeleri değiştirilmedi.</p>')
    bridge_ui = root / 'docs/assets/oguzkopru-mobile-v21.webp'
    screenshot = (f'<figure><img src="{route("assets/oguzkopru-mobile-v21.webp")}" width="315" height="700" alt="2.1 API35 emülatör kaydında OğuzKöprü 2’nin gerçek cihaz ve tek kabul arayüzü"><figcaption>2.1 API35 emülatör fixture kaydı; 2.3 ürün baytlarının kabul kanıtı değildir. Fiziksel telefon veya tasarım maketi değildir.</figcaption></figure>' if bridge_ui.is_file() else '')
    cards = []
    platforms = [
        ('OguzDows-amd64.iso', '64 bit bilgisayar', 'PC · AMD64', 'Intel/AMD 64 bit x86, Debian trixie; BIOS + 64 bit UEFI. Canlı/kurucu 1 GiB+, günlük 2 GiB+, modern web için 4 GiB+ önerilir.', 'pc'),
        ('OguzDows-i386.iso', 'Gerçek 32 bit bilgisayar', 'PC · I386', 'i686/PAE; tarayıcı için SSE2. Debian bookworm, yalnız BIOS. Az RAM tek başına 32 bit seçme nedeni değildir. Canlı/kurucu 1 GiB+.', 'pc'),
        ('OguzDows-rpi-armhf.img.xz', 'Pi için armhf', 'RASPBERRY PI · DENEYSEL', 'ARMv6 uyumlu kullanıcı alanı. Eski Zero/Pi 1 dahil; 512 MB mini deneysel, 1 GB light. Pi 5 için değil. Zero siyah ekran bildirimi açık.', 'pi'),
        ('OguzDows-rpi-arm64.img.xz', 'Pi için arm64', 'RASPBERRY PI · DENEYSEL', 'Pi 4/400/5; uygun Zero 2/Pi 2 rev1.2/Pi 3 için alternatif. Günlük 2 GB+, modern web için 4 GB+. Eski Zero/Pi 1’de açılmaz.', 'pi'),
        (APK, 'Native telefon launcher’ı', '3.1.2-DEVRİM · 5 İZİN', 'ROM/OTA/GSI değil. Nova tarzı reklamsız, Play Protect uyumlu sade launcher (8.4 MiB) + Dexora köprüsü. Güncel APK: v3.1.2-devrim/app-debug.apk.', 'phone')]
    for name, title, subtitle, warning, glyph in platforms:
        item = files[name]
        cards.append(f'<article class="download-card"><div class="download-card-top">{icon(glyph)}<span class="tag">{subtitle}</span></div><h2>{title}</h2><p>{warning}</p><p class="file-name">{name}</p><span class="file-size">{item["size"] / 1024**2:,.1f} MiB · {item["size"]:,} bayt</span>{actions(get(name, "Paketi indir " + icon("arrow")), get(name + ".sha256", "SHA-256 dosyası", "button secondary"))}<details class="checksum"><summary>SHA-256 özetini göster</summary><code>{item["sha256"]}</code><button type="button" class="copy-button" data-copy="{item["sha256"]}" data-label="SHA-256 özeti">Özeti kopyala</button></details></article>')
    feature_data = [('bridge', 'Gör, seç, gönder.', 'Aynı ağdaki uyumlu cihazlar adları ve OğuzDows varyantlarıyla görünür. PC, Raspberry Pi, telefon ve Cardputer aynı listede buluşur. Davet, parola veya karşılaştırma kodu kopyalamazsın.'),
                    ('shield', 'Son karar alıcıda.', 'Alıcı bir kez Kabul et veya Reddet seçer. Kabulden sonra dosya aktarılır, SHA-256 doğrulanır ve kalıcı kaydedilir; kendiliğinden açılmaz.'),
                    ('tools', 'Masaüstü karakteri korunur.', 'Türkçe Xfce, native panel/Dock, Haber, Mağaza, 16 araçlık Atölye ve kişisel görünüm ayarları. Pi’nin ayrı boot ve ilk hesap yolu değişmez.')]
    features = ''.join(f'<article class="feature"><span class="feature-icon">{icon(g)}</span><h3>{t}</h3><p>{text}</p></article>' for g, t, text in feature_data)
    bodies = {}
    bodies[''] = f'''
<section class="hero hero-current wrap">
  <div class="hero-copy"><p class="eyebrow"><span class="live-dot"></span>3.1 DEVRİM · DEXORA v1.0.0</p><h1>Tüm cihazların.<br><em>Tek ekosistem.</em></h1><p class="lead">PC, Raspberry Pi, Android ve Cardputer ADV. Dexora v1.0.0 ile telefonunu masaüstünden yönet; 5 izinli sade launcher ve Cardputer 36 radyo / 7 pixel-art oyun hazır.</p>{actions(link(route("indir/"), "3.1 Devrim’i indir " + icon("arrow"), "button primary"), link(route("dexora/"), "Dexora v1.0.0", "button secondary"))}<p class="fine-print">Türkçe masaüstü · İki PC ISO’su · İki deneysel Pi imajı · Native debug launcher<br>Cardputer eşi ve ses durdurma onarımı · APK normal uygulamadır; telefon ROM’u değildir.</p></div>
  <figure class="hero-visual device-showcase" aria-label="OğuzKöprü’nün gerçek PC ve telefon arayüzleri">
    <div class="device-stage"><div class="stage-backdrop"><img src="{route('assets/bogaz-sabahi.jpg')}" width="480" height="270" alt="" fetchpriority="high"><div class="stage-heading"><span>AYNI AĞ. AYNI DİL.</span><strong>Birbirine yakın.<br>Her ekranda.</strong></div></div>
      <div class="pc-device"><a class="pc-shell screen-link" href="{route('assets/oguzkopru-desktop-v21.webp')}" aria-label="PC arayüzünü tam boy aç"><img src="{route('assets/oguzkopru-desktop-v21.webp')}" width="722" height="700" alt="PC’de gerçek OğuzKöprü 2: yakındaki cihaz kartı, sistem sürümü ve dosya seçimi" fetchpriority="high"></a><div class="pc-stand" aria-hidden="true"></div><span class="device-caption">{icon('pc')}<strong>PC</strong><span>2.1 arşivli arayüz akışı.</span></span></div>
      <div class="mobile-device"><a class="phone-shell screen-link" href="{route('assets/oguzkopru-mobile-v21.webp')}" aria-label="Telefon arayüzünü tam boy aç"><img src="{route('assets/oguzkopru-mobile-v21.webp')}" width="315" height="700" alt="Android’de gerçek OğuzKöprü 2: cihaz görünürlüğü ve gelen dosya için tek kabul" fetchpriority="high"></a><span class="device-caption">{icon('phone')}<strong>Telefon</strong></span></div>
    </div>
    <figcaption>2.1’den arşivli gerçek uygulama ekranları: PC GTK/Xvfb ve Android API35 emülatörü. 2.3 ürün baytlarının kabul kanıtı değildir. <span>Ekranlara dokunarak büyütebilirsin.</span> Arka plan AI duvar kâğıdıdır; cihaz çerçeveleri temsilidir.</figcaption>
  </figure>
</section>
<section class="proof-strip wrap" aria-label="Yayın kanıtı"><div><strong>4 mimari</strong><span>amd64 · i386 · armhf · arm64</span></div><div><strong>27 + 20</strong><span>Native emülatör + JVM vakası</span></div><div><strong>26 dosya</strong><span>Bağımsız tam indirme ve dört imaj denetimi</span></div>{link(release_url, "Kabul kaydı ↗", "text-link")}</section>
<section class="section wrap"><div class="section-heading"><div><p class="eyebrow">DAHA AZ ADIM, DAHA AÇIK KONTROL</p><h2>Bir dosya için<br>bağlantı bilmecesi yok.</h2></div><p>Yalnız güvenilir yerel ağda. Cihaz adları ve OS bilgileri cihazların kendi beyanıdır; doğrulanmış kimlik değildir.</p></div><div class="feature-grid">{features}</div><p class="release-note">{icon('check')}<span>Dört imaj ve APK, tek bir 2.3 yayını. {link(release_url, 'Yayın ve doğrulama ayrıntıları ↗')}</span></p></section>
<section class="section wrap"><div class="community-banner"><div><p class="eyebrow">KÖKLERİNDEN GÜÇ ALIR.</p><h2>Türkçe. Hafif. Senin.</h2><p>PC, Pi ve telefon için farklı paketler; aynı özen. Doğru mimariyi seç, önce yedek al ve deneysel sınırları oku.</p></div>{link(route("indir/"), "Cihazına uygun paketi seç", "button primary")}</div></section>'''
    bodies['indir/'] = intro('OĞUZDOWS 3.1 DEVRİM · ÜCRETSİZ İNDİRME', 'Tüm cihazların için<br><em>3.1 Devrim.</em>', 'Bu sayfadaki iki PC ISO’su, iki Pi imajı ve APK yeniden derlenmiştir. İndirmeler doğrudan kabul edilmiş GitHub Release baytlarına gider.') + f'<div class="wrap">{limits}{proof}<div class="download-grid">{"".join(cards)}<article class="download-card"><p class="eyebrow">WINDOWS &amp; LINUX · v1.0.0</p><h2>OğuzDows Dexora</h2><p>Telefonunu bilgisayardan yönet. scrcpy 5.2 + adb gömülü; Linux paketi x86-64-baseline uyumludur.</p><p class="file-meta">OguzDows-Dexora-Windows-x64.zip · oguzdows-dexora_1.0.0_amd64.deb</p><div class="actions"><a class="button primary" href="https://github.com/PeraPlusbirPasha/OguzDows/releases/download/dexora-v1.0.0/OguzDows-Dexora-Windows-x64.zip">Windows (.zip)</a><a class="button secondary" href="https://github.com/PeraPlusbirPasha/OguzDows/releases/download/dexora-v1.0.0/oguzdows-dexora_1.0.0_amd64.deb">Linux (.deb)</a><a class="button secondary" href="/OguzDows/dexora/">Terminal rehberi</a></div></article></div><section class="section prose"><h2>İndir → doğrula → dene</h2><ol class="steps"><li>Mimarini doğrula; {link(route("pc/"), "PC")}, {link(route("raspberry-pi/"), "Pi")} veya {link(route("telefon/"), "launcher")} sınırlarını oku.</li><li>Paketi ve kendisine ait <code>.sha256</code> dosyasını aynı klasöre indir.</li><li>Özeti birebir doğrula; uyuşmuyorsa dosyayı kullanma.</li></ol><pre><code>sha256sum -c OguzDows-amd64.iso.sha256\n# Android launcher:\nsha256sum -c {APK}.sha256</code></pre><p>PowerShell: <code>Get-FileHash .\\{APK} -Algorithm SHA256</code>. Checksum kimlik sertifikası, imzalı ISO veya zararlı yazılım taraması değildir.</p><h2>Rehber ve açık kanıtlar</h2><ul class="resource-list"><li>{get("SHA256SUMS", "Dört imaj + üç APK + web arşivi: birleşik SHA256SUMS", "")}</li><li>{get("release-manifest.json", "Kaynak, bütün dosya boyutları ve hash manifesti", "")}</li><li>{get("test-evidence.tar.gz", "26 JSON + gerçek paylaşım JPEG’i: ham kabul kanıtları", "")}</li><li>{get("BAGLANTI-REHBERI.md", "Yeni PC–Pi–telefon bağlantı rehberi", "")}</li><li>{link(release_url, "Tam sürüm notları ve 26 dosya ↗")}</li></ul><p>Toplam SHA256SUMS sekiz büyük ürünü kapsar; hepsini indirmediysen eksik dosya uyarısını başarı sanma. Instrumentation ve etkisiz fixture APK’ları yalnız geliştirici/test içindir.</p><p>Ayrı tarayıcı tasarım laboratuvarı: {get(WEB, "statik web arşivi", "")} · {get(WEB + ".sha256", "SHA-256", "")}. APK, ROM veya etkin AI sunucusu değildir.</p><p>Önceki sürümler: {link(repo + "/releases/tag/v2.0", "2.0 arşivi")} · {link(repo + "/releases/tag/v2.0-arm2", "2.0 ARM düzeltmesi 2")}. Bunlar güncel 2.3 paketlerinin yerine sunulmaz.</p></section><section class="section cardputer-release-link"><p class="eyebrow">OĞUZDOWS CEP · CARDPUTER ADV</p><h2>Cep firmware’i PC/Pi/telefon paketlerinden ayrıdır.</h2><p>Cardputer ADV rc30 deneysel yükleyici ve tuş rehberi ayrı Cep sayfasında. Fiziksel test yapılmadı; imzalı kararlı yayın kabulü ayrıca korunur.</p>{link(route("cardputer/"), "Cardputer ADV durumunu ve güvenli kurulum akışını gör " + icon("arrow"), "button secondary")}</section></div>'
    bodies['pc/'] = intro('PC · TÜRKÇE XFCE / OĞUZKÖPRÜ 2', 'Bilgisayarında<br><em>kendi karakteri.</em>', 'İki PC ISO’su da 2.3 için yeniden derlendi. Türkçe masaüstü, yerel araçlar ve yeni kodsuz dosya akışı aynı pakette.') + f'<div class="wrap content-layout"><article class="prose"><h2>Doğru ISO’yu seç</h2><p><strong>amd64</strong> Intel ve AMD 64 bit x86 içindir; Debian trixie, BIOS ve 64 bit UEFI. <strong>i386</strong> gerçek i686/PAE 32 bit bilgisayarlar içindir; Debian bookworm, yalnız BIOS, tarayıcı için SSE2.</p><p>Az RAM tek başına i386 seçme nedeni değildir. Canlı/kurucu 1 GiB+, günlük 2 GiB+, modern web/ofis için 4 GiB+ önerilir. ARM/Apple Silicon için bu ISO’ları kullanma.</p><h2>Önce canlı USB</h2><ol><li>ISO ve checksum’u indir, özeti doğrula.</li><li>Yedeğini alıp 4 GB+ USB’ye imaj olarak yaz; hedef aygıt silinir.</li><li>Secure Boot kapalıyken canlı ortamda görüntü, ağ ve sesi dene. 32 bit UEFI desteklenmez.</li><li>Kurulum için 12 GiB+ hedef alan ve kişisel hesap gerekir. Diskini doğru seç.</li></ol><p>Canlı PC hesabı <code>oguz / oguz</code>; parolasız yönetici yalnız canlı ortamdadır. Kurulu PC kişisel hesabını oluşturur ve canlı hesabı temizler.</p><h2>Aynı masaüstü, daha kolay bağlantı</h2><p>Altı geri alınabilir Xfce düzeni, gerçek koyu/açık uygulama senkronu, PrintScreen, native panel/Dock, Haber, Mağaza ve 16 araçlık Atölye korunur. Altı görünüm gerçek GNOME/Plasma oturumu değildir. Kişisel panel/tema ayarları sıfırlanmaz.</p><p>OğuzKöprü’de aynı ağdaki uyumlu cihazı adı ve sürümüyle seç, dosyanı seç; alıcının tek kabulünden sonra otomatik aktarım ve kalıcı kayıt yapılır.</p><h2>Ne doğrulandı?</h2><p>Gerçek ISO içeriğinden hedef disk, çekirdek/systemd ve tam Xfce; amd64 BIOS/UEFI, i386 BIOS kapıları geçti. 512/1024 MiB düşük RAM ve normal VM boşta ölçümleri ham kanıtlardadır. Ağsız QEMU, 120 saniye yerleşme, 5 saniye aralıklı altı örnek; <code>MemTotal − MemAvailable</code>. Boşta açılması rahat kurulum/tarayıcı garantisi değildir.</p>{callout("Sınırlar açık.", "Fiziksel PC/GPU ve tüm sürücü/firmware kabulü yoktur. Tam Calamares GUI/LUKS ve her donanım matrisi sınanmış sayılmaz. Yeni ISO eski kurulumu otomatik yükseltmez.")}<p>{doc("docs/TEKNIK-REHBER.md", "Teknik rehber ↗")} · {get("desktop-idle-amd64.json", "amd64 ham RAM JSON", "")} · {get("desktop-idle-i386.json", "i386 ham RAM JSON", "")}</p>{proof}</article><aside class="side-card"><span class="platform-icon">{icon("pc")}</span><h2>Önce dene,<br>sonra kur.</h2><p>Mimarini doğrula, dosyalarını yedekle.</p>{link(route("indir/"), "2.3 PC ISO’ları", "button primary")}</aside></div>'
    bodies['raspberry-pi/'] = intro('RASPBERRY PI · DENEYSEL 2.3 PORTU', 'Küçük kartında<br><em>aynı yenilik.</em>', 'Yeni OğuzKöprü hem armhf hem arm64 SD/USB imajında. Türkçe Xfconf onarımı, kişisel ayarlar ve Pi’ye özgü ilk hesap/boot yolu korunur.') + f'<div class="wrap">{callout("Önemli: Zero siyah ekran bildirimi açık.", "İlk Zero/Zero W’de hesap ekranı sonrası siyahlık giderilmiş sayılmaz. Fiziksel Pi boot/LightDM/PAM/GPU/SD ve 512 MB performans kabulü yoktur.", "warning")}</div><div class="wrap content-layout"><article class="prose"><h2>Kartına göre seç</h2><ul><li><strong>Zero / Zero W / Pi 1:</strong> ARMv6 armhf; 512 MB mini deneysel. 256 MB günlük masaüstü önerilmez.</li><li><strong>Pi 2 rev1.0/1.1:</strong> armhf, 1 GB light.</li><li><strong>Zero 2 / Pi 2 rev1.2 / Pi 3:</strong> az RAM’de armhf; 64 bit uygulama gerektiğinde arm64 alternatifi.</li><li><strong>Pi 4 / 400 / 5:</strong> arm64; günlük 2 GB+, modern web/ofis için 4 GB+. Pi 5 armhf hedefi değildir.</li></ul><p>armhf, Raspbian bookworm ARMv6 kullanıcı alanını; arm64, Debian/Raspberry Pi bookworm tabanını korur. Teknik <code>VERSION_ID=12</code>, ayrı ürün alanı <code>OGUZDOWS_VERSION_ID=2.3</code>. Pi 5’in 2712 çekirdeği korunur.</p><h2>İlk açılışa hazırlan</h2><ol><li>Doğru <code>.img.xz</code> ve checksum’u indir, sıkıştırılmış dosyanın özetini doğrula.</li><li>Pi Imager’da özel imaj seç; 16 GB+ SD/USB’ye yaz. Tercihen 32 GB A1/A2 kart; hedef silinir.</li><li>Imager kullanıcı/SSH özelleştirmelerini uygulama; portun Türkçe ilk hesap adımını kullan.</li><li>Bölüm büyütülürken gücü kesme. Uygun güç/soğutma kullan.</li></ol><p>Ortak <code>oguz/oguz</code>, otomatik giriş veya parolasız sudo yoktur. SSH varsayılan kapalıdır. Mevcut SD kartlar otomatik güncellenmez. Bu imajlar PC ISO’su veya evrensel ARM/telefon ROM’u değildir.</p><h2>Korunan onarım ve kabul</h2><p>114 kaynak/varlık hash’i; hedef ARM1176/Cortex-A53 kullanıcı-QEMU, gerçek Python/GTK/ELF ve root olmayan tam Xfce kapıları geçti. Gerçek Türkçe Xfconf dizi/yedek/geri alma, açık/koyu GTK3 ve duvar kâğıdı piksel kapıları korundu. “Xfce dizi ayarı güvenle okunamadı” onarımı masaüstünü İngilizceye çevirmez, kişisel panelleri sıfırlamaz.</p><p>Yeni OğuzKöprü ortak cihaz/tek kabul arayüzüyle gelir. Bu kullanıcı-QEMU/host Xvfb testleri fiziksel Pi boot/GPU/performans ölçümü değildir. ARMv6 NetSurf temel web içindir; tüm modern JavaScript siteleri çalışmaz. Flatpak altyapısı arm64 tarifindedir; armhf’de bütün Flathub uygulamaları varmış gibi davranılmaz.</p><p>{doc("raspberrypi/README.md", "Model ve kurulum rehberi ↗")} · {doc("docs/ARM-GORUNUM-TESHIS.md", "Kurulu kartta güvenli görünüm teşhisi ↗")}</p>{proof}</article><aside class="side-card"><span class="platform-icon">{icon("pi")}</span><h2>Tek dosya,<br>her karta değil.</h2><p>Modeli, revizyonu ve hedef SD kartı kontrol et.</p>{link(route("indir/"), "2.3 Pi imajları", "button primary")}</aside></div>'
    bodies['telefon/'] = intro('ANDROID · NATIVE HOME / DEBUG APK', 'Akıncı,<br><em>cebine göre.</em>', 'Native launcher, gerçek uygulama envanteri, kısayollar, widget’lar ve yerel Rıfkı. Yeni OğuzKöprü ile dosya aktarımı arka planda da sürer.') + f'<div class="wrap">{callout("Launcher APK’sı, ROM değil.", "Normal debug imzalı uygulamadır. Android’i, global SystemUI’ı veya güvenli sistem PIN/biyometri kilidini değiştirmez. Önce boş emülatörde dene; günlük telefonunun Telefon/SMS rollerini bu deneysel paketle değiştirme.", "warning")}</div><div class="wrap content-layout"><article class="prose"><h2>2.3’de yeni dosya akışı</h2><p>Aynı ağdaki uyumlu OğuzDows cihazları adları ve sürümleriyle görünür. Cihazı ve dosyayı seç; alıcı bir kez Kabul et veya Reddet seçer. Dosya otomatik aktarılır, hash’i doğrulanır ve <strong>İndirilenler/OguzKopru</strong> içine kalıcı kaydedilir.</p><p>Aktarım görünür bildirimli foreground servise aittir; uygulama değiştirmek bilerek bağlantıyı kesmez. Bildirimdeki <strong>Durdur</strong> görünürlüğü ve etkin işleri kapatır; kaydedilmiş dosyayı silmez. Ağ kaybı veya Android’in süreci öldürmesi yine aktarımı kesebilir.</p><h2>Önce boş emülatör</h2><p>MinAPI29; kabul API35 Google APIs, x86_64/Pixel6 QEMU, 4 GiB RAM/256 MiB heap. 4–6 GB telefon hedefi fiziksel RAM/FPS/pil ölçümü değildir. APK sürümü <code>2.3.0-akinci</code>, versionCode 23.</p><ol><li>Kişisel veri/SIM içermeyen boş emülatör hazırla.</li><li>APK ve SHA-256 dosyasını indirip özeti doğrula.</li><li><code>adb install -t {APK}</code> ile kur; HOME rolünü sistem seçicisinden ayrıca seç.</li><li>Rehber, çağrı/SMS ve ekran paylaşımı izinlerini yalnız denediğin iş için ver.</li></ol><p>Root/flash veya bootloader açma gerekmez. Debug anahtarı koşular arasında değişebilir; eski verileri silerek güncellemeyi zorlamadan önce yedek ve imzayı kontrol et. Instrumentation/fixture APK’ları günlük uygulama değildir.</p><h2>Kabul ve sınırlar</h2><p>27 native + 20 JVM vaka; gerçek cihaz kartı/UDP, pin reddi, tek kabul, MediaStore, Activity arka planı ve bildirimden Durdur geçti. Eski dört ve yeni iki dosyanın bağımsız PC↔Android hash’leri eşleşti; kabulde ürün ANR/çökmesi yoktu.</p>{phone_performance}<p>Telecom/SMS provider, sanal radyo, sistem yükleyicisi, gerçek MediaProjection ve canlı imzalı F-Droid kapıları korundu. Bu fiziksel SIM/operatör/acil çağrı, MMS/RCS, GMS/Play/Integrity/bankacılık/DRM veya bütün OEM/izin matrislerinin kabulü değildir.</p><p>Rıfkı yerel ve kural tabanlıdır; bulut model, mikrofon, ASR/TTS veya wake-word etkin değildir. Ücretli çağrı/SMS, kişi ve kurulum işlemleri ayrı son yerel onay ister; Köprü bu yetkileri devralmaz.</p><p>{doc("mobile/INSTALL.md", "Ayrıntılı kurulum ↗")} · {doc("mobile/VERIFICATION.md", "Kabul ve geçmiş hata kayıtları ↗")}</p>{proof}</article><aside class="side-card native-card">{screenshot}{get(APK, "2.3 debug launcher indir")}{get(APK + ".sha256", "SHA-256 dosyası", "text-link")}</aside></div>'
    bodies['cardputer/'] = cardputer['page'](route, link, icon, callout, cardputer_release, repo)
    bodies['oguzkopru/'] = intro('OĞUZKÖPRÜ 2 · AYNI AĞDA KOLAY DOSYA AKTARIMI', 'Cihazını seç.<br><em>Dosyanı gönder.</em>', 'Davet kopyalamak, parola girmek veya iki ekranda kod karşılaştırmak yok. PC, Pi, telefonda ve Cardputer’da daha sade bir dosya akışı.') + f'<div class="wrap content-layout"><article class="prose"><h2>Dört basit adım</h2><ol class="steps"><li><strong>Aynı güvenilir yerel ağa bağlan.</strong> Her iki cihazda OğuzKöprü 2’yi aç ve yerel ağda görünürlüğü etkin tut.</li><li><strong>Cihazı kendi adıyla bul.</strong> Listede cihazın adı, OğuzDows sürümü ve PC/Pi/Android varyantı görünür. Uyumsuz eski protokol 1 cihazı bu yeni akışa katılmaz.</li><li><strong>Cihazı, sonra dosyanı seç.</strong> PC/Pi’de dosyayı seçili cihaza sürükleyebilirsin; telefonda yalnız seçtiğin dosyalar okunur.</li><li><strong>Alıcı bir kez Kabul et / Reddet seçsin.</strong> Kabulden sonra gönderim ve kalıcı kayıt otomatiktir. Ayrı Gönder/Kaydet adımı yoktur.</li></ol><h2>Dosya nereye gider?</h2><p>PC/Pi’de İndirilenler/OguzKopru veya seçtiğin kayıt klasörü; Android’de İndirilenler/OguzKopru. SHA-256 doğrulanmadan tamamlandı sayılmaz. İsim çakışınca eski dosya ezilmez; dosya kendiliğinden açılmaz, kurulmaz veya çalıştırılmaz. Görünürlüğü durdurmak kaydedilmiş dosyayı silmez.</p><h2>Açık kontrol, açık sınırlar</h2><dl class="limits-grid"><div><dt>Dosya başına</dt><dd>4 GiB</dd></div><div><dt>Etkin kuyruk</dt><dd>8 dosya / 8 GiB</dd></div><div><dt>Bekleyen istek</dt><dd>2 dakika</dd></div><div><dt>Kabul edilmiş aktarım</dt><dd>30 dakika</dd></div></dl><p>Yeterli geçici ve kalıcı disk alanı gerekir. Görünürlük en çok 1 saat. Bu sınırlar çok-GiB fiziksel aktarım performansı ölçümü değildir.</p><p><strong>Cardputer eşi:</strong> Cardputer ADV kendini <code>cardputer</code> türüyle duyurur; PC, Pi ve telefon onu listede görür ve dosya gönderir. Cardputer gelen teklifi ekranda kabul veya ret eder, dosyayı TLS üzerinden alır ve SD karta yazar. PSRAM olmadığı için dosya sınırı 64 MiB’dir. Bu akış yalnız derleme ve host sözleşme testleriyle doğrulandı; fiziksel cihazda denenmedi.</p>{callout("Cihaz adı, kimlik doğrulaması değildir.", "Ad, OS/varyant ve sertifika duyurusu cihazın kendi beyanıdır. TLS seçilen duyurunun sertifikasına sabitlenir; sahte yerel duyurulara karşı doğrulanmış kimlik garantisi verilmez. Yalnız güvenilir LAN’da kullan ve beklemediğin isteği reddet.", "warning")}<p>Keşif sınırlı multicast/broadcast ile yerel ağdadır; WAN/alt ağ taraması, bulut hesabı, internet portu açma veya router yönlendirmesi gerekmez. Misafir ağları ve istemci yalıtımı keşfi engelleyebilir; güvenlik duvarını topluca kapatma.</p><h2>Ekran paylaşımı ayrı, gelişmiş işlevdir</h2><p>Eski, ayrı onaylı salt-ekran akışı gelişmiş bölümde korunur; yeni dosya aktarımının bir adımı değildir. Android her başlangıçta taze MediaProjection sistem izni ve foreground bildirim ister. PC/Pi kaynağı doğrulanabilir kilitsiz X11 gerektirir. Uzaktan fare/klavye, mikrofon, rehber/SMS/Telecom veya yükleme yetkisi vermez.</p><h2>Gerçekte ne sınandı?</h2><p>Bookworm/Trixie gerçek GTK, dar ekran, UDP/TLS ve iki yönlü kalıcı kayıt; Android gerçek Kabul et düğmesi, MediaStore, arka planda devam ve bildirimden Durdur. Yeni iki bağımsız PC↔Android kalıcı dosya hash’i ve önceki dört hash eşleşti. Sanal ağ/host Xvfb/emülatör kapsamıdır; gerçek Wi-Fi veya fiziksel PC/Pi/telefon kabulü değildir.</p><p>{get("BAGLANTI-REHBERI.md", "Yayınla gelen bağlantı rehberi ↗", "")} · {link(release_url, "Kabul ve güvenlik sınırları ↗")}</p></article><aside class="side-card native-card"><span class="platform-icon">{icon("bridge")}</span><h2>Şifre yok.<br>Son söz alıcıda.</h2><p>Güvenilir ağında, seçtiğin dosya için tek yerel kabul.</p>{screenshot}{link(route("indir/"), "Tüm 2.3 paketlerini gör", "button primary")}</aside></div>'
    faq = [('Cardputer da OğuzKöprü eşi mi?', 'Evet. Cardputer ADV yerel ağda kendini cardputer türüyle duyurur. PC, Pi ve telefon onu listede görür ve dosya gönderir; Cardputer gelen teklifi ekranda kabul veya ret eder. Durdurulan MP3 çalma sonrası çıkan tıkırtı da 2.3’te giderildi. Her iki düzeltme yalnız derleme ve host sözleşme testleriyle doğrulandı; fiziksel cihazda kulakla denenmedi. Dosya sınırı 64 MiB’dir.'),
           ('Eski sistemim kendiliğinden 2.3 olur mu?', 'Hayır. Dört imaj ve APK yeniden derlendi; mevcut PC kurulumu veya SD kart otomatik yükselmez. Önce yedek al. Önceki 2.0/ARM/1.x yayınları korunur; eski dosyalar yeniden adlandırılmadı.'),
           ('Hangi dosyayı seçmeliyim?', 'PC için işlemci mimarine uygun amd64/i386 ISO; Pi için modeline uygun armhf/arm64 img.xz; Android için normal debug launcher APK. Pi imajı evrensel ARM/telefon ROM’u değildir. Az RAM tek başına i386 seçme nedeni değildir.'),
           ('OğuzKöprü için kod veya parola gerekiyor mu?', 'Yeni protokol 2 dosya akışında hayır. Uyumlu görünür cihazı adı/varyantıyla seç, dosyanı seç; alıcı bir kez kabul etsin. Eski ayrı onaylı gelişmiş salt-ekran akışı yeni dosya aktarımının bir adımı değildir.'),
           ('Otomatik görünmek otomatik dosya kabulü mü?', 'Hayır. Ad ve OS cihazın kendi beyanıdır, doğrulanmış kimlik değildir. Alıcı onayı olmadan dosya kaydedilmez; kendiliğinden açılmaz/kurulmaz. Yalnız güvenilir LAN’da kullan.'),
           ('Pi Zero siyah ekranı çözüldü mü?', 'Çözülmüş sayılmaz. İlk Zero/Zero W’de hesap sonrası siyahlık bildirimi açıktır. Yeni Pi imajlarında Türkçe Xfconf ve görünüm onarımı korunur; fiziksel boot/LightDM/PAM/GPU/SD ve performans kabulü ayrı kalır.'),
           ('APK bir ROM veya yeni Android sürümü mü?', 'Hayır. Normal debug imzalı launcher’dır; root/flash/bootloader açma gerekmez. Global SystemUI ve güvenli sistem kilidini değiştirmez. Önce kişisel veri/SIM olmayan boş emülatörde dene.'),
           ('Fiziksel telefon/SIM, GMS veya bankacılık garantisi var mı?', 'Yok. Kabul API35 x86_64 emülatördedir. Fiziksel SIM/operatör/acil çağrı, MMS/RCS, OEM matrisi, GMS/Play/Integrity/bankacılık/DRM veya pil/GPU performansı kanıtlanmış değildir.'),
           ('Rıfkı mikrofonu dinliyor veya bulut AI kullanıyor mu?', 'Bu sürümde Rıfkı yerel ve kural tabanlıdır. Bulut model, mikrofon, ASR/TTS ve wake-word etkin değildir; site de bir model sunucusu çalıştırmaz.'),
           ('Ücretsiz mi; site beni izliyor mu?', 'GitHub Release indirmeleri ücretsizdir; hesap gerekmez. Operatör/internet/üçüncü taraf hizmet ücretleri ayrı olabilir. Site çerez, reklam, analiz SDK’sı, uzaktan font veya otomatik API isteği eklemez. GitHub’ın standart barındırma günlükleri bu iddiaya dahil değildir.'),
           ('Nasıl katkı veririm?', 'GitHub’da hata kaydı aç; model, mimari ve sürümü yaz, kişisel verilerini çıkar. Projeye yıldız verebilir veya ilgili bir toplulukta kendi isteğinle paylaşabilirsin. Spam, sahte yorum veya satın alınmış bağlantı yok.')]
    bodies['sss/'] = intro('KISA SORU, AÇIK YANIT', 'Merak ettiklerin.<br><em>Süslemeden.</em>', 'Neyi indireceğini, hangi izni verdiğini ve hangi kabulün fiziksel cihaz garantisi olmadığını bil.') + '<section class="wrap faq-list">' + ''.join(f'<details class="faq-item"><summary>{escape(q)}</summary><p>{escape(a)}</p></details>' for q, a in faq) + '</section>'
    share = 'OğuzDows 3.1 Devrim: Türkçe PC/Pi masaüstü, Android launcher ve Cardputer ADV. Aynı ağda cihazı seç, dosyanı gönder: ' + base
    footer = f'<footer class="site-footer"><div class="wrap footer-grid"><div><a class="brand" href="{route()}"><img src="{route("web/logo.svg")}" width="32" height="32" alt=""><span>OğuzDows<small>KÖKLERİNDEN GÜÇ ALIR.</small></span></a><p>Biraz Anadolu. Biraz merak.<br>Bolca emek.</p></div><nav aria-label="Kaynaklar"><strong>Keşfet</strong>{link(route("indir/"), "İndirmeler")}{link(repo + "/releases/tag/v3.1.0-devrim", "3.1 Devrim notları ↗")}{link(release_url, "2.3 imaj arşivi ↗")}{link(repo, "Kaynak kodu ↗")}{link(repo + "/issues", "Hata / öneri ↗")}</nav><nav aria-label="Rehberler"><strong>Birlikte çalışır</strong>{link(route("pc/"), "PC kurulumu")}{link(route("raspberry-pi/"), "Raspberry Pi")}{link(route("telefon/"), "Native launcher")}{link(route("cardputer/"), "Cep / Cardputer")}{link(route("oguzkopru/"), "OğuzKöprü 2")}</nav><div><strong>Görünür kıl.</strong><p>Kendi sesinle paylaş; otomatik gönderi veya takip yok.</p><button class="copy-button" type="button" data-copy="{escape(share, quote=True)}" data-label="Tanıtım metni">Tanıtım metnini kopyala</button><span class="copy-status" role="status" aria-live="polite"></span></div></div><div class="wrap footer-bottom"><p>Debian / Raspberry Pi kaynakları ve üçüncü taraf lisansları korunur. APK ROM değildir; Pi portları deneyseldir.</p><p>Statik, hafif, reklamsız. {link(route("sss/"), "Sınırlar ve gizlilik")}</p></div></footer>'
    def document(path, title, description, body, not_found=False):
        links = ''.join(f'<a href="{route(p)}"' + (' aria-current="page"' if p == path and not not_found else '') + f'>{t}</a>' for p, t in entries)
        nav = f'<header class="site-header"><div class="wrap header-inner"><a href="{route()}" class="brand" aria-label="OğuzDows ana sayfa"><img src="{route("web/logo.svg")}" width="36" height="36" alt=""><span>OğuzDows<small>3.1 · DEVRİM</small></span></a><nav aria-label="Ana menü" class="desktop-nav">{links}</nav><details class="mobile-menu"><summary>Menü <span aria-hidden="true">+</span></summary><nav aria-label="Mobil menü">{links}</nav></details>{link(repo, "GitHub ↗", "github-link")}</div></header>'
        nodes = [{'@type': 'Organization', '@id': base + '#proje', 'name': 'OğuzDows', 'url': base, 'logo': base + 'web/logo.svg', 'sameAs': [repo]},
                 {'@type': 'WebSite', '@id': base + '#website', 'name': 'OğuzDows', 'url': base, 'inLanguage': 'tr-TR'},
                 {'@type': 'WebPage', '@id': base + path + '#page', 'url': base + path, 'name': title, 'description': description, 'inLanguage': 'tr-TR'}]
        if path in ('', 'pc/', 'indir/', 'raspberry-pi/', 'telefon/'):
            name = APK if path == 'telefon/' else ('OguzDows-rpi-arm64.img.xz' if path == 'raspberry-pi/' else 'OguzDows-amd64.iso')
            nodes.append({'@type': 'SoftwareApplication', 'name': 'OğuzDows Mobile 2.3 debug launcher' if path == 'telefon/' else 'OğuzDows 2.3 Akıncı',
                          'applicationCategory': 'UtilitiesApplication' if path == 'telefon/' else 'DesktopEnhancementApplication',
                          'operatingSystem': 'Android 10+' if path == 'telefon/' else 'Debian Linux / Raspberry Pi OS',
                          'softwareVersion': '2.3.0-akinci' if path == 'telefon/' else '2.3', 'url': base + path, 'downloadUrl': files[name]['url'],
                          'offers': {'@type': 'Offer', 'price': '0', 'priceCurrency': 'TRY', 'url': base + 'indir/'}})
        ld = '' if not_found else json.dumps({'@context': 'https://schema.org', '@graph': nodes}, ensure_ascii=False, separators=(',', ':')).replace('<', '\\u003c')
        cardputer_config = cardputer['config_element'](cardputer_release) if path == 'cardputer/' else ''
        cardputer_script = (f'<script type="module" src="{web_asset("cardputer-installer.js")}"></script><script type="module" src="{web_asset("cep-local-flasher.js")}"></script>'
                            if path == 'cardputer/' else '')
        connect_src = ("'self' https://github.com https://objects.githubusercontent.com https://release-assets.githubusercontent.com"
                       if path == 'cardputer/' and cardputer_release else "'none'")
        digest = base64.b64encode(hashlib.sha256(ld.encode()).digest()).decode()
        csp = f"default-src 'none'; img-src 'self' data:; style-src 'self'; script-src 'self' 'sha256-{digest}'; font-src 'self'; connect-src {connect_src}; object-src 'none'; base-uri 'none'; form-action 'none'"
        canonical = '' if not_found else f'<link rel="canonical" href="{base + path}">'
        verified = f'<meta name="google-site-verification" content="{verification}">' if verification else ''
        ld_script = '<script type="application/ld+json">' + ld + '</script>' if ld else ''
        return f'<!doctype html>\n<html lang="tr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta http-equiv="Content-Security-Policy" content="{escape(csp, quote=True)}"><title>{escape(title)}</title><meta name="description" content="{escape(description, quote=True)}"><meta name="robots" content="{("noindex,follow" if not_found else "index,follow,max-image-preview:large")}">{canonical}{verified}<meta name="theme-color" content="#f7f5f0"><meta name="color-scheme" content="light"><meta property="og:type" content="website"><meta property="og:site_name" content="OğuzDows"><meta property="og:locale" content="tr_TR"><meta property="og:title" content="{escape(title, quote=True)}"><meta property="og:description" content="{escape(description, quote=True)}"><meta property="og:url" content="{base + path}"><meta property="og:image" content="{base}web/oguzdows-akinci.jpg"><meta property="og:image:width" content="1200"><meta property="og:image:height" content="630"><meta property="og:image:alt" content="OğuzDows 3.1 Devrim — PC, Pi, native launcher ve Cardputer ADV"><meta name="twitter:card" content="summary_large_image"><meta name="twitter:title" content="{escape(title, quote=True)}"><meta name="twitter:description" content="{escape(description, quote=True)}"><meta name="twitter:image" content="{base}web/oguzdows-akinci.jpg"><link rel="icon" type="image/svg+xml" href="{route("web/logo.svg")}"><link rel="stylesheet" href="{web_asset("site.css")}"><script src="{web_asset("site.js")}" defer></script><script src="{web_asset("atmosphere.js")}" defer></script>{cardputer_script}{cardputer_config}{ld_script}</head><body><a class="skip-link" href="#icerik">İçeriğe geç</a>{nav}<main id="icerik">{body}</main>{footer}{atmosphere["markup"](route)}</body></html>\n'
    result = {path + 'index.html': document(path, title, desc, bodies[path]).encode() for path, (title, desc) in PAGES.items()}
    result['404.html'] = document('', 'Sayfa bulunamadı — OğuzDows', 'Bu sayfa bulunamadı. Güncel OğuzDows 2.3 indirmelerine veya ana sayfaya dön.', intro('404 · BİR YOL AYRIMI', 'Bu sayfa yok.<br><em>Akıncı burada.</em>', 'Adres değişmiş veya yanlış yazılmış olabilir.') + '<div class="wrap section">' + actions(link(route(), 'Ana sayfaya dön', 'button primary'), link(route('indir/'), 'İndirmeler', 'button secondary')) + '</div>', True).encode()
    result['robots.txt'] = ('# Project Pages: crawler directives apply only when this file is at the origin root.\nUser-agent: *\nAllow: /\nSitemap: ' + base + 'sitemap.xml\n').encode()
    result['sitemap.xml'] = ('<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n' + ''.join('  <url><loc>' + xml_escape(base + path) + '</loc></url>\n' for path in PAGES) + '</urlset>\n').encode()
    result['.nojekyll'] = b''
    for name in ('site.css', 'site.js', 'logo.svg', *atmosphere['ASSETS'], *cardputer['ASSETS']):
        result['web/' + name] = (source / 'assets' / name).read_bytes()
    result['web/oguzdows-akinci.jpg'] = (source / 'assets/oguzdows-akinci-v21.jpg').read_bytes()
    return result
