# OğuzDows Cep · M5Stack Cardputer ADV teknik ve güvenlik rehberi

> **Durum: yayın öncesi kaynak iskeleti.** Bu belge Cardputer ADV için indirilebilir bir firmware, fiziksel cihaz kabulü veya radyo/haber yayını bulunduğunu söylemez. Güncel PC/Pi/Android v2.2 yayınından ayrıdır; onun ISO/APK dosyaları Cardputer'a yazılamaz.

## Amaç ve sınır

OğuzDows Cep, ESP32-S3 üzerinde çalışan küçük, klavye öncelikli ve kişiselleştirilebilir retro kabuktur. Debian/Xfce görüntüsünü ESP32'ye taşımaya çalışmaz. İlk hedef M5Stack Cardputer ADV'dir. Başka ESP32 el cihazı “uyumlu” değildir; her biri kendi kart profili, elektriksel kontrolü ve kabul kaydı olmadan desteklenmiş sayılmaz.

İlk kaynak ağacı ESP-IDF 5.4.2 ve LVGL entegrim noktaları için ayrılmıştır. Yerel kabuk artık seçilebilir ana ekran sayfaları, iki tema için NVS tercihi ve TCA8418 için dar bir gezinme adaptörü içerir; ancak donanım bağlı olmadığı için ekran sürme, tuş eşleme, SD okuma, Wi-Fi bağlantısı, Bluetooth oturumu, ses çıkışı/girişi, pil ölçümü ve geri dönüş davranışı **fiziksel olarak doğrulanmamıştır**. Başlangıç firmware'i medya, ağ, kayıt, emülasyon veya Bluetooth oturumu başlatmaz.

## Kart referans profili

| Parça | Referans | Durum |
| --- | --- | --- |
| SoC / flash | ESP32-S3FN8, 8 MiB flash, PSRAM yok | M5Stack ADV kaynak tanımı; fiziksel doğrulama bekliyor |
| LCD | ST7789V2; fiziksel 135×240, kabuk 240×135; ofset 52/40; SCLK 36, MOSI 35, DC 34, CS 37, RST 33, BL 38 | Ekran yönü/ofset sürücüsü kabulü bekliyor |
| Klavye | TCA8418, I²C `0x34`, kesme GPIO 11 | Matris/eşleme kabulü bekliyor |
| İç I²C | SDA 8, SCL 9, ESP-IDF I²C host 1 | Codec/klavye birlikte test edilecek |
| Ses | ES8311; BCLK 41, WS 43, hoparlör 42, mikrofon 46 | Hoparlör/mikrofon/format kabulü bekliyor |
| SD | MISO 39, MOSI 14, SCLK 40, CS 12 | Dosya sistemi/çıkarma dayanımı bekliyor |

Kaynak provenance: M5Stack'in `M5Cardputer-UserDemo` içindeki CardputerADV dalı ile M5GFX ve M5Unified kart tanımları. Bu bilgi donanım referansıdır; üçüncü taraf firmware kodu projeye kopyalanmamıştır.

## Yol haritası

1. **Güvenli bring-up:** NVS, kart profili, seri günlük, klavye kesmesi, kontrollü arka ışık, LCD/LVGL ve bellek ölçümü.
2. **Yerel kabuk:** Türkçe retro ana ekran, tema/duvar kâğıdı/ayar tercihlerinin NVS'de saklanması, saat ve pil durumunun gerçek ölçümle gösterilmesi.
3. **Medya:** SD'den kullanıcının kendi müziği, sonra fiziksel kabulden geçen dar codec seti; ES8311 kayıt yolu ve yalnız açık eylemle ses notu.
4. **Ağ:** kullanıcı başlatmalı Wi‑Fi provizyonu; TLS kaynaklı RSS/Atom başlıkları ve yayıncı kaynaklı radyo katalog girişleri.
5. **Oyun:** yalnız CHIP-8/homebrew başlangıç profili; ROM/BIOS dağıtımı yok. Kullanıcı içerikleri SD'de kalır.
6. **Sonra:** küresel katalog, OTA/geri dönüş, Bluetooth özellikleri, ölçülmüş güç/bellek sınırları.

Bluetooth ses, evrensel ses codec desteği, konuşma tanıma, her radyo istasyonu veya ticari konsol emülasyonu için söz verilmez.

## Mevcut yerel kabuk ve tuşlar

Aday kaynak, yalnız yerel ve güvenli bir başlangıç kabuğu sunar: **Medya, Radyo, Haber, Ayar ve Oyun** bölümleri arasında gezinir; Gece/Açık tema tercihini NVS'de saklar. Bu bölümlerin medya/ağ/emülasyon işlevleri henüz açılmaz; ekrandaki metinler bekleyen kabul durumunu gösterir.

TCA8418 için kodlanan ilk beklenen gezinme katmanı, M5Stack ADV kullanıcı demosundaki 7×8 matris ve yazılı tuş konumlarından türetilmiştir: `Fn`+`,` sol, `Fn`+`;` yukarı, `Fn`+`.` aşağı, `Fn`+`/` sağ, `Enter` aç ve `Fn` + sol üst köşe tuşu geri. Bu eşleme **fiziksel klavye kabulü yapılana kadar sözleşme değildir**; yanlış/eşleşmeyen davranışta yayın kapısı açılmaz. Yazı girişi, kısayollar ve tuş tekrar davranışı sonraki fiziksel kabul işidir.

## Türkiye öncelikli katalog ilkeleri

`cardputer/catalog/radios.tr.json` ve `news.tr.json` küçük bir Türkiye öncelikli **aday** başlangıç seti taşır. TRT Dinle'ın resmi kanal sayfaları ve TRT Haber'in resmi “Sitene Ekle” sayfası kaynak provenance'i için kaydedilmiştir. Bunlar doğrudan cihazda çalıştığı onaylanmış yayınlar değildir: radyo girdilerinde akış URL'si/codec `null`, haber girdisinde de cihaz TLS/ayrıştırıcı kabulü beklenir. Firmware bu `pending_*` durumlarını oynatılabilir istasyon ya da otomatik ağ kaynağı olarak sunmaz.

Bir girişin `ready` olması için aşağıdakilerin tamamı gerekir:

- yayıncının kendi sitesi veya yazılı izni ile kaynak URL,
- UTC son kontrol zamanı ve kontrol eden sürüm,
- cihazda test edilmiş MIME/codec/bitrate sınırı,
- erişim/marka/lisans koşullarının özeti,
- kullanıcı raporu ve çıkarma yolu.

Katalog bir dizin iddiası değildir. Akış bozulursa, yayıncı izin vermezse veya cihaz çözemiyorsa giriş kaldırılır ya da görünmez yapılır. Uygulama kullanıcı favorilerini yerelde tutar; bunları katalogla veya üçüncü tarafla kendiliğinden paylaşmaz.

## Firmware yayın, Web Serial ve masaüstü yükleyici sözleşmesi

Yayınlayıcı bir `firmware-manifest.json` ile firmware kesim adlarını, flash ofsetlerini, bayt boyutlarını, SHA-256 değerlerini, kaynak commit'ini, hedefi ve HTTPS kurtarma belgesini duyurur. Bu ham JSON baytlarının yanına `firmware-manifest.json.sig` olarak Ed25519 imzası konur. Masaüstü paketi yalnız root-owned `/usr/share/oguzdows/keys/cardputer-release-ed25519.pub` yayın anahtarını kullanır; kullanıcı seçtiği anahtarı veya “imzayı atla” seçeneğini veremez. Şema `cardputer/firmware-manifest.schema.json` yolundadır. Geliştirme/deneme manifesti “yayınlandı” sayılmaz.

OğuzDows sitesindeki **Cep / Cardputer** sayfası, uygun Chromium/Edge masaüstü tarayıcısında Web Serial ile yazma altyapısını taşır. Yalnız gerçek bir yayın için `docs/releases/cardputer-adv-release.json` makbuzu tümüyle doğrulanırsa açılır: sabitlenmiş Ed25519 JWK, ham manifestin imzası, yayın varlıklarının bağımsız hash denetimi ve Cardputer ADV üzerinde USB seri/ekran/klavye/Web Serial/kurtarma kabulü zorunludur. Tarayıcı manifesti ve firmware SHA-256 değerlerini doğrular; kullanıcı port seçicisini kendisi açar, son açık onayı verir, ESP32-S3/8 MiB kontrolü geçer ve yazma sonrası kesimler cihazdan geri okunarak tekrar hash'lenir. Sayfa port taramaz/açmaz, telemetri göndermez ve aday URL'si kabul etmez. `cardputer/web-release-receipt.schema.json`, site yayın makbuzunun dar sözleşmesidir.

Henüz yayın anahtarı, imzalı firmware paketi veya fiziksel Cardputer ADV kabul makbuzu yoktur. Bu nedenle site Web Serial düğmelerini kapalı tutar ve masaüstü yükleyici tasarımı gereği bütün adayları **reddeder**. Tarayıcı akışının açılması, imzalı bir GitHub Release ve bağımsız yayın denetiminden sonra; masaüstü anahtarının paketlenmesi ise ayrı bir OğuzDows masaüstü güncellemesiyle olur.

Masaüstündeki **OğuzDows Cep Cihazı Yükleyici**:

- firmware indirmez; kullanıcının seçtiği yerel manifestin Ed25519 imzasını ve aynı klasördeki kesimleri SHA-256 ile denetler,
- yalnız `m5stack-cardputer-adv`, `esp32s3` ve 8 MiB flash sözleşmesini kabul eder,
- yalnız `/dev/serial/by-id/*`, `/dev/ttyACM*`, `/dev/ttyUSB*` karakter aygıtlarını seçtirir,
- kabuk komutu üretmez; `esptool.py --chip esp32s3 … write_flash --verify` argv dizisini normal kullanıcı olarak çalıştırır,
- ham disk yazıcısını ve Polkit/root ayrıcalığını kullanmaz,
- işlemi iptal edebilir; iptal edilmiş yazma geçerli firmware değildir ve kurtarma gerektirir.

Araç, USB aygıtının gerçekten Cardputer ADV olduğuna dair fiziksel model kimliği çıkaramaz. `esptool.py` ESP32-S3 hedefini kontrol eder; kullanıcı seri port seçimini kablo/cihaz etiketiyle dikkatle yapar.

### Kurtarma

1. Yükleme başarısızsa kabloyu ve aracın günlüğünü koru; yanlış port seçtiğinden şüpheleniyorsan başka hiçbir porta tekrar yazma.
2. Cardputer ADV'yi üreticinin güncel bootloader yönergesiyle indirme moduna al.
3. Aynı yayın sürümünün doğrulanmış manifestini yeniden seç; kesim SHA-256 değerlerini yükleyicide tekrar doğrula.
4. Manifestte verilen HTTPS kurtarma belgesindeki komutu, yalnız doğru `/dev/serial/by-id/...` yolu ile uygula.
5. Çözülmezse GitHub hata kaydına firmware sürümünü, kart revizyonunu ve kişisel bilgi/seri numarası içermeyen günlüğü ekle.

## Geliştirici derlemesi

```sh
git submodule update --init --recursive cardputer/components/lvgl
cd cardputer
. "$IDF_PATH/export.sh"
idf.py set-target esp32s3
idf.py build
# Çıktı idf.py tarafından build/oguzdows-cep-cardputer-adv.bin olarak oluşur.
idf.py merge-bin -f raw -o oguzdows-cep-cardputer-adv.bin
```

Bu komut bir yayın üretmez. Bir kesimin yayın manifestine konması için tekrar üretilebilir derleme, SHA-256 kaydı ve fiziksel kabul gerekir.

## Yasal içerik

Firmware hiçbir telifli oyun ROM'u, BIOS dosyası, ticari müzik, haber tam metni veya yayıncı markası içermez. Emülatör yalnız homebrew, public-domain veya kullanıcının hukuken edinip SD karta koyduğu içerik içindir. Kullanıcı içeriklerinin hukuka uygunluğundan kullanıcı sorumludur; proje korsan içerik indirme/dağıtma hizmeti sağlamaz.
