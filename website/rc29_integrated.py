"""Embed the tested rc29 flasher into the real Cardputer page, never an iframe."""
import re
from pathlib import Path

def integrate(root, outputs):
    original=(root/'docs/cardputer/rc29/kur.html').read_text(encoding='utf-8')
    page=outputs['cardputer/index.html'].decode('utf-8')
    # Keep the existing site's header, footer, navigation and atmosphere.
    sections=re.findall(r'<section class="card">.*?</section>',original,re.S)
    firmware=next(x for x in sections if 'id="fwmeta"' in x)
    install=next(x for x in sections if 'id="flashBtn"' in x)
    logs=next(x for x in sections if 'id="logBtn"' in x)
    firmware=firmware.replace('Gömülü yazılım (dosya seçmene gerek yok)','rc29 hazır · BIN seçmene gerek yok')
    install=install.replace('1) Otomatik yükle (M5Burner gibi)','Cardputer ADV’ye rc29 yükle').replace('Bağlan ve Otomatik Yükle','Portu seç ve rc29 yükle')
    details=''.join(re.findall(r'<details>.*?</details>',original,re.S))
    details='\n'.join(line.rstrip() for line in details.split('\n'))
    details=re.sub(r' style="[^"]*"','',details)
    blobs=''.join(re.findall(r'<script[^>]*type="application/octet-stream"[^>]*>.*?</script>',original,re.S))
    blobs+=''.join(re.findall(r'<script[^>]*type="text/plain"[^>]*>.*?</script>',original,re.S))
    app=re.findall(r'<script>(.*?)</script>',original,re.S)[-1]
    firmware=firmware.replace('href="#"','href="#rc29"')
    install=re.sub(r' style="[^"]*"','',install)
    body='''<section class="page-intro wrap" id="rc29"><p class="eyebrow">OĞUZDOWS CEP · RC29</p><h1>Cardputer ADV’ni<br><em>buradan yükle.</em></h1><p class="lead">20 Türk radyosu, düzeltilen MP3 stack yolu. Firmware bu sayfada hazır; BIN indirme veya dosya seçme adımı yok.</p><aside class="callout warning"><strong>Deneysel ön sürüm · Fiziksel cihaz testi yapılmadı.</strong><p>Tam flash/NVS silinir; eski Launcher/Bruce ve Wi-Fi ayarları kaybolur. SD kart silinmez. SHA-256 bütünlük kontrolüdür; Ed25519 imzalı kararlı yayın iddiası yoktur.</p></aside><p><a class="button secondary" href="/OguzDows/cardputer/rc29/rehber.html">Kurulum ve bütün tuşlar</a> <a class="text-link" href="https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/cardputer-v0.2.0-rc29">GitHub Release ↗</a></p></section><div class="wrap rc29-grid">'''+install+firmware+'</div><div class="wrap rc29-bottom">'+logs+'''<aside class="callout note"><strong>G0 kurtarma</strong><p>Otomatik bağlantı başarısızsa cihazı kapat; G0 basılıyken USB veri kablosunu tak, port görünce bırak ve tekrar dene. Diğer seri-port araçlarını kapat.</p></aside><section class="card"><h2>Fn’siz tuşlar</h2><p><code>;</code> yukarı · <code>.</code> aşağı · <code>,</code> sol · <code>/</code> sağ · Enter seç · sol üst ters tırnak geri.</p><p>Radyo: sol/sağ istasyon, yukarı/aşağı ses; Enter liste, geri durdur. Not: Ctrl+S kaydet, Ctrl+Q çık. Hesap makinesi: Enter veya = hesapla. Fn/Bluetooth kapalı.</p><p>Yalnız seçtiğin radyo açılır. Saat gerekirse bir kez eşitlenir. Yayıncı kaynaklı kesinti, gecikme veya reset olmaması garanti edilmez.</p></section>'''+details+'</div>'+blobs
    page=re.sub(r'<main id="icerik">.*?</main>',lambda m:'<main id="icerik">'+body+'</main>',page,flags=re.S)
    page=re.sub(r'<script type="module" src="[^"]*(?:cardputer-installer|cep-local-flasher)\.js[^\"]*"></script>','',page)
    page=re.sub(r'<script[^>]*id="cardputer[^>]*>.*?</script>','',page,flags=re.S)
    page=page.replace('</head>','<link rel="stylesheet" href="/OguzDows/web/rc29-integrated.css"><script src="/OguzDows/web/rc29-integrated.js" defer></script></head>')
    page=page.replace("script-src &#x27;self&#x27;", "script-src &#x27;self&#x27; blob:")
    page=page.replace("object-src &#x27;none&#x27;", "worker-src blob:; object-src &#x27;none&#x27;")
    outputs['cardputer/index.html']=page.encode('utf-8')
    outputs['web/rc29-integrated.js']=app.encode('utf-8')
    outputs['web/rc29-integrated.css']='''/* rc29 integrated controls; existing site palette retained. */
.rc29-grid{display:grid;grid-template-columns:1.2fr 1fr;gap:28px;align-items:start}.rc29-grid .card,.rc29-bottom .card{border:1px solid #d9dcd3;border-radius:24px;padding:32px;background:#fffefb;margin-bottom:24px;min-width:0}.rc29-grid .card:first-child{background:#edf1e6}.rc29-grid h2,.rc29-bottom h2{font-size:1.8rem;line-height:1.2;margin-bottom:24px}.rc29-grid ol{padding-left:24px;line-height:1.8}.rc29-grid .row,.rc29-bottom .row{display:flex;gap:12px;flex-wrap:wrap;margin:20px 0}.rc29-grid button,.rc29-bottom button,.rc29-grid .btn{display:inline-block;border:0;border-radius:32px;padding:16px 24px;background:#b62e49;color:#fff;font:700 15px/1.4 system-ui;cursor:pointer;text-decoration:none}.rc29-grid button:disabled,.rc29-bottom button:disabled{opacity:.45;cursor:not-allowed}.rc29-grid .secondary,.rc29-bottom .secondary{background:#e3eae4;color:#225e59}.rc29-grid input[type=checkbox]{width:22px;height:22px;vertical-align:middle;accent-color:#a52642}.rc29-grid label{line-height:1.7}.rc29-grid .meta{overflow-wrap:anywhere;line-height:1.8;font-size:.88rem}#status{padding:18px;border-left:3px solid #28736d;background:#e6efea;overflow-wrap:anywhere}#status.error{color:#8f1831}#log{background:#173940;color:#e0f2ec;padding:22px;border-radius:18px;min-height:150px;max-height:360px;overflow:auto;white-space:pre-wrap;overflow-wrap:anywhere}.rc29-bottom{padding-top:24px;padding-bottom:64px}.rc29-bottom details{margin:20px 0}.rc29-bottom details pre{max-height:240px;overflow:auto;white-space:pre-wrap;overflow-wrap:anywhere}progress{width:85%}@media(max-width:800px){.rc29-grid{grid-template-columns:1fr}.rc29-grid .card,.rc29-bottom .card{padding:22px}.rc29-grid h2,.rc29-bottom h2{font-size:1.5rem}}
'''.encode()
    return outputs
