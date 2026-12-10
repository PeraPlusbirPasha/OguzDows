# rc38 · hız, Dur ve ağ bellek düzeltmeleri

Bu derleme, rc38 arayüzünü açık temaya taşıyıp üç açık şikâyeti kapatır:
MP3/WAV çalarken Dur'un etkisiz kalması, radyonun bağlanmaması ve haberlerin
gelmemesi. Ağ katmanı Archy Radio ve Bruce'un doğrudan HTTP/TLS akış
mimarisine göre sadeleştirildi.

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
  arenada, TLS el sıkışmasından **önce** ayrılır. Parçalanmış iç heap'te
  `AACInitDecoder` başarısız olup radyo sessiz kalmıyor.
- 12 KiB radyo halkası BSS'te sabit; Wi-Fi/TLS sonrası `malloc` yok.
- Akışlar `http://` ve `https://` kabul eder; Icecast'in `206 Partial
  Content` yanıtı geçerli sayılır. Yönlendirme HTTP→HTTPS yükseltebilir,
  HTTPS→HTTP düşüremez.
- Ağ görevi yığını **16 KiB** (önceki kodda 12 KiB kalmıştı). TLS el
  sıkışması artık yığın taşması/reboot üretmiyor.
- HLS/AAC yolu `need_aac` ile önceden belirlenir; doğrudan MP3 akışında
  gereksiz AAC arenası ayrılmaz.
- Wi-Fi bağlı değilse RSS/radyo 70 s beklemeden anında uyarı verir.

## Haberler

- RSS önce CA paketiyle doğrulanır; bellek/sertifika hatasında Archy tarzı
  doğrulamasız profile düşer. Radyo doğrudan doğrulamasız profile gider.
- HTTPS öncesi NTP beklenmiyor. Derleme tarihi ilk isteği başlatır; NTP
  yalnız **Saat Eşitle** işleminde zorlanır.
- RSS hata mesajı HTTP/TLS kodunu ve nedeni gösterir.

## Arayüz

- LCD SPI **40 MHz** (önceki 20 MHz).
- LVGL tema geçişi **0 ms**; menüde sayfa değişiminde yalnız gövde yeniden
  çizilir, üst/alt çubuk yerinde kalır.
- Varsayılan tema **Gündüz · açık**: sıcak kâğıt zemin, taş karolar, koyu
  amber seçim. Gece teması isteyenler için korunur.
- Ana ekran referans tasarımla aynı: metal çerçeve, 4-bit rol simgeleri.

## Doğrulama

- ESP-IDF 5.4.2 `idf.py build`: sıfır uyarı.
- Host testleri: 92 557 doğrulama, 12 modül.
- Birleşik imaj: `oguzdows-cep-cardputer-adv-rc38_0x0.bin`,
  **1.517.616 bayt**, SHA-256
  `5975941696bb845c9658ce3246e1451affb540a0c6f65bf8f0bfab7e31bf4df6`.
- Fiziksel Cardputer ADV testi yapılmadı; bu bir ön sürümdür.
