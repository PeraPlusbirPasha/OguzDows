# OğuzDows 2.2 · Akıncı — yakınındakine gönder

OğuzKöprü 2; **PC, Raspberry Pi ve Android launcher** arasında aynı güvenilir yerel ağda dosya aktarır. Davet kopyalama, parola yazma veya karşılaştırma kodu yoktur. Alıcı **her dosya için bir kez Kabul et / Reddet** seçer; kabulden sonra gönderim, SHA-256 doğrulaması ve kalıcı kayıt otomatiktir.

## Üç adım

1. İki cihazı aynı Wi-Fi/Ethernet ağına bağla ve ikisinde de **OğuzKöprü** aç. Telefonda launcher’ın **Dosyalar / OğuzKöprü** bölümündedir. Görünürlük açık olsun.
2. **Yakındaki cihazlar** içinde cihazın **kendi adını, OğuzDows sürümünü ve PC / Raspberry Pi / Android türünü** görürsün. Göndermek istediğin cihazı seç; **Dosya seç ve gönder** de. PC/Pi’de dosyayı bırakma alanına sürükleyebilirsin.
3. Alıcı, gönderen adını ve dosya adını/boyutunu inceleyip **Kabul et** der. Başka Gönder / İndir / Kaydet düğmesi arama. Tamamlanınca kayıt yeri aktarım kartında görünür.

**Kayıt yeri:** PC/Pi’de kullanıcının İndirilenler dizini altındaki `OguzKopru` (bulunamazsa `~/Downloads/OguzKopru`); arayüzden başka klasör seçebilirsin. Android’de **İndirilenler/OguzKopru**. Doğrulanmamış parçalar kalıcı dosya olarak gösterilmez. Mevcut dosyalar ezilmez; aynı isimde yeni kayıt oluşturulur. Dosya kendiliğinden açılmaz, çalıştırılmaz veya kurulmaz.

**Cihaz adı:** bu cihaz kartındaki adı düzenle. İlk ad PC/Pi’de sistemin makine adı, Android’de sistem cihaz adıdır. Görünen OS satırı kurulu ürünün sürümünü ve varyantını belirtir; sıradan ağdaki bütün cihazların işletim sistemini tarayarak bulmaz. **Diğer cihazda da uyumlu OğuzKöprü 2 açık olmalıdır.**

## Görünürlük ve aktarım

- Keşif yalnız yerel IPv4 çoklu/yayın paketleriyle çalışır: UDP `239.255.79.71:49771`, TTL 1. Sabit aralıklarla sınırlı duyuru; internet rölesi, hesap, adres defteri aktarımı veya alt ağ taraması yoktur.
- Dosya seçilen cihazın duyurduğu sertifikaya sabitlenmiş **TLS 1.2+** bağlantısından gider. UDP’de dosya veya yetki anahtarı taşınmaz. Her aktarımın kısa ömürlü ayrı yetkisi vardır; bu, dosya sistemine genel erişim değildir.
- **Cihaz adı, OS ve sertifika duyurusu cihazın kendi beyanıdır; doğrulanmış kimlik değildir.** Sahte cihaz duyurusu mümkün olduğundan yalnız güvendiğin LAN’da kullan. Parola/kod kaldırılması kimlik doğrulama garantisi anlamına gelmez. Tanımadığın bir isteği reddet.
- En çok **4 GiB/dosya, 8 etkin dosya ve 8 GiB/kuyruk**. Seçilmiş dosyanın özel kopyası için geçici, alım için kalıcı boş alan gerekir. Android yayınlama sırasında ek geçici alan kullanır. Sınır, çok-GiB fiziksel cihaz performans ölçümü değildir.
- İstek **2 dakika**, kabul edilmiş aktarım en çok **30 dakika**, görünürlük en çok **1 saat** geçerlidir. Kaybolan cihazlar yaklaşık 12 saniyede listeden kalkar. **İptal et** yarım alımı kaldırır.
- PC/Pi’de pencereyi kapatmak veya görünürlüğü kapatmak keşif ve aktarımı bitirir. Kaydedilmiş dosyalar kalır.
- Android’de başka uygulamaya geçmek aktarımı kapatmaz: açık foreground servis ve durdurma bildirimi sürdürür. **Durdur** / görünürlük anahtarı ile sonlandır. Bildirim izni verilmezse istekleri görmek için Köprü ekranını aç. Android süreç sonlandırması, güç kısıtlaması veya ağ kopması yine aktarımı kesebilir; kesintisiz çalışma veya otomatik devam garantisi yoktur.

## Cihaz görünmüyorsa

İkisinde de OğuzKöprü **2** ve görünürlük açık mı; aynı yerel ağdalar mı, kontrol et. **Yenile** veya görünürlüğü kapatıp aç. Misafir Wi-Fi / AP isolation, VPN, kurumsal ağ ve çoklu yayın engeli cihazları ayırabilir. Yönetilen bir ağda yetkiliye yerel UDP 49771 ve uygulamanın geçici TCP dinleyicisi için izin sor. **Güvenlik duvarını tümüyle kapatma, modemden port açma/yönlendirme yapma.**

## Ayrı gelişmiş araç: yalnız ekran görüntüsü

Eski protokol-1 ekran aracı **Gelişmiş · ayrı izinli ekran paylaşımı** altında tutulur; yeni dosya akışının bir adımı değildir. Bu eski araç kendi davet/kod ve yerel onayını kullanır. Android kaynağında her başlatmada taze MediaProjection sistem onayı ve foreground bildirim, PC/Pi’de doğrulanabilen kilitsiz X11 gerekir. Kilit/izin kaybında durur; Wayland veya bilinmeyen kilit durumu reddedilir. Salt JPEG görüntüdür; mikrofon, ses, fare/klavye, SMS/çağrı veya kurulum yetkisi vermez.

## Doğru paket

[2.2 Akıncı sürüm dosyaları](https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/v2.2): PC için amd64/i386 **ISO**, Raspberry Pi için armhf/arm64 **`.img.xz`**, telefon için `OguzDows-Mobile-2.2-Akinci-debug.apk`. Android minAPI29+ normal **launcher uygulamasıdır, ROM/OTA/GSI değildir**. Önce boş emülatörde dene; günlük telefonunun Telefon/SMS rollerini deneysel paketle değiştirme. Debug imzası koşular arasında değişebilir; eski kişisel veriyi silerek güncellemeyi zorlama.

Eski 2.0/protokol-1 ve 1.x kurulumlar otomatik yükselmez. Aynı ağdaki eski bir cihaz yeni listede uyumlu protokol-2 eş gibi gösterilmez. Yeni sürümde dört imaj ve APK ayrı ayrı gerçekten derlenip doğrulanmalıdır; eski dosyanın adını değiştirmek güncelleme değildir. Fiziksel PC/Pi/telefon, gerçek Wi-Fi donanımı, Pi Zero siyah ekranı ve çok-GiB/pil/performans kabulü ayrıca yapılmalıdır.

## Cardputer ADV de OğuzKöprü eşi

Cardputer ADV firmware'i aynı OğuzKöprü 2 keşif paketini `cardputer` türüyle duyurur. PC, Pi ve telefon onu aynı **Yakındaki cihazlar** listesinde görür. **Araçlar > Köprü** ekranı yakındaki cihazları, bekleyen isteği ve gönderim durumunu gösterir.

- **Almak:** PC/Pi/telefon Cardputer'ı seçip dosya gönderir. Cardputer ekranında **Enter: kabul et** ile onaylanır; dosya `/sdcard/oguz/kopru` altına yalnız SHA-256 doğrulandıktan sonra kaydedilir.
- **Göndermek:** Medya listesinde bir şarkı seç, **Araçlar > Köprü**'de cihazı seç, Enter'a bas.
- Köprü yalnız Wi-Fi bağlıyken açılır. Kapanınca UDP 49771 soketi ve TLS uç noktası birlikte kapanır.
- Sertifika firmware'e gömülüdür; pin tek bir fiziksel cihazı değil **bu firmware derlemesini** adlandırır. Keşif paketi kendini duyurur, doğrulanmış kimlik değildir; yalnız güvendiğin yerel ağda kullan.
- Sınır: dosya başına 64 MiB (PSRAM yok). Fiziksel Cardputer'da henüz denenmedi.
