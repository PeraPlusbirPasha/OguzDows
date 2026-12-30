# Değişiklik Günlüğü (CHANGELOG)

## [3.1.5 "Devrim"] - 2026-12-30

### 1. Kurulum disk/RAM engeli kaldırıldı
- Calamares `installer/modules/welcome.conf`: `required` listesinden `storage` ve `ram` çıkarıldı; kurulum artık 12 GiB altı diskte veya 1 GiB altı RAM'de de sürer. Uygunluk düzeyleri karşılama ekranında uyarı olarak görünmeye devam eder.

### 2. Site güncellemesi
- İndirme sayfalarındaki 2.3 yayın kanıtı bloğu ve 26 dosya bilgisi 3.1.5 yayınıyla güncellendi; Dexora sayfasına evrensel `.deb` (tüm mimariler) kartı eklendi.

## [3.1.4 "Devrim"] - 2026-12-30

### 1. İmaj içi sürüm kimliği düzeltmesi (2.3 → 3.1)
- PC ISO ve Raspberry Pi imajlarında ürün kimliği artık her yerde **3.1 · Devrim**: `system/usr/share/oguzdows/product.json` (`version`, `codename`, `release_tag=v3.1.4-devrim`, mobil `3.1.0-devrim`/kod 31), `os-release` (`VERSION_ID=3.1`), PC `lsb-release`, `/etc/issue`, Calamares marka sürümü, Xfce oturumu/tema adı ve Pi ilk açılış yazısı güncellendi. OğuzKöprü artık cihazları 3.1 · Devrim olarak duyurur. Tarihî `docs/releases/v2.x` kayıtları değiştirilmedi.

### 2. Açılış ekranı sloganı
- Plymouth açılışında OğuzDows'un altındaki "3.1 · Devrim" yazısı kaldırıldı; `scripts/render-assets.py` artık tagline görseline **"KÖKLERİNDEN GÜÇ ALIR."** yazıyor. BIOS/GRUB açılış görseli (`assets/boot-background.svg`) zaten bu sloganı taşıyordu.

### 3. Dexora her mimaride (i386 + armhf dahil)
- Evrensel Python istemcisi (`dexora/dexora_app.py`) artık her iki imajda da `/usr/share/oguzdows/dexora/dexora_app.py` olarak gömülür; başlatıcı (`oguzdows-dexora`) ve karşılayıcı önce native paketi, yoksa Python istemcisini açar.
- scrcpy sürümüne uygun bayraklar (1.x/2.x); scrcpy yoksa cihaz/uygulama/pil/tuş özellikleri adb ile sürer ve görüntü **adb screencap önizlemesi** (`/preview.png`) ile gösterilir.
- Yeni `oguzdows-dexora_1.0.0_all.deb` (`Architecture: all`) workflow ile üretilir. Ayrıntılar: `docs/dexora/MIMARI-NOTU.md`.

### 4. Cardputer ADV radyo paketi kaybı (rc89, bellek düzeni aynı)
- `ring_emit()`: halka dolduğunda 5 sn sonunda bağlantıyı koparmak yerine 512 B dilimlerle gönderim + süre dolarsa kalan dilimi düşürüp akışı sürdürme (çözücü senkronla toparlanır). Halka/tampon/yığın boyutlarının hiçbiri değişmedi.
- Ayrıntılı inceleme: `cardputer/RADYO_PAKET_KAYBI_RC89.md`; host testi: `cardputer/tests/radio_ring_host.py`.

## [3.0.0 "Devrim"] - 2026-12-23

### 1. Cardputer AI Modülü (Encoding & Parsing Düzeltmesi)
- `cardputer/main/oguz_ai.c`: `extract_json_str()` içinde `\uXXXX` Unicode kaçış dizilerini (ve UTF-16 vekil çiftlerini) ham karakter olarak ekrana basan hata düzeltildi.
- `oguz_ai_sanitize_utf8()` eklendi: geçerli Türkçe karakterleri (`ç, Ç, ğ, Ğ, ı, İ, ö, Ö, ş, Ş, ü, Ü`) korur, kontrol karakterlerini/bozuk baytları/desteklenmeyen sembolleri temizler ve güvenli null-termination garantisi verir.
- `oguz_ai_strip_chunked()` eklendi ve `cardputer/main/oguz_net.c` içindeki `run_ai_web_job()` fonksiyonuna **yerinde (0 bayt ek stack)** bağlandı.

### 2. Cardputer Radyo Mimarisi ve Katalog Genişletmesi
- `cardputer/main/oguz_radio_catalog.c` ve `oguz_radio_catalog.h` 36 kanala genişletildi (yerel Türkçe pop/rock/arabesk/haber istasyonlarına ek olarak **BBC World Service, NPR News Live, Power FM, Power Gold, SomaFM** ve **Radio Paradise**).
- Kategori filtreleme API'si eklendi (`Tümü`, `Türkçe Pop`, `Global Hit`, `Haber`, `Rock`, `Elektronik`, `Chill / Jazz`, `Türkü / Arabesk`).
- İsteğe bağlı SD kart JSON yapılandırması (`/sdcard/oguz/radyo.json`) ve yerleşik liste fallback desteği eklendi.

### 3. Cardputer Oyun Kütüphanesi (Pixel Art)
- `cardputer/main/include/oguz_games_v3.h` ve `cardputer/main/oguz_games_v3.c` eklendi (sıfır heap, sabit bellek, 8×8 RGB565 pixel-art menü ikonları):
  - **Pac-Man** (19×11 labirent)
  - **Doom 3D** (hafif raycasting motoru)
  - **Solitaire** (Klondike)
  - **Okey** (14 taşlık ıstaka)
  - **Mayın Tarlası** (12×7)
  - **Pinball** (flipper + bumper fiziği)
  - **Angry Birds** (sapan + yerçekimi fiziği)

### 4. Cardputer Bluetooth/BLE, Arama ve Bildirim Sistemi
- `cardputer/main/include/oguz_bt_notify.h` ve `cardputer/main/oguz_bt_notify.c` eklendi.
- **Donanım Notu:** M5Stack Cardputer ADV üzerindeki **ESP32-S3FN8** yongası yalnızca Bluetooth 5.0 LE (BLE) destekler; klasik Bluetooth (A2DP/HFP) donanım düzeyinde bulunmadığından ses ve arama yönlendirmesi **BLE + Wi-Fi OğuzKöprü** hibrit mimarisiyle tasarlanmıştır.
- 12 kayıtlı sabit bellek bildirim halkası, gelen arama durum makinesi ve ayırt edilebilir buzzer/hoparlör bildirim ton profilleri eklendi.

### 5. Wi-Fi Acil Durum Dosya Sunucusu (OğuzKöprü Fallback)
- `cardputer/main/include/oguz_fileserver.h` ve `cardputer/main/oguz_fileserver.c` eklendi.
- Responsive HTML/JS arayüzü (Flash `.rodata`), path-traversal koruması (`..` engeli), sabit zamanlı isteğe bağlı token doğrulaması ve listeleme/yükleme/indirme/silme/klasör oluşturma uç noktaları.

### 6. OğuzDows Mobil Ekosistemi ("Devrim")
- `mobile/android/app/build.gradle.kts`: **APK Signature Scheme v1, v2, v3 ve v4** (`enableV1Signing`–`enableV4Signing`) hem `debug` hem ortam değişkeni tabanlı `release` yapılandırmasına eklendi.
- `minSdk = 29` (Android 10+) korundu (21 Java/Kotlin dosyasındaki API 22–29+ sistem çağrıları nedeniyle Android 5.0 / API 21 geçişi ayrı bir uyumluluk PR'ında ele alınacaktır).
- `mobile/android/app/src/main/res/drawable/` ve `mobile/preview/public/assets/apps/` içindeki 24 vektör ikon, Android 5.0+ güvenli `0.xxx` ondalık formatına ve Linux LF satır sonuna hizalanıp SHA-256 manifestleri güncellendi.
- `raspberrypi/system/usr/lib/oguzdows/oguz-android-mgr.sh`: bellek kapasitesine göre Waydroid konteyneri veya ADB/scrcpy yansıtma köprüsünü başlatan entegre Android yöneticisi eklendi.
- `mobile/DEVRIM_3_0.md` mimari belgesi eklendi.
