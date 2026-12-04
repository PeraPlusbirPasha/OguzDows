# OğuzDows Cep · Cardputer ADV

OğuzDows Cep, **M5Stack Cardputer ADV** için ESP-IDF/LVGL tabanlı, retro görünümlü ve klavye öncelikli küçük bir cep arayüzüdür. Bu dizin PC/Pi imajı değildir; Cardputer'ın yerine geçen genel amaçlı bir Linux dağıtımı da değildir.

## 0.1.0 yayın hazırlığı ve kabul durumu

`cardputer-v0.1.0`, fiziksel kabulü tamamlanmış ilk Cardputer ADV yayın hedefidir. Yayın hedefi, elle kabul edilen aday commit'i `b316e93242f93e84830bf4ea6959dfabc4838ff4` ve yalnız **M5Stack Cardputer ADV / ESP32-S3 / 8 MiB flash** birleşimidir. GitHub Release ile Web Serial etkinliği ancak aşağıdaki imza/tekrar-derleme/bağımsız-denetim iş akışları tamamlanınca görünür olur.

`docs/releases/cardputer-adv-0.1.0-hardware-acceptance.json` aşağıdaki kabul kapsamının makine-okunur kaydıdır:

- ST7789 ekran yönü ve ofsetleri,
- TCA8418 fiziksel gezinme ve `Fn` haritalaması,
- NVS’de Gece/Açık tema kalıcılığı,
- USB seri yükleme,
- Chromium/Edge Web Serial yükleme ve geri-okuma doğrulaması,
- kurtarma akışı.

Genel indirme/Web Serial akışı, **yalnız** GitHub Release varlıklarını tekrar indirip Ed25519 manifest imzasını, bütün SHA-256 değerlerini ve değişmez Release metadatasını doğrulayan bağımsız denetimin oluşturduğu `docs/releases/cardputer-adv-release.json` ile açılır. Bu koruma kaldırılmaz; doğrulanmış 0.1.0 makbuzu onu açar. Yayın imzasının genel anahtarı masaüstü yükleyici için `system/usr/share/oguzdows/keys/cardputer-release-ed25519.pub` yolundadır.

## İlk donanım profili

- Kart: **M5Stack Cardputer ADV**, ESP32-S3FN8, 8 MiB flash, PSRAM yok.
- Ekran: ST7789V2, fiziksel 135×240 (ofset 52/40), kabuk için mantıksal 240×135 piksel, SPI3. **0.1.0’da kabul edildi.**
- Klavye: TCA8418, I²C adresi `0x34`; kesme GPIO 11. **0.1.0 gezinme/Fn katmanı kabul edildi.**
- Ses: ES8311 codec; I²S BCLK 41, WS 43, hoparlör veri çıkışı 42, mikrofon veri girişi 46. **Bu sürümde kabul edilmedi veya etkinleştirilmedi.**
- Ağ: ESP32-S3 Wi-Fi ve Bluetooth LE. **Bu sürümde etkinleştirilmedi.**
- Depolama: SD kart, kullanıcı medyası ve yalnız kullanıcının sağladığı homebrew ROM'lar için. **Bu sürümde kabul edilmedi veya etkinleştirilmedi.**

Kart pinleri M5Stack'in CardputerADV UserDemo ve M5Stack M5GFX/M5Unified kaynaklarındaki açık kart tanımlarına karşılık gelir. Donanım revizyonu farklıysa `main/include/oguz_cardputer_adv.h` içinde yeni bir profil ve ayrı kabul kaydı olmadan bu firmware yüklenmemelidir.

## İşlev katmanları

| Katman | 0.1.0 durumu | Güvenlik / sınır |
| --- | --- | --- |
| Retro kabuk ve temalar | LVGL ana ekranı, NVS tema tercihi, ekran/klavye kabulü | Kişiselleştirme yalnız yerelde saklanır. |
| Web Serial / USB kurtarma | Fiziksel kabul + imzalı yayın sözleşmesi | Kullanıcı portu seçer ve son yazma onayını verir; yazma sonrası firmware cihazdan okunup hash’lenir. |
| Wi‑Fi / Bluetooth | Etkin değil | Otomatik ağ bağlantısı, eşleştirme veya veri aktarımı yoktur. |
| Müzik / ses | Etkin değil | ES8311, codec ve SD medya kabulü ayrı aşamadır. |
| Çevrimiçi radyo / haber | Etkin değil | Yayıncı URL'si, TLS, codec ve cihaz kabulü olmadan ağ isteği yapılmaz. |
| Mikrofon / kayıt | Etkin değil | Açık kullanıcı eylemi olmadan kayıt yoktur; konuşma tanıma/bulut yoktur. |
| Emülasyon | Etkin değil | Ticari BIOS/ROM dağıtılmaz. Yalnız yasal homebrew veya kullanıcı içeriği. |

Bu ayrım, bir menü kartını çalışan ses, radyo, mikrofon veya emülatör gibi göstermemek içindir. İlk TRT katalog girdileri yalnız yayıncı provenance'i taşır; akış URL'si/codec ve cihaz uyumluluğu `null`/`unverified` olduğundan oynatılmaz. “Tüm Türk radyoları” sabit veya kalıcı bir liste iddiası değildir.

## Derleme

Gerekenler: ESP-IDF **5.4.2**, Python 3 ve ESP32-S3 araç zinciri. LVGL 9.2.2, `cardputer/components/lvgl` içindeki sabit Git alt modülüdür.

```sh
git submodule update --init --recursive cardputer/components/lvgl
cd cardputer
. "$IDF_PATH/export.sh"
idf.py set-target esp32s3
idf.py build
idf.py merge-bin -f raw -o oguzdows-cep-cardputer-adv.bin
```

Yerel derleme kendi başına yayın değildir. 0.1.0 için yayın iş akışı aynı kaynaktan iki temiz ESP-IDF derlemesi üretir, baytları karşılaştırır, ham manifesti imzalar ve GitHub Release’a yalnız eşleşen `0x0` kesimini ekler.

## Kurulum ve kurtarma

En kolay yol, OğuzDows sitesinin **Cep / Cardputer** sayfasındaki Web Serial akışıdır:

1. Chrome veya Edge masaüstünde **Yayını doğrula** seçeneğine basın.
2. Site, imzalı manifesti ve firmware SHA-256 özetini doğrular.
3. **Cardputer portunu seç** ile doğru USB seri cihazını kendiniz seçin.
4. Açık onayı işaretleyin ve yazmayı başlatın. Yazma sonrasında kesim cihazdan geri okunur ve tekrar hash’lenir.

Site port taramaz/açmaz, telemetri göndermez veya kullanıcı onayı olmadan yazmaz. USB veri kablosu kullanın; yanlış ESP32 porta yazmak o cihazdaki firmware’i silebilir. Firefox ve Safari Web Serial sunmaz.

Web Serial kullanılamıyorsa masaüstü **OğuzDows Cep Cihazı Yükleyici** aynı imzalı manifesti yerelden doğrulayan alternatif yoldur. Paketlenmiş yükleyicinin 0.1.0 genel anahtarını içeren bir OğuzDows masaüstü güncellemesi gerekir; araç ağdan firmware indirmez, yönetici ayrıcalığı istemez ve yalnız güvenli seri aygıt yollarını kabul eder.

Başarısız yüklemede:

1. Kabloyu ve yükleyici günlüğünü koruyun; doğru porttan emin değilseniz başka bir aygıta yazmayın.
2. Cardputer ADV'yi üreticinin güncel bootloader yönergesiyle indirme moduna alın.
3. Aynı yayın sürümünün imzalı manifestini ve SHA-256 değerlerini tekrar doğrulayın.
4. Web Serial veya masaüstü yükleyiciyle doğrulanmış `0x0` kesimini yeniden yazın.
5. Sorun sürerse kart revizyonu, yayın sürümü ve kişisel bilgi içermeyen günlükle GitHub hata kaydı açın.

## Lisans ve içerik

OğuzDows Cep kaynakları proje lisansı altında kalır. Radyo yayınları, haber başlıkları, logo/kapak görselleri, ticari oyun ROM'ları ve BIOS dosyaları bu kaynak ağacına dahil değildir. Bir radyo istasyonunun katalogda olması, yayın sahibinin markasıyla ilişki veya kesintisiz erişim garantisi değildir.
