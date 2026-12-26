# OğuzDows Cardputer ADV · rc50 notları

Bu paket, upstream `rc49` (f947125) üzerine hazırlanmış **özel rc50** değişiklikleridir.
Upstream sürüm `cardputer/CMakeLists.txt` içinde hâlâ `0.2.0-rc37` yazıyor; bu notlarda
kaynak sürümü ile belge arasındaki fark bilinçli olarak korunmuştur (sürüm numarasına dokunulmadı).

## Yapılanlar

1. **Yerel Türkçe AI modeli (`oguz_ai_lm.c`, `oguz_ai_tr_model.h`)**
   - Cihazda çalışan, internet gerektirmeyen istatistiksel kelime-bigram modeli:
     99 cümle, 468 kelime, 542 kenar; tablo tamamen Flash `.rodata` içinde (~18 KB), SRAM ~0.
   - Üretim: xorshift32 ile ağırlıklı zincir, noktalamada durma, iki kelimelik döngü engeli,
     ilk harf büyütme, Türkçe küçük harf (I→ı, İ→i, Ç/Ğ/Ö/Ş/Ü/Â/Î/Û). Aynı prompt + aynı tohum
     daima aynı cümleyi verir; büyük/küçük harf yazımı sonucu değiştirmez.
   - `oguz_ai_query` sırası: mantık matrisi → hesap → birim → bilgi kartı (KB) → SD → **yerel LM** → (Wi-Fi varsa) web özeti.
     LM yanıtı `score 4`, `confidence 25`, `needs_web = true` ile döner; etiket "YEREL LM".
   - **Sınır:** Bu bir parametre modeli değil; genel bilgi sorularında doğruluk garantisi yoktur.
     Gerçek bir LLM (milyonlarca parametre) 512 KB SRAM + PSRAM'siz ESP32-S3'e sığmaz.
   - Tablo `tools/train_tr_lm.py` ile derlemden üretilir (deterministik).

2. **Ana ekran simgeleri (`oguz_ui_icons.h`, `generate_ui_icons.py`)**
   - 9 karo için 46×13 1-bit piksel ikonlar; karo 70×27'ye büyütüldü, ikon üstte (y=1), etiket altta (y=15).

3. **7/8/9. karo artık işlevsel**
   - **BELLEK (RAM_CLEAN):** canlı panel (boş yığın, en büyük blok, oturum, rezerv, katalog/SD durumu).
     Enter: açık radyo/medya/kayıt oturumunu kapatır, `oguz_audio_refresh_stream_buffers()` ile MP3 çözücü
     ve AAC arena tamponlarını sıfırlar.
   - **M.LAUNCH:** `/sdcard/oguz/magaza.json` kataloğu (`apps` dizisi; `name/ad/isim`, `file/dosya/url`, `desc/aciklama`).
   - **SD APPS:** `/sdcard/apps` altındaki `.bin` dosyaları.
   - Başlatma: imaj 4 KiB parçalarla boştaki OTA yuvasına yazılır, `esp_ota_end` ile doğrulanır,
     `esp_ota_set_boot_partition` seçilir ve onaylı `esp_restart` yapılır. **SD'den yerinde çalıştırma değildir**;
     her uygulama 2 MiB OTA yuvasına sığacak büyüklükte (64 KiB–2 MiB) olmalıdır.

4. **Radyo**
   - Codec artık URL'e göre zorlanmıyor; ilk çerçeve baytlarından otomatik algılanıyor
     (ADTS `(b1&0xF6)==0xF0`, MP3 `(b1&0xE0)==0xE0`).
   - Her yayın başında `oguz_audio_refresh_stream_buffers()` ile bellek tazeleniyor.
   - Katalog 30 kanala indirildi (Power FM 404 ve 5 SomaFM 403 çıkarıldı; BBC World Service,
     NPR News Live, Power Gold, Radio Paradise eklendi). `catalog/radios.tr.json` senkron;
     `python3 tools/validate_catalog.py` geçer. AAC: 14, MP3: 16 kanal.

5. **OYUNLAR**
   - Araçlar'dan "Oyunlar 3.0" satırı kaldırıldı (10 araç). OYUNLAR kökü artık 11 oyunluk galeri
     (4×3 karo, 16×16 pixel ikon): Pac-Man, Doom 3D, Solitaire, Okey, Mayın Tarlası, Pinball,
     Angry Birds, Yılan, Platform, Tetris, Yarış. Enter: başlat; oyundan `` ` `` ile çıkış galeriye döner.
   - **Yapılmayan:** oyun içi çizimlerin sıfırdan pixel-art (veya 3D) yeniden yazımı bu pakette yok;
     oyunlar upstream çizimleriyle çalışıyor, yalnızca galeri ikonları ve giriş akışı yenilendi.

6. **Dosya sunucusu (`oguz_fileserver.c`)**
   - HTML XSS'e kapalı DOM API ile yeniden yazıldı; dosya adları JSON'da kaçırılıyor.
   - Yükleme: 0 veya >64 MiB reddedilir, soket zaman aşımında tekrar denenir, hata halinde yarım dosya silinir.
   - `ap_mode` artık gerçekten captive portal başlatır (aşağıya bakın).

7. **Captive portal (`oguz_portal.c`)**
   - SoftAP: SSID `OguzDows-Cep`, WPA2 parola `oguzdows`, kanal 6, en fazla 2 istemci, IP `192.168.4.1`.
   - UDP/53 DNS yakalayıcı: tüm A sorgularına `192.168.4.1` yanıtı (AAAA vb. yanıtsız bırakılır, istemci A'ya düşer).
   - Port 80 wildcard: `/` portal sayfası, `/files` → `http://192.168.4.1:8080/`, diğer tüm yollar (Android
     `/generate_204`, Apple `/hotspot-detect.html`, Windows `/connecttest.txt` dahil) 302 → `http://192.168.4.1/`.
   - FILESRV sayfasında "Sağ: AP/STA" ile açılan AP modu portalı başlatır; kapatınca portal durur.

## Doğrulama

- `bash cardputer/tools/run_host_tests.sh` → geçti:
  `PASS: 92562 assertions across 12 host-testable modules`, NVS testleri, `PASS: rc50 ai_lm/launcher/portal host testleri`.
- `python3 cardputer/tools/validate_catalog.py` → 30 kayıt geçerli.
- Yeni host testleri (`cardputer/tests/ai_lm_tests.c`): LM determinizmi, cümle sonu/ilk harf, İ/istanbul eşdeğerliği,
  NULL/küçük tampon reddi; manifest ayrıştırma (iç içe `apps`, `ad/dosya`, `..` reddi, bozuk JSON);
  yol çözümleme ve imaj boyutu; portal yönlendirme tablosu ve DNS A yanıt paketi (AAAA/kesik/QR=1 reddi).

## Donanımda / ESP-IDF'de DOĞRULANAMAYANLAR

- Bu ortamda ESP-IDF 5.4.2 kurulu değil → tam firmware derlemesi yapılmadı.
- `cardputer/components/lvgl` alt modülü klonda boş → `oguz_lvgl.c` ve LVGL 9.2 çağrıları derlenerek doğrulanmadı.
- Fiziksel Cardputer ADV / SD / Wi-Fi / ses donanım testi yapılmadı: portalın telefonlarda otomatik açılması,
  DNS yakalama, OTA yuvasından uygulama başlatma, 30 radyo kanalının canlı akışı cihazda denenmedi.
- Katalog codec bilgileri 2026-12-26 tarihli ana makine yoklamasına dayanır; yayıncı codec değiştirirse
  otomatik algılama yine de ilk baytlara bakar, ancak yayın tamamen kapanırsa kanal çalmaz.

## Uygulama

`oguzdows-rc50-overlay.zip` dosyasını repo köküne çıkarıp `bash UYGULA.sh` çalıştırın. Betik yalnızca
`cardputer/...` altındaki dosyaları kopyalar, değişen dosyaları `.rc50-yedek/` altına yedekler ve
`MANIFEST.sha256` ile overlay'i doğrular.
