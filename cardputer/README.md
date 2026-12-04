# OğuzDows Cep · Cardputer ADV

OğuzDows Cep, **M5Stack Cardputer ADV** için ESP-IDF/LVGL tabanlı, retro görünümlü küçük bir cep arayüzü çalışmasıdır. Bu dizin PC/Pi imajı değildir ve Cardputer'ın yerine geçen genel amaçlı bir Linux dağıtımı değildir.

## Dürüst durum

Bu kaynak ağacı henüz yayınlanmış firmware, GitHub Release varlığı veya fiziksel cihaz kabulü değildir. Bu nedenle ana indirme sayfasına firmware bağlantısı eklenmez. Firmware yalnız aşağıdakiler birlikte tamamlanınca yayınlanabilir:

1. ESP-IDF ile tekrar üretilebilir bir `merged-flash.bin` üretilmesi,
2. Cardputer ADV üzerinde ekran, klavye, SD, Wi-Fi, Bluetooth, hoparlör ve mikrofon için ayrı kabul kayıtları,
3. yerel yükleyicinin doğruladığı sürüm manifesti ve SHA-256 değerleri,
4. bağımsız indirme/hash denetimi ve mevcut yayın kapılarının eşdeğeri.

`firmware-manifest.schema.json` bu yayın sözleşmesini, `catalog/radios.tr.json` ise yayıncı kaynaklı Türkiye radyo kataloğu sözleşmesini tanımlar. İlk TRT adayları yalnız resmi kanal sayfası provenance'i taşır; doğrudan akış URL'si, codec ve cihaz uyumluluğu henüz `null`/`unverified` olduğundan uygulamada oynatılmaz. Katalogda yalnız kaynak sahibi açıkça yayınlamış, HTTPS üzerinden doğrulanmış, codec sınırını geçmiş ve son kontrol tarihi bulunan akışlar `ready` durumuna geçebilir. “Tüm Türk radyoları” sabit/doğrulanabilir bir liste değildir; yayıncıların akış URL'leri ve lisansları değiştiği için uygulama hiçbir tahmini veya üçüncü tarafça kopyalanmış URL'yi çalışıyor diye sunmaz.

Mevcut aday kaynakta klavye odaklı bir **yerel ana ekran**, Medya/Radyo/Haber/Ayar/Oyun sayfaları ve NVS'de Gece/Açık tema tercihi vardır. TCA8418 için yalnız dar gezinme tuşları kodlanmıştır. Bu kod, gerçek ADV üzerinde klavye, ekran ve geri dönüş kabulü geçmeden bir özellik/uyumluluk sözü değildir; SD, Wi‑Fi, ses, radyo, RSS, kayıt, emülasyon ve Bluetooth oturumu başlatmaz.

## İlk donanım profili

- Kart: **M5Stack Cardputer ADV**, ESP32-S3FN8, 8 MiB flash, PSRAM yok.
- Ekran: ST7789V2, fiziksel 135×240 (ofset 52/40), kabuk için mantıksal 240×135 piksel, SPI3.
- Klavye: TCA8418, I²C adresi `0x34`; kesme GPIO 11.
- Ses: ES8311 codec; I²S BCLK 41, WS 43, hoparlör veri çıkışı 42, mikrofon veri girişi 46.
- Ağ: ESP32-S3 Wi-Fi ve Bluetooth LE.
- Depolama: SD kart, kullanıcı medyası ve yalnız kullanıcının sağladığı homebrew ROM'lar için.

Kart pinleri M5Stack'in CardputerADV UserDemo ve M5Stack M5GFX/M5Unified kaynaklarındaki açık kart tanımlarına karşılık gelir. Donanım revizyonu farklıysa `main/include/oguz_cardputer_adv.h` içinde yeni bir profil oluşturulmadan firmware yüklenmemelidir.

## İşlev katmanları

| Katman | İlk kaynak durumu | Güvenlik / sınır |
| --- | --- | --- |
| Retro kabuk ve temalar | LVGL ana ekranı, NVS ayar sözleşmesi | Kişiselleştirme yalnız yerelde saklanır. |
| Wi‑Fi / Bluetooth | ESP-IDF istasyonu ve NimBLE başlatma katmanı | Otomatik ağ bağlantısı, eşleştirme veya veri aktarımı yoktur. Kullanıcı açıkça başlatır. |
| Müzik / ses | ES8311 + I²S PCM çıkış/giriş temeli | MP3/AAC/OGG çözücü ve SD medya kabulü ayrı bir aşamadır. |
| Çevrimiçi radyo | Türkiye öncelikli, doğrulanmış-katalog sözleşmesi | Yayıncı URL'si, TLS ve son kontrol kaydı yoksa istasyon listelenmez. |
| Haber | RSS/Atom sağlayıcı sözleşmesi | Kaynak izinleri ve güvenli metin ayrıştırma olmadan ağdan içerik çekilmez. |
| Mikrofon | ES8311 I²S giriş temeli | Kayıt, açık kullanıcı eylemi olmadan başlamaz; konuşma tanıma/bulut yoktur. |
| Emülasyon | CHIP-8 çekirdek sınırı | Ticari BIOS/ROM dağıtılmaz. Yalnız homebrew veya kullanıcının yasal olarak sağladığı ROM. |

Bu ayrım, bir menü kartını çalışan ses, radyo, mikrofon veya emülatör gibi göstermemek içindir.

## Derleme

Gerekenler: ESP-IDF **5.4.2**, Python 3 ve ESP32-S3 araç zinciri. LVGL 9.2.2, `cardputer/components/lvgl` içindeki sabit Git alt modülüdür; derlemeden önce onun da alınması gerekir.

```sh
git submodule update --init --recursive cardputer/components/lvgl
cd cardputer
. "$IDF_PATH/export.sh"
idf.py set-target esp32s3
idf.py build
# Çıktı idf.py tarafından build/oguzdows-cep-cardputer-adv.bin olarak oluşur.
idf.py merge-bin -f raw -o oguzdows-cep-cardputer-adv.bin
```

İlk flash işlemi yalnız bir doğrulanmış yerel firmware manifestiyle OğuzDows masaüstündeki **Cep Cihazı Yükleyici** üzerinden yapılmalıdır. Geliştirici için eşdeğer komut:

```sh
esptool.py --chip esp32s3 --port /dev/serial/by-id/CIHAZ --baud 460800 \
  write_flash -z 0x0 build/oguzdows-cep-cardputer-adv.bin
```

Kablo yalnız şarj kablosu olmamalı; Cardputer ADV USB seri arayüzü görünmelidir. Flash öncesi kullanıcı cihazı bootloader moduna alma yönergesini üreticinin güncel belgesinden doğrulamalıdır. Yanlış seri porta yazmak, bağlantılı farklı bir ESP32'nin firmware'ini silebilir.

## Yükleme ve yayın modeli

OğuzDows sitesindeki **Cep / Cardputer** sayfası, M5 tarzı tarayıcı kurulumuna hazırlık olarak bir Web Serial akışı içerir. Bu akış **yalnız** tüm yayın kapıları geçmiş bir Cardputer ADV sürümü için açılır: sayfaya sabitlenmiş Ed25519 açık anahtarı, ham manifestin bitişik imzasını; ardından her firmware kesiminin boyutunu/SHA-256 değerini doğrular. Kullanıcı ancak bundan sonra Chromium/Edge masaüstündeki seri port seçicisini açar. Site port taramaz/açmaz, telemetri göndermez ve kullanıcının son açık onayı olmadan yazmaz. Yazma öncesinde ESP32-S3 ve 8 MiB flash beklenir; yazma sonrasında kesimler cihazdan geri okunup SHA-256 ile tekrar doğrulanır.

Bu tarayıcı akışı, imzalı manifest ile bağımsız indirme/hash denetimi ve gerçek Cardputer ADV üzerinde USB seri, ekran, klavye, Web Serial ve kurtarma kabul makbuzları olan bir `docs/releases/cardputer-adv-release.json` olmadan etkinleşmez. Yayın makbuzu yoksa site herhangi bir firmware URL'si veya anahtar üretmez; görünür durum kontrolleri kapalıdır ve port/yazma işlemi başlatamaz. Şu anki durum budur: aday CI çıktısı **yayın değildir**.

Masaüstü **Cep Cihazı Yükleyici** desteklenen alternatif olarak korunur. Yerel `.json` manifestinin yanındaki Ed25519 imzasını, pakete gömülü root-owned yayın anahtarıyla doğrular; sonra yalnız doğrulanmış kesimleri seçilmiş seri porta `esptool.py --chip esp32s3 … --verify` ile yazar. Yerel yükleyici ağdan firmware indirmez, yönetici yetkisi istemez ve seri-port iznini değiştirmez. Web Serial desteklenmiyorsa veya tarayıcı seri izni uygun değilse bu yol tercih edilir.

## Lisans ve içerik

OğuzDows Cep kaynakları proje lisansı altında kalır. Radyo yayınları, haber başlıkları, logo/kapak görselleri, ticari oyun ROM'ları ve BIOS dosyaları bu kaynak ağacına dahil değildir. Bir radyo istasyonunun listede olması, yayın sahibinin markasıyla ilişki veya kesintisiz erişim garantisi değildir.
