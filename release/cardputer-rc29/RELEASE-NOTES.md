# OğuzDows rc29 · Radyo Stack Düzeltmesi · Tek Dosya Yükleyici

**Cardputer ADV için deneysel ön sürüm. PC/Pi/Android2.2 yayını değildir.**

## Başlamak için

1. Assets altından **OguzDows-Cardputer-ADV-rc29-Radyo-Stack-Duzeltme.html** indir.
2. Masaüstü Chrome/Edge’de aç; USB veri kablosuyla ADV’yi bağla.
3. SHA-256 kontrolünü bekle, **tam flash silme** onayını ver, USB portunu seç.
4. Yazma ve tam geri-okuma hash doğrulaması bitmeden USB’yi çıkarma.
5. Ayarlar → Wi-Fi ağı ile2,4GHz ağa bağlan; Radyo’dan tek kanal seç.

**Tüm flash/NVS ve mevcut Launcher/Bruce/eski firmware silinir.** Wi-Fi yeniden
girilir. SD kart dosyaları silinmez. Normal Cardputer/başka kart için onay değildir.

- [Sitedeki rc29 kurulumu ve tam rehber](https://peraplusbirpasha.github.io/OguzDows/cardputer/#rc29)
- Assets: **KURULUM-VE-TUSLAR.md** — kurulum, bütün kısayollar, Wi-Fi, radyo,
  hesap makinesi, notlar, SD listesi, hata kaydı ve G0 kurtarma tek tek açıklanır.

## Önemli düzeltme: MP3 neden reset oluşturabilirdi?

rc28’de minimp3 fonksiyonunun otomatik stack’i **16.592bayt**, ses görevinin
**toplam stack’i6144bayt** idi. Bu gerçek derleyici ölçümüyle bir taşma hatasıdır.
Önceki masaüstü decoder testleri cihazın FreeRTOS stack sınırını test etmediği için
bu hatayı kaçırdı. rc29’da aynı fonksiyon **352bayt stack** kullanır.16.256bayt
scratch alanı yalnız MP3 sırasında ayrılır ve çıkışta bırakılır; bellek ayrılamazsa
ses işleyici hata vererek döner. Cihazdan panic logu olmadan her reset bu hataya
bağlanamaz; bu sürüm “hiç reset olmaz” garantisi değildir.

## Yalnız seçilen radyo, tek ağ işi

- Wi-Fi bağlanınca kanalların tümü indirilmez; yalnız seçilen radyo başlatılır.
- İlk HTTPS için saat gerekiyorsa bir defa SNTP; başarıda veya zaman aşımında
  SNTP kapanır. Geçerli saat sonraki kanallarda tekrar kullanılır. TLS doğrulaması korunur.
- Radyo/RSS/saat işleri tek görevde ve tek rezervasyonla; Wi-Fi taraması da
  sıradaki veya çalışan işle çakışmaz.
- HTML/JSON yanıtı decoder’a verilmez. Bozuk MP3 verisi üzerinde aynı yerde
  dönme engeli ve12s çözülemeyen-ses zaman aşımı vardır.

## Revize20 kanal

TRT Haber · TRT Radyo1 · NTV Radyo · TRT FM · Alem FM · Süper FM · PowerTürk ·
PowerTürk Taptaze · Power Pop · JoyTürk · PowerTürk Slow · Baba Radyo · Damar FM ·
Efkar · TRT Türkü · TRT Nağme · PowerTürk Akustik · Rock · Rap · Dans.

Best FM/Slow/Kına/Rap hazır listeden çıkarıldı.20 adres iki sıralı turda yeniden
kontrol edildi;40 gerçek ses örneği üretim decoder’larıyla çözüldü. Sunucu testi
fiziksel cihazda duyulan ses/uzun süreli RF testi değildir. Yayın adresleri değişebilir.
Power kanallarının bazıları256kbps, HLS doğal olarak daha gecikmelidir. Ek transcoding yok.

## Hızlı tuşlar

| Yer | Tuş / işlem |
|---|---|
| Menü | `;` yukarı, `.` aşağı, `,` sol, `/` sağ; Enter seç |
| Menüde geri | Sol üst ters tırnak ` veya Ctrl+Q |
| Radyo oynatıcı | Sol/sağ istasyon, yukarı/aşağı ses, Enter liste, geri durdur |
| Metin | Ctrl+ok imleç; normal ok baskılı tuşlar noktalama yazar |
| Not | Enter yeni satır, Ctrl+S SD’ye kaydet, Ctrl+Q çık |
| Hesap makinesi | İşlemi yaz, Enter veya = hesapla; Ctrl+Backspace temizle |
| Türkçe | Alt/Opt + c/g/i/o/s/u → ç/ğ/ı/ö/ş/ü; Shift büyük eşler |

Fn ve Bluetooth/BLE/HID kapalı. RAM not taslağı güç kesilince kaybolur. Oyunlar,
notlar, hesap makinesi, haberler, menüler ve önceki modal düzeltmeler korunur.

## Test kapsamı

- Xtensa gerçek üretim derleyicisinden stack önce/sonra ölçümleri.
-40 gerçek örnekte eski/yeni decoder PCM hash’leri aynı.
-2.000 bozuk/kesik/rastgele MP3 girdisi ve boş workspace testi.
-92.557 host doğrulaması+NVS,32KiB LVGL dispatcher/parola/hesap geçişleri,
  AAC/TS/RSS, LCD HAL ve taklit Wi-Fi akış testleri.
- Ağ iş rezervasyonu ve SNTP’nin başarı/timeout kapanışı gerçek fonksiyonlardan host testinde.

**Fiziksel Cardputer testi yok.** MP3/AAC kayıplı sıkıştırmadır; kayıpsız ses,
sıfır gecikme, kesintisizlik veya sıfır reset sözü verilmez. İmzalı kararlı
firmware kabulü iddia edilmez. Reset sürerse yükleyicide **Açılış Logunu Oku**
aracıyla panic/backtrace al; özel bilgileri gizleyerek issue aç.

Firmware kaynak commit’i: `a4f3ff2`.
Birleşik BIN: **0x0**, **1.476.224bayt**.
SHA-256: `55f519fd63eedd219000c82a4fc04d8313838ad82459a0ab888eae84d9bb6b56`.
