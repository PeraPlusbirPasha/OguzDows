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
ASSETS = ('cardputer-installer.js', 'esptool-js-0.7.1.js', 'esptool-js-0.7.1-LICENSE.txt')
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


def page(route, link, icon, callout, release, repository):
    """Render the server-first Cardputer page; controls remain inert without a receipt."""
    status = ('İmzalı, fiziksel kabulden geçmiş bir yayın bu sayfada doğrulama/yazma akışını açar.' if release
              else 'Henüz imzalı yayın ve fiziksel Cardputer ADV kabulü yok. Bu nedenle indirme, port seçimi ve yazma düğmeleri kapalıdır.')
    version = ('<p class="release-note">Yayın <code>' + escape(release['version']) + '</code> · kaynak <code>'
               + escape(release['source_revision'][:7]) + '</code> · '
               + link(release['release_url'], 'yayın kaydı ↗') + '</p>') if release else ''
    recovery = (link(release['recovery_url'], 'Kurtarma belgesini aç ↗', 'text-link') if release
                else link(repository + '/blob/main/docs/CARDPUTER-ADV.md', 'Geliştirme ve güvenlik durumunu oku ↗', 'text-link'))
    return f'''
<section class="page-intro wrap cardputer-intro"><p class="eyebrow">OĞUZDOWS CEP · M5STACK CARDPUTER ADV</p><h1>Cep cihazını<br><em>tarayıcıdan doğrula.</em></h1><p class="lead">Uygun Chromium tarayıcısında Web Serial ile yazma hazırlığı. Site yalnız imzalı manifesti ve firmware özetlerini doğruladıktan sonra, senin seçtiğin seri porta yazabilir.</p></section>
<section class="wrap"><aside class="callout {'note' if release else 'warning'}"><strong>{'Yayın akışı hazır.' if release else 'Firmware yayınlanmadı.'}</strong><p>{status}</p></aside>{version}</section>
<section class="wrap cardputer-layout" data-cardputer-installer>
  <article class="installer-panel"><div class="installer-panel-heading"><span class="feature-icon">{icon('shield')}</span><div><p class="eyebrow">GÜVENLİK KAPISI</p><h2>İmza → özet → senin onayın</h2></div></div>
    <ol class="installer-steps"><li><strong>Yayını doğrula.</strong> Ham manifestin bitişik Ed25519 imzası, sayfaya sabitlenmiş yayın anahtarıyla kontrol edilir.</li><li><strong>Firmware’i doğrula.</strong> Her kesim boyut ve SHA-256 ile kontrol edilir; 8 MiB Cardputer ADV flash alanı dışına veya üst üste yazılamaz.</li><li><strong>Portu sen seç.</strong> Tarayıcı, seri port seçicisini yalnız düğmeye bastığında açar. Site arka planda port aramaz veya açmaz.</li><li><strong>Yazmayı sen başlat.</strong> Son açık onaydan sonra yalnız ESP32-S3 doğrulanır; yazma sonrası cihazdan geri okunan SHA-256 tekrar karşılaştırılır.</li></ol>
    <p class="small">Chrome/Edge masaüstü ve Web Serial gereken tarayıcılardır. Firefox/Safari desteklemez. USB veri kablosu kullan; yanlış ESP32 porta yazmak o cihazdaki firmware’i silebilir.</p>
    <p>{recovery}</p>
  </article>
  <aside class="installer-panel installer-console" aria-label="Cardputer tarayıcı yükleyicisi">
    <div class="installer-panel-heading"><span class="feature-icon">{icon('tools')}</span><div><p class="eyebrow">WEB SERIAL · KULLANICI EYLEMİYLE</p><h2>Kurulum durumu</h2></div></div>
    <p class="installer-status" data-installer-status aria-live="polite">{status}</p>
    <progress data-installer-progress value="0" max="100" hidden>0%</progress>
    <div class="actions"><button type="button" class="button primary" data-verify-release {'disabled' if not release else ''}>1 · Yayını doğrula</button><button type="button" class="button secondary" data-select-port disabled>2 · Cardputer portunu seç</button></div>
    <label class="installer-confirm"><input type="checkbox" data-flash-confirm disabled> <span>Doğru cihazı seçtiğimi, yazmanın mevcut firmware’i değiştireceğini ve işlem sırasında kabloyu çıkarmayacağımı anlıyorum.</span></label>
    <button type="button" class="button danger" data-flash disabled>3 · Doğrulanmış firmware’i yaz</button>
    <details class="installer-log"><summary>Teknik günlüğü göster</summary><pre data-installer-log aria-live="polite"></pre></details>
    <p class="small">Kayıt, analiz, çerez, arka plan port taraması veya üçüncü taraf CDN yoktur. Flash işlemi tarayıcıda gerçekleşir; OğuzDows sitesi seri verini almaz.</p>
  </aside>
</section>
<section class="section wrap prose"><h2>Bu sayfa neyi yapmaz?</h2><p>Cardputer ADV için yayınlanmamış aday firmware’i indirmez/yazmaz; hangi portun doğru olduğunu tahmin etmez; yönetici izni, sürücü yükleme veya cihaz kurtarma sözü vermez.</p><p>Kaynak ağacındaki 0.2.0 geliştirme hattı Türkçe kabuk, microSD MP3/WAV, açık onaylı mikrofon kaydı, kullanıcı HTTPS MP3 radyo listesi, TRT Haber RSS başlıkları, BMI270 ve NEC IR kodunu içerir; ancak fiziksel Cardputer ADV kabul kaydı ve bağımsız imzalı yayın denetimi tamamlanmadan hiçbiri cihazda doğrulandı diye sunulmaz. Bluetooth derlemede kapalıdır; emülasyon yoktur; TRT canlı radyoları HLS/AAC kullandığı için PSRAM’sız MP3 yapısında çalınmaz.</p><p>Masaüstü yükleyici yolu korunur. Tarayıcı Web Serial desteğin yoksa veya güvenilir seri izinlerin hazır değilse, yayınla birlikte verilen aynı imzalı manifesti kullanan masaüstü akışını tercih et. Eski bilgisayar/Pi ISO’ları ve Android launcher bu Cardputer firmware’inin yerine geçmez.</p><p>Tarayıcı yazma katmanı, yerel olarak sunulan <a href="{route('web/esptool-js-0.7.1-LICENSE.txt')}">esptool-js 0.7.1 Apache-2.0 lisans metnini</a> kullanır. Bu, Espressif veya M5Stack tarafından onaylandığı anlamına gelmez.</p></section>
'''
