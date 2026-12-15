# OğuzDows Masaüstü Modu (DeX tarzı) — kullanım ve sınırlar

OğuzDows Mobile APK'sına eklenen deneysel masaüstü kabuğu, telefona **HDMI / USB-C ekran kablosu**
veya **kablosuz ekran (Miracast / Wi-Fi Display)** bağlandığında harici ekranda modern bir OğuzDows
masaüstü açar. Telefon ekranı kullanılabilir kalır.

## Ne yapar?

- **Otomatik geçiş:** `DesktopDisplayService` sistemdeki genel (private olmayan) ikincil ekranları izler.
  HDMI, USB-C DisplayPort ve kablosuz ekran bağlanınca masaüstü o ekranda açılır; ekran çıkınca kapanır.
- **Modern masaüstü:** manzara duvar kâğıdı, üst durum çubuğu (bağlantı türü, batarya, tarih/saat),
  masaüstü kısayolları, **Başlat menüsü** (arama ile 20 OğuzDows uygulaması + kurulu Android uygulamaları),
  **görev çubuğu** ve açık pencereler.
- **Pencereler:** başlık çubuğundan sürükleme, küçültme, büyütme ve kapatma. Her pencere bağımsızdır.
- **20 OğuzDows uygulaması:** Mağaza, Atölye, Haber, Koleksiyon, Dosyalar, Google, Cihazım, Ayarlar,
  Rıfkı, Telefon, Mesajlar, Kişiler, Takvim, Saat, Müzik, Tarayıcı, Galeri, Hesap, Defter, Günüm.
  Uygulamalar APK içindeki çevrimdışı arayüzü aynı güvenli köprüyle açar.
- **Kurulu uygulamalar:** Başlat menüsündeki Android uygulamaları bağlı ekranda açılmayı dener;
  platform izin vermezse normal şekilde açılır.
- **Telefon içi kontrol ekranı:** Uygulama çekmecesindeki **OğuzDows Masaüstü** simgesi bağlı ekranları
  listeler, kablosuz ekran ayarlarını açar ve masaüstünü telefon ekranında denemenizi sağlar.

## Bağlantı

### Kablo ile

1. HDMI (veya USB-C → HDMI/DisplayPort) kablosunu telefona ve ekrana takın.
2. Ekran girişini doğru kaynağa alın. Telefon destekliyorsa harici ekran görüntüsü gelir.
3. OğuzDows Masaüstü birkaç saniye içinde kendiliğinden açılır. Bildirimde "1 harici ekranda masaüstü açık" görünür.

### Kablosuz

1. TV/monitörde **Kablosuz ekran / Miracast / Screen Mirroring** özelliğini açın.
2. Telefonda **OğuzDows Masaüstü → Kablosuz ekran ayarlarını aç** düğmesine basın (sistem ekran yansıtma ayarları).
3. Ekranı seçip bağlanın. Cihaz ekranı ikincil ekran olarak sunarsa masaüstü otomatik açılır.

> Not: Bazı üreticiler kablosuz yansıtmayı yalnız aynalama (telefon ekranının kopyası) olarak sunar.
> O durumda masaüstü ayrı ekran olarak açılmaz. Google Cast (Chromecast) aynalama da ayrı ekran değildir.

## Güvenlik ve onaylar

- Yeni izin istenmez; mevcut APK izinlerine yalnız `FOREGROUND_SERVICE_SPECIAL_USE` eklenir.
- SMS gönderimi, arama, varsayılan rol seçimi, izin istekleri ve dosya seçimi **telefon ekranında**
  sistem onayıyla tamamlanır. Masaüstü penceresi hiçbir onayı otomatik vermez.
- WebView yalnız paketlenmiş `appassets.androidplatform.net` kaynağını açar; uzak ağ isteği engellenir.

## Açık sınırlar

- Bu **debug imzalı normal bir APK'dır**; ROM/OTA/GSI değildir.
- Fiziksel HDMI/USB-C/Miracast donanımıyla kabul testi yapılmadı. Bazı TV ve üretici Android sürümleri
  ikincil ekrana uygulama çizilmesine izin vermeyebilir.
- Harici ekranda ses çıkış yolu ve klavye/fare davranışı üreticiye göre değişebilir.
- Masaüstü penceresindeki OğuzDows uygulamalarında SMS/arama gibi sistem onayları telefon ekranında görünür.
- MMS/RCS, bulut AI ve gerçek GMS/Play hizmetleri bu APK'da yoktur (ürünün genel sınırları).
