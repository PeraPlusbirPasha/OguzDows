# OğuzDows 3.0 "Devrim" · Mobil Ekosistem Mimarisi

## 1. Modern Aero/OğuzDows Launcher Yenilemesi
- Jest tabanlı akıcı gezinme (yukarı kaydır: uygulama çekmecesi, aşağı kaydır: bildirim ve cihaz bağlantısı merkezi, sola/sağa: masaüstü/widget sayfaları).
- Düşük bellek tüketimli Compose bileşenleri ve modüler widget ızgarası.
- Aero Glass / OğuzDows 3.0 renk paleti ve tutarlı ikonografi.

## 2. Cihazlar Arası Telefon Bağlantısı (Link to Windows Benzeri)
- OğuzKöprü/2 (TLS + SHA-256) ve BLE GATT üzerinden:
  - Gelen bildirimlerin tüm OğuzDows cihazlarında görüntülenmesi ve hızlı yanıtlanması.
  - Gelen aramaları görme, kabul etme, reddetme ve sessize alma.
  - İsteğe bağlı masaüstü **yansıtma (mirroring)** ve uzaktan kontrol oturumu (Raspberry Pi ve masaüstü ISO tarafında `oguz-android-mgr.sh`).

## 3. Android Uyumluluğu ve Çoklu İmzalama
- Mevcut Java/Kotlin kaynakları (21 dosya: `RoleManager`, `NotificationChannel`, `startForegroundService`, `InCallService`, `SubscriptionManager`, `WindowInsetsController` vb.) doğrudan API 22–29+ kullandığı için bu sürümde `minSdk = 29` (Android 10+) ve `targetSdk = 35` korunmuştur.
- Android 5.0.0 (API 21) tam geriye uyumluluğu, tüm API 22–29 çağrılarının `Build.VERSION.SDK_INT` / AndroidX compat ile sarılarak ayrı bir uyumluluk PR'ında uygulanacaktır.
- APK Signature Scheme **v1 (JAR), v2 (APK Signature), v3 (Key Rotation) ve v4 (Incremental)** `build.gradle.kts` içinde etkinleştirilmiştir.
- Yayın imzalama anahtarı ortam değişkenlerinden (`OGUZ_KEYSTORE_PATH`, `OGUZ_KEYSTORE_PASS`, `OGUZ_KEY_ALIAS`, `OGUZ_KEY_PASS`) güvenli şekilde okunur; eksikse otomatik debug imzalama devreye girer.

## 4. Raspberry Pi ve ISO İçinde Entegre Android Yönetimi
- `raspberrypi/system/usr/lib/oguzdows/oguz-android-mgr.sh` betiği donanım belleğini denetler:
  - **>= 3 GB RAM + Waydroid kurulu:** Yerel Waydroid Android konteynerini başlatır.
  - **Düşük RAM veya Waydroid yok:** `adb` + `scrcpy` üzerinden bağlı Android cihazı doğrudan OğuzDows masaüstüne yansıtır ve kontrol eder.
