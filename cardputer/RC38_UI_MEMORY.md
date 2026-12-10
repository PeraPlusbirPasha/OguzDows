# rc38 · piksel arayüz ve bellek düzeltmeleri

Bu sürüm üç kullanıcı şikâyetini kapatır: MP3/WAV çalarken Dur'un etkisiz
kalması, radyonun açılmaması ve haberlerin gelmemesi. Aynı zamanda ana ekran
referans tasarımla yeniden çizilir.

## MP3/WAV Dur

- `mp3dec_scratch_t` (~7 KiB) artık `oguz_audio_init()` sırasında bir kez
  ayrılır ve firmware ömrü boyunca kalır. Önceki kod her çalmada ayırıp
  bırakıyordu; parçalanmış heap'te `malloc` başarısız olunca Dur yolu sessizce
  ölüyordu.
- `oguz_audio_stop()` üreticiyi de iptal eder (`session->abort`). Böylece ağ
  görevi halka tamponunu doldurmaya devam etmez.
- I2S kanalı artık yalnız `audio_task` içinde kapatılır. Başka görevden
  `i2s_channel_disable()` çağırmak, `i2s_channel_write()` içinde bekleyen
  görevle yarışıyordu.
- Hoparlör, Dur anında I2C ile sessize alınır; ses 200 ms içinde kesilir.

## Radyo

- Halka tamponu 16 KiB yerine **6 KiB** (128 kbps'de ~0,4 sn), HLS parçası
  **8**, manifest **6 KiB**. PSRAM'siz kartta TLS el sıkışmasına yer açılır.
- `xRingbufferCreateWithCaps` yalnız `MALLOC_CAP_INTERNAL` ister; kartta PSRAM
  yokken önce SPIRAM denemesi boşuna başarısız oluyordu.
- Wi-Fi beklerken basılan Dur artık yutulmaz: `s_radio_abort` işin başında
  temizlenir, `wait_for_wifi` sonrasında tekrar sıfırlanmaz.
- HTTP okuma tamponu (2 KiB) ağ görevi yığınından statik alana taşındı; 12 KiB
  yığında mbedTLS el sıkışmasına yer kalır.

## Haberler

- Tamamlanan RSS akışı (~6 KiB) UI görev yığınında kopyalanmaz. Kilitli statik
  tamponla devredilir; `taskENTER_CRITICAL` içinde 6 KiB kopyalama kaldırıldı.
- Ağ görevinin 2 KiB okuma tamponu statik `s_io_buf` oldu.
- Hata durumunda ekranda HTTP/TLS kodu gösterilir.

## Arayüz

- Metal çerçeve, köşe perçinleri, ay-yıldız, iki satırlı kimlik
  (`OğuzDows v1.0` / `Hazır · rc38`), ortada tarih/saat, sağda SD, Wi-Fi ve
  pil göstergesi.
- 70×36 zeytin metal karolar, 46×22 4-bit rol bitmap simgeler ve amber seçim
  köşeleri. Simgeler `cardputer/tools/generate_ui_icons.py` ile üretilir;
  `cardputer/main/oguz_ui_icons.h` elle düzenlenmez.
- Alt bilgi çubuğu sayfa ipucunu ve tuş özetini taşır; toast aynı satırda
  amber renkte görünür.
- Oyun etkinleşince alt bilgi gizlenir ve gövde tam genişliğe geçer; 240×98
  oyun alanı kırpılmaz.

## Doğrulama

- ESP-IDF 5.4.2, `idf.py build`: sıfır uyarı.
- Host testleri: 92 557 doğrulama, 12 modül.
- Site testleri: 27 test.
- Fiziksel Cardputer ADV testi yapılmadı; bu bir ön sürümdür.
