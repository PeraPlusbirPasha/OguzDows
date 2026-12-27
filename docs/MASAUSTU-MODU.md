# OğuzDows Masaüstü Modu (DeX tarzı) — kullanım ve sınırlar

OğuzDows Mobile APK'sına eklenen masaüstü modu, telefona **HDMI / USB-C ekran kablosu**
veya **kablosuz ekran (Miracast / Wi-Fi Display)** bağlandığında masaüstünü bağlı ekrana
otomatik olarak getirir. Ekran yalnızca aynalanıyorsa OğuzDows ana ekranı masaüstü arayüzüne geçer.

## DeX mimarisinden uyarlananlar

Samsung DeX, Android'in çoklu pencere ve harici ekran altyapısını Samsung'un sistem servisleriyle
(desktop mode durumu, DeX ekran kategorisi, ücretsiz pencere yönetimi) birleştirir. Normal bir
üçüncü taraf uygulama sistem sürecine veya gizli çerçeve yetkilerine erişemez. Bu mod aynı akışı
izin verilen genel Android API'leriyle kurar:

- **Ekran algılama (`DesktopTopology`):** Samsung DeX ekran kategorisi
  (`com.samsung.android.hardware.display.category.DESKTOP`), sunum ekranları
  (`android.hardware.display.category.PRESENTATION`) ve genel (private olmayan) tüm ikincil ekranlar
  izlenir. Ayrıca HDMI / ARC / eARC ses çıkışı ve sistem olayları (HDMI takma, DeX moduna girme,
  USB cihaz takma) dinlenir.
- **Harici ekranda masaüstü:** Ekran önce `Presentation` penceresiyle tam ekran kapsanır. Bu
  başarısız olursa aynı ekranda `DesktopActivity` masaüstü kipi başlatılır
  (`ActivityOptions.setLaunchDisplayId`). İki yol da olmazsa veya cihaz hiç ayrı ekran sunmuyorsa
  **aynalama yedeği** devreye girer.
- **Aynalama yedeği:** Cihaz görüntüyü yalnızca kopyalıyorsa OğuzDows ana ekranı (`LauncherActivity`)
  kabloyu algılayınca kendi içinde masaüstünü açar. Böylece TV telefon arayüzü yerine masaüstünü
  gösterir; kablo çıkınca normal ana ekrana döner.
- **Kalıcı servis:** `DesktopDisplayService` ön plan servisi olarak çalışır, `START_STICKY` ile
  yeniden başlar; OğuzDows ana ekranı veya uygulama açıldığında otomatik başlar.
- **Bildirim:** "Masaüstünü aç" düğmesi masaüstünü bağlı harici ekranda (yoksa telefon ekranında)
  hemen açar.

## Ne yapar?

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
  listeler, DeX durumunu ve aynalama yedeğini gösterir, kablosuz ekran ayarlarını açar ve masaüstünü
  hemen açma / telefon ekranında deneme düğmelerini sunar.

## Bağlantı

### Kablo ile

1. HDMI (veya USB-C → HDMI/DisplayPort) kablosunu telefona ve ekrana takın.
2. Ekran girişini doğru kaynağa alın.
3. OğuzDows ana ekranı veya uygulaması açıksa (servis çalışıyorsa) masaüstü birkaç saniye içinde
   bağlı ekranda açılır. Bildirimde "1 harici ekranda masaüstü açık" görünür.
4. TV yalnızca aynalıyorsa telefon ekranı masaüstü arayüzüne geçer; TV bu masaüstünü gösterir.
   Başka bir uygulama açıksa bildirimdeki **Masaüstünü aç** düğmesini veya OğuzDows ana ekranını kullanın.
5. Servis, OğuzDows ana ekranı ilk açıldığında başlar. Telefon açıldıktan sonra OğuzDows ana ekranı
   bir kez görünürse sonraki kablolu bağlantılar kendiliğinden algılanır.

### Kablosuz

1. TV/monitörde **Kablosuz ekran / Miracast / Screen Mirroring** özelliğini açın.
2. Telefonda **OğuzDows Masaüstü → Kablosuz ekran ayarlarını aç** düğmesine basın (sistem ekran yansıtma ayarları).
3. Ekranı seçip bağlanın. Cihaz ekranı ikincil ekran olarak sunarsa masaüstü otomatik açılır;
   yalnızca aynalama sunarsa telefon ekranı masaüstüne geçer.

> Not: Bazı üreticiler kablosuz yansıtmayı yalnız aynalama (telefon ekranının kopyası) olarak sunar.
> Google Cast (Chromecast) aynalama ayrı ekran değildir ve bu modda masaüstü yedeği telefon ekranında açılır.

## Güvenlik ve onaylar

- Ek izin istenmez: `SYSTEM_ALERT_WINDOW` (ekranın üzerine çizme), ekran yakalama veya boot alıcısı yoktur.
- SMS gönderimi, arama, varsayılan rol seçimi, izin istekleri ve dosya seçimi **telefon ekranında**
  sistem onayıyla tamamlanır. Masaüstü penceresi hiçbir onayı otomatik vermez.
- WebView yalnız paketlenmiş `appassets.androidplatform.net` kaynağını açar; uzak ağ isteği engellenir.

## Açık sınırlar

- Bu **debug imzalı normal bir APK'dır**; ROM/OTA/GSI değildir.
- Fiziksel HDMI/USB-C/Miracast donanımıyla kabul testi yapılmadı. Üretici Android sürümü harici ekranda
  uygulama penceresine izin vermiyorsa yalnız aynalama yedeği çalışır; sistem DeX/desktop launcher'ının
  yerini almak sistem yetkisi olmadan mümkün değildir.
- Telefon kilitliyken veya başka bir uygulama ön plandayken arka plandan ana ekrana geçiş Android
  tarafından kısıtlanabilir; bu durumda bildirimdeki **Masaüstünü aç** düğmesi kullanılır.
- Harici ekranda ses çıkış yolu ve klavye/fare davranışı üreticiye göre değişebilir.
- Masaüstü penceresindeki OğuzDows uygulamalarında SMS/arama gibi sistem onayları telefon ekranında görünür.
- MMS/RCS, bulut AI ve gerçek GMS/Play hizmetleri bu APK'da yoktur (ürünün genel sınırları).
