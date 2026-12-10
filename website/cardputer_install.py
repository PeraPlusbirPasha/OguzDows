"""Embed the tested rc38 flasher into the real Cardputer page, never an iframe."""
import hashlib
import re
from pathlib import Path

def integrate(root, outputs):
    original=(root/'website/assets/rc38-installer.html').read_text(encoding='utf-8')
    page=outputs['cardputer/index.html'].decode('utf-8')
    # Keep the existing site's header, footer, navigation and atmosphere.
    sections=re.findall(r'<section class="card">.*?</section>',original,re.S)
    firmware=next(x for x in sections if 'id="fwmeta"' in x)
    install=next(x for x in sections if 'id="flashBtn"' in x)
    logs=next(x for x in sections if 'id="logBtn"' in x)
    firmware=firmware.replace('Gömülü yazılım (dosya seçmene gerek yok)','rc38 hazır · BIN seçmene gerek yok')
    install=install.replace('1) Otomatik yükle (M5Burner gibi)','Cardputer ADV’ye rc38 yükle').replace('Bağlan ve Otomatik Yükle','Portu seç ve rc38 yükle')
    details=''.join(re.findall(r'<details>.*?</details>',original,re.S))
    details='\n'.join(line.rstrip() for line in details.split('\n'))
    details=re.sub(r' style="[^"]*"','',details)
    blobs=''.join(re.findall(r'<script[^>]*type="application/octet-stream"[^>]*>.*?</script>',original,re.S))
    blobs+=''.join(re.findall(r'<script[^>]*type="text/plain"[^>]*>.*?</script>',original,re.S))
    app=re.findall(r'<script>(.*?)</script>',original,re.S)[-1]
    firmware=firmware.replace('href="#"','href="#rc38"')
    install=re.sub(r' style="[^"]*"','',install)
    guide=(root/'docs/cardputer/rc38/rehber.html').read_text(encoding='utf-8')
    guide=re.search(r'<main>(.*?)</main>',guide,re.S)[1]
    guide=re.sub(r'<nav>.*?</nav>','',guide,flags=re.S)
    guide=re.sub(r'<h1[^>]*>.*?</h1>','',guide,flags=re.S)
    guide=guide.replace('rc38 yükleyicisini aç','Portu seç ve rc38 yükle').replace('kur.html','/OguzDows/cardputer/#kurulum')
    install=install.replace('<section class="card">','<section class="card" id="kurulum" aria-label="Cardputer tek kurulum alanı">',1)
    technical='<details id="teknik"><summary>Teknik dosyalar, kaynak ve SHA-256</summary>'+firmware+'</details>'
    documentation='<details id="rehber"><summary>Kurulum, tuşlar ve sorun giderme rehberi</summary>'+guide+'</details>'
    logpanel='<details id="tani"><summary>Açılış logu ve tanılama</summary>'+logs+'</details>'
    warning='<aside class="callout warning"><strong>rc38 deneysel ön sürüm · Fiziksel cihaz testi yapılmadı.</strong><p>Tam flash/NVS silinir; Launcher/Bruce ve Wi-Fi ayarları kaybolur. SD silinmez. SHA-256 bütünlük kontrolüdür; imzalı kararlı yayın iddiası değildir.</p></aside>'
    install=install.replace('<ol>',warning+'<ol>',1)
    install=install.rsplit('</section>',1)[0]+documentation+technical+logpanel+'<details><summary>Üçüncü taraf lisansları</summary>'+details+'</details></section>'
    body='<section class="page-intro cep-hero wrap" id="rc38"><p class="eyebrow">OĞUZDOWS CEP · CARDPUTER ADV</p><h1>Tek alan.<br><em>Hazır rc38 kurulumu.</em></h1><p class="lead">Açık tema, 20 Türk radyosu, RSS haberleri, hesap makinesi, notlar ve oyunlar. Dosya seçmeden aşağıdaki tek kurulum alanından yükle.</p><div class="cep-specs"><span>ESP32-S3 · 8 MiB</span><span>240×135 piksel</span><span>microSD · MP3/WAV</span><span>Wi-Fi · RSS · HLS</span></div><figure class="cep-shot"><img src="/OguzDows/cardputer/rc38/arayuz.png" alt="rc38 açık tema ana ekran: MEDYA, RADYO, HABER, ARAÇLAR, OYUN ve AYARLAR karoları" width="720" height="405" loading="lazy" decoding="async"><figcaption>rc38 ana ekran · açık tema · MP3 Dur, radyo ve haber bağlantı düzeltmeleri</figcaption></figure></section><div class="wrap rc38-grid">'+install+'</div>'+blobs
    page=re.sub(r'<main id="icerik">.*?</main>',lambda m:'<main id="icerik">'+body+'</main>',page,flags=re.S)
    page=re.sub(r'<script type="module" src="[^"]*(?:cardputer-installer|cep-local-flasher)\.js[^\"]*"></script>','',page)
    page=re.sub(r'<script[^>]*id="cardputer[^>]*>.*?</script>','',page,flags=re.S)
    # Version query: a browser that cached the previous flasher must not keep
    # running it after the embedded image changes.
    app_version=hashlib.sha256(app.encode('utf-8')).hexdigest()[:12]
    page=page.replace('</head>','<link rel="stylesheet" href="/OguzDows/web/rc38-integrated.css"><script src="/OguzDows/web/rc38-integrated.js?v='+app_version+'" defer></script></head>')
    page=page.replace("script-src &#x27;self&#x27;", "script-src &#x27;self&#x27; blob:")
    page=page.replace("object-src &#x27;none&#x27;", "worker-src blob:; object-src &#x27;none&#x27;")
    outputs['cardputer/index.html']=page.encode('utf-8')
    outputs['web/rc38-integrated.js']=app.encode('utf-8')
    outputs['web/rc38-integrated.css']='''/* rc38 integrated controls; existing site palette retained. */
.cep-hero{position:relative;margin-top:28px;padding:30px 30px 26px;background:#16202a;border:1px solid #5c6b57;border-radius:26px;box-shadow:0 24px 60px #0a0f1422;overflow:hidden}.cep-hero::before{content:"";position:absolute;inset:0 0 auto;height:3px;background:linear-gradient(90deg,#e8a93a,#6e7a72 45%,transparent)}.cep-hero .eyebrow{color:#e8a93a}.cep-hero h1{color:#f2f0e6}.cep-hero h1 em{color:#e8a93a}.cep-hero .lead{color:#c3ccc4;max-width:62ch}.cep-specs{display:flex;flex-wrap:wrap;gap:8px;margin-top:18px}.cep-specs span{border:1px solid #5c6b57;border-radius:999px;padding:6px 12px;background:#0e1620;color:#e8a93a;font-size:.8rem;letter-spacing:.02em}.cep-shot{max-width:744px;margin:22px auto 0;padding:12px;background:linear-gradient(155deg,#6e7a72,#3d4a42 55%,#2b3630);border:1px solid #93a0a8;border-radius:20px;box-shadow:0 18px 40px #00000055}.cep-shot img{display:block;width:100%;max-width:720px;height:auto;margin:0 auto;image-rendering:pixelated;border:1px solid #0a0f14;border-radius:10px;background:#1b2530}.cep-shot figcaption{margin-top:10px;color:#c3ccc4;font-size:.92rem}.rc38-grid{max-width:1000px;display:grid;grid-template-columns:1fr;gap:28px;align-items:start}.rc38-grid .card,.rc38-bottom .card{border:1px solid #d9dcd3;border-radius:24px;padding:32px;background:#fffefb;margin-bottom:24px;min-width:0}.rc38-grid .card:first-child{background:#edf1e6}.rc38-grid h2,.rc38-bottom h2{font-size:1.8rem;line-height:1.2;margin-bottom:24px}.rc38-grid ol{padding-left:24px;line-height:1.8}.rc38-grid .row,.rc38-bottom .row{display:flex;gap:12px;flex-wrap:wrap;margin:20px 0}.rc38-grid button,.rc38-bottom button,.rc38-grid .btn{display:inline-block;border:0;border-radius:32px;padding:16px 24px;background:#b62e49;color:#fff;font:700 15px/1.4 system-ui;cursor:pointer;text-decoration:none}.rc38-grid button:disabled,.rc38-bottom button:disabled{opacity:.45;cursor:not-allowed}.rc38-grid .secondary,.rc38-bottom .secondary{background:#e3eae4;color:#225e59}.rc38-grid input[type=checkbox]{width:22px;height:22px;vertical-align:middle;accent-color:#a52642}.rc38-grid label{line-height:1.7}.rc38-grid .meta{overflow-wrap:anywhere;line-height:1.8;font-size:.88rem}#status{padding:18px;border-left:3px solid #28736d;background:#e6efea;overflow-wrap:anywhere}#status.error{color:#8f1831}#log{background:#173940;color:#e0f2ec;padding:22px;border-radius:18px;min-height:150px;max-height:360px;overflow:auto;white-space:pre-wrap;overflow-wrap:anywhere}.rc38-bottom{padding-top:24px;padding-bottom:64px}.rc38-bottom details{margin:20px 0}.rc38-bottom details pre{max-height:240px;overflow:auto;white-space:pre-wrap;overflow-wrap:anywhere}progress{width:85%}@media(max-width:800px){.rc38-grid{grid-template-columns:1fr}.rc38-grid .card,.rc38-bottom .card{padding:22px}.rc38-grid h2,.rc38-bottom h2{font-size:1.5rem}.cep-hero{padding:22px 18px}.cep-shot{padding:8px;border-radius:16px}.cep-shot img{border-radius:8px}}
'''.encode()
    # Every device selector and download entry shares this single install target.
    target='/OguzDows/cardputer/#kurulum'
    chooser='<nav class="wrap actions" aria-label="Cihaza göre indirme"><a class="button secondary" href="/OguzDows/pc/">PC</a><a class="button secondary" href="/OguzDows/raspberry-pi/">Raspberry Pi</a><a class="button secondary" href="/OguzDows/telefon/">Telefon</a><a class="button secondary" href="'+target+'">Cardputer ADV</a></nav>'
    product='<article class="download-card" data-cardputer-download><div class="download-card-top"><p class="eyebrow">CEP · CARDPUTER ADV</p><h2>OğuzDows Cep rc38</h2></div><p>20 Türk radyosu, hesap makinesi, notlar ve oyunlar. ESP32-S3 / 8 MiB ADV için deneysel firmware; PC ISO’su değildir.</p><p>Fiziksel cihaz testi yok. Tam flash/NVS silinir. Kurulum, rehber ve teknik dosyalar tek alandadır.</p><a class="button primary" href="'+target+'">Cardputer indir / kur</a></article>'
    for name,value in list(outputs.items()):
        if not name.endswith('index.html'):continue
        html=value.decode('utf-8')
        html=html.replace('href="/OguzDows/cardputer/"','href="'+target+'"')
        html=re.sub(r'(href="/OguzDows/cardputer/#kurulum"[^>]*>)Cep</a>',r'\1Cardputer</a>',html)
        if name=='indir/index.html':
            html=re.sub(r'<section class="section cardputer-release-link">.*?</section>','',html,flags=re.S)
            html=html.replace('</div><section class="section prose">',product+'</div><section class="section prose">',1)
        if name!='cardputer/index.html':
            html=html.replace('<main id="icerik">','<main id="icerik">'+chooser,1)
            html=re.sub(r'(<a href="/OguzDows/indir/" class="button primary">.*?</a>)',lambda m:m[1]+'<a class="button secondary" href="'+target+'">Cardputer indir / kur</a>',html)
        outputs[name]=html.encode('utf-8')
    # Old standalone URL is now only a compatibility redirect, not a second flasher.
    outputs['cardputer/rc29/kur.html']=outputs['cardputer/rc38/kur.html']=b"<!doctype html><html lang=\"tr\"><meta charset=\"utf-8\"><meta http-equiv=\"refresh\" content=\"0;url=/OguzDows/cardputer/#kurulum\"><title>Cardputer tek kurulum alani</title><link rel=\"canonical\" href=\"https://peraplusbirpasha.github.io/OguzDows/cardputer/\"><p>Kurulum tek adreste: <a href=\"/OguzDows/cardputer/#kurulum\">Cardputer kurulumu</a></p></html>"
    return outputs
