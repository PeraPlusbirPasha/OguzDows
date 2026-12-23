> **OğuzDows 3.0 “Devrim” kaynak sürümü yayında.** Cardputer ADV firmware’i **rc47** (ESP-IDF 5.4.2, siteye gömülü), Android projesinde **minSdk 21** uyumluluk çalışması ve 3.0 web sitesi. PC ISO’ları, Raspberry Pi imajları ve Android APK’sı ise bağımsız denetlenmiş **2.3 “Akıncı”** ikilileri olarak değiştirilmeden sunulur. **[Web sitesi →](https://peraplusbirpasha.github.io/OguzDows/)** · **[Ücretsiz indir →](https://peraplusbirpasha.github.io/OguzDows/indir/)** · [3.0 sürüm notları](docs/releases/v3.0.md) · [3.0 kaynak makbuzu](docs/releases/v3.0-release.json) · [2.3 tam yayın makbuzu](docs/releases/v2.3-release.json).

> **Güncel Cardputer ADV ön sürümü: rc47.** ESP-IDF 5.4.2 ile iki temiz derleme bayt-bayt aynı doğrulandı; fiziksel cihaz kabulü yoktur. Sade üst panel, 26 doğrulanmış doğrudan HTTPS radyo, TRT Haber RSS + SD önbelleği, SD dosya yöneticisi, Oğuz AI ekranı ve tek-görev oturum yöneticisi. **[Tek indirme ve kurulum alanı](https://peraplusbirpasha.github.io/OguzDows/cardputer/#kurulum)** · SHA-256: `13cebc2bbe367992031d0bc10dc1655b4e7083ddf2519405c04bb013f376fe22`. Tam flash/NVS silinir, SD korunur. Fn/Bluetooth/IR yoktur (`CONFIG_BT_ENABLED=n`).

<p align="center">
  <img src="docs/assets/oguzdows-banner.svg" width="100%" alt="OğuzDows 3.0 · Devrim — PC, Raspberry Pi, native launcher ve Cardputer ADV. Cihazını seç, dosyanı gönder.">
</p>

<h1 align="center">OğuzDows 3.0 · Devrim</h1>

<p align="center">
  <b>Türkçe. Hafif. Birbirine yakın.</b><br>
  PC ve Raspberry Pi’de Debian tabanlı Xfce; Android’de ayrı native launcher; Cardputer ADV’de ESP32-S3 cep kabuğu.<br>
  Aynı ağda cihazını adıyla gör. Dosyanı seç. Alıcı bir kez kabul etsin.
</p>

<p align="center">
  <a href="https://peraplusbirpasha.github.io/OguzDows/indir/"><kbd>3.0 · Devrim / tüm güncel paketler</kbd></a>
  &nbsp; <kbd>PC · Pi · launcher APK · Cardputer</kbd> &nbsp; <kbd>OğuzKöprü 2</kbd> &nbsp; <kbd>Türkçe</kbd>
</p>

<p align="center">
  <a href="https://peraplusbirpasha.github.io/OguzDows/"><b>Web sitesi ↗</b></a> &nbsp; · &nbsp;
  <a href="#indir"><b>↓ İndir</b></a> &nbsp; · &nbsp;
  <a href="#ozellikler">Neler var?</a> &nbsp; · &nbsp;
  <a href="#manzaralar">Manzaralar</a> &nbsp; · &nbsp;
  <a href="#performans">RAM ölçümleri</a> &nbsp; · &nbsp;
  <a href="docs/AKINCI-BAGLANTI.md">Bağlantı adımları</a> &nbsp; · &nbsp;
  <a href="https://github.com/PeraPlusbirPasha/OguzDows/issues">Sorun bildir</a>
</p>

---

## 3.0 · Devrim — Kaynak sürümü, rc47 firmware ve API 21 uyumluluğu.

- **Cardputer ADV firmware rc47:** ESP-IDF 5.4.2 / `esp32s3` hedefiyle derlenen `oguzdows-cep-cardputer-adv.bin` (1.560.720 bayt, SHA-256 `13cebc2b…`) siteye gömülüdür; ayrı `.bin` gerekmez. Fiziksel cihaz kabulü yoktur; BLE kapalıdır, classic A2DP/HFP yoktur.
- **Android API 21 uyumluluğu:** `minSdk` 29’dan 21’e indirildi; API 22–29 çağrıları `Build.VERSION.SDK_INT` kontrolleri ve yedek yollarla sarıldı. Yayınlanan APK hâlâ 2.3 Akıncı debug derlemesidir; API 21 emülatör açılışı bu ortamda çalıştırılmadı.
- **3.0 web sitesi ve makbuz:** site yalnız `docs/releases/v3.0-release.json` kaynak makbuzu (2.3 makbuzunun SHA-256 bayt bağı + değişen dosyaların gerçek hash’leri) ile 3.0’a geçer. 3.0 ISO/Pi/APK ikilisi yoktur; indirmeler 2.3 Akıncı’dan değiştirilmeden gelir.

### 2.3 · Akıncı — Cihazını seç, dosyanı gönder.

- **Cardputer ADV OğuzKöprü eşi ve rc45:** cihaz yerel ağda `cardputer` türüyle görünür; kabulde TLS üzerinden SD karta dosya alır (64 MiB sınırı, PSRAM yok). ES8311 ses durdurma tıkırtısı giderildi (6 ms rampa + 12 ms sessizlik), MP3 çalışma alanı yaşam boyu tutulur.
- **Oğuz AI (yerel + web):** hesap makinesi görünümünden ayrılıp 240×135 ekrana özel kaydırılabilir arayüze taşındı; Flash `.rodata` mantık matrisi (0 ek SRAM), doğrudan hesap/birim dönüşümü ve Wi-Fi bağlıyken hafif Wikipedia TR özet desteği içerir.
- **Android Masaüstü Modu ve OğuzDows Pocket:** harici HDMI/kablosuz ekranlar için DeX benzeri masaüstü modu ve düşük bellekli Pi cihazları için doğrudan açılışlı Cep kabuğu eklendi.

### 2.1 · Akıncı — Temel mimari ve yayın doğrulaması

**Yeni OğuzKöprü 2 bağlantı mantığı tüm güncel dağıtımlarda:** aynı güvenilir yerel ağdaki uyumlu ve görünür cihazlar **kendi adları, OğuzDows sürümleri ve PC/Pi/Android varyantlarıyla otomatik görünür**. Davet, parola veya iki ekranda karşılaştırma kodu yoktur.

1. Her iki cihazda OğuzKöprü’yü aç, yerel ağ görünürlüğünü etkinleştir.
2. Cihazı adıyla seç, göndereceğin dosyayı seç veya PC/Pi’de sürükle.
3. Alıcı bir kez **Kabul et / Reddet** seçsin. Kabulden sonra gönderim, SHA-256 doğrulaması ve **kalıcı kayıt otomatiktir**; ayrı Gönder/Kaydet adımı yoktur.

PC/Pi’de **İndirilenler/OguzKopru** veya seçilen klasör; Android’de **İndirilenler/OguzKopru**. Dosya kendiliğinden açılmaz/kurulmaz/çalıştırılmaz; eski dosya ezilmez. Android’de uygulama değiştirmek aktarımı bilerek kesmez: görünür foreground bildirimindeki **Durdur** açık çıkıştır. Kaydedilmiş dosyalar durdurulunca silinmez. [Adım adım kullanım ve sınırlar →](docs/AKINCI-BAGLANTI.md)

**Güvenlik:** ad, OS ve sertifika duyurusu cihazın kendi beyanıdır; doğrulanmış kimlik değildir. TLS seçilen duyurunun sertifikasına sabitlenir. Yalnız güvenilir LAN’da kullan, beklemediğin isteği reddet. Alıcı onayı olmadan dosya kaydı yoktur. 4 GiB/dosya ve 8 dosya/8 GiB kuyruk uygulama sınırıdır, ölçülmüş çok-GiB performansı değildir. Eski, ayrıca onaylı salt-ekran aracı gelişmiş bölümde korunur; uzaktan fare/klavye, SMS/Telecom/kurulum yetkisi vermez.

### Gerçekten yeni paketler, aynı kaynak

İki PC ISO’su (**amd64/i386**), iki Pi SD/USB imajı (**armhf/arm64**) ve **native launcher APK’sı**, **`1f20d0f95c9c7863d913dd1b4d3b1f2a3c573fe2`** kaynağından yeniden derlendi. Ürün **2.1**, protokol **2**, APK **`2.1.0-akinci` / kod21**. Telefon paketi **debug uygulamasıdır, ROM/OTA/GSI değildir**. Deneysel paylaşılan ARM katmanları da ortak kodu alır; evrensel ARM/telefon ROM’u üretildiği iddia edilmez.

**23 başarılı kaynak işi / dört gerçek imaj derlemesi**, dokuz gerçek GTK/UDP/TLS/tek kabul raporu; Android’de **18 zorunlu seçim / 27 native +20 JVM**, eski dört ve yeni iki bağımsız dosya hash’i, MediaStore/arka plan/bildirimden Durdur. Gerçek MediaProjection ve canlı imzalı F-Droid kapıları korundu. **26 yayın dosyasının tamamı ayrı salt-okunur runner’da yeniden indirildi, hash’lendi ve dört imaj tekrar açılıp incelendi.** [Kaynak ve kabul kaydı](docs/releases/v2.1-host.json) · [Yayın denetimi](docs/releases/v2.1-release.json) · [Sürüm notları ve ham kanıtlar](docs/releases/v2.1.md) · [Yayın adımları / kaynak üstverisinin sınırı](docs/releases/v2.1-publication.md).

**Pi’de korunan onarım:** Türkçe **“Xfce dizi ayarı güvenle okunamadı”** hatasının önceki [ARM düzeltmesi 2](https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/v2.0-arm2) onarımı 2.1’dedir. **77 birebir kaynak/varlık hash’i**, gerçek Türkçe Xfconf dizi/tipli yedek/geri alma ve normal kullanıcı tam Xfce kapıları geçti; kişisel paneller sıfırlanmaz. Teknik Bookworm/12, Pi çekirdeği/firmware’i ve ilk kişisel hesap yolu korunur. **Mevcut kurulum ve SD kartlar otomatik güncellenmez.**

**Masaüstü:** native panel/Dock, gerçek koyu/açık uygulama senkronu, PrintScreen, Haber, Mağaza, 16 araçlık Atölye ve altı geri alınabilir Xfce tarzı korunur; gerçek GNOME/Plasma oturumu diye sunulmaz. **Telefon:** native HOME/uygulama arama/widget/kısayollar, Telefon/SMS/rehber ve yerel Rıfkı; bulut AI, mikrofon/ASR/TTS/wake-word etkin değildir. [Launcher kurulumu](mobile/INSTALL.md) · [Gerçek yeni Köprü ekranı](docs/assets/oguzkopru-mobile-v21.webp) (API35 emülatör fixture’ı, fiziksel telefon veya tasarım maketi değil).

> **Sınırlar açık:** Pi Zero/Zero W hesap sonrası siyah ekran bildirimi hâlâ açıktır. Fiziksel PC/Pi/telefon, gerçek Wi-Fi/GPU/SD/SIM ve pil/FPS kabulü yoktur. Kabul koşusunda ANR/çökme yoktu, fakat **2247 ms HWUI beklemesi** gözlendi; kalıcı kararlılık iddia edilmez. [Pi teşhis](docs/PI-ZERO-OTURUM.md) · [Mobil geçmiş](mobile/VERIFICATION.md).

**Tarih korunur:** [2.0](docs/releases/v2.0.md), [ARM1](docs/releases/v2.0-arm1.md)/[ARM2](docs/releases/v2.0-arm2.md), [1.2](docs/releases/v1.2.md), [1.1](docs/releases/v1.1.md) ve [1.0.0](docs/releases/v1.0.0.md) dosyaları değişmedi. Eski imaj/APK yeniden adlandırılmaz; önceki ölçümler yeni sürüm kanıtı değildir.

<a id="indir"></a>

## Cihazına uygun paketle başla

**Güncel tam sürüm: [PC + Pi + native launcher APK · 2.1 Akıncı](https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/v2.1).**

İndirmeler herkese açıktır; GitHub hesabı gerekmez. **Önce CPU mimarisi, sonra RAM seçilir.** `amd64` Intel ve AMD 64 bit PC’ler içindir; düşük RAM tek başına 32 bit imaj seçme gerekçesi değildir.

| Cihazın | Paket | RAM / önemli koşul | Bütünlük dosyası |
| :--- | :--- | :--- | :--- |
| **64 bit PC** · Intel/AMD · ASUS X553M dahil | **[amd64 ISO ↗](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-amd64.iso)** | Canlı/kurucu **1 GiB+**, günlük **2 GiB+**, modern web/ofis **4 GiB+ önerilir**; BIOS / 64 bit UEFI | [SHA-256](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-amd64.iso.sha256) |
| **32 bit PC** · i686/PAE, tarayıcı için SSE2 | **[i386 ISO ↗](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-i386.iso)** | Canlı/kurucu **1 GiB+**, günlük **2 GiB+ önerilir**; yalnız BIOS | [SHA-256](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-i386.iso.sha256) |
| **Pi Zero/1/2**, düşük RAM’li **Zero 2/3** | **[Pi armhf IMG.XZ ↗](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-rpi-armhf.img.xz)** | 512 MB deneysel **mini**, 1 GB **light**; NetSurf temel web. **Zero siyah ekran sorunu açık; Pi 5 için değil** | [SHA-256](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-rpi-armhf.img.xz.sha256) |
| **Pi 4/400/5**; 64 bit uygulama isteyen **Zero 2/3 / Pi 2 rev 1.2** | **[Pi arm64 IMG.XZ ↗](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-rpi-arm64.img.xz)** | Günlük **2 GB+**, modern web/ofis **4 GB+ önerilir**. Eski Zero/Pi 1/erken Pi 2 için değil | [SHA-256](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-rpi-arm64.img.xz.sha256) |
| **Boş API35 x86_64 telefon emülatörü** | **[Launcher APK ↗](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-Mobile-2.1-Akinci-debug.apk)** | MinAPI29, kabul API35/Google APIs/4 GiB QEMU; debug imzalı uygulama, **ROM değildir**. [Kurulum](mobile/INSTALL.md) | [SHA-256](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-Mobile-2.1-Akinci-debug.apk.sha256) |
| **Tarayıcı tasarım laboratuvarı** | [Statik web arşivi ↗](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-Web-2.1-Akinci.tar.gz) | Ayrı yerel tasarım yüzeyi; SIM/native widget/etkin model sunucusu yok | [SHA-256](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-Web-2.1-Akinci.tar.gz.sha256) |

**Pi dosyaları PC ISO’su değildir; fiziksel kart doğrulaması yoktur.** Pi 1’in 256 MB modelleri günlük masaüstü için önerilmez. Telefonlara/diğer ARM kartlarına bu imajları yazmayın. [Tam model/revizyon ve kapasite tablosu →](raspberrypi/README.md)

**APK için:** önce [boş emülatör kılavuzunu](mobile/INSTALL.md) izle; günlük fiziksel telefonunun varsayılan Telefon/SMS uygulamasını değiştirme. HOME ve diğer roller/izinler ayrıdır; ücretli/kişi/ekran işlemleri son yerel onay ister.

### İndir → doğrula → dene

1. **İmajı ve ona ait SHA-256 dosyasını** aynı klasöre indir. Örneğin:
   ```sh
   sha256sum -c OguzDows-amd64.iso.sha256
   # Pi için, sıkıştırılmış dosya üzerinde:
   sha256sum -c OguzDows-rpi-armhf.img.xz.sha256
   ```
   Sonuç `OK` olmalı. [2.1 SHA256SUMS](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/SHA256SUMS) yeni dört imaj + üç APK + web olmak üzere sekiz girdidir. Yalnız bir paket indirdiysen ona ait ayrı checksum’u kullan; indirmediğin dosyaları doğrulanmış sayma. Eski 2.0/ARM checksum listeleri yeni baytları kapsamaz. SHA-256 bütünlük denetimidir; ayrıca imzalı ISO veya zararlı yazılım taraması iddiası yoktur.
2. **PC:** ISO’yu güvendiğin bir imaj aracıyla **4 GB+ USB’ye** yaz. USB’den aç, **OğuzDows’u dene** ile donanımı kontrol et; hazır olunca **OğuzDows’u kur**.
3. **Pi:** `.img.xz` dosyasını Raspberry Pi Imager → **özel imaj** ile **16 GB+ SD/USB’ye** yaz; tercihen 32 GB A1/A2 kart kullan. **Imager kullanıcı/SSH özelleştirmelerini uygulama**; ilk açılışta portun kendi Türkçe kişisel hesap adımını tamamla. [Pi kurulum rehberi →](raspberrypi/README.md)

> [!IMPORTANT]
> **Önce yedek al; yazılan aygıtın içeriği silinir.** PC’de Secure Boot kapalı olmalıdır; 32 bit UEFI desteklenmez. Canlı PC hesabı `oguz` / `oguz`; parolasız yönetici yetkisi yalnız canlı ortam içindir. Kurulu PC’de kişisel hesap belirlenir ve canlı hesap temizlenir. **Pi’de ortak hesap/otomatik giriş/parolasız sudo yoktur; SSH varsayılan kapalıdır.** Yeni imaj mevcut kurulumu kendiliğinden yükseltmez.

[2.1 kaynak/dosya manifesti](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/release-manifest.json) · [26 JSON + gerçek paylaşım JPEG’i](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/test-evidence.tar.gz) · [Önceki 2.0](docs/releases/v2.0.md) · [Önceki ARM2](docs/releases/v2.0-arm2.md) · [Önceki v1.2](docs/releases/v1.2.md) · [v1.1 yayını](https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/v1.1) · [Korunan v1.0.0](https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/v1.0.0)

<a id="ozellikler"></a>

## Tanıdık hissettirir. Kendi karakterini taşır.

| Gündelik kolaylık | OğuzDows dokunuşu |
| :--- | :--- |
| **🇹🇷 Baştan sona Türkçe**<br>Türkçe Q klavye, İstanbul saat dilimi, anlaşılır karşılama ve OğuzDows kimliği taşıyan kurulum ekranları. | **🪶 Hafif Xfce masaüstü**<br>Opak ve okunaklı panel/başlıklar; varsayılan kapalı görsel efektler. Mağaza ve güncelleyici için otomatik başlayan süreç yok. |
| **🔧 OğuzDows Güncelleyici**<br>Önce paket/sürüm planını gör, sonra açık onay ve yönetici doğrulamasıyla ilerle. Donanımla eşleşen firmware önerilerini incele. | **📦 Uygulamalar, sen isteyince**<br>Yerel C/GTK mağaza: önce plan/izin, sonra koşullu kurulum ve ayrı Aç. Uygun mimaride kullanıcı Flatpak/Flathub; gelişmiş GNOME Yazılımlar seçeneği. Snap yok; otomatik indirme kapalı. |
| **🎨 Altı farklı tarz**<br>OğuzDows/XP, KDE, GNOME/Ubuntu, Klasik Xfce, elementary esintili Mac ve ortalı Windows 11: aynı hafif masaüstünde geri alınabilir düzenler; bağımsız açık/koyu tema. | **🐾 Rıfkı yanında**<br>İsteğe bağlı, hafif Van kedisi rehber; çevrimdışı Türkçe yazılı yardım ve yerel konuşma kayıtları. Mikrofon veya ağ üzerinden sohbet yok. |

**İnce dokunuşlar:** yerel hareketli **tespih imleci**, **nazar boncuğu pil göstergesi**, ay-yıldızlı açılış animasyonu, güvenli görüntü / düşük bellek önyükleme seçenekleri ve **20 kültür duvar kâğıdı**. Hafif C/GTK Haber, otomatik ağ isteği olmadan RSS/Atom özetlerini ve çevrimdışı önbelleği gösterir.

**Kurulumda sürpriz değil, açık sonuç:** kurucu başarı, iptal, hata ve doğrulanamayan sonucu ayırır; sonuç ekranı kendiliğinden kaybolmaz. Yeniden başlatma ayrıca onay ister. Ek sürücü uyarısı, temel kurulum başarısı gibi sunulmaz.

### Biraz da bizden

| Araç | Ne yapar? |
| :--- | :--- |
| **🍵 Çay Molası** | Kısa bir nefes için istek üzerine açılan mola aracı. |
| **⌨️ Türkçe Hızlı Yazım** | `I/ı` ve `İ/i` dahil Türkçe yazım alıştırmaları. |
| **🎒 Heybe** | Senin seçtiğin klasörlerden yerel yedek arşivi oluşturur. |
| **🤝 İmece** | Seçtiğin dosyaları paylaşmaya hazır yerel bir ZIP’e koyar. |

Bu araçlar kendiliğinden dosya yüklemez, paylaşmaz veya kaynak silmez. Heybe/İmece arşivleri **şifreli değildir**; özel içeriklerini kontrol et.

<a id="manzaralar"></a>

## Masaüstünde Türkiye’den izler

<table>
  <tr>
    <td width="33%" align="center"><a href="system/usr/share/backgrounds/oguzdows/bogaz-sabahi.jpg"><img src="docs/assets/bogaz-sabahi.jpg" width="100%" alt="Boğaz Sabahı duvar kâğıdı önizlemesi"></a><br><b>Boğaz Sabahı</b></td>
    <td width="33%" align="center"><a href="system/usr/share/backgrounds/oguzdows/kackar-sisi.jpg"><img src="docs/assets/kackar-sisi.jpg" width="100%" alt="Kaçkar Sisi duvar kâğıdı önizlemesi"></a><br><b>Kaçkar Sisi</b></td>
    <td width="33%" align="center"><a href="system/usr/share/backgrounds/oguzdows/kapadokya-isigi.jpg"><img src="docs/assets/kapadokya-isigi.jpg" width="100%" alt="Kapadokya Işığı duvar kâğıdı önizlemesi"></a><br><b>Kapadokya Işığı</b></td>
  </tr>
  <tr>
    <td align="center"><a href="system/usr/share/backgrounds/oguzdows/oludeniz-kiyisi.jpg"><img src="docs/assets/oludeniz-kiyisi.jpg" width="100%" alt="Ölüdeniz Kıyısı duvar kâğıdı önizlemesi"></a><br><b>Ölüdeniz Kıyısı</b></td>
    <td align="center"><a href="system/usr/share/backgrounds/oguzdows/tuz-golu-aksami.jpg"><img src="docs/assets/tuz-golu-aksami.jpg" width="100%" alt="Tuz Gölü Akşamı duvar kâğıdı önizlemesi"></a><br><b>Tuz Gölü Akşamı</b></td>
    <td align="center"><a href="system/usr/share/backgrounds/oguzdows/ani-kisi.jpg"><img src="docs/assets/ani-kisi.jpg" width="100%" alt="Ani Kışı duvar kâğıdı önizlemesi"></a><br><b>Ani Kışı</b></td>
  </tr>
</table>

Bu altı önizleme, **20 kültür görselli** galeriden bir seçkidir. Her manzaranın sağ altında **OğuzDows logosu** bulunur. 1920×1080 yerel görseller; ağdan indirme veya sürekli çalışan slayt servisi yoktur. Özel duvar kâğıdın korunur.

<sub>Bu altı önizleme yapay zekâ üretimidir; galerinin tamamı 16 AI görsel + 4 özgün çizimdir. Bunlar gerçek kamera fotoğrafı veya birebir coğrafi belge değildir. Bu galeri masaüstü ekran görüntüsü değil, paketlenen duvar kâğıtlarının önizlemesidir. [Görsel ve ses kaynakları →](artwork/README.md)</sub>

<a id="performans"></a>

## Hafiflik, yalnızca bir sıfat değil

**2.1 / `1f20d0f` ISO’larından** hazırlanan özel disklerde gerçek tam Xfce ölçümü; yeni dosyalar, yeni ölçümler:

| İmaj · en yüksek kullanım (decimal MB) | 512 MiB VM | 1024 MiB VM | 2048 MiB VM |
| --- | ---: | ---: | ---: |
| **amd64** | **294.4** | **492.2** | **516.8** |
| **i386** | **211.0** | **408.1** | **483.1** |

Ağsız QEMU/TCG · 2 sanal CPU/std VGA · **120 saniye yerleşme + 5 saniye aralıklı 6 örnek**, `MemTotal − MemAvailable`. Rehber/Rıfkı/Mağaza/Haber/compositor kapalı; 512/1024 MiB’de OOM yokluğu ve kullanılabilir RAM payı zorunlu. Fiziksel PC/Pi/telefon veya gerçek GNOME/Plasma için ölçüm değildir. **512 MiB boşta açılış, canlı kurucu veya modern tarayıcı konforu demek değildir.** [2.1 yöntem ve ham kanıt →](docs/releases/v2.1.md)

<details>
<summary>Tarihsel 1.2 ölçümleri — 2.1 sayıları değildir</summary>

**Yayımlanmış v1.2**, `dc92fe9` ISO içeriğinden hazırlanan özel test diskinde gerçek **tam Xfce oturumu** ile ölçüldü; eski sürüm sayıları kullanılmaz.

| İmaj · en yüksek kullanım (decimal MB) | 512 MiB VM | 1024 MiB VM | 2048 MiB VM |
| :--- | ---: | ---: | ---: |
| **amd64** | **290.0 MB** | **474.8 MB** | **507.2 MB** |
| **i386** | **191.9 MB** | **413.7 MB** | **471.5 MB** |

**Koşullar:** ağsız QEMU/TCG · 2 sanal CPU/std VGA · 120 saniye yerleşme + 5 saniye aralıklı 6 örnek. `MemTotal − MemAvailable`, RSS toplamı değil. Rehber/Rıfkı/Mağaza/Haber ve compositor kapalı; 512/1024 MiB'de OOM yokluğu ve `max(32 MiB, MemTotal/10)` kullanılabilir pay kapıları geçti.

**512 MiB'de boşta Xfce'nin açılması, kurucu/tarayıcı/ofisin rahat çalışacağı anlamına gelmez.** Fiziksel PC, Pi ve gerçek KDE/GNOME bu RAM ölçümünün kapsamında değildir. [1.2 ölçüm/test sınırları](docs/releases/v1.2.md) · [Tarihsel 1.1](docs/V1.1-TEST-KANITI.md) · [v1.0.0](docs/MASAUSTU-TEST-KANITI.md)

</details>

### Donanım için kısa rehber

| | Beklenti |
| :--- | :--- |
| **İşlemci** | amd64 için 64 bit x86; i386 için i686/PAE, tarayıcı için SSE2. |
| **Bellek** | Günlük kullanım için **en az 2 GiB önerilir**. Canlı ortam/kurucu en az 1 GiB kontrolü yapar; tarayıcı/ofis ek bellek ister. |
| **Disk** | Kurulumda en az **12 GiB boş alan** kontrol edilir; uygulama ve dosyaların için ek yer ayır. |
| **Önyükleme** | amd64 BIOS + 64 bit UEFI; i386 BIOS. **Secure Boot kapalı** olmalı. |
| **Eski aygıtlar** | Eski görüntü/ağ firmware’leri ve lisans onaylı çevrimdışı ek sürücü akışı. Her donanım için uyumluluk garantisi yoktur. |

Siyah ekranda **güvenli görüntü**, az bellekte **düşük bellek** açılışını dene. Donanım merkeziyle sürücü durumunu incele; rastgele depolardan sistem/çekirdek paketi karıştırma. [Sürücü ve kurulum ayrıntıları →](docs/TEKNIK-REHBER.md#eski-cihazlar-ve-sürücüler)

## Senin sistemin, senin kararın

- **Onay önce gelir.** Kurulum, ek sürücü, güncelleme ve isteğe bağlı depo işlemlerinde açık kullanıcı/yönetici onayı gerekir. Heybe/İmece dosyalarını otomatik göndermez.
- **Pardus kanalı varsayılan kapalıdır.** Yalnızca uygun amd64/trixie tabanında, sabit anahtar ve güncel imza/mimari/tarih/pin denetimleriyle dar uygulama listesi değerlendirilir. Genel sistem deposu karıştırılmaz.
- **KDE/GNOME tarzı ≠ gerçek KDE/GNOME.** Altı tarz Xfce görünümüdür. Gerçek masaüstleri amd64 / ARM64’te ayrıca, daha yüksek kaynak beklentisi ve onaylı paket planıyla sunulur; gerçek giriş oturumları henüz doğrulanmadı.
- **Sınırlar saklanmaz.** İmzalı APT ile Flatpak/GNOME Software bileşen kurulumu ayrı CI kaplarında geçti; etkileşimli Polkit, Flathub uygulaması indirme/çalıştırma, şifreli tam kurulum ve fiziksel aygıt kapsamı ayrı kalır. i386/eski ARM için Flathub kapsamı varsayılmaz.
- **Rıfkı bilinçli olarak hafiftir.** Pencere takip eden ağır animasyonlar kaldırıldı. Konuşmalar yapay zekâ ile hazırlanmış yerel kayıtlardır; panel rehberleri yerel kayıtlara bağlıdır; değişken hata / haber metni otomatik seslendirilmez.

[Masaüstü ve bakım rehberi →](docs/MASAUSTU-VE-BAKIM.md)

## Raspberry Pi için ayrı bir yol

Zero–5 ailesi için ayrı `armhf` / `arm64` SD/USB imajı akışı bulunur. PC ISO’su Pi’ye yazılmaz; Pi’de ilk açılışta kişisel hesap oluşturulur, ortak canlı parola veya parolasız sudo yoktur.

**Güncel Pi indirmeleri [2.1 Akıncı](https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/v2.1) tam yayınına aittir; portlar deneyseldir.** ARM1176/Cortex-A53 kullanıcı-QEMU + host Xvfb’de 77 kaynak/varlık hash’i, normal kullanıcı tam Xfce, gerçek Türkçe Xfconf/açık-koyu GTK3/duvar kâğıdı pikselleri geçti. Fiziksel Pi açılışı/LightDM/PAM/GPU/performans doğrulaması değildir; **Zero hesap sonrası siyahlık bildirimi açıktır**. [Mimari karşılaştırma →](docs/ARM-MIMARI-VE-PORTLAMA.md) · [Pi rehberi →](raspberrypi/README.md)

## Yeni bir sayfa, yeni bir ana sürüm

```text
v1.0.0  ·  Ay Yıldız — yayımlandı
   ↓
v1.1    ·  Ara güncelleme — PC + Pi yayımlandı
   ↓
v1.2    ·  23 yeni işlev / modern arayüz — PC + Pi yayımlandı
   ↓
v2.0    ·  Akıncı — PC + Pi + native launcher APK / OğuzKöprü
   ├─ v2.0-arm1 · önceki Pi duvar kâğıdı onarımı (arşiv)
   └─ v2.0-arm2 · tarihsel Türkçe tema/dizi onarımı, ürün yine 2.0
   ↓
v2.1    ·  Akıncı — güncel tam yayın / OğuzKöprü 2 / dört yeni imaj + APK
   ↓
v2.2    ·  Akıncı — yayımlandı
   ↓
v2.3    ·  Akıncı — dört imaj + APK aynı kaynaktan yeniden derlendi
   ↓
v3.0    ·  Devrim — kaynak sürümü + Cardputer rc47 + Android API 21 uyumluluğu
```

Bundan sonraki yeni ana yayınlar **v2.0, v3.0, …** olarak ilerler. Bu bir sürümleme düzenidir; takvim veya henüz tamamlanmamış özellikler için söz değildir. **Mevcut v1.0.0 etiketi ve ISO’ları yeniden adlandırılmaz.** Her yeni yayın kendi kaynak commit’i, ISO’ları, SHA-256 dosyaları, Türkçe sürüm notları ve test kanıtlarıyla paylaşılır.

[Yayın ve sürümleme politikası →](docs/SURUM-POLITIKASI.md) · [Tüm yayınlar →](https://github.com/PeraPlusbirPasha/OguzDows/releases)

## Merak edenler ve katkı verenler için

```sh
# ISO üretmeden, çevrimdışı yapılandırmayı incele:
python3 scripts/configure.py --arch amd64 --output /tmp/oguzdows-config

# Test bağımlılıkları hazırken yerel kontroller:
python3 -m unittest discover -s tests -p 'test_*.py' -v
```

Tam ISO derlemesi root, ağ ve yeterli disk alanı gerektirir. Hazırlık adımları, test ortamı, kaynak düzeni ve temizlik kuralları **[teknik rehberde](docs/TEKNIK-REHBER.md)**. Çalışan bir ISO/Pi işi yeni bir iş geldi diye iptal edilmez.

| Yol gösterici | İçerik |
| :--- | :--- |
| [Web sitesi ve ücretsiz görünürlük](docs/WEB-VE-GORUNURLUK.md) | GitHub Pages, sayfa/SEO altyapısı, Search Console adımları ve ücretsiz tanıtım planı. |
| [Teknik rehber](docs/TEKNIK-REHBER.md) | Derleme, kurulum güvenliği, eski sürücüler, Rıfkı ve geliştirici testleri. |
| [Masaüstü ve bakım](docs/MASAUSTU-VE-BAKIM.md) | Mağaza, güncelleyici, tarzlar, kültür araçları ve depo güveni. |
| [macOS esintisi ve WacOS incelemesi](docs/MAC-GORUNUM-VE-WACOS.md) | Kaynak geliştirmesi: yerel hızlı arama, denetim merkezi ve Dock; lisans nedeniyle bağımsız uygulama. Mevcut 2.1 imajları güncellenmiş değildir. |
| [3.0 Devrim kaynak sürümü](docs/releases/v3.0.md) | rc47 gömülü firmware, Android API 21 uyumluluğu, kaynak makbuzu ve 2.3 Akıncı ikilileri. |
| [2.3 Akıncı tam yayını](docs/releases/v2.3.md) | Aynı kaynaktan dört imaj + APK; bağımsız 26 dosya denetimi. |
| [2.1 Akıncı indirme ve test kanıtı](docs/releases/v2.1.md) | Aynı kaynaklı dört yeni imaj + APK, kodsuz cihaz seçimi ve bağımsız 26 dosya/dört imaj denetimi. |
| [Tarihsel 2.0 Akıncı indirme ve test kanıtı](docs/releases/v2.0.md) | Aynı kaynaklı dört imaj + native APK/web, onaylı bağlantı, düşük RAM/ABI ve 26 dosyalı yayın denetimi. |
| [Tarihsel ARM düzeltmesi 2](docs/releases/v2.0-arm2.md) | Türkçe Xfconf dizi/tema hatası, gerçek tipli yedek/geri alma ve ayrı 11 dosyalı denetim. |
| [Tarihsel ARM düzeltmesi 1](docs/releases/v2.0-arm1.md) | Önceki duvar kâğıdı onarımı; bu Türkçe dizi düzeltmesini içermez, dosyaları korunur. |
| [Mobil kurulum ve geçmiş](mobile/INSTALL.md) | Debug APK, gerçek emülatör kabulü ve açık fiziksel SIM/ROM/AI sınırları. |
| [Tarihsel 1.2](docs/releases/v1.2.md) | Önceki dört imaj, 23 işlev ve değişmeyen yayın kanıtı. |
| [Tarihsel 1.1 kanıtı](docs/V1.1-TEST-KANITI.md) | Önceki imajların değişmeyen kaynak, ölçüm ve test sınırları. |
| [Kurulum karşılaştırması](docs/KURULUM-KARSILASTIRMA.md) | Kali/Linux Mint kaynak incelemesi ve kurulum kontrollerinin gerekçeleri. |
| [Raspberry Pi](raspberrypi/README.md) | ARM hedefleri, ilk hesap, güvenlik ve fiziksel test sınırları. |

Bir sorun bildirirken cihaz modelini, ISO mimarisini/sürümünü ve kişisel bilgileri ayıklanmış hata çıktısını ekle. Donanım raporun **kendiliğinden gönderilmez**.

---

<sub>OğuzDows PC tabanı amd64 için Debian trixie, i386 için Debian bookworm’dur. Xfce, Calamares, GNOME Software, Flatpak ve diğer üçüncü taraf bileşenlerin köken, telif ve lisans bilgileri korunur. Ürün kimliği, bu bilgileri gizlemek anlamına gelmez.</sub>

<p align="center"><b>Biraz Anadolu. Biraz merak. Bolca emek.</b><br><sub>OğuzDows 3.0 · Devrim</sub></p>
