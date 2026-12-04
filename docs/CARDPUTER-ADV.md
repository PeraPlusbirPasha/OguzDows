# OğuzDows Cep · M5Stack Cardputer ADV teknik ve güvenlik rehberi

> **Durum: Cardputer ADV 0.1.0 genel yayın hazırlık sözleşmesi.** Firmware hedefi `cardputer-v0.1.0` ve kaynak commit’i `b316e93242f93e84830bf4ea6959dfabc4838ff4`’tür. GitHub Release ve Web Serial etkinliği, aşağıdaki imzalı tekrar-derleme ile bağımsız indirme denetimi tamamlanınca açılır. Bu hedef yalnız M5Stack Cardputer ADV / ESP32-S3 / 8 MiB flash içindir; PC/Pi/Android v2.2 dosyaları Cardputer'a yazılamaz.

## Amaç ve sınır

OğuzDows Cep, ESP32-S3 üzerinde çalışan küçük, klavye öncelikli ve kişiselleştirilebilir retro kabuktur. Debian/Xfce görüntüsünü ESP32'ye taşımaya çalışmaz. İlk ve tek desteklenen kart M5Stack Cardputer ADV'dir. Başka ESP32 el cihazları, kendi kart profili, elektriksel kontrolü ve kabul kaydı olmadan uyumlu sayılmaz.

0.1.0, ESP-IDF 5.4.2 + LVGL kabuğunun fiziksel temel kabulünü tamamlar: ekran yönü/ofseti, TCA8418 gezinme ve `Fn` haritası, NVS tema kalıcılığı, USB seri, Web Serial yazma/geri-okuma ve kurtarma cihaz üzerinde doğrulandı. Bu durumun dar, makine-okunur kaydı `docs/releases/cardputer-adv-0.1.0-hardware-acceptance.json` yolundadır.

İlk firmware medya, ağ, kayıt, emülasyon veya Bluetooth oturumu başlatmaz. Bu işlevler için ayrı kabul kaydı olmadığı sürece çalışan veya desteklenen diye sunulmaz.

## Kart referans profili

| Parça | Referans | 0.1.0 durumu |
| --- | --- | --- |
| SoC / flash | ESP32-S3FN8, 8 MiB flash, PSRAM yok | USB/Web Serial hedef denetiminde kabul edildi |
| LCD | ST7789V2; fiziksel 135×240, kabuk 240×135; ofset 52/40; SCLK 36, MOSI 35, DC 34, CS 37, RST 33, BL 38 | Yön/ofset ve LVGL kabuk kabul edildi |
| Klavye | TCA8418, I²C `0x34`, kesme GPIO 11 | Dar gezinme + `Fn` haritası kabul edildi |
| İç I²C | SDA 8, SCL 9, ESP-IDF I²C host 1 | Klavye profili kapsamında kabul edildi; codec birlikte kabul edilmedi |
| Ses | ES8311; BCLK 41, WS 43, hoparlör 42, mikrofon 46 | Etkin değil; ayrı kabul gerekir |
| SD | MISO 39, MOSI 14, SCLK 40, CS 12 | Etkin değil; ayrı kabul gerekir |

Kaynak provenance: M5Stack'in `M5Cardputer-UserDemo` içindeki CardputerADV dalı ile M5GFX ve M5Unified kart tanımları. Bu bilgi donanım referansıdır; üçüncü taraf firmware kodu projeye kopyalanmamıştır.

## Yerel kabuk ve tuşlar

0.1.0 yalnız yerel ve güvenli başlangıç kabuğunu açar: **Medya, Radyo, Haber, Ayar ve Oyun** bölümleri arasında gezinir; Gece/Açık tema tercihini NVS'de saklar. TCA8418 için kabul edilen gezinme katmanı `Fn`+`,` sol, `Fn`+`;` yukarı, `Fn`+`.` aşağı, `Fn`+`/` sağ, `Enter` aç ve `Fn` + sol üst köşe tuşu geri davranışıdır.

Bu kabul, yalnız yukarıdaki dar gezinme sözleşmesi içindir. Genel metin girişi, kısayollar, tuş tekrar davranışı ve başka kartların klavyeleri için garanti değildir.

Medya/ağ/emülasyon menüleri bilerek işlev başlatmaz. NVS’de sadece görsel tema saklanır; Wi‑Fi parolası, kayıt, medya veya kullanıcı içeriği saklanmaz.

## Türkiye öncelikli katalog ilkeleri

`cardputer/catalog/radios.tr.json` ve `news.tr.json` küçük bir Türkiye öncelikli **aday** başlangıç seti taşır. TRT Dinle'ın resmi kanal sayfaları ve TRT Haber'in resmi “Sitene Ekle” sayfası provenance içindir. Bunlar doğrudan cihazda çalıştığı onaylanmış yayınlar değildir: radyo girdilerinde akış URL'si/codec `null`, haber girdisinde cihaz TLS/ayrıştırıcı kabulü beklenir. Firmware bu `pending_*` girişleri oynatılabilir istasyon veya otomatik ağ kaynağı olarak sunmaz.

Bir girişin `ready` olması için yayıncının kendi sitesi veya yazılı izni ile kaynak URL, UTC son kontrol zamanı, cihazda sınanmış MIME/codec/bitrate sınırı, erişim/marka/lisans özeti ve kullanıcı raporu/çıkarma yolu gerekir. Katalog bir dizin iddiası değildir; akış bozulur veya izin kaybolursa giriş kaldırılır ya da görünmez yapılır.

## İmzalı firmware yayını ve Web Serial

0.1.0 GitHub Release’ı aşağıdaki değişmez zincir tamamlanınca oluşturulur:

1. `cardputer-adv-0.1.0` yayın iş akışı, `b316e93…` kaynağını iki temiz ESP-IDF 5.4.2 build ağacında üretir ve iki raw firmware baytını karşılaştırır.
2. Eşleşen `oguzdows-cep-cardputer-adv.bin` kesimi `0x0` ofsetinde yayınlanır. `firmware-manifest.json` boyut, SHA-256, kaynak commit’i, hedef kart/chip/flash ve kurtarma belgesini içerir.
3. Ham manifest baytları bitişik `firmware-manifest.json.sig` Ed25519 imzasıyla doğrulanır. Genel anahtar kaynakta `system/usr/share/oguzdows/keys/cardputer-release-ed25519.pub` yolundadır; gizli anahtar kaynak ağacına veya release varlıklarına girmez.
4. Ayrı `cardputer-adv-0.1.0-release-audit` işi bütün Release varlıklarını yeniden indirir, imzayı ve hash’leri kontrol eder, indirme sırasında tag/varlık kümesinin değişmediğini doğrular ve ancak o zaman `docs/releases/cardputer-adv-release.json` makbuzunu yazar.
5. Statik site bu makbuzu doğrulamadan hiçbir firmware URL’si, yayın anahtarı veya etkin port/yazma denetimi üretmez.

Bu korumalar yayın açıldıktan sonra da kalır: “fail closed” davranışı devreden çıkarılmaz; 0.1.0 imzalı/auditli makbuzu doğrulama şartlarını sağladığı için akış açılır. Şema `cardputer/firmware-manifest.schema.json`, web makbuzu şeması `cardputer/web-release-receipt.schema.json` yolundadır.

Uygun Chromium/Edge masaüstü tarayıcısında site:

- manifest ve imzayı yayın kaydındaki SHA-256 ile indirir,
- sabitlenmiş Ed25519 JWK ile ham manifesti doğrular,
- firmware kesiminin boyutunu/hash’ini ve 8 MiB flash sınırlarını denetler,
- yalnız kullanıcı düğmeye bastığında seri-port seçicisini açar,
- son açık onaydan sonra ESP32-S3/8 MiB hedefini doğrular,
- yazma ardından aynı kesimi cihazdan geri okuyup SHA-256 ile yeniden kontrol eder.

Sayfa port taramaz/açmaz, seri veriyi sunucuya göndermez, telemetri/çerez/üçüncü taraf CDN eklemez ve aday URL’yi kabul etmez. Web Serial desteklenmiyorsa Firefox/Safari yerine Chrome veya Edge masaüstü kullanın ya da masaüstü yükleyiciyi tercih edin.

## Masaüstü yükleyici ve kurtarma

Masaüstündeki **OğuzDows Cep Cihazı Yükleyici** yayın anahtarını root-owned `/usr/share/oguzdows/keys/cardputer-release-ed25519.pub` yolundan kullanır. Bu anahtarı içeren bir OğuzDows masaüstü paketi gerekir. Araç:

- kullanıcı seçtiği yerel manifestin imzasını ve aynı klasördeki kesimleri SHA-256 ile doğrular,
- yalnız `m5stack-cardputer-adv`, `esp32s3` ve 8 MiB flash sözleşmesini kabul eder,
- yalnız `/dev/serial/by-id/*`, `/dev/ttyACM*`, `/dev/ttyUSB*` karakter aygıtlarını seçtirir,
- kabuk komutu üretmez; `esptool.py --chip esp32s3 … write_flash --verify` argv dizisini normal kullanıcı olarak çalıştırır,
- ham disk yazıcısı, Polkit/root ayrıcalığı veya ağdan firmware indirme kullanmaz.

Kurtarma akışı 0.1.0 fiziksel kabulünün parçasıdır:

1. Yazma başarısızsa kabloyu ve günlüğü koruyun; farklı bir porta rastgele tekrar yazmayın.
2. Cardputer ADV'yi üreticinin güncel bootloader yönergesiyle indirme moduna alın.
3. Aynı `cardputer-v0.1.0` manifestini ve kesim SHA-256 değerlerini yeniden doğrulayın.
4. Web Serial veya masaüstü yükleyiciyle doğrulanmış `0x0` kesimini yeniden yazın.
5. Çözülmezse yayın sürümü, kart revizyonu ve kişisel bilgi/seri numarası içermeyen günlükle hata kaydı açın.

Araç USB aygıtından Cardputer ADV model adını kanıtlayamaz; ESP32-S3 ve flash boyutu kontrol edilir, doğru kablo/port seçimi kullanıcı sorumluluğundadır.

## Sonraki sınırlar

Sonraki işler SD medya, ES8311 ses/kayıt, kullanıcı başlatmalı Wi‑Fi, radyo/RSS, Bluetooth, pil/zaman ölçümü ve yalnız yasal homebrew/public-domain/kullanıcı içeriği için emülasyondur. Firmware hiçbir telifli oyun ROM'u, BIOS dosyası, ticari müzik, haber tam metni veya yayıncı markası içermez.
