# OğuzDows Cep rc41 · Cardputer ADV

**Kaynak düzeyinde test ön sürümü.** Fiziksel Cardputer ADV kabulü, ESP-IDF 5.4.2 ile temiz derleme ve imzalı kararlı yayın henüz tamamlanmadı. Bu notlar, GitHub Release ve site duyurusu için hazırlanmıştır; indirilebilir `.bin` üretimi GitHub Actions içindeki iki tekrarlı derleme adımına bırakılmıştır.

## Öne çıkanlar

- **Radyo:** 37 aday akış canlı olarak denendi; 6 HLS ve 5 düz `http://` kanalı çıkarıldı. Yerleşik katalogda **26 doğrudan HTTPS MP3 / AAC-LC ADTS** kanalı kaldı.
- **Haber:** Haber sayfası açılınca tek yenileme, boş/erişilemez kategoride TRT Son Dakika yedeği, `/sdcard/oguz/haber.onbellek` çevrimdışı önbelleği.
- **SD:** Her hız denemesinde SPI bus sıfırlanır, başarısız denemede DMA serbest bırakılır, kart sonradan takılırsa 5 sn'de bir yeniden denenir. **Araçlar > SD dosya yöneticisi** tüm dosya türlerini tek klasör seviyesinde gösterir.
- **MP3/WAV:** Dosya başlığı doğrulanıp `minimp3` / PCM WAV yoluyla çalınır. AAC-LC yalnız canlı radyoda çözülür; SD'deki `.aac` dosyaları oynatılmaz.
- **Arayüz:** Üst panelde sol logo + `OĞUZDOWS`, orta tarih/saat, sağda SD / Wi-Fi / pil. Alt panelde yalnızca tek `? Nedir?` tuşu.
- **Bellek / çakışma:** Yeni `oguz_session` yöneticisi her iş başlarken diğer oturumları kapatır, en büyük bitişik heap bloğunu doğrular, tamamlanan oturumları serbest bırakır. Köprü artık Wi-Fi bağlanır bağlanmaz değil, yalnızca kendi ekranında açılır.
- **OğuzKöprü:** Protokol 2 uyumluluğu korunur; 2.1 / 2.2 / 2.3 ISO'ları ile kaynak düzeyinde alıp gönderebilir, 2.0 ile uyumsuzdur.

## Açık sınırlar

- Fiziksel cihazda SD mount, MP3 dinleme, cihaz TLS/CA, radyo ve Köprü aktarımı test edilmedi.
- ISO önyükleme ve canlı OğuzKöprü dosya aktarımı yapılmadı.
- `oguz_kopru_cert.h` içindeki sertifika + özel anahtar herkese açıktır; pin cihazı değil derlemeyi tanımlar. Cihaz başına anahtar / TOFU önerilir.
- Sitedeki mevcut yükleyici hâlâ rc40 imajını gömer; rc41 için Release'ten indirilen `.bin` seçilmelidir.

## Doğrulama

`run_host_tests.sh` (92.562 doğrulama + NVS), `run_session_tests.sh` (ASan/UBSan), `run_lcd_hal_tests.sh`, `run_radio_sample_tests.sh`, `validate_catalog.py` ve değişen C dosyaları için sözdizimi denetimi geçti. `run_stream_tests.sh` ortamda `ffmpeg` bulunmadığı için koşulamadı.

Ayrıntılar: `cardputer/RC41_NOTLAR.md`, `cardputer/OGUZDOWS_CARDPUTER_ANALIZ_RAPORU.md`.
