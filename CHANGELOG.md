# Değişiklik Günlüğü (CHANGELOG)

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
