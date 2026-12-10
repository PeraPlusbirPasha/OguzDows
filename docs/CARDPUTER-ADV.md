# OğuzDows Cep · M5Stack Cardputer ADV teknik ve güvenlik rehberi

> **Güncel Cardputer ADV ön sürümü: rc38.** Yeni piksel arayüz (metal çerçeve, iki satırlı durum çubuğu, 46×22 simgeler, amber seçim köşeleri), MP3/WAV Dur düzeltmesi, radyo ve haber bellek düzeltmeleri. rc37 microSD/radyo düzeltmeleri korunur. **[Tek indirme ve kurulum alanı](https://peraplusbirpasha.github.io/OguzDows/cardputer/#kurulum)** · [rc38 Release](https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/cardputer-v0.2.0-rc38) · [Tuşlar ve kurulum](https://peraplusbirpasha.github.io/OguzDows/cardputer/rc38/rehber.html). Fiziksel test yapılmadı. Tam flash/NVS silinir, SD korunur. Fn/Bluetooth/IR yoktur.

> **Durum özeti (2026-12-05):**
> - **`0.1.0`** (`cardputer-v0.1.0`, kaynak `b316e93242f93e84830bf4ea6959dfabc4838ff4`): dar temel kabul (ekran, dar `Fn` gezinmesi, NVS teması, USB/Web Serial yazma, kurtarma) tamamlanmıştır. 0.1.0 yayın ve denetim iş akışları değiştirilmemiştir.
> - **`0.2.0-dev`** (`arena/cardputer-complete` geliştirme dalı): tam Türkçe kabuk + ses + SD + Wi‑Fi/RSS/MP3 + IMU + IR + pil + A/B OTA kodu ESP-IDF 5.4.2 ile **sıfır uyarıyla** derlenmektedir. **Fiziksel 0.2.0 donanım kabulü henüz YAPILMAMIŞTIR.**
> - `docs/releases/cardputer-adv-release.json` **yoktur**; Web Serial indirme/yazma düğmeleri kapalı kalmaya devam eder. Hiçbir 0.2.0 özelliği fiziksel kabulden geçmeden “cihazda doğrulandı” sayılmaz.

## Amaç ve sınır

OğuzDows Cep, ESP32-S3 üzerinde çalışan küçük, klavye öncelikli ve kişiselleştirilebilir Türkçe retro kabuktur. Desteklenen tek kart **M5Stack Cardputer ADV** (ESP32-S3FN8, 8 MiB flash, **PSRAM yok**) modelidir. PC/Pi ISO'ları veya Android APK'ları bu karta yazılamaz. Eski Cardputer (1.1) farklı pin/ekran/kart revizyonudur; ayrı profil ve kabul olmadan uyumlu sayılmaz.

## Kart referans profili (`oguz_cardputer_adv.h`)

| Parça | Bağlantı / adres | 0.2.0 kod durumu | Fiziksel kabul |
| --- | --- | --- | --- |
| SoC / flash | ESP32-S3FN8, 8 MiB, PSRAM yok | `esp32s3` hedefi | 0.1.0 yazma kabulü var |
| LCD | ST7789V2; mantıksal 240×135; ofset (52, 40); SCLK 36, MOSI 35, DC 34, CS 37, RST 33, BL 38 (SPI3, 40 MHz) | 2×20 satır RGB565 DMA tamponu (19,2 KB) | 0.1.0 yön/ofset kabulü var; yeni ekranlar bekliyor |
| Klavye | TCA8418 `0x34`, 7×8 matris, INT GPIO 11 (düşen kenar) | 56 tuş, Alt/Opt Türkçe katmanı, 420/70 ms tekrar | Dar gezinme 0.1.0; tam katman bekliyor |
| İç I²C | SDA 8, SCL 9, I2C_NUM_1, 400 kHz | Özyinelemeli (`recursive`) veri yolu kilidi | Klavye kapsamında; çoklu aygıt bekliyor |
| Ses | ES8311 `0x18`; BCLK 41, WS 43, DOUT 42 (hoparlör), DIN 46 (mik), MCLK 45 | I²S std mode + minimp3/WAV + kayıt | Bekliyor |
| IMU | Bosch BMI270 `0x68` | 100 Hz ivme/jiro; resmi Bosch SensorAPI | Bekliyor |
| SD kart | MISO 39, MOSI 14, SCLK 40, CS 12 (SPI2) | SDSPI + FAT, biçimlendirme kapalı | Bekliyor |
| IR verici | GPIO 44 (RMT TX) | 38 kHz NEC çerçevesi | Bekliyor |
| Pil | GPIO 10 (ADC1_CH9), 1/2 gerilim bölücü (1500 mAh LiPo) | Kalibre edilebilir ADC (`ADC_ATTEN_DB_12`) | Bekliyor |
| G0 düğmesi | GPIO 0 (aktif düşük) | Kısa = geri, 900 ms = iki kez geri | Bekliyor |

Pin ve sürücü davranışları M5Stack `M5Cardputer-UserDemo` (CardputerADV dalı) ve M5Unified (MIT) ile karşılaştırıldı; kod kopyalanmadı. Kaynak özeti `cardputer/THIRD_PARTY.md` dosyasındadır.

## Mimari ve eşzamanlılık

- **Tek UI iş parçacığı:** Bütün LVGL çağrıları yalnız `lvgl_task` (çekirdek 1, öncelik 5) içinde yapılır. Klavye görevi ve ağ geri çağrıları doğrudan LVGL'e dokunmaz; 16 elemanlı `ui_event_t` kuyruğuna olay bırakır.
- **Paylaşılan I²C kilidi:** TCA8418 kesme boşaltması, ES8311 yazmaç erişimi ve BMI270 okumaları `oguz_i2c_lock()` / `oguz_i2c_unlock()` altında çalışır; çok yazmaçlı aktarımlar bölünmez.
- **Akış senkronizasyonu:** `oguz_stream_session_t` üretici (`oguz_net`, çekirdek 0) ve tüketici (`oguz_audio`) arasında sahiplik ve iptal bayrağını eşitler. Radyo halka tamponu 6 KiB (128 kbps için ~0,4 sn); HLS parçaları 8, manifest 6 KiB; kapatırken iki taraf da boşalmayı bekler.
- **Görev gözetimi:** `app_main` yalnız başlatma sırasını kurar (`NVS → tercihler → kart/BL/G0 → I²C → ses → güç → LVGL → giriş → IMU → IR → SD → OTA onayı`). Eksik SD/IMU/klavye panik üretmez; güvenli biçimde devre dışı kalır.

## Yerel kabuk ve tuşlar

Ana ekran 2×3 ızgaradır: **Medya · Radyo · Haber / Araçlar · Oyun · Ayarlar**.

- `Fn` + `,` `;` `.` `/`: sol / yukarı / aşağı / sağ (ana ızgarada ±1 ve ±3).
- `Enter`: aç/seç; metinde yeni satır; oyunda başlat/duraklat.
- `Alt` veya `Opt` + `c g i o s u`: `ç ğ ı ö ş ü` (`Shift` veya `Fn` ile büyük).
- `` ` ``: metne `` ` `` yazar (`Shift` ile `~`); ``Fn+` `` her yerde **Geri**'dir.
- `Fn+Del`: ileriye sil (DELETE); `Backspace`: geriye sil.
- `Ctrl+S`: Wi‑Fi parolasını gönder / açık notu anında diske yaz.
- `Fn` + `[` / `]`: sayfa yukarı / aşağı; `Esc`: geri.
- `G0`: kısa basış geri, 900 ms uzun basış iki ardışık geri (ana ekrana dönüş).

Üç tema (**Gece**, **Parşömen**, **Bakır**) ve parlaklık/ses seviyesi NVS `oguz_cep` ad alanında tutulur. Yazma, son değişiklikten 1200 ms sonra veya Ayarlar'dan çıkarken yapılır (flaş yıpranmasını sınırlar). **Wi‑Fi parolası NVS'ye asla yazılmaz.**

## Güvenlik ve rıza sınırları

1. **Açılışta sıfır RF:** `oguz_net_init` sürücüyü hazırlar ama `esp_wifi_start()` çağırmaz. Wi‑Fi taraması ve bağlantı yalnız Ayarlar → Ağ ekranındaki açık eylemle başlar. Bluetooth derleme düzeyinde kapalıdır (`CONFIG_BT_ENABLED=n`).
2. **Yalnız RAM'de parola:** Parola tamponu bağlantı isteği kuyruğa alındıktan sonra UI tarafında `memset` ile sıfırlanır; bağlantıdan sonra hedef tampon da silinir. Yeniden açılışta parola tekrar girilir.
3. **TLS ve yeniden yönlendirme:** Bütün ağ istekleri `https://` + `esp_crt_bundle_attach` (tam Mozilla kök paketi) kullanır. En çok 3 yeniden yönlendirme izlenir ve hedefin mutlak `https://` olması şarttır; `http://` düşüşü reddedilir. Kullanıcı bilgili (`user:pass@host`) URL'ler kabul edilmez.
4. **Mikrofon rızası:** Mikrofon yalnız Medya → **Kayıt** ekranında açık **KAYDI BAŞLAT** eylemiyle açılır. Kayıt sürerken durum çubuğunda ve ekranda kırmızı `REC` göstergesi yanıp söner. UI her kayıt oturumunu 60 sn ile sınırlar (ses motoru mutlak tavanı 120 sn); dosya yalnız `/sdcard/oguz/kayit/` altına yazılır.
   - *ES8311 mikrofon uyarısı:* I²S saati başladıktan sonra codec `0x0D` yazmacının +30/+60/+90 ms aralıklarla `0x01` yapılması gerekir (M5Unified bilinen sorunu). Kod bu yeniden-kurma adımlarını uygular; gerçek kartta mikrofon seviyesi mutlaka fiziksel kabulde ölçülmelidir.
5. **SD kart güvenliği:** `format_if_mount_failed = false`. Not kaydı aynı dizinde geçici `.tmp` + `fsync` + atomik `rename` ile yapılır (en çok 1536 bayt/not).
6. **RSS sınırları:** Akışlı (streaming) ayrıştırıcı tam XML'i belleğe almaz; 10 başlığa ulaşınca okumayı erken keser, tel üst sınırı 128 KiB'dir. CDATA içindeki HTML varlıkları ikinci kez çözülmez; yalnız `<title>` ve `<pubDate>`/`<updated>` tutulur.
7. **A/B OTA geri alma:** `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` ve `CONFIG_APP_ROLLBACK_ENABLE=y`. Yeni OTA bölümü açıldığında `ESP_OTA_IMG_PENDING_VERIFY` durumundadır; başlatma zinciri ve `lvgl` görevi sağlıklı kurulduktan sonra `oguz_board_confirm_ota()` çağrılır. Açılamayan imaj sonraki yeniden başlatmada önceki geçerli bölüme döner.

## Türkiye öncelikli katalog ve içerik politikası

`cardputer/catalog/radios.tr.json` ve `news.tr.json` (2026-12-05 güncellendi):

- **TRT Radyo 1 / TRT FM:** Resmî TRT Dinle sayfaları incelendi; canlı dağıtım HLS (`.m3u8`) + AAC-LC (`mp4a.40.2`) olarak doğrulandı. Bu PSRAM'sız yapı yalnız MP3/WAV çözdüğünden `stream_url: null`, `status: pending_direct_stream_validation` ve `device_compatibility: unverified` kalır. Cihaz bunları oynatılabilir göstermez. Kullanıcı kendi `/sdcard/oguz/radyo.m3u` dosyasında yalnız doğrudan `https://` MP3 akışları ekleyebilir; `oguz_m3u.c` büyük/küçük harf duyarsız olarak `.m3u8` ve `.mpd` uzantılarını reddeder.
- **TRT Haber · Son Dakika:** `https://www.trthaber.com/sondakika_articles.rss` canlı HTTPS 200 UTF‑8 olarak sınandı; ana bilgisayar ASan/UBSan testi ilk 10 öğeyi 18.432 tel baytında doğru tarih ve Türkçe karakterlerle çözdü. Durum, cihaz üzerindeki mbedTLS el sıkışması doğrulanana kadar `pending_device_tls_parser_acceptance` olarak kalır.

Katalog “tüm Türk radyoları” iddiası değildir. Akış kapanırsa, codec değişirse veya yayıncı izni kalkarsa giriş kaldırılır; bildirim URL'si her katalogda `policy.report_url` alanındadır.

## Derleme, boyut bütçesi ve testler

Temiz derleme (ESP-IDF 5.4.2, `rm -f sdkconfig && idf.py set-target esp32s3 && idf.py build`):

- `oguzdows_cep.bin`: `0x1448e0` bayt; 2 MiB uygulama yuvasında **%37 boş**.
- Statik DIRAM: 239.007 / 341.760 bayt (**102.753 bayt boş**, ~%30). Radyo tamponu 16 KiB + LVGL DMA 19,2 KiB + görev yığınları (`lvgl` 6 KiB, `net` 8 KiB, `audio` 5 KiB, `input` 3,5 KiB) ve dinamik mbedTLS el sıkışma tamponları (~35 KiB tepe) bu paya sığar.
- CI kapısı (`Cardputer ADV firmware → compile`): her PR/push'ta `espressif/idf:v5.4.2` kabında temiz derleme yapar, herhangi bir `warning:` çıkarsa başarısız olur, rollback/dinamik TLS Kconfig'lerini denetler ve statik DIRAM boşluğunun ≥ 60 KiB kalmasını şart koşar.

Ana bilgisayar testleri:

- `cardputer/tools/run_host_tests.sh`: 10 saf‑C modül (`oguz_keymap`, `oguz_shell`, `oguz_wav`, `oguz_rss`, `oguz_textbuf`, `oguz_m3u`, `oguz_ir_nec`, `oguz_path`, `oguz_snake`, `oguz_battery`) — **1199 onay**, `-Werror -Wshadow -Wconversion` + ASan/UBSan.
- `generate_tr_font.py --check`: `oguz_font_tr.c` çıktısının Montserrat Medium TTF + sürüm/piksel ayarlarından bayt-bayt aynı üretildiğini doğrular.
- `tests/test_cardputer.py`: manifest/flaşlayıcı sözleşmeleri, açılışta Wi‑Fi kapalılığı, CA paketi, biçimlendirme kapalılığı ve v0.2.0 donanım-kabul kapısı.

## 0.2.0 fiziksel kabul listesi (manuel)

Gerçek M5Stack Cardputer ADV üzerinde aşağıdaki maddeler tek tek sınanmadan v0.2.0 yayımlanamaz:

1. **Ekran & klavye:** 240×135 yön/ofset, üç tema, Türkçe glifler; 56 tuşun tamamı, `Alt/Opt` Türkçe harfleri, ``Fn+` `` geri, `Fn+Del` ileri sil, uzun basış tekrarı, G0 kısa/uzun.
2. **SD & Notlar:** FAT32 microSD takma/çıkarma; not yazma, yeniden açılışta korunma, 1536 bayt sınırı; SD çıkarılınca kilitlenme olmaması.
3. **Ses & Mikrofon:** MP3 (CBR + VBR) ve WAV çalma, ses seviyesi; **Kayıt** ekranında açık onayla 16 kHz kayıt, kaydın PC'de açılması ve ses seviyesi; kayıt dışında mikrofonun sessiz olması.
4. **Wi‑Fi & Ağ:** Açılışta RF kapalı; tarama, WPA2 bağlantısı, yanlış parola hatası, parolanın NVS dump'ta bulunmaması; TRT RSS indirme (TLS) ve başlık/tarih görünümü; kullanıcı HTTPS MP3 radyo akışı + durdurma + HTTP/HLS reddi; NTP saat eşitleme.
5. **IMU & IR:** BMI270 kabarcığının cihazı eğince doğru yöne akması; NEC IR ön ayarının IR alıcı/kamera ile doğrulanması.
6. **Güç & OTA:** Pil yüzdesinin şarj/pil değişiminde makul kalması; 60 sn karartma / 180 sn kapama ve tuşla uyanma; A/B bölüm geçişi ve bozuk imajda geri dönüş.
7. **Yazma & Kurtarma:** USB seri `esptool` yazma, masaüstü yükleyici ve Web Serial doğrula → seç → yaz → geri-oku; BOOT indirme modundan kurtarma. Masaüstü yükleyicinin yazma düğmesi `esptool` kuruluysa açılır; 64 bit trixie ISO `esptool` paketini taşır, i386 ve Pi imajları taşımaz (Debian bookworm bu paketi vermez), orada Web Serial yükleyicisini kullan.

Kabul tamamlanınca `docs/releases/cardputer-adv-0.2.0-hardware-acceptance.template.json` kopyalanıp `docs/releases/cardputer-adv-0.2.0-hardware-acceptance.json` olarak gerçek commit SHA'sı ve yalnız doğrulanan `true` alanlarıyla kaydedilir.

## Tarayıcıdan test kurulumu (M5Burner tarzı yerel `.bin` yazıcısı)

`/cardputer/` sayfası iki ayrı yol sunar:

1. **Kendi `.bin` dosyanı yaz (yerel yazıcı):** Fiziksel kabul öncesi cihazınıza 0.2.0 test derlemesini yüklemek içindir. Bilgisayarınızdan birleşik `0x0` imajını (`oguzdows-cep-cardputer-adv.bin`) seçersiniz. Tarayıcı `0xE9` ESP imaj başlığını ve ≤ 8 MiB boyutu denetler, SHA-256 özetini ekranda gösterir; yalnız siz düğmeye bastığınızda seri port seçtirilir, yazmadan önce ESP32-S3 + 8 MB flash doğrulanır ve yazma sonrası tüm baytlar cihazdan geri okunup SHA-256 ile karşılaştırılır. Dosya hiçbir ağ isteğiyle dışarı gönderilmez (`connect-src 'none'`). Bu yol dosyanın imzasını doğrulamaz; yalnız güvendiğiniz kaynaktan aldığınız imajı seçin.
2. **Otomatik doğrulanmış kurulum (resmî sürüm):** Ed25519 imzalı manifest ve bağımsız yayın denetimi tamamlanana kadar kapalı kalır.

> **Canlı önizleme notu:** Web Serial, tarayıcı güvenlik politikası gereği çoğu gömülü `iframe` önizlemesinde engellenir. Yazma işlemi için sayfayı masaüstü Chrome/Edge'de **ayrı bir üst düzey sekmede** HTTPS üzerinden açın.

### Test ön sürümü (`-rcN`) yayımlama — imza anahtarı gerekmez

Fiziksel kabul tamamlanmadan önce GitHub Releases üzerinden denenebilir bir paket paylaşmak için **`Publish Cardputer ADV test pre-release`** (`.github/workflows/cardputer-prerelease.yml`) iş akışı kullanılır:

- Yalnız `cardputer-vX.Y.Z-rcN` biçimindeki etiketleri kabul eder (kararlı sürüm etiketi verilemez).
- Aynı commit'i iki temiz ağaçta derleyip baytları `cmp` ile karşılaştırır ve derleyici uyarısı varsa durur.
- GitHub'da **Pre-release** olarak `oguzdows-cep-cardputer-adv.bin`, `SHA256SUMS`, `build-evidence.json` ve derleme günlüğünü yayımlar.
- `firmware-manifest.json.sig` üretmez, `docs/releases/cardputer-adv-release.json` dosyasına dokunmaz ve resmî tek-tık Web Serial akışını **açmaz**.

### İmza anahtarı kontrolü ve kaybolmuşsa yenileme

Resmî (imzalı) 0.2.0 yayını için GitHub deposunda **Settings → Secrets and variables → Actions → Repository secrets** altında `CARDPUTER_RELEASE_ED25519_PRIVATE_KEY` adlı sırrın bulunması gerekir. GitHub sır değerini göstermez ama **adını listede görebilirsiniz**:

- **Listede ad varsa:** Hiçbir şeyi değiştirmeyin; mevcut açık anahtar (`system/usr/share/oguzdows/keys/cardputer-release-ed25519.pub`, JWK `x = ganf0EITgFmkbh3nuTHuDRP76OPQzsnLHDuViyP-Now`) kullanılmaya devam eder. İş akışı özel anahtardan türettiği açık anahtarı depodaki `.pub` dosyasıyla karşılaştırır; eşleşmezse imzalamadan durur.
- **Listede yoksa ve özel anahtar elinizde değilse:** Eski anahtarla imza üretilemez. Yeni anahtar çifti üretmek (anahtar rotasyonu) eski 0.1.0 imzalarının yeni masaüstü yükleyicilerde doğrulanma kökünü değiştirir; bunu yalnız bilinçli bir sürüm kararıyla yapın. Güvenli bir Linux/macOS uçbiriminde:
  ```sh
  umask 077
  openssl genpkey -algorithm ED25519 -out cardputer-release-ed25519.pem
  openssl pkey -in cardputer-release-ed25519.pem -pubout \
    -out system/usr/share/oguzdows/keys/cardputer-release-ed25519.pub
  # Tarayıcıya sabitlenecek JWK x değerini üretin:
  openssl pkey -pubin -in system/usr/share/oguzdows/keys/cardputer-release-ed25519.pub -outform DER \
    | tail -c 32 | basenc --base64url | tr -d '=\n'; echo
  ```
  Ardından yeni JWK `x` değerini ilgili yayın iş akışlarındaki `PUBLISHER_JWK_X` ve `tests/test_cardputer.py` sözleşmesiyle güncelleyin; PEM dosyasının **içeriğini** GitHub Secret `CARDPUTER_RELEASE_ED25519_PRIVATE_KEY` olarak ekleyin ve yerel PEM kopyanızı çevrimdışı kasada saklayıp çalışma dizininden silin. Özel anahtar asla git'e commit'lenmez veya sohbete yapıştırılmaz.

## İmzalı v0.2.0 yayını ve Web Serial etkinleştirme

v0.1.0 iş akışlarına dokunulmaz. v0.2.0 için iki ayrı, yalnız `workflow_dispatch` ile çalışan iş akışı vardır:

1. **Hazırlık:** Fiziksel kabul kaydını commit'leyin; `cardputer/CMakeLists.txt` içinde `PROJECT_VER` değerini `"0.2.0"` yapın; `.github/workflows/cardputer-release-0.2.0.yml` ve `cardputer-release-audit-0.2.0.yml` içindeki `SOURCE_REVISION` alanına bu commit'in 40 hex SHA'sını yazın ve birleştirin. Depo sırrı `CARDPUTER_RELEASE_ED25519_PRIVATE_KEY`, `system/usr/share/oguzdows/keys/cardputer-release-ed25519.pub` ile eşleşmelidir (JWK `x` = `ganf0EITgFmkbh3nuTHuDRP76OPQzsnLHDuViyP-Now`).
2. **`Publish Cardputer ADV 0.2.0`:** Önce donanım kabul kaydının tüm alanlarının `true` ve commit ile eşleştiğini doğrular (aksi halde durur). Ardından aynı kaynağı iki temiz ağaçta derleyip baytları `cmp` ile karşılaştırır, `firmware-manifest.json` üretip Ed25519 ile imzalar ve varsa mevcut Release'e dokunmayı reddederek `cardputer-v0.2.0` oluşturur.
3. **`Audit Cardputer ADV 0.2.0 public release`:** Tüm Release varlıklarını yeniden indirir, indirme öncesi/sonrası Release JSON'unun değişmediğini, Ed25519 imzasını, bütün SHA-256 değerlerini ve genişletilmiş 0.2.0 kabul kapsamını (`V020_SCOPE_FIELDS`) doğrular; siteyi üretip makbuzu commit'ler. Canlı yolda daha eski (`<0.2.0`) bir makbuz varsa onu silmek yerine `docs/releases/cardputer-adv-<sürüm>-release-receipt.json` adıyla değişmez arşive taşır; `≥0.2.0` makbuz varsa üzerine yazmayı reddeder.

Statik site makbuz yokken hiçbir firmware URL'si veya anahtar üretmez. Web Serial yalnız kullanıcı tıklamasıyla port ister; yazma sonrası flash'ı geri okuyup SHA-256 karşılaştırır. Masaüstü yükleyici ağdan indirme yapmaz, root istemez ve yalnız `/dev/serial/by-id/*`, `/dev/ttyACM*`, `/dev/ttyUSB*` kabul eder.

## Kurtarma

1. Yazma yarıda kesilirse kabloyu çıkarmayın; günlüğü saklayın ve başka bir ESP32 portuna rastgele yazmayın.
2. İndirme moduna geçmek için (M5Stack ADV yönergesi) yan güç anahtarını **OFF** konumuna getirin, **G0** düğmesini basılı tutarken USB‑C veri kablosunu bilgisayara takın ve cihaz enerjilendikten sonra G0'ı bırakın.
3. İmzalı `firmware-manifest.json` ve `oguzdows-cep-cardputer-adv.bin` SHA-256 özetini yeniden doğrulayıp birleşik imajı `0x0` ofsetine yazın.
4. Açılış sonrası çöken bir OTA güncellemesinde bootloader otomatik olarak önceki geçerli bölüme döner; Ayarlar → Sistem/Tanılama ekranından etkin bölüm ve OTA durumunu kontrol edin.

## Bilinen kapsam dışı alanlar

Bluetooth (derlemede kapalı), emülasyon/ROM oynatma, HLS/DASH/AAC radyo çözme, haber tam metni veya görsel indirme, bulut/telemetri ve otomatik Wi‑Fi bağlantısı yoktur. Hiçbir ticari ROM, BIOS, müzik veya yayıncı logosu depoya dahil edilmez.
