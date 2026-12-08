# rc22 — geliştirme kontrol noktası, firmware teslimatı DEĞİL

## Kullanıcının kesinleştirdiği kapsam
- Fn ve Fn kombinasyonları işlem yapmayacak.
- Bruce kaynaklı ADV LCD, Wi-Fi ve BLE altyapısı; yalnız BLE tarama ve onaylı uyumlu bağlantı, saldırı/spam özellikleri değil.
- Archy Radio radyo arayüzü.
- Cardputer mağazasında uygun haber okuyucu varsa kaynak/lisans uyumuyla yeniden kullanım.
- Hesap makinesi; güzel grafikli 2D oyunlar ve ortak kaliteli arayüz.
- Son firmware: tek dosyalık gömülü yükleyici, Gofile bağlantısı; eksik özellikli eski dosya yeni sürüm diye gönderilmeyecek.

## Gerçek tamamlanma durumu
| Parça | Durum |
|---|---|
| Fn ve tüm Fn kombinasyonlarını engelleme | Mevcut C kaynakta uygulandı; press/release/repeat ve takılı modifier testleri geçti. Yeni firmware olarak yayımlanmadı. |
| Fn’siz menü ve editör | WASD, Tab/Shift+Tab, Ctrl+IJKL, Ctrl+U/O/H/E, Ctrl+Q. Kaynak yardım metinleri güncellendi. |
| Host testler | 92.472 doğrulama/12 modül + NVS geçti. Donanım kabulü değil. |
| Hesap makinesi | Mevcut firmware kaynağında zaten var. Yeni grafik taslağında da yerel güvenli ifade ayrıştırıcısı var. |
| Yeni arayüz | 240x135 etkileşimli TARAYICI PROTOTİPİ. Native firmware renderer’a aktarılmadı. |
| 2D oyunlar | Prototipte oynanabilir üç mini mod. Cihazdaki oyun grafiklerine aktarılmadı; platform modu yalnız hareket/zıplama/rota taslağıdır, tam oyun değildir. |
| Bruce altyapı geçişi | Kaynak incelendi/sabitlendi. Tam geçiş ve derleme yapılmadı. Mevcut rc21 LCD’si hâlâ BIN’den yeniden kurulmuş HAL; gerçek Bruce kaynak entegrasyonu diye sunulamaz. |
| Archy Radio | Gerçek MIT kaynak indirildi; arayüz akışı incelendi. Firmware’e alınmadı. |
| BLE tarama/GATT bağlantı | HENÜZ UYGULANMADI. Prototipteki liste ve dBm değerleri açıkça örnek. |
| Haber okuyucu | Mağaza tarandı; uygun açık lisanslı doğrudan Cardputer haber okuyucu doğrulanamadı. News-Reader adayı Guardian anahtarı istiyor; lisansı belirsiz, kopyalanmadı. Mevcut TRT RSS kodu korunuyor. |
| Yeni BIN / cihaz testi | Yok. Bu kontrol noktası kurulabilir rc22 değildir. |

## Mimari geçiş kararı / henüz uygulanmamış
Bruce C++/Arduino (TFT_eSPI ve NimBLE); Archy C++/Arduino (M5GFX ve ESP8266Audio); mevcut uygulama ESP-IDF5.4.2/LVGL C. Aynı pinleri kopyalamak bu altyapıları birleştirmez.

İzlenecek geçiş: ayrı Arduino/C++ hedefinde tek sahibi olan DisplayService, WifiService, BleCentralService, AudioService ve UI görevleri. Bruce ADV kart profilinin LCD/I2C/backlight işlevleri adaptörle ayrılacak; ilgili kaynakların AGPL lisansı ve eksiksiz kaynak teslimatı korunacak. Archy görüntü kodu aynı çizim arayüzüne uyarlanacak; M5GFX ve TFT_eSPI aynı LCD/SPI’yi aynı anda başlatmayacak. Ses ve BLE aynı anda büyük tampon ayırmayacak; ADV no-PSRAM bütçesi ölçülecek. Lisans uyumluluğu kontrol edilmeden mevcut Helix/diğer bileşenlerle birleşik dağıtım yapılmayacak.

BLE: pasif tarama varsayılan, kullanıcı seçiminden sonra bağlantı; bağlantı zaman aşımı, iptal, bağlantı kesme; standart Battery Service/Device Information read-only desteği ve bilinmeyen hizmet için açık desteklenmiyor durumu. Kullanıcı onayı olmadan GATT write/notify aboneliği, eşleşme veya cihaz kontrolü yok.

Ağ: kayıtlı ağ listesi, SSID/parola girişi, başarısız bağlantıdan geri dönüş, NTP/TLS, radyo/HTTP yaşam döngüsü. Haberler gerçek RSS’ten kaynak/tarih/özet/bağlantı; ağ yoksa açık hata; örnek haberler cihazda gerçek haber diye gösterilmeyecek.

## Yayın kapısı
1. Yeni hedefin bağımlılık ve lisans kapanışı, kaynak pinleri.
2. Önce gerçek ADV ekran/klavye/SD/ses açılışı; ardından Wi-Fi ve BLE.
3. AAC/HLS yayın akışı, RSS ve hesap makinesi testleri; yalnız derleme başarısı yeterli değil.
4. 2D renderer’da sprite, katman, skor ve çarpışma alanlarının tutarlılığı; ölçülen FPS/heap.
5. Yeni BIN bölümleri ve SHA-256 doğrulaması; yükleyicide yanlış çip, iptal, geri okuma ve silme onayı testleri.
6. Fiziksel cihazda gözlem/log yoksa bu açıkça belirtilir; çalıştığı garanti edilmez.

## Tasarım prototipi
`arayuz-onizleme.html` tamamen çevrimdışı. Radyo/Wi-Fi/BLE/haber örnektir; canlı servis çağrısı veya cihaz yüklemesi yapmaz. Altı ekran, hesaplama ve üç oyun modu tarayıcı testinden geçti. Prototip oyuncak oyunları cihaz kodu yerine geçmez.
