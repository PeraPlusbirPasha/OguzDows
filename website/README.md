# OğuzDows tanıtım sitesi

Ücretsiz statik GitHub Pages sitesi. Native launcher/mobil tasarım laboratuvarı veya OS imajı değildir. Büyük ürün dosyalarını yeniden barındırmaz; yalnız doğrulanmış GitHub Release indirmelerine bağlanır. **2.1 indirmelerini hazırlamak, etkinleştirmek değildir:** yayın makbuzu yoksa tarihsel 2.0/ARM2 görünümü kalır.

- [Canlı adres](https://peraplusbirpasha.github.io/OguzDows/)
- [SEO, Google Search Console, ücretsiz tanıtım ve dal sınırları](../docs/WEB-VE-GORUNURLUK.md)

## Derle ve önizle

```sh
python3 website/build.py
python3 website/build.py --check
python3 website/serve.py --host 0.0.0.0 --port 4174
```

Önizleme: `http://127.0.0.1:4174/OguzDows/`. Tarayıcıdaki asset/link’ler origin-relative olduğundan paylaşımlı preview host’unda da çalışır; canonical/OG/sitemap üretim adresini kullanır. Önizleme sunucusu indekslenmez.

Giriş noktası/tarihsel geri dönüş: `build.py`; etkin 2.2 şablonu ve kabul doğrulayıcısı: `release22.py`; korunmuş 2.1 şablonu: `release21.py`. Cardputer yayın makbuzu/doğrulayıcısı: `cardputer.py`. Görünüm: `assets/site.css`. `assets/site.js` yalnız kopyalama/menü kolaylığı, `assets/atmosphere.js` isteğe bağlı yerel süsleme hareketidir; içerik, indirmeler ve tam boy ekran bağlantıları JS olmadan da çalışır. `site.json` canonical ve gerçek Search Console etiketi ayarını tutar; henüz Google sahiplik doğrulaması yapılmış değildir.

Geçerli 2.2 görünümünde üretilen **24 sabit dosya** `docs/` altına commit edilir: sekiz HTML sayfası, SEO dosyaları, yerel görünüm varlıkları ve Cardputer Web Serial modülü/lisansı. Cardputer için yayın makbuzu yoksa sayfa yine görünür ama imzalı firmware URL’si, yayın anahtarı ve seri-port yazma kontrolü üretmez. Tarihsel makbuz geri dönüşü 19 çıktıda kalır. `.nojekyll` ile paket yöneticisi/ücretli build gerekmeden sunulur. `docs/releases/v2.2-release.json` yalnız gerçekten yayımlanmış, aynı kaynaklı 26 dosya ve bağımsız kabul/indirme denetimi içerirse PC/Pi/Android indirmelerini etkinleştirir. Ayrı `docs/releases/cardputer-adv-release.json` ise yalnız fiziksel ADV kabulü, Ed25519 manifest imzası, bağımsız varlık hash denetimi ve Web Serial gözden geçirmesi tamamlanınca tarayıcı yazma akışını etkinleştirir. Eksik/bozuk/kısmi makbuzlar veya adaylar reddedilir; test fixture’ları hiçbir zaman üretim yayın makbuzu olarak yazılmaz. Başka rehber, tarihsel yayın veya native ürün dosyası oluşturucu tarafından yeniden yazılmaz.

## Test

```sh
.venv/bin/python -W error::ResourceWarning -m unittest discover -s tests -p 'test_website*.py' -v
# Önizleme açıkken; var olan mobile/preview test bağımlılıklarıyla:
node --test website/tests/browser.test.mjs
```

Pillow yalnız görsel testleri ve isteğe bağlı `make-social.py` yeniden üretimi içindir; site oluşturucusunun bağımlılığı değildir. Tarayıcı araçları test içindir, ziyaretçiye indirilmez. HTML/Chromium kontrol işi `contents:read` kullanır; release, etiket veya ürün derlemesine yazamaz. Yalnız `main` push’undaki ayrı `pages-source` işi, önceden onaylı `main:/docs` Pages kaynağını doğrulayabilir/gerekirse eşleştirebilir; PR veya çalışma dalına Pages ayarı yetkisi verilmez. Kaynak ayarının doğru olması canlı deployment doğrulaması yerine geçmez.

## Görsel köken

- `logo.svg`: mevcut `assets/oguzdows.svg` proje geometrisinin aynısı; ayrı, yeni marka/lisans iddiası yok.
- `oguzdows-akinci.jpg` (2.0) ve `oguzdows-akinci-v21.jpg` (2.1): özgün tipografik 1200×630 paylaşım kartları; OS ekranı veya AI görseli değil. DejaVu Sans sistem fontuyla rasterize edilir, font dosyası dağıtılmaz. `make-social.py --version 2.1` ayrı varlığı üretir; tarihsel kartı ezmez. Yalnız etkin 2.1 oluşturucusu yeni kartı `docs/web/oguzdows-akinci.jpg` olarak sunar.
- Hero arka planı: mevcut `docs/assets/bogaz-sabahi.jpg`, açıklanmış AI duvar kâğıdı.
- 2.1 telefon/Köprü: `docs/assets/oguzkopru-mobile-v21.webp`, aynı kaynaklı kabul edilmiş API35 native fixture’ından elde edilip incelenmiş gerçek UI; [kaynak/hash kaydı](../docs/evidence/nearby-native-ui.json). Fiziksel telefon, MediaProjection karesi veya tasarım maketi değildir. Tarihsel `docs/assets/oguzdows-mobile-v2.jpg` 2.0 görüntüsü olarak korunur.
- 2.1 PC/Köprü: `docs/assets/oguzkopru-desktop-v21.webp`, başarılı gerçek GTK/Xvfb işinin yedi sıralı annotation parçasından alınmış birebir WebP; dört çalışma zamanı dosyası yayımlanmış kaynakla hash eşittir. [Kaynak/hash ve kapsam](../docs/evidence/nearby-desktop-ui.json). Tam Xfce masaüstü veya fiziksel PC fotoğrafı diye sunulmaz. Hero’daki iki gerçek uygulama ekranına dokunmak tam dosyayı açar; PC/telefon çerçeveleri temsili CSS’tir.

## İstanbul detayları

`atmosphere.py` dekoratif HTML’i üretir. Sarı sarman yeni AI görselidir, gerçek hayvan videosu veya mevcut Van kedisi Rıfkı’nın değiştirilmiş ürün görseli değildir. Bakır çaydanlık ve bardak, projenin açıklanmış eski AI kaynaklarından hazırlanır. [Kaynaklar ve dönüşümler](artwork/README.md). `prepare-atmosphere.py` yalnız geliştirme sırasında Pillow ile saydam WebP’leri hazırlar; ziyaretçi tarafında model, matting, video, canvas veya render kütüphanesi yoktur.

- Kedi başı yalnız ince imleç varken ve görünürken sınırlı dönüşlerle takip eder. `requestAnimationFrame` hedefe varınca durur; sürekli boşta JS çizim döngüsü yoktur. Buhar ve çok hafif nefes CSS’tir.
- **1440 px ve üstünde** dekorlar yalnız 1220 px içerik alanının dışındaki boş kenarlara yerleşir. Daha dar/dokunmatik ekranda sayfa sonuna alınır; indirme düğmelerinin üstünde sabit katman olmaz. Görseller tıklamaları tutmaz.
- **Hareketi durdur/başlat** ve **gizle** kontrolleri klavyeyle kullanılabilir. `prefers-reduced-motion`, sekme gizlenmesi, sayfa yaşam döngüsü ve görünüm dışı duraklatma desteklenir. Dokunmatik ekranda sahte hover veya cihaz yönelim izni kullanılmaz.
- JS kapalıyken iki dekor da sabittir ve işlevsiz kontrol gösterilmez. Otomatik ses, kayıt, depolama, dış istek veya imleç verisi gönderimi yoktur; kapatma/ara verme sayfa yenilenince sıfırlanır.
- Yeni beş web çıktısı toplam **80 KB altındadır**. Çalışma zamanı kaynakları testlerde boyut/alpha ve Chromium’da gerçek hareket, durdurma, azaltılmış hareket, dokunma, yaşam döngüsü, görünüm dışı durma ve JS-kapalı akışlarıyla sınanır. Bunlar fiziksel GPU/pil performansı ölçümü değildir.

Üçüncü taraf font/CDN, reklam, analitik, gizli form, API/model çağrısı, çerez veya kayıt hesabı eklenmez. Hosting sağlayıcısının standart erişim günlükleri bu kapsama dahil değildir.
