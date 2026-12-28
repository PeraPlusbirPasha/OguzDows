# rc85 bellek analizi — Cardputer ADV (ESP32-S3FN8, PSRAM yok)

Ölçülen değerler CI derleme çıktısından (`idf.py size`, rc84 koşusu 52295305178)
ve kod denetiminden alınmıştır. Tahmini aralıklar "≈" ile işaretlidir.

## Donanım sınırları

| Kaynak | Toplam | Not |
|---|---|---|
| Flash | 8 MiB | 3× 2 MiB uygulama slotu (factory + ota_0 + ota_1) |
| App imajı (rc84) | 1.696.432 / 2.097.152 bayt | %81 dolu, ~400 KB boş |
| DRAM (S3 iç SRAM) | ~320 KiB | PSRAM yok; tüm heap bu havuzdan |
| **Statik DIRAM kalanı** | **79.145 bayt** (rc84) → **79.169** (rc85) | Boot sonrası heap tavanı (CI kapısı ≥ 60.000) |

Not: rc85 kesintileri statik BSS'i değil **çalışma zamanı tepelerini** vurur
(64 KB'lık indirme işi, TLS'siz HTTP akışları, senkron stop). Statik kalanın
neredeyse aynı kalması beklenen bir sonuçtur; sorun zaten statik değil,
eşzamanlı tahsis tepeleri ve geç boşalan oturumlardı.

## Zorunlu tüketim (dokunulmadılar)

| Kalem | Boyut | Tür |
|---|---|---|
| IDF çekirdeği + sürücüler (.bss/.data) | DIRAM used ≈ 248 KB | statik |
| lwIP statik havuzlar (pbuf/pcb/mbox) | sdkconfig ile sabitlenmiş | statik |
| Wi-Fi statik RX tamponu 4 × ~1,6 KB | ~6,5 KB | statik |
| Görev yığınları: main 4K + lvgl 12K + net 12K + tcpip ~3,5K | ~32 KB | heap (kalıcı) |
| LVGL çizim tamponu 240×8×2 | 3.840 B | heap (kalıcı) |
| mbedTLS SSL_IN 16 KiB + SSL_OUT 4 KiB | 20 KB | heap (yalnız TLS oturumunda) |

Boşta kalan heap (Wi-Fi bağlı, uygulama yok) ≈ 15–35 KB aralığında geziyor;
dinamik Wi-Fi tamponları (RX8/TX8) boşta bırakılıyor, trafikte ~13 KB geri alınıyor.

## Uygulama başına eşzamanlı tepe (rc84, kesintiden önce)

Hesaplama: ring + decoder + iş tamponları + TLS aynı anda.

| Uygulama | Tepe tahsisler | Toplam |
|---|---|---|
| Radyo HTTPS+AACC | ring 16K + AAC arena 21K + mp3_buf 8K + TLS ~26K + http ~4K | ~75 KB |
| Radyo HTTP+MP3 | ring 16K + MP3 scratch ~15K + mp3_buf 8K + http 2K | ~41 KB |
| Radyo top-liste indirme (rc80 işi) | gövde 64K (+32K yedek) + TLS 26K | ~90 KB — **bu yüzden hiç tutmuyordu** |
| Haber çekme | TLS ~26K + http + parser (statik, 0 heap) | ~30 KB (geçici) |

## Bulunan sorunlar ve rc85 düzeltmeleri

1. **Top-liste işi (64 KB tek blok)** kaldırıldı. Katalog flash'a gömüldü
   (77 preset, ~24 KB flash .rodata, 0 bayt SRAM). İndirme işi ve `t` kısayolu silindi.
2. **`oguz_net_stop_radio` asenkrondur**: ring/arena, üretici işi uyandığında
   (ring gönderimi 100 ms, HTTP okuması saniyeler sürebilir) bırakılıyordu.
   Oturum kapısı bu sırada ölçüm yapıp "bellek yetersiz" diyordu.
   rc85: stop senkron — abort + ses görevi onayı + reap bekleme (≤2,5 sn) + settle.
3. **`session_gate` tek retry** yapıyordu (settle + 80 ms). rc85: 4 deneme (settle + 80 ms ×4).
4. **HTTPS istasyonlarında halka 16K → 12K** ile başlanır (TLS payı korunur);
   HTTP istasyonlarında 16K. Katalogda mümkün olan yerde HTTP akışları seçildi.
5. **Wi-Fi dinamik tamponlar** RX 8→6, TX 8→6 (tepe ~6 KB kazanım).
6. **Haber SD önbellek yükleme** 5,7 KB heap kopyası yerine var olan statik
   çalışma alanını kullanıyor (geçici heap tahsisi kalktı).
7. **FM kadran UI'ı kaldırıldı** (canvas + FM yardımcıları ~200 satır); radyo
   standart liste sayfasına döndü. Sayfadan çıkınca (ve BACK) senkron stop +
   oturum sonu + settle ile bellek tazeleniyor.

## Katalog notu

Presetler radio-browser.info'nun `hidebroken=true` (son kontrolde çalışan)
kayıtlarından ve mevcut çalışan desenlerden (PowerApp, SomaFM, BBC, TRT,
streamtheworld) derlendi. Akış adresleri zamanla değişebilir; SD üzerinden
`/sdcard/station_list.txt` ve `/sdcard/oguz/radyo.json` ile kullanıcı listesi
eklenebilir (mevcut destek korunuyor).
