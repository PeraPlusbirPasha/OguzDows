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
- `minSdk` 21’e (Android 5.0+) indirildi; `targetSdk = 35` korunur. API 22–29 çağrıları (`NotificationChannel`, `startForegroundService`, `RoleManager`, `InCallService`, `SubscriptionManager`, `WindowInsetsController` vb.) `Build.VERSION.SDK_INT` kontrolleri ve yedek yollarla sarılır.
- Yayınlanan APK hâlâ **2.3 Akıncı** debug derlemesidir; 3.0 APK’sı yayınlanmadı. API 21 emülatör açılışı ve fiziksel cihaz kabulü bu ortamda çalıştırılmadı.

## 4. Raspberry Pi ve ISO İçinde Entegre Android Yönetimi
- `raspberrypi/system/usr/lib/oguzdows/oguz-android-mgr.sh` betiği donanım belleğini denetler:
  - **>= 3 GB RAM + Waydroid kurulu:** Yerel Waydroid Android konteynerini başlatır.
  - **Düşük RAM veya Waydroid yok:** `adb` + `scrcpy` üzerinden bağlı Android cihazı doğrudan OğuzDows masaüstüne yansıtır ve kontrol eder.
