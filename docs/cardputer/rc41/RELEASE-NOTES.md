# OğuzDows Cep rc41 · Cardputer ADV

**İmzasız test ön sürümü.** ESP-IDF 5.4.2 içinde iki temiz derleme bayt-bayt aynı doğrulandı; `.bin`, `SHA256SUMS` ve build kanıtı `cardputer-v0.2.0-rc41` GitHub Pre-release’inde yayınlandı. Fiziksel Cardputer ADV kabulü ve imzalı kararlı yayın henüz tamamlanmadı.

## Öne çıkanlar

- **Radyo:** 37 aday akış canlı olarak denendi; 6 HLS ve 5 düz `http://` kanalı çıkarıldı. Yerleşik katalogda **26 doğrudan HTTPS MP3 / AAC-LC ADTS** kanalı kaldı.
- **Haber:** Haber sayfası açılınca tek yenileme, boş/erişilemez kategoride TRT Son Dakika yedeği, `/sdcard/oguz/haber.onbellek` çevrimdışı önbelleği.
- **SD:** Her hız denemesinde SPI bus sıfırlanır, başarısız denemede DMA serbest bırakılır, kart sonradan takılırsa 5 sn'de bir yeniden denenir. **Araçlar > SD dosya yöneticisi** tüm dosya türlerini tek klasör seviyesinde gösterir.
- **MP3/WAV:** Dosya başlığı doğrulanıp `minimp3` / PCM WAV yoluyla çalınır. AAC-LC yalnız canlı radyoda çözülür; SD'deki `.aac` dosyaları oynatılmaz.
- **Arayüz:** Üst panelde sol logo + `OĞUZDOWS`, orta tarih/saat, sağda SD / Wi-Fi / pil. Alt panelde yalnızca tek `? Nedir?` tuşu.
- **Bellek / çakışma:** Yeni `oguz_session` yöneticisi her iş başlarken diğer oturumları kapatır, en büyük bitişik heap bloğunu doğrular, tamamlanan oturumları serbest bırakır. Köprü artık Wi-Fi bağlanır bağlanmaz değil, yalnızca kendi ekranında açılır.
- **OğuzKöprü:** Protokol 2 uyumluluğu korunur; 2.1 / 2.2 / 2.3 ISO'ları ile kaynak düzeyinde alıp gönderebilir, 2.0 ile uyumsuzdur.

## rc41 bellek kapısı düzeltmesi

İlk rc41 imajında `oguz_session` iş bütçeleri (radyo 45 KiB, haber/Köprü 40 KiB) yanlışlıkla **tek bitişik heap bloğu** olarak isteniyordu; Wi-Fi/LVGL/FATFS/mbedTLS açıldıktan sonra hiçbir işlem açılamıyordu. Bu imajda bütçeler azaltılmadı; üstüne 8 KiB sistem rezervi ve ayrı bir bitişik-blok kontrolü eklendi. ~9 KiB kalıcı BSS geri alındı, tema hafifletildi. 60 KiB statik DIRAM CI kapısı korundu.

- Kaynak commit: `580851eb6033f5799a6c4a0c12c84d07cd55e6bb`
- ESP-IDF CI: https://github.com/PeraPlusbirPasha/OguzDows/actions/runs/48794972324
- Yeni SHA-256: `9de0ccad7f39942c29f86ff8b73463351332ba9ba665acdf5367514164f00108`
- İmaj boyutu: 1.529.248 bayt

## Açık sınırlar

- Fiziksel cihazda SD mount, MP3 dinleme, cihaz TLS/CA, radyo ve Köprü aktarımı test edilmedi.
- ISO önyükleme ve canlı OğuzKöprü dosya aktarımı yapılmadı.
- `oguz_kopru_cert.h` içindeki sertifika + özel anahtar herkese açıktır; pin cihazı değil derlemeyi tanımlar. Cihaz başına anahtar / TOFU önerilir.
- Sitenin `/cardputer/` sayfası artık rc41 imajını gömer: ayrı `.bin` indirmeden tek düğmeyle kurulum yapılır. Release’ten indirilen `.bin` yalnız M5Burner/esptool kullananlar içindir.

## Doğrulama

`run_host_tests.sh` (92.562 doğrulama + NVS), `run_session_tests.sh` (ASan/UBSan), `run_lcd_hal_tests.sh`, `run_radio_sample_tests.sh`, `validate_catalog.py` ve değişen C dosyaları için sözdizimi denetimi geçti. GitHub Actions içinde ESP-IDF 5.4.2 ile iki temiz derleme bayt-bayt aynı çıktı; SHA-256 `9de0ccad7f39942c29f86ff8b73463351332ba9ba665acdf5367514164f00108`. `run_stream_tests.sh` ortamda `ffmpeg` bulunmadığı için koşulamadı.

Ayrıntılar: `cardputer/RC41_NOTLAR.md`, `cardputer/OGUZDOWS_CARDPUTER_ANALIZ_RAPORU.md`.
