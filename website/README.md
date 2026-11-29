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

Giriş noktası/tarihsel şablon: `build.py`; tam 2.1 şablonu ve kabul doğrulayıcısı: `release21.py`. Görünüm: `assets/site.css`. JS yalnız kopyalama/menü kolaylığıdır; site JS olmadan da çalışır. `site.json` canonical ve gerçek Search Console etiketi ayarını tutar; henüz Google sahiplik doğrulaması yapılmış değildir.

Üretilen 15 sabit dosya `docs/` altına commit edilir. `.nojekyll` ile paket yöneticisi/ücretli build gerekmeden sunulur. `docs/releases/v2.1-release.json` **yalnız gerçekten yayımlanmış, aynı kaynaklı 26 dosya, beş başarılı kaynak koşusu, 27 native +20 JVM, gerçek yakın-cihaz/arka plan kabulü, ayrı contents:read tam indirme/dört imaj denetimi ve yayın öncesi/sonrası canlı metaveri eşleşmesi** içerirse 2.1’i etkinleştirir. Eksik/bozuk/kısmi veya eski imaj/APK baytını yeniden adlandıran makbuz reddedilir; yoksa sabit tarihsel 2.0 + ARM2 makbuzları kullanılır. Test fixture’ları hiçbir zaman üretim yayın makbuzu olarak yazılmaz. Başka rehber, tarihsel yayın veya native ürün dosyası oluşturucu tarafından yeniden yazılmaz.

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

Üçüncü taraf font/CDN, reklam, analitik, gizli form, API/model çağrısı, çerez veya kayıt hesabı eklenmez. Hosting sağlayıcısının standart erişim günlükleri bu kapsama dahil değildir.
