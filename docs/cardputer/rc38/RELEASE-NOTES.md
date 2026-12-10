# rc38 · hız, Dur ve ağ bellek düzeltmeleri

Bu derleme, rc38 arayüzünü koruyup üç açık şikâyeti kapatır: MP3/WAV
çalarken Dur'un etkisiz kalması, radyonun ses vermemesi ve haberlerin
gelmemesi. Ayrıca menü geçişleri hızlandırıldı.

## MP3/WAV Dur

- `oguz_audio_stop()` artık komut sırası numarasını (`s_stop_at`) yazar.
  Çalma komutu kuyruktan alındıktan hemen sonra basılan Dur, `s_abort`
  yarışı yüzünden yutulmuyor.
- Kuyrukta bekleyen çalma komutları sahipliklerini iade eder; radyo
  oturumu kilitli kalmaz.
- Hoparlör Dur anında I2C ile sessize alınır; I2S kanalını yalnız
  `audio_task` kapatır. Ses 200 ms içinde kesilir.

## Radyo

- AAC çözücü 120 B + 20,8 KiB iki ayrı `malloc` yerine tek **21 KiB**
  arenada, TLS el sıkışması ve 6 KiB halka tamponundan **önce** ayrılır.
  Parçalanmış iç heap'te `AACInitDecoder` başarısız olup radyo sessiz
  kalmıyor.
- Ağ görevi yığını **16 KiB** (önceki kodda 12 KiB kalmıştı). TLS el
  sıkışması artık yığın taşması/reboot üretmiyor.
- HLS/AAC yolu `need_aac` ile önceden belirlenir; doğrudan MP3 akışında
  gereksiz AAC arenası ayrılmaz.
- Wi-Fi bağlı değilse RSS/radyo 70 s beklemeden anında uyarı verir.

## Haberler

- HTTPS öncesi NTP beklenmiyor. Derleme tarihi sertifika tarih denetimine
  yettiği için RSS/radyo ilk saniyede başlar; NTP yalnız **Saat Eşitle**
  işleminde zorlanır.
- RSS hata mesajı HTTP/TLS kodunu ve nedeni gösterir.

## Arayüz

- LCD SPI **40 MHz** (önceki 20 MHz).
- LVGL tema geçişi **0 ms**; menüde sayfa değişiminde yalnız gövde yeniden
  çizilir, üst/alt çubuk yerinde kalır.
- Ana ekran referans tasarımla aynı: metal çerçeve, zeytin karolar, amber
  seçim, 4-bit rol simgeleri.

## Doğrulama

- ESP-IDF 5.4.2 `idf.py build`: sıfır uyarı.
- Host testleri: 92 557 doğrulama, 12 modül.
- Birleşik imaj: `oguzdows-cep-cardputer-adv-rc38_0x0.bin`,
  **1.518.272 bayt**, SHA-256
  `e579c2bb13488d399e6b9e34893171b2b90343603eb575491ad47e7d841e06bf`.
- Fiziksel Cardputer ADV testi yapılmadı; bu bir ön sürümdür.
