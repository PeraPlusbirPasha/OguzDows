# OğuzDows 2.1 · Akıncı — launcher’ı kur

**2.1 yayımlandı:** APK aynı kaynaklı PC/Pi imajlarıyla kabul edildi; 26 yayın dosyası ayrı salt-okunur runner’da yeniden indirilip hash’lendi ve dört imaj tekrar incelendi. [Gerçek yayın makbuzu](../docs/releases/v2.1-release.json).

**Gerçek APK sürümü `2.1.0-akinci`, versionCode `21`.** Kotlin/Compose HOME, altı mobil düzen, gerçek sistem Ayarları/rehberi, Telefon/SMS/Mağaza/widget ve yeni OğuzKöprü 2. **Debug imzalı normal uygulamadır; telefon ROM’u, OTA, GSI veya ISO değildir.**

## 1. Kalıcı yayın dosyasını indir

### [OguzDows-Mobile-2.1-Akinci-debug.apk](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-Mobile-2.1-Akinci-debug.apk)

[Tüm PC / Pi / APK dosyaları](https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/v2.1) · [APK SHA-256](https://github.com/PeraPlusbirPasha/OguzDows/releases/download/v2.1/OguzDows-Mobile-2.1-Akinci-debug.apk.sha256) · [Yeni bağlantı adımları](../docs/AKINCI-BAGLANTI.md)

| Dosya | Ne için? |
| --- | --- |
| **`OguzDows-Mobile-2.1-Akinci-debug.apk`** | Ana launcher, **24.598.976 bayt** |
| `OguzDows-Mobile-2.1-Akinci-tests.apk` | Instrumentation testleri; günlük uygulama değildir |
| `OguzDows-inert-install-fixture.apk` | Kurulum/widget testlerinin etkisiz örneği; elle kurmana gerek yok |
| `APK-SIGNATURE.txt`, `MOBILE-BUILD.txt`, `SHA256SUMS`, `release-manifest.json` | İmzacı özeti, kaynak SHA’sı, boyutlar/hash’ler ve test kökeni |
| `OguzDows-Web-2.1-Akinci.tar.gz` | Ayrı statik tarayıcı tasarım laboratuvarı; APK/ROM veya etkin AI sunucusu değildir |

Kaynak **`1f20d0f95c9c7863d913dd1b4d3b1f2a3c573fe2`**. [Tam kabul koşusu 46197879937](https://github.com/PeraPlusbirPasha/OguzDows/actions/runs/46197879937): **18/18 seçimde 27/27 native +20/20 JVM**, lint **0 hata / 50 uyarı / 1 bilgi**. Önceki dört ve yeni iki bağımsız PC↔Android dosya hash’i, gerçek Kabul et/MediaStore/Activity arka planı/bildirimden Durdur, MediaProjection ve canlı imzalı F-Droid kapıları geçti. [Kaynak/native makbuzları](../docs/releases/v2.1-host.json) · [Bağımsız yayın denetimi](https://github.com/PeraPlusbirPasha/OguzDows/actions/runs/46211034484). Bunlar fiziksel telefon veya Wi-Fi kanıtı değildir.

Kalıcı Release, 14 günlük [Actions artifact’ından](https://github.com/PeraPlusbirPasha/OguzDows/actions/runs/46197879937/artifacts/15284986101) ayrıdır. ZIP digest’i APK hash’i değildir.

## 2. İndirdiğin kopyayı doğrula

Ana APK’nın SHA-256 değeri:

```text
fd3ff3dedd911fdb8d10ceeb5a5a74cda0174819f8ba5fdfbea095e074382d15
```

APK ile ona ait `.sha256` dosyasını aynı klasöre indir:

```sh
sha256sum -c OguzDows-Mobile-2.1-Akinci-debug.apk.sha256
```

Windows PowerShell:

```powershell
Get-FileHash .\OguzDows-Mobile-2.1-Akinci-debug.apk -Algorithm SHA256
```

Değer farklıysa kurma. Hash malware taraması değildir; debug imzası üretim imzası/Play sertifikası değildir. Koşular arasında test anahtarı değişebilir: eski debug kuruluma güncelleme garantisi yoktur. İmza uyuşmazlığı için günlük telefon verilerini silme; temiz emülatör kullan.

## 3. Boş emülatöre kur ve ana ekran yap

Android Studio AVD Manager’da **Pixel 6 · API 35 · Google APIs · x86_64 · 4 GB RAM** oluştur. Bu Play Store imajı değildir. APK’nın asgari API’si 29’dur; kabul matrisi yalnız API35/x86_64’tür. Başka API/ARM/OEM’ler ayrıca sınanmalıdır.

Fiziksel telefonlarını adb’den ayır. `adb devices` başka bir `emulator-*` numarası gösterirse aşağıdaki numarayı değiştir. **QEMU çıktısı `1` değilse devam etme.**

```sh
adb devices
adb -s emulator-5554 shell getprop ro.kernel.qemu
# Çıktı 1 olmalı.
adb -s emulator-5554 install -t OguzDows-Mobile-2.1-Akinci-debug.apk
adb -s emulator-5554 shell am start -n org.oguzdows.mobile/.LauncherActivity
```

1. **Ana ekran yap** → sistem seçiminde OğuzDows’u onayla. Alternatif: Ayarlar → Uygulamalar → Varsayılan uygulamalar → Ana ekran.
2. HOME hareketi gerçek native OğuzDows’a dönmeli; ana ekran WebView değildir. Günlük araçların bir kısmı çevrimdışı paketli modüldür.
3. Telefon/SMS, HOME’dan **ayrı rollerdir**. Yalnız boş emülatörde seç; alıcı/metin/ücret için son yerel onay ayrıca gerekir. Rol seçimi arama/mesaj başlatmaz.
4. Rehber okuma/yazma ve her yeni ekran paylaşımının sistem izni ayrıdır. İptal edilen işlem yapılmış sayılmaz.
5. Çıkmak için Varsayılan uygulamalar → Ana ekran’da stok launcher’ı seç. Root, bootloader açma veya flash gerekmez.

## 4. PC / Pi / telefon bağla

Yeni **2.1 PC/Pi imajları ve bu APK OğuzKöprü 2 içerir**; eski imajlar kendiliğinden güncellenmez. Her iki cihazı aynı güvenilir yerel ağa bağla ve OğuzKöprü’de görünürlüğü aç. Cihazlar kendi adları, OğuzDows sürümleri ve PC/Pi/Android varyantlarıyla görünür.

1. Listeden cihazını seç.
2. Sistem seçicisinden göndereceğin dosyayı seç.
3. Alıcı bir kez **Kabul et / Reddet** seçsin. Kabulden sonra gönderim, SHA-256 doğrulaması ve kalıcı kayıt otomatiktir; davet/parola/karşılaştırma kodu ya da ayrı Gönder/Kaydet adımı yoktur.

Android hedefi **İndirilenler/OguzKopru**; PC/Pi hedefi aynı klasör veya seçilmiş kayıt dizinidir. Mevcut dosya ezilmez, dosya otomatik açılmaz/kurulmaz. **4 GiB/dosya, 8 etkin dosya/8 GiB kuyruk**, yeterli geçici ve kalıcı alan; bunlar ölçülmüş büyük dosya performansı değildir. Ad/OS/sertifika duyurusu cihazın kendi beyanıdır, doğrulanmış kimlik değildir. Yalnız güvenilir LAN’da kullan; beklemediğin isteği reddet.

**Uygulama değiştirmek aktarımı bilerek kesmez:** görünür bildirimli foreground servis sürdürür. Bildirimdeki **Durdur** görünürlüğü/etkin işleri kapatır; kaydedilen dosyalar kalır. Android süreç öldürmesi, ağ kaybı veya provider/disk hatası yine aktarımı kesebilir. Önce küçük bir dosyayla dene.

Gelişmiş eski salt-ekran aracı yeni dosya akışının bir adımı değildir: her başlangıçta gerçek MediaProjection sistem izni ve foreground bildirim; PC/Pi kaynağı için doğrulanabilir kilitsiz X11 gerekir. **Ses/mikrofon/uzaktan fare-klavye/SMS/kurulum yetkisi yoktur.** [Ayrıntılı bağlantı ve güvenlik](../docs/AKINCI-BAGLANTI.md).

## Ne tamamlandı, ne tamamlanmadı?

- **Var:** gerçek kurulu uygulama arama/başlatma, kalıcı iki kısayol sayfası, en çok iki gerçek AppWidgetHost alanı; medya sesi, kendi pencere parlaklığı ve gerçek Ayarlar bağlantıları; gerçek sistem rehberi, açık onayla kişi ekleme ve Telefon/SMS taslakları; altı mobil düzen/duvar kâğıdı vurgu rengi; yerel, dokunmaya/bağlama tepki veren Rıfkı; native Telefon/SMS ve imzalı F-Droid.
- **Sistem yerine geçmez:** kendi immersive penceresi ve nazar kilit eşlikçisi; SystemUI/bildirim perdesi/güvenli PIN-biyometri cihaz genelinde kaldırılmaz. Üçüncü taraf uygulamalar zorla temalanmaz.
- **AI sınırı:** bulut üretken model, mikrofon/ASR/TTS ve wake-word bağlı değildir. Ücretli hizmet etkinleştirilmedi.
- **Açık performans/otomasyon sınırı:** bu 2.1 kabulünde ürün ANR/çökmesi yoktu, ancak **2247 ms HWUI ana iş parçacığı beklemesi** gözlendi. Önceki 2.0/0.x reddedilen koşular ve sağlık kayıtları [mobil geçmişte](VERIFICATION.md) saklanır; kalıcı ANR/odak/kararlılık çözümü veya fiziksel pil/FPS/RAM kabulü iddia edilmez.
- **Fiziksel kabul yok:** gerçek SIM/operatör/acil arama, MMS/RCS, çoklu SIM/çağrı, tüm rol/izin/süreç ölümü matrisi, GMS/Integrity/bankacılık/DRM/tüm APK uyumluluğu, gerçek pil/RAM/FPS ve PC–telefon–Pi Wi-Fi matrisi açık kalır. 4–6 GB bir ürün hedefidir, ölçülmüş garanti değildir.

**Günlük fiziksel telefonunda varsayılan Telefon/SMS uygulamanı bu deneysel paketle değiştirme.** ROM için cihaz modeli/kod adı ve stok geri dönüş yolu bilinmeden flash hazırlanmaz.

APK ve tam MediaProjection JPEG’i yerel sandbox’ta bağımsız çalıştırılmadı/hash’lenmedi; tam bayt/imza/ham kabul denetimi ayrı GitHub runner’ındadır. Yeni **315×700 native OğuzKöprü önizlemesi** ise kabul edilmiş API35 fixture PNG’sinden alınıp yerelde gerçekten açılıp incelendi: [görsel](../docs/assets/oguzkopru-mobile-v21.webp) · [kaynak/hash/kapsam kaydı](../docs/evidence/nearby-native-ui.json). Fiziksel telefon veya paylaşım karesi değildir. [Doğrulama/geçmiş](VERIFICATION.md).

Önceki [2.0 kabulü](android/evidence/acceptance-5a44de0.json), [0.4](android/evidence/package-7244164.json), [0.3](android/evidence/package-fb6cad5.json) ve [0.2](android/evidence/package-023a89c.json) değişmez; eski APK hash’leri 2.1’e taşınmaz. Cihazlara flash atılmaz.
