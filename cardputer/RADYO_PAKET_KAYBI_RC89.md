# Cardputer ADV radyo paketi kaybı incelemesi — rc89

Kapsam: `cardputer/main/oguz_net.c` (üretici) ile `oguz_audio.c` (tüketici)
arasındaki canlı radyo yolu. **Bu değişiklikte hiçbir bellek boyutu,
görev yığını, halka kapasitesi veya tampon düzeni değiştirilmedi;**
değişen tek şey `ring_emit()` gönderim mantığıdır. Boyutların aynen
korunduğunu `tests/test_cardputer.py` içindeki
`test_rc89_radio_packet_loss_fix_keeps_every_memory_size_unchanged`
sözleşme testi ve `cardputer/tests/radio_ring_host.py` host testi doğrular.

## Korunan bellek düzeni (değiştirilmedi)

| Kalem | Boyut | Konum |
|---|---|---|
| Radyo halkası (HTTP) | 16 KiB (`RADIO_RING_BYTES`) | `radio_ring_create()` |
| Radyo halkası (HTTPS başlangıç / yedek) | 12 KiB / 8 KiB | `radio_ring_create()` |
| Net görev yığını | 12 KiB | `oguz_net_init()` |
| Ortak okuma tamponu | 4096 B | `s_io_buf` |
| Doğrudan akış okuma tamponu | 1536 B (görev yığınında) | `run_radio_job()` |
| HTTP istemci tamponları | `buffer_size=1024`, `buffer_size_tx=512` | `open_url_once()` |
| MP3 çözüm tamponu | 8192 B (`MP3_BUF_BYTES`) | `oguz_audio.c` |
| AAC arena (BSS) | 21000 B | `oguz_audio.c` |
| Ses görevi yığını | 12 KiB | `oguz_audio_init()` |

## Akış zinciri ve kayıp noktaları

1. **Ağ → üretici:** `esp_http_client_read()` (doğrudan akışta 1536 B
   tampona, pratikte istemci tamponu nedeniyle ≤1024 B; HLS segmentlerinde
   `s_io_buf` 4096 B). Geçici okuma zaman aşımları
   `http_read_retryable()` ile 8 sn'ye kadar yeniden denenir — sağlıklı.
2. **ICY ayrıştırma:** `icy_strip()` yerinde sıkıştırır; metadata bloğu
   okumalar arasında bölünse bile durum korunur — sağlıklı, dokunulmadı.
3. **Üretici → halka (`ring_emit`):** *asıl sorun buradaydı.*
   - Parça (1024 B) halkada yer bulamazsa FreeRTOS BYTEBUF gönderimi
     atomik olarak başarısız olur; eski kod aynı parçayı 100 ms
     aralıklarla 5 sn boyunca yeniden deniyor, süre dolarsa
     `ESP_ERR_TIMEOUT` dönüyordu.
   - Çağıranlar (doğrudan akış döngüsü, HLS segment döngüsü, TS demux)
     bu hatayı **ölümcül** sayıp TLS bağlantısını tamamen kapatıyordu.
     Sonuç: halkanın anlık dolması bile saniyelerce sessizlik +
     yeniden TLS el sıkışması + ön tampon kaybı demekti.
   - Tüketici I2S yazımında (gerçek zamanlı) bloklandığı için halka
     düzenli olarak dolar; yani bu yol nadir değil, akışın doğal
     parçasıydı. Parça boyutu (1024 B) ile halka boş alanı arasındaki
     uyumsuzluk (ör. 800 B boş varken 1024 B'lik parçanın hiç
     sığamaması) beklemeyi uzatıyordu.
4. **Halka → tüketici:** `xRingbufferReceiveUpTo(..., 120 ms)` tek
   çekim deseni (rc41 bilinen-iyi) korundu. Altında kalan boşlukta
   `diag_underruns` sayacı zaten vardı.
5. **Çözücü senkronu:** AAC tarafında `AACFindSyncWord`, MP3 tarafında
   minimp3 çerçeve senkronu kayıp baytlardan sonra kendiliğinden
   toparlanır; bu yüzden *bağlantıyı koparmadan* ara bayt düşürmek,
   koparıp yeniden bağlanmaktan çok daha az kayıp üretir.

## rc89 düzeltmesi (yalnız `ring_emit`)

1. Parça önce **bütün** gönderilir (tüketici tarafı ve verim rc41
   deseninde aynen kalır).
2. ~500 ms baskı sürerse gönderim **512 baytlık dilimlere** bölünür.
   Tüketici halkayı boşaltır boşaltmaz küçük dilim sığar; üretici
   TCP/TLS penceresini uzun süre kilitlemez, sunucu tarafında
   "yavaş istemci" düşmesi gecikir.
3. Eski 5 sn üst sınırı korunur ama süre dolarsa kalan dilim
   **düşürülür** (bayt/bölüm sayacı + bölüm başına tek günlük satırı)
   ve fonksiyon başarılı döner: TLS bağlantısı yaşar, TS demux ve
  segment okuma sürer, çözücü sonraki senkronda toparlanır.
4. Durdurma yolları (`s_radio_abort`, `session->abort`,
   `session->consumer_done`) eskisi gibi **hemen ve katı** `false`
   döner; Stop tepkisi değişmedi.
5. Oturum sonunda `Radio stop` günlüğü artık `dropped=<bayt>/<bölüm>`
   alanını da yazar; sahada teşhis için yeterlidir.

## Doğrulama

- `cardputer/tests/radio_ring_host.py`: üretim `ring_emit` gövdesi
  çıkarılıp sahte atomik halkayla derlenir — bütün gönderim, baskıda
  dilimleme, 5 sn'de düşüş (kopuş değil), katı abort ve olay sayacı
  senaryoları çalışır. `cardputer/tools/run_host_tests.sh` içinde koşulur.
- `tests/test_cardputer.py`: tüm bellek sabitlerinin aynen korunduğunu
  ve eski kopuş satırının kalmadığını kaynak sözleşmesiyle doğrular.
- ESP-IDF derlemesi ve `idf.py size` DIRAM ≥ 60 KiB kapısı CI'da
  (`cardputer.yml`) koşulur; bu değişiklik statik DIRAM'i değiştirmez
  (yeni sayaçlar üç küçük statik değişkendir, heap tahsisi yoktur).
- Fiziksel cihaz üzerinde uzun dinleme kabulü ayrıca yapılmalıdır;
  bu not host/derleme kanıtıdır.
