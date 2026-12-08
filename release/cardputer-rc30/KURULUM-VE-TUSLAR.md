# OğuzDows Cep rc30 — Cardputer ADV kurulum ve tuş rehberi

> **Yalnız M5Stack Cardputer ADV / ESP32-S3 / 8 MiB flash.** Bu, Debian ISO’su
> veya PC kurulumu değildir. Normal Cardputer ve başka kartlar için onay değildir.
> **Ön sürüm / fiziksel cihaz testi yapılmadı.** Host testleri ses, Wi-Fi RF veya
> hiçbir reset olmayacağı garantisi vermez. Çalışan düzenini değiştirmeden yedek al.

## 1. Hangi dosya ne işe yarar?

- `OguzDows-Cardputer-ADV-rc30-Radyo-Stack-Duzeltme.html`: Önerilen **tek dosyalık
  yükleyici**. Firmware, esptool ve kaynak ZIP’i içinde; ek CDN indirmesi yok.
- `oguzdows-cep-cardputer-adv-rc30_0x0.bin`: Geliştiriciler için birleşik flash
  imajı; yazma başlangıcı **0x0**, uygulama bölümü içeride **0x10000**.
- `cardputer-rc30-kaynak.zip`: Firmware kaynak arşivi; üçüncü taraf lisansları dahil.
  LVGL git alt modülü ayrıca alınır. Günlük kullanımda derleme gerekmez.
- `build-evidence.json`: Test sınırları, kaynak commit’i ve firmware SHA-256.
- `SHA256SUMS`: Release dosyalarının SHA-256 listesi. İmza/kimlik belgesi değildir.

## 2. Hazırlık ve veri kaybı uyarısı

1. USB veri taşıyan bir USB-C kablo ve masaüstü **Chrome veya Edge** hazırla.
   Sadece şarj kablosu çalışmaz. Firefox/Safari ve telefon tarayıcısı önerilmez.
2. Önemli ayarları not et ve mevcut firmware’in yedeğini kendi aracınla al.
3. **Tam flash silinir:** Launcher/Bruce/eski firmware ve NVS/Wi-Fi ayarları
   kaybolur. Bu bir launcher içine uygulama ekleme işlemi değildir.
4. SD kart dosyaları silinmez. Yine de önemli SD dosyalarını yedekle.
5. Seri monitör, M5Burner ve aynı USB portunu kullanan diğer araçları kapat.

## 3. Siteden veya tek HTML’den kurulum

1. [Cardputer sayfasına](https://peraplusbirpasha.github.io/OguzDows/cardputer/) git.
2. **rc30 yükleyicisini aç** düğmesine bas. Alternatif: Release’ten HTML’yi indir
   ve dosyayı Chrome/Edge’de aç. Yerel `file://` ile açılışta güvenli bağlam/Web Serial
   yoksa HTTPS sitedeki yükleyiciyi kullan. Uygulama içi önizleme/iframe kullanma.
3. Sayfadaki SHA-256 bütünlük kontrolünün geçmesini bekle.
4. Cardputer ADV’yi USB ile bağla. Doğru cihazı seçtiğini ve **tüm flash’ın
   silineceğini** anladıysan onay kutusunu işaretle.
5. Yükleme düğmesine bas; tarayıcının port seçicisinden Cardputer’ın portunu seç.
   USB erişimi kullanıcı izni gerektirir: bir site bu seçiciyi sessizce atlayamaz.
6. Yazma ve **tam geri-okuma SHA-256 doğrulaması** bitene kadar kabloyu çıkarma.
   Birkaç dakika sürebilir. Başarısız doğrulamayı başarılı kurulum sayma.
7. Otomatik reset uygulanır. Açılmazsa bir kez normal reset/yeniden açmayı dene.
8. Bağlantı kurulamıyorsa sayfanın **G0 kurtarma** yönergesini uygula: cihazı
   kapat/USB’yi ayır, **G0 basılıyken USB’yi tak**, port göründüğünde bırak ve
   tekrar seç. Kartın fiziksel reset/güç düzenine göre bir reset gerekebilir.
   Tanınmıyorsa kablo, port, tarayıcı izni ve işletim sistemi USB sürücüsünü kontrol et.

**İleri seviye esptool örneği:** Doğru portu kendin belirle. Aşağıdaki komutların
ikisi de mevcut kurulumu etkiler; ilk komut **tüm flash’ı siler**.

```sh
python -m esptool --chip esp32s3 --port PORT erase_flash
python -m esptool --chip esp32s3 --port PORT write_flash --flash_mode dio --flash_freq 80m --flash_size 8MB 0x0 oguzdows-cep-cardputer-adv-rc30_0x0.bin
```

Bu örnek HTML yükleyicinin yaptığı tam geri-okuma hash karşılaştırmasının yerine
geçmez. Günlük kullanım için HTML yolu tercih edilir.

## 4. Genel tuşlar — Fn kullanmadan

| İşlem | Tuş |
|---|---|
| Yukarı | `;` üzerindeki yukarı oku veya `W` |
| Aşağı | `.` üzerindeki aşağı oku veya `S` |
| Sol | `,` üzerindeki sol oku veya `A` |
| Sağ | `/` üzerindeki sağ oku veya `D` |
| Seç / aç | `Enter` |
| Geri / ana ekrana dön | Sol üstteki ters tırnak **\`** tuşu, metin dışında |
| Sonraki / önceki liste satırı | `Tab` / `Shift+Tab` |
| Metin alanından iptal / geri | `Ctrl+Q` veya `Ctrl+` sol üst ters tırnak |
| Harf büyüt / sembol | `Shift` (ör. `Shift+8` → `*`, `Shift+=` → `+`) |

**Fn ve Fn’li tüm kombinasyonlar bilinçli olarak kapalıdır.** Bluetooth/BLE/HID
ve uzaktan kumanda özelliği yoktur. Tuş sesi açılışta açıktır; ses oynarken tuş
bipleri araya karışmaz. Uyuyan ekranda ilk tuş yalnız uyandırır, seçimi çalıştırmaz.

## 5. Wi-Fi’ye bağlanma — tek tek

1. Ana ekrandan **Ayarlar** bölümünü aç.
2. **Wi-Fi ağı** seçeneğine gir ve taramanın tamamlanmasını bekle.
3. **2,4 GHz** ağını oklarla seç; `Enter` bas. 5 GHz ağı desteklenmez.
4. Parolayı klavyeden yaz. Büyük harf/sembol için `Shift`; silmek için `Del/Backspace`.
5. Parola alanında `Enter` ile bağlan. İptal için `Ctrl+Q`.
6. “Bağlandı” ve IP alınmasını bekle; sonra radyo bölümüne geç.
7. İlk HTTPS isteğinde saat geçersizse tek seferlik NTP/saat eşitlemesi gerekir.
   NTP bittiğinde istemci kapanır; sonraki kanallar mevcut saati kullanır.
8. Wi-Fi bağlanınca 20 radyo topluca indirilmez. Yalnız seçtiğin kanal açılır.
   Radyo/RSS/saat işi sırasında ikinci ağ işi veya Wi-Fi taraması reddedilebilir;
   bu durumda önce yayını durdur ve işin kapanmasını bekle.

Açık Wi-Fi desteklenir. WEP, WPA2-Enterprise, web girişli captive portal ve her
modem düzeni destekleniyor diye kabul etme. İnternet/NTP engelliyse sertifika
kontrolü atlanmaz; bağlantı hata verebilir.

## 6. Radyo — seç, dinle, değiştir, durdur

1. Ana ekrandan **Radyo** bölümüne gir; SD kart takılı olmasa da20 hazır kanal var.
2. `;` / `.` ile kanalı seç; alt satırda tür ve yaklaşık bit hızı görünür.
3. `Enter` ile **yalnız seçili kanalı** başlat; TLS/ilk saat eşitlemesi birkaç saniye sürebilir.
4. Oynatıcı açıkken **`,` / `/`** (sol/sağ) önceki/sonraki istasyonu seçer.
5. Oynatıcı açıkken **`;` / `.`** (yukarı/aşağı) sesi5’er artırır/azaltır.
6. `Enter` istasyon listesine döndürür; **geri tuşu yayını durdurur**. Listedeki
   **Radyo durdur** satırıyla da durdurabilirsin. Sadece Enter ile listeye dönmek
   durdurma komutu değildir.
7. Yayın açılmıyorsa bir süre hata/zaman aşımı sonucunu bekle, başka kanal seç.
   Peş peşe yükleme veya cihazı silme ilk çözüm değildir.

| Tür | Kanallar |
|---|---|
| Haber / kültür | TRT Haber, TRT Radyo1, NTV Radyo |
| Pop / nostalji | TRT FM, Alem FM, Süper FM, PowerTürk, PowerTürk Taptaze, Power Pop |
| Slow | JoyTürk, PowerTürk Slow |
| Arabesk / türkü | Baba Radyo, Damar FM, Efkar |
| Türkü / sanat müziği | TRT Türkü, TRT Nağme |
| Akustik / rock / rap / dans | PowerTürk Akustik, Rock, Rap, Dans |

Best FM/Slow/Kına/Rap hazır listeden çıkarıldı. Bu, onların her zaman kapalı
olduğu iddiası değildir. Power yayınları yaklaşık256kbps ile daha fazla bant
ister. HLS segment gecikmesi vardır. MP3/AAC sıkıştırmalı yayınlar **kayıpsız**
değildir; sıfır gecikme/kesintisizlik veya yayıncının sürekli erişilebilirliği garanti edilmez.

### Kendi radyo listen — isteğe bağlı

SD kartta `/oguz/radyo.m3u` oluştur (firmware yolu `/sdcard/oguz/radyo.m3u`).
UTF-8 metin, en fazla8 ek kayıt;20 hazır kanalın sonuna eklenir. Örnek şema:

```text
#EXTM3U
#EXTINF:-1,Kanalın görünen adı
https://YAYINCININ-GERCEK-ADRESI/stream.mp3
```

Yukarıdaki örnek adres **çalışan bir kanal değildir**. Gerçek HTTPS MP3/AAC-LC
adresi kullan. SD listesini yenileme tüm yayınları test etmez, yalnız dosyayı okur.
AAC-LC / MP3 ve şifresiz ADTS/MPEG-TS HLS desteklenir. HE-AAC/SBR, fMP4, DRM
ve HTTP’ye düşen yönlendirmeler desteklenmez.

## 7. Hesap makinesi

1. **Araçlar → Hesap makinesi** aç.
2. Klavyeden örneğin `(2+3)*4/2` yaz.
3. `Enter` veya `=` → sonuç `10`.
4. `Del/Backspace` son karakteri siler; `Ctrl+Backspace` tüm işlemi temizler.
5. Metin alanında `Ctrl+,` (sol) da temizler. Çıkmak için `Ctrl+Q`.
6. `+ - * / ( )` ve ondalık nokta desteklenir; virgül noktaya çevrilir.
   Geçersiz işlem/sıfıra bölme hata mesajı verir; cebir/simgesel hesap sistemi değildir.

## 8. Notlar ve Türkçe yazı

1. **Araçlar → Notlar** bölümünde RAM taslağını veya SD notunu seçip `Enter` bas.
2. Normal yaz; `Enter` yeni satır, `Backspace` önceki karakteri siler.
3. **`Ctrl+S`** kaydeder; kalıcı SD kayıt için SD takılı olmalı.
   **RAM taslağı güç kesilince kaybolur.**
4. Yazarken `; , . /` normal noktalama yazar. İmleç için **Ctrl ile** kullan:
   `Ctrl+;` yukarı, `Ctrl+,` sol, `Ctrl+.` aşağı, `Ctrl+/` sağ.
5. Alternatif: `Ctrl+I/J/K/L` yukarı/sol/aşağı/sağ; `Ctrl+H/E` satır başı/sonu;
   `Ctrl+U/O` dört satır yukarı/aşağı.
6. **`Alt` veya `Opt` + `c/g/i/o/s/u`** → `ç/ğ/ı/ö/ş/ü`; Shift ile büyük
   Türkçe eşleri. Parola alanında yanlışlıkla Alt/Opt kullanmamaya dikkat et.
7. `Ctrl+Q` veya `Ctrl+` sol üst ters tırnak ile çık. Kaydetmeden çıkarsan
   taslağın kalıcı olduğunu varsayma. SD indeksleri12 not/12 ses ile sınırlıdır.

## 9. Haberler, medya, oyunlar ve araçlar

- **Haberler:** Sol/sağ ile haber kaynağını seç; üstteki yenileme satırında `Enter`
  ile yalnız seçili RSS kaynağını al. Başlığı açmak için `Enter`, metni kaydırmak
  için yukarı/aşağı, çıkmak için geri. Radyo aktifken önce durdur.
- **Medya:** SD ses dosyasını seçip `Enter` ile oynat. Medya oynatıcıda Enter
  duraklat/devam ettir işlevi görebilir; radyo Enter davranışıyla karıştırma.
  Yerel MP3/WAV desteği bütün ses formatlarının desteklendiği anlamına gelmez.
- **Oyunlar:** Oyun seçicide oklarla seç, `Enter` ile başlat. Ok/WASD yön
  komutları oyuna gider; geri oyun seçicisine döner. Yılan/platform/Tetris/yarış
  deneysel basit oyunlardır; masaüstü sürüm değildir.
- **Kronometre:** Enter başlat/durdur, sağ tuş çalışırken tur kaydı alır, duruyorken sıfırlar; geri çık.
- **Ayarlar:** Parlaklık/ses/tuş sesi ve Wi-Fi seçeneklerini menü üzerinden yönet.

## 10. Reset / sessizlik / bağlantı sorunu olduğunda

1. Hangi sürüm, hangi kanal, Wi-Fi bağlantısından kaç saniye sonra ve hangi tuşta
   olduğunu not et. Sesi sıfırdan yukarı çıkar; başka düşük bit hızlı kanal dene.
2. Yükleyiciyi aç, **Açılış Logunu Oku** aracını kullan ve cihazı bir kez resetle.
3. `reset_reason`, `Guru Meditation`, `Stack canary`, `Backtrace`, `heap` geçen
   bölümleri ve çevresindeki satırları sakla. Parola/SSID/MAC gibi özel verileri
   herkese açık issue’ya göndermeden önce gizle. Firmware dosyasını değil logu paylaş.
4. [GitHub Issues](https://github.com/PeraPlusbirPasha/OguzDows/issues) üzerinden
   raporla. Log olmadan belirli bir fiziksel resetin nedeninin çözüldüğü iddia edilmez.

## rc30 teknik özeti ve dürüst sınırlar

- rc28’de MP3 fonksiyonu16.592bayt stack, toplam ses görevi6144bayt: gerçek
  derleyici ölçümüyle taşma riski. rc30’da aynı fonksiyon352bayt;16.256bayt
  çalışma alanı yalnız MP3 sırasında heap’ten ayrılır ve çıkışta bırakılır.
-20 yayın iki sıralı turda kontrol edildi,40 gerçek örnek decoder testinden geçti.
-2.000 bozuk/kesik/rastgele MP3 girdisi ve boş çalışma alanı güvenli test edildi.
- Kalıcı RAM alanları rc28’le aynı; bu fiziksel boş heap ölçümü değildir.
- Host testleri FreeRTOS cihaz açılışı, I2S hoparlör veya uzun süreli RF testi değildir.
- Ön sürüm imzalı/fiziksel kabulden geçmiş kararlı yayın diye sunulmaz. Diğer
  PC/Pi/Android2.2 yayınlarının “latest” işareti değiştirilmez.
