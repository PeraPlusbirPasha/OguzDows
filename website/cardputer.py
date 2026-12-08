#!/usr/bin/env python3
"""Fail-closed website contracts for the Cardputer ADV Web Serial installer.

A missing receipt is normal while the firmware is unverified. This module never
creates release assets or keys: it merely decides whether a *published* receipt
may enable a browser to fetch and verify an already-released signed manifest.
"""
from __future__ import annotations

from html import escape
import json
import re
from urllib.parse import urlsplit

PRODUCT = 'oguzdows-cep'
BOARD = 'm5stack-cardputer-adv'
CHIP = 'esp32s3'
FLASH_SIZE_BYTES = 8 * 1024 * 1024
MANIFEST_MAX_BYTES = 256 * 1024
SIGNATURE_BYTES = 64
FIRMWARE_MAX_BYTES = 8 * 1024 * 1024
ASSETS = ('cardputer-installer.js', 'cep-local-flasher.js', 'esptool-js-0.7.1.js', 'esptool-js-0.7.1-LICENSE.txt')
NAME_RE = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]{0,127}$')
VERSION_RE = re.compile(r'^[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9.-]+)?$')
SHA256_RE = re.compile(r'^[0-9a-f]{64}$')
REVISION_RE = re.compile(r'^[0-9a-f]{40}$')
JWK_X_RE = re.compile(r'^[A-Za-z0-9_-]{43}$')


def _release_asset_url(repository, tag, name):
    return repository + '/releases/download/' + tag + '/' + name


def _https_url(value, label):
    if not isinstance(value, str) or len(value) > 1200:
        raise ValueError(label + ' geçerli bir HTTPS URL değil.')
    parsed = urlsplit(value)
    if parsed.scheme != 'https' or not parsed.netloc or parsed.username or parsed.password or parsed.fragment:
        raise ValueError(label + ' geçerli bir HTTPS URL değil.')
    return value


def _asset(item, repository, tag, *, maximum, exact_size=None):
    if not isinstance(item, dict) or set(item) != {'name', 'url', 'size', 'sha256'}:
        raise ValueError('Cardputer yayın varlığı beklenen alanlarla eşleşmiyor.')
    name, url, size, digest = item['name'], item['url'], item['size'], item['sha256']
    if (not isinstance(name, str) or not NAME_RE.fullmatch(name)
            or url != _release_asset_url(repository, tag, name)
            or not isinstance(size, int) or isinstance(size, bool) or not 0 < size <= maximum
            or exact_size is not None and size != exact_size
            or not isinstance(digest, str) or not SHA256_RE.fullmatch(digest)):
        raise ValueError('Cardputer yayın varlığı adı, URL’si, boyutu veya özeti geçersiz.')
    return {'name': name, 'url': url, 'size': size, 'sha256': digest}


def _artifacts(rows, repository, tag):
    if not isinstance(rows, list) or not 1 <= len(rows) <= 8:
        raise ValueError('Cardputer yayın makbuzu bir ila sekiz firmware kesimi içermeli.')
    names, offsets, accepted = set(), set(), []
    for row in rows:
        if not isinstance(row, dict) or set(row) != {'name', 'url', 'offset', 'size', 'sha256'}:
            raise ValueError('Cardputer firmware kesimi beklenen alanlarla eşleşmiyor.')
        name, url = row['name'], row['url']
        offset, size, digest = row['offset'], row['size'], row['sha256']
        if (not isinstance(name, str) or not NAME_RE.fullmatch(name) or name in names
                or url != _release_asset_url(repository, tag, name)
                or not isinstance(offset, int) or isinstance(offset, bool) or not 0 <= offset < FLASH_SIZE_BYTES
                or not isinstance(size, int) or isinstance(size, bool) or not 0 < size <= FIRMWARE_MAX_BYTES
                or offset + size > FLASH_SIZE_BYTES or offset in offsets
                or not isinstance(digest, str) or not SHA256_RE.fullmatch(digest)):
            raise ValueError('Cardputer firmware kesimi geçersiz.')
        names.add(name); offsets.add(offset)
        accepted.append({'name': name, 'url': url, 'offset': offset, 'size': size, 'sha256': digest})
    accepted.sort(key=lambda item: item['offset'])
    for former, latter in zip(accepted, accepted[1:]):
        if former['offset'] + former['size'] > latter['offset']:
            raise ValueError('Cardputer firmware kesimleri flash alanında çakışıyor.')
    return accepted


def validate_release(receipt, repository):
    """Validate an audited, public release receipt or fail closed.

    This is intentionally stricter than the unsigned candidate evidence. The
    browser receives only a receipt that attests to physical ADV acceptance,
    detached-manifest verification and an independent release download audit.
    """
    required = {
        'schema_version', 'published', 'draft', 'prerelease', 'tag', 'version',
        'product', 'board', 'chip', 'flash_size_bytes', 'source_revision',
        'tag_target', 'release_url', 'publisher_key', 'manifest', 'signature',
        'artifacts', 'recovery_url', 'hardware_acceptance', 'release_download_audit',
    }
    if not isinstance(receipt, dict) or set(receipt) != required:
        raise ValueError('Cardputer yayın makbuzu beklenen şemayla aynı değil.')
    tag, version, revision = receipt['tag'], receipt['version'], receipt['source_revision']
    if (receipt['schema_version'] != 1 or receipt['published'] is not True
            or receipt['draft'] is not False or receipt['prerelease'] is not False
            or not isinstance(tag, str) or not re.fullmatch(r'cardputer-v[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9.-]+)?', tag)
            or not isinstance(version, str) or not VERSION_RE.fullmatch(version)
            or tag != 'cardputer-v' + version
            or receipt['product'] != PRODUCT or receipt['board'] != BOARD or receipt['chip'] != CHIP
            or receipt['flash_size_bytes'] != FLASH_SIZE_BYTES
            or not isinstance(revision, str) or not REVISION_RE.fullmatch(revision)
            or receipt['tag_target'] != revision
            or receipt['release_url'] != repository + '/releases/tag/' + tag):
        raise ValueError('Cardputer yayın kimliği veya hedef donanım sözleşmesi geçersiz.')

    key = receipt['publisher_key']
    if not isinstance(key, dict) or set(key) != {'kty', 'crv', 'x'} or key.get('kty') != 'OKP' or key.get('crv') != 'Ed25519' or not JWK_X_RE.fullmatch(str(key.get('x', ''))):
        raise ValueError('Cardputer yayın anahtarı tarayıcıya sabitlenebilecek Ed25519 JWK değil.')

    manifest = _asset(receipt['manifest'], repository, tag, maximum=MANIFEST_MAX_BYTES)
    signature = _asset(receipt['signature'], repository, tag, maximum=SIGNATURE_BYTES, exact_size=SIGNATURE_BYTES)
    if signature['name'] != manifest['name'] + '.sig':
        raise ValueError('Cardputer manifest imzası manifest adının bitişiğinde olmalı.')
    artifacts = _artifacts(receipt['artifacts'], repository, tag)
    reserved = {manifest['name'], signature['name']}
    if reserved & {item['name'] for item in artifacts}:
        raise ValueError('Manifest veya imza firmware kesmi olarak yeniden kullanılamaz.')

    recovery_url = _https_url(receipt['recovery_url'], 'Cardputer kurtarma belgesi')
    hardware = receipt['hardware_acceptance']
    required_hardware = {'physical_cardputer_adv', 'usb_serial', 'display', 'keyboard', 'web_serial_flash', 'recovery_documented'}
    if not isinstance(hardware, dict) or set(hardware) != required_hardware or any(hardware.get(name) is not True for name in required_hardware):
        raise ValueError('Cardputer fiziksel ADV kabul makbuzu eksik.')
    audit = receipt['release_download_audit']
    required_audit = {'conclusion', 'source_revision', 'run_id', 'manifest_signature_verified', 'all_assets_redownloaded_and_hashed', 'browser_web_serial_reviewed', 'release_modified'}
    if (not isinstance(audit, dict) or set(audit) != required_audit
            or audit.get('conclusion') != 'success' or audit.get('source_revision') != revision
            or not isinstance(audit.get('run_id'), int) or isinstance(audit.get('run_id'), bool) or audit['run_id'] <= 0
            or any(audit.get(name) is not True for name in ('manifest_signature_verified', 'all_assets_redownloaded_and_hashed', 'browser_web_serial_reviewed'))
            or audit.get('release_modified') is not False):
        raise ValueError('Cardputer bağımsız yayın indirme/manifest denetimi eksik.')
    return {
        'schema_version': 1,
        'published': True,
        'tag': tag,
        'version': version,
        'source_revision': revision,
        'release_url': receipt['release_url'],
        'publisher_key': key,
        'manifest': manifest,
        'signature': signature,
        'artifacts': artifacts,
        'recovery_url': recovery_url,
    }


def browser_config(release):
    """Return data consumed by the local module; absent release means no fetches."""
    if release is None:
        return {'schema_version': 1, 'published': False}
    return {
        'schema_version': 1,
        'published': True,
        'product': PRODUCT,
        'board': BOARD,
        'chip': CHIP,
        'flash_size_bytes': FLASH_SIZE_BYTES,
        **release,
    }


def config_element(release):
    payload = json.dumps(browser_config(release), ensure_ascii=False, separators=(',', ':')).replace('<', '\\u003c')
    return '<script id="cardputer-release-config" type="application/json">' + payload + '</script>'


def _device_svg():
    """Inline Cardputer ADV illustration: no external image or network needed."""
    keys = []
    for row in range(4):
        for col in range(14):
            if row == 3 and 4 <= col <= 9:
                continue
            x = 22 + col * 20.2
            y = 142 + row * 18.5
            fill = '#3a3d42' if (row, col) not in ((0, 0), (3, 13)) else '#7a4b2a'
            keys.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="16.5" height="14" rx="2.5" fill="{fill}"/>')
    return (
        '<svg class="burner-device-svg" viewBox="0 0 320 232" role="img" aria-label="M5Stack Cardputer ADV cihaz çizimi">'
        '<rect x="4" y="4" width="312" height="224" rx="20" fill="#202226" stroke="#3c4047" stroke-width="2"/>'
        '<rect x="12" y="8" width="14" height="6" rx="3" fill="#8b9099"/>'
        '<rect x="84" y="16" width="152" height="86" rx="6" fill="#101820" stroke="#4a5058" stroke-width="2"/>'
        '<text x="92" y="28" fill="#e8d9b5" font-size="6.5" font-family="monospace">OGUZDOWS CEP</text>'
        '<text x="205" y="28" fill="#7fd1b9" font-size="6" font-family="monospace">0.2.0</text>'
        '<rect x="90" y="33" width="42" height="28" rx="3" fill="#b87333"/>'
        '<text x="97" y="49" fill="#fff8ec" font-size="7" font-weight="700" font-family="sans-serif">MEDYA</text>'
        '<rect x="136" y="33" width="42" height="28" rx="3" fill="#1d2c35"/>'
        '<text x="144" y="49" fill="#e8d9b5" font-size="7" font-family="sans-serif">RADYO</text>'
        '<rect x="182" y="33" width="46" height="28" rx="3" fill="#1d2c35"/>'
        '<text x="190" y="49" fill="#e8d9b5" font-size="7" font-family="sans-serif">HABER</text>'
        '<rect x="90" y="65" width="42" height="28" rx="3" fill="#1d2c35"/>'
        '<text x="95" y="81" fill="#e8d9b5" font-size="6.5" font-family="sans-serif">ARAÇLAR</text>'
        '<rect x="136" y="65" width="42" height="28" rx="3" fill="#1d2c35"/>'
        '<text x="147" y="81" fill="#e8d9b5" font-size="7" font-family="sans-serif">OYUN</text>'
        '<rect x="182" y="65" width="46" height="28" rx="3" fill="#1d2c35"/>'
        '<text x="187" y="81" fill="#e8d9b5" font-size="6.5" font-family="sans-serif">AYARLAR</text>'
        '<rect x="244" y="20" width="62" height="78" rx="5" fill="#181a1e" stroke="#34383f"/>'
        '<circle cx="255" cy="32" r="4" fill="#b87333"/>'
        '<text x="263" y="35" fill="#9aa1ab" font-size="6" font-family="sans-serif">G0</text>'
        '<text x="250" y="55" fill="#6f7782" font-size="6" font-family="monospace">ESP32-S3</text>'
        '<text x="250" y="65" fill="#6f7782" font-size="6" font-family="monospace">8MB FLASH</text>'
        '<text x="250" y="75" fill="#6f7782" font-size="6" font-family="monospace">240x135</text>'
        '<text x="250" y="85" fill="#6f7782" font-size="6" font-family="monospace">USB-C</text>'
        + ''.join(keys) +
        '<rect x="102.8" y="197.5" width="117.5" height="14" rx="2.5" fill="#4a4e56"/>'
        '</svg>'
    )


def page(route, link, icon, callout, release, repository):
    """Render the M5Burner-style Cardputer page.

    Two deliberately separate paths:
      1. Local .bin burner: flashes a user-chosen file from disk (no download,
         no signature claim; explicit risk consent + read-back verification).
      2. Official signed release: unchanged fail-closed Ed25519 verified flow.
    """
    status = ('İmzalı, fiziksel kabulden geçmiş bir yayın resmî tek-tık kurulumu açar.' if release
              else 'Resmî imzalı yayın henüz açılmadı (fiziksel kabul bekleniyor). Aşağıdaki yerel .bin yazıcısıyla kendi derlemeni şimdi cihazına yükleyip test edebilirsin.')
    version = ('<p class="release-note">Resmî yayın <code>' + escape(release['version']) + '</code> · kaynak <code>'
               + escape(release['source_revision'][:7]) + '</code> · '
               + link(release['release_url'], 'yayın kaydı ↗') + '</p>') if release else ''
    recovery = (link(release['recovery_url'], 'Kurtarma belgesini aç ↗', 'text-link') if release
                else link(repository + '/blob/main/docs/CARDPUTER-ADV.md', 'Geliştirme, test ve güvenlik durumunu oku ↗', 'text-link'))
    official_badge = ('<span class="burner-badge ok">İmzalı yayın hazır</span>' if release
                      else '<span class="burner-badge pending">Fiziksel kabul bekleniyor</span>')
    return f'''
<section class="page-intro wrap cardputer-intro"><p class="eyebrow">OĞUZDOWS CEP · WEB BURNER</p><h1>Cardputer ADV’ni<br><em>tarayıcıdan yaz.</em></h1><p class="lead">Masaüstü Chrome veya Edge’de USB-C kablosuyla kurulum. Program yükleme yok: kendi <code>.bin</code> dosyanı seçip yazabilir veya resmî imzalı sürüm açıldığında tek tıkla doğrulanmış kurulum yapabilirsin.</p></section>

<section class="section wrap" id="rc29"><div class="download-card"><p class="eyebrow">RC29 · AYRI DENEYSEL ÖN SÜRÜM</p><h2>20 Türk radyosu. Düzeltilen MP3 stack yolu.</h2><p>rc29 tek dosyalık yükleyicisi: firmware ve kaynak gömülü, CDN veya BIN seçme gereği yok. Yalnız <strong>M5Stack Cardputer ADV</strong> içindir. Diğer PC/Pi/Android sürümlerini değiştirmez.</p><aside class="callout warning"><strong>Fiziksel cihaz testi yapılmadı.</strong><p>Bu aday, aşağıdaki imzalı/kararlı yayın kabulü değildir. Tam flash ve NVS silinir; eski Launcher/Bruce ve Wi-Fi ayarları kaybolur. SD kart silinmez. Kullanıcı onayı ve tarayıcının USB port seçimi zorunludur.</p></aside><div class="action-row">{link(route('cardputer/rc29/kur.html'), 'rc29 yükleyicisini aç ' + icon('arrow'), 'button primary')}{link(route('cardputer/rc29/rehber.html'), 'Adım adım kurulum ve bütün tuşlar', 'button secondary')}{link(repository + '/releases/tag/cardputer-v0.2.0-rc29', 'rc29 Release ve dosyalar ↗', 'text-link')}</div><p><a href="{route('cardputer/rc29/kur.html')}" download="OguzDows-Cardputer-ADV-rc29-Radyo-Stack-Duzeltme.html">Çevrimdışı kullanım için tek HTML’yi indir</a> · <a href="{route('cardputer/rc29/KURULUM-VE-TUSLAR.md')}">Markdown rehber</a></p><h3>İlk kurulum: 1 → 2 → 3</h3><ol class="steps"><li>Masaüstü Chrome/Edge ve USB veri kablosuyla ADV’yi bağla; diğer seri araçları kapat.</li><li>Yükleyiciyi aç, SHA-256 kontrolünü bekle, silme onayını ver ve doğru USB portunu seç.</li><li>Yazma ve tam geri-okuma doğrulaması bitince Ayarlar → Wi-Fi ağı ile bağlan; Radyo’dan tek kanal seç.</li></ol><h3>Fn’siz hızlı tuşlar</h3><ul><li><code>;</code> yukarı, <code>.</code> aşağı, <code>,</code> sol, <code>/</code> sağ; <code>Enter</code> seç; sol üst ters tırnak geri.</li><li>Radyo oynatıcı: sol/sağ istasyon; yukarı/aşağı ses; Enter liste; geri durdur.</li><li>Metin alanında oklar için <code>Ctrl</code>; not kaydet <code>Ctrl+S</code>; çıkış <code>Ctrl+Q</code>.</li><li>Hesap makinesi: işlemi yaz → Enter veya <code>=</code>; <code>Ctrl+Backspace</code> temizle. Fn/Bluetooth kapalı.</li></ul><p>Yalnız seçili radyo açılır. Saat gerekiyorsa tek seferlik eşitlenip SNTP kapatılır. Wi-Fi taraması/RSS/radyo aynı anda başlatılmaz.20 yayın iki turda40 gerçek örnekle host decoder testinden geçti; sürekli erişilebilirlik veya sıfır reset garantisi değildir.</p><p class="small">Firmware SHA-256: <code>55f519fd63eedd219000c82a4fc04d8313838ad82459a0ab888eae84d9bb6b56</code>. Kaynak <code>a4f3ff2</code>. Ayrıntılar ve kurtarma adımları yukarıdaki rehberde.</p></div></section>

<section class="wrap burner-hero">
  <div class="burner-device-card">
    <div class="burner-device-art">{_device_svg()}</div>
    <div class="burner-device-info">
      <p class="eyebrow">DESTEKLENEN TEK KART</p>
      <h2>M5Stack Cardputer ADV</h2>
      <p class="small">ESP32-S3FN8 · 8 MiB flash · PSRAM yok · 240×135 ST7789V2 · 56 tuş · ES8311 · BMI270</p>
      <div class="burner-pills"><span>Ofset <code>0x0</code></span><span>Birleşik imaj</span><span>Geri-okuma SHA-256</span><span>Sunucuya yükleme yok</span></div>
      <aside class="callout {'note' if release else 'warning'}"><strong>{'Resmî yayın hazır.' if release else 'Resmî firmware yayınlanmadı — yerel .bin test modu açık.'}</strong><p>{status}</p></aside>{version}
    </div>
  </div>
</section>

<section class="wrap burner-grid">
  <article class="installer-panel installer-console burner-panel" data-local-flasher aria-labelledby="local-burner-title">
    <div class="installer-panel-heading"><span class="feature-icon">{icon('tools')}</span><div><p class="eyebrow">HIZLI YAZICI · M5BURNER TARZI</p><h2 id="local-burner-title">Kendi .bin dosyanı yaz</h2></div></div>
    <p class="small">GitHub ön sürümünden veya kendi derlemenden indirdiğin birleşik <code>oguzdows-cep-cardputer-adv.bin</code> dosyasını seç. Dosya yalnız senin tarayıcında okunur; internete yüklenmez.</p>
    <p class="installer-status" data-local-status aria-live="polite">1. adım: Birleşik <code>0x0</code> <code>.bin</code> dosyanı seçerek başla.</p>
    <div class="actions burner-actions">
      <label class="button primary burner-file-button">1 · .bin dosyası seç<input type="file" data-local-file accept=".bin,application/octet-stream"></label>
      <button type="button" class="button secondary" data-local-port>2 · Cardputer portunu seç</button>
    </div>
    <div class="burner-file-meta"><p class="small" data-local-meta>Henüz dosya seçilmedi.</p><button type="button" class="text-link burner-copy" data-local-copy hidden>SHA-256 özetini kopyala</button></div>
    <div class="burner-progress-row"><progress data-local-progress value="0" max="100" hidden>0%</progress><span class="burner-percent" data-local-percent aria-live="polite"></span></div>
    <label class="installer-confirm burner-option"><input type="checkbox" data-local-erase> <span>Yazmadan önce tüm flash’ı sil <em>(isteğe bağlı; cihazdaki NVS tema/ayarlarını da sıfırlar)</em></span></label>
    <label class="installer-confirm burner-option"><input type="checkbox" data-local-confirm> <span>Bu yerel dosyanın <strong>OğuzDows imzası doğrulanmadığını</strong> ve cihazdaki mevcut yazılımın üzerine yazılacağını anlıyorum.</span></label>
    <button type="button" class="button danger burner-flash-button" data-local-flash>3 · CİHAZA YAZ (FLASH)</button>
    <details class="installer-log" open><summary>Teknik günlük ve SHA-256</summary><pre data-local-log aria-live="polite"></pre></details>
  </article>

  <article class="installer-panel burner-panel" data-cardputer-installer aria-labelledby="official-burner-title">
    <div class="installer-panel-heading"><span class="feature-icon">{icon('shield')}</span><div><p class="eyebrow">RESMÎ SÜRÜM · ED25519 DOĞRULAMALI</p><h2 id="official-burner-title">Otomatik doğrulanmış kurulum</h2></div></div>
    <p>{official_badge}</p>
    <ol class="installer-steps"><li><strong>Yayını doğrula.</strong> Ham manifestin bitişik Ed25519 imzası, sayfaya sabitlenmiş yayın anahtarıyla kontrol edilir.</li><li><strong>Firmware’i doğrula.</strong> Boyut ve SHA-256 denetlenir; 8 MiB flash sınırı dışına yazılamaz.</li><li><strong>Portu sen seç.</strong> Seri port seçicisi yalnız düğmeye bastığında açılır.</li><li><strong>Yaz ve geri oku.</strong> Yazma sonrası cihazdan okunan baytlar tekrar SHA-256 ile karşılaştırılır.</li></ol>
    <p class="installer-status" data-installer-status aria-live="polite">{status}</p>
    <progress data-installer-progress value="0" max="100" hidden>0%</progress>
    <div class="actions"><button type="button" class="button primary" data-verify-release {'disabled' if not release else ''}>1 · Yayını doğrula</button><button type="button" class="button secondary" data-select-port disabled>2 · Cardputer portunu seç</button></div>
    <label class="installer-confirm"><input type="checkbox" data-flash-confirm disabled> <span>Doğru cihazı seçtiğimi, yazmanın mevcut firmware’i değiştireceğini ve işlem sırasında kabloyu çıkarmayacağımı anlıyorum.</span></label>
    <button type="button" class="button danger" data-flash disabled>3 · Doğrulanmış firmware’i yaz</button>
    <details class="installer-log"><summary>Teknik günlüğü göster</summary><pre data-installer-log aria-live="polite"></pre></details>
    <p class="small">{recovery}</p>
  </article>
</section>

<section class="wrap burner-guide">
  <div class="installer-panel">
    <p class="eyebrow">PORT GÖRÜNMÜYORSA · İNDİRME MODU</p>
    <h2>Cardputer ADV’yi indirme moduna al</h2>
    <ol class="burner-boot-steps">
      <li><span>1</span><div><strong>Yan güç anahtarını <code>OFF</code> yap.</strong><p>Cihazın sol yanındaki anahtarı kapat.</p></div></li>
      <li><span>2</span><div><strong><code>G0</code> düğmesini basılı tut.</strong><p>Üst kenardaki G0 düğmesini bırakmadan USB-C <em>veri</em> kablosunu bilgisayara tak.</p></div></li>
      <li><span>3</span><div><strong>Enerji gelince G0’ı bırak.</strong><p>Ekran karanlık kalır (normaldir). Tarayıcıda <strong>Cardputer portunu seç</strong> düğmesine bas.</p></div></li>
      <li><span>4</span><div><strong>Yazma bitince anahtarı <code>ON</code> yap.</strong><p>OğuzDows Cep açılmazsa Reset düğmesine bir kez bas.</p></div></li>
    </ol>
  </div>
</section>

<section class="section wrap prose"><h2>Bu sayfa neyi yapmaz?</h2><p>Yerel <code>.bin</code> yazıcısı internetten dosya indirmez, seçtiğin dosyayı hiçbir sunucuya göndermez ve arka planda port taramaz; yalnız sen seçtiğinde çalışır. Seçtiğin dosyanın kim tarafından üretildiğini kanıtlayamaz — bu yüzden yalnız güvendiğin kaynaktan aldığın birleşik <code>0x0</code> imajını seç ve SHA-256 özetini karşılaştır. Yanlış bir ESP32 portunu seçersen yazma başlamadan önce ESP32-S3 ve 8 MiB flash kontrolü işlemi durdurur.</p><p>Resmî imzalı sürüm kartı, fiziksel Cardputer ADV kabul kaydı ve bağımsız yayın denetimi tamamlanmadan açılmaz. 0.2.0 geliştirme hattı Türkçe kabuk, microSD MP3/WAV, açık onaylı mikrofon kaydı, kullanıcı HTTPS MP3 radyo listesi, TRT Haber RSS başlıkları, BMI270 ve NEC IR kodunu içerir. Bluetooth derlemede kapalıdır; emülasyon yoktur; TRT canlı radyoları HLS/AAC kullandığı için PSRAM’sız MP3 yapısında çalınmaz.</p><p>Web Serial desteğin yoksa masaüstü <strong>OğuzDows Cep Cihazı Yükleyici</strong> veya <code>esptool</code> kullanılabilir. Tarayıcı yazma katmanı yerel olarak sunulan <a href="{route('web/esptool-js-0.7.1-LICENSE.txt')}">esptool-js 0.7.1 Apache-2.0 lisanslı</a> betiği kullanır; bu Espressif veya M5Stack onayı anlamına gelmez.</p></section>
'''
