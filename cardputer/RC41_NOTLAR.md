# rc41 · sade arayüz, tek görev, SD dosya yöneticisi

> Kaynak düzeyinde değişiklik seti. Fiziksel Cardputer ADV, gerçek SD kart ve gerçek Wi-Fi üzerinde uçtan uca kabul **yapılmadı**. Ana bilgisayar sözleşme testleri ve canlı ağ/codec denetimleri geçti.

## 1. Radyo: 37 → 26

`cardputer/main/oguz_radio_catalog.c` flash kataloğu yeniden yazıldı. 37 adayın tamamı 2026-12-11'de host üzerinden `GET` ile denendi; hepsi 200/206 + geçerli MP3 (MPEG Layer III) veya AAC-LC ADTS (profile=1) çerçeve zinciri döndürdü. Yani **ölü URL yoktu**; "çalmayan kanal" sorunu taşıma/yük kaynaklıdır.

Çıkarılan 11 kanal:

| Tür | Kanallar | Gerekçe |
| --- | --- | --- |
| HLS `.m3u8` (6) | TRT Türkü, TRT Nağme, Kral FM, Kral Pop, Best FM, Pal FM | Her parça ayrı TLS bağlantısı + 2 KiB ortak manifest + 12 KiB halka + 21 KiB AAC arena. Segmentler ID3 önekli ham ADTS; kod yolu çalışır ama PSRAM'siz kartta en pahalı ve en kırılgan yoldur. |
| Düz `http://` (5) | NTV Radyo, Radyo Trafik, Show Radyo, Radyo 7, Slow Türk | Şifresiz taşıma; birçok ağda 80. port engelli; `open_url_once` HTTPS→HTTP düşürmeyi zaten reddediyor. |

Kalan 26 kanal: doğrudan HTTPS, MP3 veya AAC-LC ADTS, 64–256 kbps, 22.05–48 kHz. `OGUZ_RADIO_PRESET_COUNT 26`. Katalog JSON'u (`catalog/radios.tr.json`) da aynı 26 kaydı ve çıkarma gerekçelerini taşır; `tools/validate_catalog.py` yeni `host_verified_pending_device` durumunu doğrular.

`oguz_hls.c` / `run_hls()` silinmedi: kod korunur, yalnızca yerleşik katalogdan HLS adresleri kaldırıldı. HLS playlist/TS çalışma alanı RSS ayrıştırıcısıyla aynı `union` içine alındı; 6 KiB ayrı manifest tamponu kaldırılıp mevcut 2 KiB `s_io_buf` kullanıldı. Kullanıcı kendi `radyo.m3u` listesine isterse HLS ekleyebilir; sorumluluk kullanıcıdadır.

## 2. Haberlerin gelmemesi

Kök nedenler (koddan):

1. Haber **yalnızca** kullanıcı Haber sayfasında ilk satıra Enter basarsa ve Wi-Fi bağlıysa geliyordu; Wi-Fi yoksa ekran boş kalıyordu.
2. Radyo açıkken `oguz_net` tek iş kapısı (`enqueue_exclusive`) `s_status.job == RADIO` olduğu için RSS isteği `ESP_ERR_INVALID_STATE` ile reddediliyordu.
3. `refresh_chrome()` Wi-Fi bağlanır bağlanmaz `oguz_kopru_start()` çağırıyordu: TLS sunucusu + 5 KiB dinleme görevi + soket, RSS'nin CA paketi ve radyonun TLS/AAC alanıyla aynı heap'i paylaşıyordu.
4. Önbellek yoktu: ağ düşerse son başlıklar kayboluyordu.

Yapılanlar:

- `oguz_shell_enter_page(NEWS)` sayfa açılınca (açık kullanıcı isteği) Wi-Fi bağlıysa bir kez `NEWS_FETCH` kuyruğa alır. Açılışta otomatik ağ isteği **yoktur**.
- `oguz_net.c`: `read_one_feed()` ile kategori boş/erişilemezse aynı `net_workspace_t` union'ı yeniden kullanılarak TRT Son Dakika bir kez denenir. İkinci ayrıştırıcı için heap ayrılmaz.
- `oguz_storage.c`: son başarılı akış `/sdcard/oguz/haber.onbellek` dosyasına sınırlı, aynı-derleme biçiminde yazılır; açılışta okunur. Bozuksa dosya silinir.
- `refresh_news_list()` boş ekranda "Wi-Fi yok · SD önbelleğindeki haberler" / "ENTER: yenile" gösterir.
- Köprü artık yalnızca **Araçlar > Köprü** ekranına girilince açılır; ekrandan çıkınca `oguz_kopru_stop()` ile TLS uç noktası kapanır.

## 3. SD kartın görünmemesi / MP3 belirsizliği

Donanım haritası **doğru**: M5Stack resmî Cardputer ADV PinMap microSD için `CS G12 / MOSI G14 / CLK G40 / MISO G39` diyor; `oguz_cardputer_adv.h` aynı değerleri kullanıyor. Sorun yazılım tarafında:

- `oguz_storage_mount()` SPI veri yolunu yalnızca **ilk** denemede kuruyordu. `esp_vfs_fat_sdspi_mount()` başarısız olduğunda aygıtı/bus'ı bıraktığı için 10 MHz ve 400 kHz yedek denemeleri ölü bus'a takılıyordu. rc41'de `sd_bus_reset()` her denemede yolu temiz kurar; başarısız deneme sonunda `spi_bus_free()` ile DMA kanalı Wi-Fi/TLS'e geri verilir.
- Kart sonradan takılırsa UI görevi 5 sn'de bir, **yalnızca başka oturum yokken**, yeniden dener; SD simgesi üst panelde her zaman görünür (takılı değilse soluk).
- Medya listesi yalnızca `.mp3/.wav` gösteriyordu; kartta başka dosya/klasör varsa kullanıcı "kartı göremiyorum" sanıyordu. Yeni **Araçlar > SD dosya yöneticisi** bütün dosya türlerini, tek klasör seviyesinde, sabit 12 satırlık diziyle listeler; üst klasör ve yenile satırları vardır.
- `oguz_storage_probe_media()` dosyanın ilk 512 baytından MP3/WAV/AAC-LC başlığını okur; çözülebilir MP3/WAV için "Enter: ÇAL" gösterir, diğerleri için biçim ve boyut bilgisi verir. **AAC-LC yalnız radyo akışında çözülür; SD'deki `.aac` dosyaları oynatılmaz** ve arayüz bunu açıkça söyler. Ses açmadan doğrulama yapar. Tanılama ekranı da ilk ses dosyasının denetim sonucunu ve `oguz_storage_last_error_text()` çıktısını gösterir.
- `oguz_audio_play_file()` yolu değişmedi: `minimp3` + PCM WAV + ES8311 I²S. **MP3'ün gerçekten duyulup duyulmadığı fiziksel cihazda hâlâ doğrulanmalı**; kod yolu ve başlık denetimi doğrulandı.

## 4. Arayüz

`build_chrome()` / `refresh_chrome()` baştan yazıldı:

- Üst panel: **sol** ay-yıldız logo + `OĞUZDOWS`; **orta** tek satır `gg.aa.yyyy  ss:dd`; **sağ** SD kart, 4 çubuklu Wi-Fi, pil simgesi. Sürüm/kanal metni, CAPS, REC noktası, `85% / 3.9V` yazısı kaldırıldı.
- Alt panel: **yalnızca tek tuş** `? Nedir?`. Shift+`/` (`?`) veya tuşa dokunma ile açılır; bulunulan ekranı, üst/alt paneli, tek-görev kuralını, aktif oturumu ve SD durumunu anlatır. ` / Geri` ile kapanır. Eski çoklu tuş efsaneleri ekrana basılmaz.
- Araçlar: `SD dosya yöneticisi` ilk sıraya alındı (`OGUZ_SHELL_TOOLS_COUNT 7`). `TOOL_HINTS` 5 iken 6 araç vardı — sınır dışı okuma düzeltildi.

## 5. Bellek ve çakışma: `oguz_session`

Yeni `oguz_session.c/.h`: her kullanıcı işi tek bir oturumdur. `oguz_session_begin(kind)` diğer bütün oturumların kayıtlı `stop` fonksiyonlarını çağırır (radyo → `oguz_net_stop_radio()+oguz_audio_stop()`, medya → `oguz_audio_stop()`, kayıt → `oguz_audio_record_stop()`, Köprü → `oguz_kopru_stop()`, oyun → durdur), sonra bellek kapısını doğrular. Yetersizse hiçbir oturum açık kalmaz.

**Yayın sonrası bulunan regresyon:** ilk kapı `BUDGETS[kind]` değerini `heap_caps_get_largest_free_block()` ile karşılaştırıyordu. 45 KiB radyo / 40 KiB haber–Köprü bütçesi aslında işin *toplamda* ayıracağı heap idi; tek bitişik blok olarak istenince Wi-Fi, LVGL, FATFS ve mbedTLS açıldıktan sonra **bütün işlemler** "Bellek yetersiz" ile reddediliyordu. 12 KiB radyo halkası, 21 KiB AAC arena ve 8 KiB MP3 tamponu zaten statik BSS'te ayrılmış olduğu için bu ölçü hem yanlış hem gereksizdi. Eskiden çalışan sürümlerde bu kapı yoktu.

Düzeltme **kapıyı gevşetmedi**:

- Orijinal bütçeler aynen korundu: Dosyalar 4 KiB, Medya 8 KiB, Radyo 45 KiB, Haber 40 KiB, Köprü 40 KiB, Kayıt 8 KiB, Wi-Fi 12 KiB.
- Üstüne **8 KiB zorunlu sistem rezervi** eklendi. `oguz_session_begin()` artık `toplam boş heap >= bütçe + rezerv` **ve** `en büyük bitişik iç blok >= MIN_BLOCK[kind]` koşullarını birlikte doğrular. `MIN_BLOCK`: TLS işleri 16 KiB, medya/kayıt/Wi-Fi 8 KiB, dosyalar 4 KiB, oyun/tanılama 0.
- Başarısız `begin()` hiçbir oturum açık bırakmaz; alt çubuktaki toast artık `boş / istenen / blok` KB değerlerini gösterir. `oguz_session_last_*()` ölçümleri tanılama ekranına da yazılır.
- `.github/workflows/cardputer.yml` içindeki **60 KiB statik DIRAM CI kapısı değiştirilmedi**. Ona yer açmak için kalıcı BSS küçültüldü: RSS `summary` 256→160, `link` 192→128 (iki parser kopyası ≈3,2 KiB); HLS playlist + TS demuxer, RSS parser ile aynı `union` içine alındı ve 6 KiB manifest tamponu kaldırılıp mevcut 2 KiB `s_io_buf` kullanıldı (≈6 KiB). Ana bilgisayar nesne dosyalarında ölçülen toplam **9.456 B** BSS azalması (`oguz_net.o` −6.280 B, `oguz_lvgl.o` −3.200 B, `oguz_session.o` +24 B) ESP-IDF DIRAM raporuyla birebir olmayabilir; yine de son CI raporundaki 58.261 B'yi ≈67.717 B'ye taşır ve 60 KiB eşiği korunarak aşılır.
- Tema hafifletildi: küçük köşe yarıçapları düzleştirildi (yalnız logo daireleri yuvarlak), sıfır kenarlıkta gereksiz stil yazımı atlandı, karo başına onlarca `fill_rect` yapan hatch/köşe artıları kaldırıldı, `refresh_home()` içindeki ikinci `lv_obj_invalidate()` silindi. `CONFIG_LV_THEME_DEFAULT_TRANSITION_TIME=0`, 10 Hz canlı yenileme ve 100 Hz UI döngüsü korundu.

`oguz_kopru_start()` artık `refresh_chrome()` içinden **çıkarıldı** — bu, Wi-Fi bağlıyken sürekli açık kalan TLS sunucusunun radyo/RSS/SD ile çakışmasını ortadan kaldıran en önemli bellek düzeltmesidir.

Ana bilgisayar testi: `cardputer/tools/run_session_tests.sh` (ASan/UBSan) bütçelerin azaltılmadığını, 8 KiB rezervi ve iki bağımsız koşulu doğrular. Mevcut `run_host_tests.sh` de geçer (92.562 doğrulama). ESP-IDF/CI derlemesi bu kaynak düzeltmesi için geçti (https://github.com/PeraPlusbirPasha/OguzDows/actions/runs/48794972324); fiziksel cihaz kabulü hâlâ yapılmadı. Yeni imaj SHA-256 `7b24df10f7f4fe5ce3205e84ee0d34c99e3b0c23cf0aa144f16020f12704de22`.

## 6. OğuzKöprü ve güncel ISO'lar

Ayrıntılı uyumluluk matrisi `OGUZDOWS_CARDPUTER_ANALIZ_RAPORU.md` dosyasındadır. Özet: firmware protokol **2**'yi (`239.255.79.71:49771`, `kind:"cardputer"`, `/v2/transfers` POST/GET/PUT, SHA-256, alıcı onayı) konuşur; bu yüzden **2.1 / 2.2 / 2.3** PC ISO, Pi imajı ve Android launcher'ı ile veri alıp gönderebilir. **2.0** protokol 1'dir ve uyumsuzdur. 2.2 eşleri Cardputer'ı "bilinmeyen cihaz" olarak görebilir; 2.3 `cardputer` türünü tanır. Sınırlar: 64 MiB/dosya (cihaz) ↔ 4 GiB (PC/Pi), `oguz_kopru_cert.h` içinde herkese açık sertifika + özel anahtar bulunur (pin cihazı değil derlemeyi tanımlar), fiziksel uçtan uca aktarım hiç denenmedi.

## 7. Yayın

Yerel etiket: `cardputer-v0.2.0-rc41`. GitHub Release ve site yayını için `cardputer/RELEASE_RC41.md` + `cardputer/tools/publish-rc41.sh` hazırlandı; bunlar `GH_TOKEN` ortam değişkeniyle çalışır, sohbete yapıştırılan PAT'i kullanmaz. GitHub Pages sayfası `docs/cardputer/rc41/index.html`, GitHub Actions tarafından üretilecek imzasız test ön sürümü notları `.github/workflows/cardputer-prerelease.yml` içinde rc41'e güncellendi.

## 8. Değişen dosyalar

`main/oguz_lvgl.c`, `main/oguz_shell.c`, `main/oguz_storage.c`, `main/oguz_net.c`, `main/oguz_radio_catalog.c`, ilgili başlıklar, `main/oguz_session.c/.h` (yeni), `main/CMakeLists.txt`, `catalog/*.json`, `tools/validate_catalog.py`, `tests/session_tests.c` (yeni), `tools/run_session_tests.sh` (yeni), `README.md`.
