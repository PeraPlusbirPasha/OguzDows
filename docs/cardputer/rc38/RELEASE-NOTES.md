# OğuzDows Cep rc38 — piksel arayüz, MP3 Dur, radyo ve haber düzeltmeleri

Bu, M5Stack Cardputer ADV (ESP32-S3FN8, 8 MiB flash, PSRAM yok) için deneysel
bir ön sürümdür. Fiziksel cihaz testi yapılmadı.

## Düzeltmeler

- **MP3/WAV Dur:** çözücü çalışma alanı önyüklemede bir kez ayrılır; Dur
  üreticiyi iptal eder ve I2S yalnız ses görevinde kapatılır. Çalma artık
  Dur ile hemen susar.
- **Radyo:** 6 KiB iç halka, 8 HLS parçası, 6 KiB manifest ve statik HTTP
  okuma tamponu. PSRAM'siz kartta TLS için yer açılır. Wi-Fi beklerken basılan
  Dur yutulmaz.
- **Haberler:** ~6 KiB RSS akışı UI görev yığını yerine kilitli tamponla
  devredilir; ağ görevi yığını rahatlar.
- **Arayüz:** metal çerçeve, ay-yıldız, iki satırlı durum çubuğu, 46×22
  simgeler, zeytin metal karolar ve amber seçim köşeleri.

## Dosyalar

- `oguzdows-cep-cardputer-adv-rc38_0x0.bin` — 0x0 birleşik flash imajı
- `oguzdows-rc38-kaynak.zip` — firmware kaynak arşivi (LVGL alt modülü hariç)
- `SHA256SUMS` — SHA-256 listesi; imza değildir

## Kurulum

Tek kurulum alanı: https://peraplusbirpasha.github.io/OguzDows/cardputer/#kurulum

Tam flash/NVS silinir; Launcher/Bruce ve Wi-Fi ayarları kaybolur. SD kart
dosyaları silinmez. Chrome veya Edge ve USB veri kablosu gerekir.
