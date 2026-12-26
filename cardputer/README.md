# OğuzDows Cep · Cardputer ADV

> **Cardputer ADV çalışma dalı: OğuzDows 3.0 “Devrim” / rc47 (kaynak düzeyi).** Sade üst panel, `? Nedir?` tuşu, SD dosya yöneticisi, **36** kanallı radyo kataloğu (+ isteğe bağlı `/sdcard/oguz/radyo.json`), `oguz_ai` chunked/UTF-8 Türkçe temizliği, 7 pixel-art oyun modülü (`oguz_games_v3`), **BLE/Wi-Fi OğuzKöprü hibrit bildirim-arama altyapısı** (`oguz_bt_notify`; ESP32-S3FN8 klasik A2DP/HFP desteklemediğinden `CONFIG_BT_ENABLED=n` ile köprü modundadır) ve Wi-Fi acil durum dosya sunucusu (`oguz_fileserver`). Araçlar menüsünde 3 yeni ekran (`Oyunlar 3.0`, `Bildirim / Arama`, `Wi-Fi Dosya Sunucusu`) bağlıdır. Ayrıntılar: `CHANGELOG.md` · **[Tek indirme ve kurulum alanı](https://peraplusbirpasha.github.io/OguzDows/cardputer/#kurulum)**. Fiziksel Cardputer ADV testi yapılmadı.

OğuzDows Cep, **M5Stack Cardputer ADV** (ESP32-S3FN8, 8 MiB flash, **PSRAM yok**) için ESP-IDF **5.4.2** ve LVGL **9.2.2** üzerinde çalışan, klavye öncelikli Türkçe bir cep kabuğudur. PC/Pi imajı değildir ve Cardputer üzerinde Linux çalıştırmaya çalışmaz.

## Yayın ve kabul durumu (önemli)

- **`0.1.0`** (`b316e93242f93e84830bf4ea6959dfabc4838ff4`): yalnız ekran yönü/ofseti, dar `Fn` gezinmesi, NVS tema kalıcılığı, USB/Web Serial yazma ve kurtarma kabul edildi (`docs/releases/cardputer-adv-0.1.0-hardware-acceptance.json`). Yayın iş akışı değişmezdir.
- **`0.2.0-dev`** (bu dal): ses, microSD, Wi‑Fi/RSS/MP3 radyo, BMI270, NEC IR, pil ve A/B OTA geri alma kodunu içerir ve ESP-IDF 5.4.2 altında **sıfır uyarıyla** derlenir. **Ancak 0.2.0 fiziksel donanım kabulü henüz tamamlanmamıştır.**
- Web Serial etkinleştirme kapısı **kapalı** kalır: `docs/releases/cardputer-adv-release.json` yalnız gerçek donanım kabul kaydı + iki temiz tekrar-derleme + Ed25519 imzası + bağımsız Release yeniden-indirme denetimi geçince oluşturulabilir. Şablon (`docs/releases/cardputer-adv-0.2.0-hardware-acceptance.template.json`) hiçbir kapıyı açmaz.

## 0.2.0-dev işlev katmanları

| Ekran / Katman | Kod durumu | Donanım kabulü | Güvenlik / sınır |
| --- | --- | --- | --- |
| **Kabuk & Temalar** | Tam (2×3 ana ızgara, Gece/Parşömen/Bakır, Türkçe Montserrat 14 px) | 0.1.0 kapsamı + yeni ızgaranın fiziksel gözlemi bekliyor | Tema/parlaklık/ses NVS'de; 1.2 sn hareketsizlik sonrası toplu yazma. |
| **56 tuş + Türkçe katman** | Tam (`oguz_keymap` + `oguz_input`, kesme + 420/70 ms tekrar) | Bekliyor | `Alt`/`Opt`+`c g i o s u` → `ç ğ ı ö ş ü`; `Fn+Del`=ileri sil; ``Fn+` ``=geri. |
| **Medya (MP3 / WAV)** | Tam (`minimp3` + PCM WAV, ES8311 I²S) | Bekliyor | `/sdcard/oguz/muzik/`; CBR/VBR MP3 ve 16-bit PCM WAV. |
| **Radyo** | 26 doğrulanmış flash kanalı + kullanıcı `radyo.m3u` | Bekliyor | Yalnız doğrudan `https://` MP3 / AAC-LC ADTS. HLS (`.m3u8`), düz `http://`, `.mpd`/DASH ve kimlik bilgili URL katalogdan çıkarıldı. |
| **Haber (TRT RSS)** | Tam + SD önbellek + Son Dakika yedeği | Cihaz TLS bekliyor | 4 kategori; sayfa açılınca Wi-Fi varsa bir kez yeniler, yoksa `/sdcard/oguz/haber.onbellek` okunur. 10 başlıkta erken durur, 128 KiB üst sınır. |
| **Ses Kaydı** | Tam (16 kHz mono 16-bit WAV) | Bekliyor | Yalnız ekranda açık **KAYDI BAŞLAT** eylemiyle; `/sdcard/oguz/kayit/` dışına yazmaz; kırmızı REC göstergesi. |
| **Notlar** | Tam (`oguz_textbuf`, 1536 bayt/not) | Bekliyor | `/sdcard/oguz/notlar/*.txt`; geçici `.tmp` + atomik `rename` + `fsync`. |
| **Araçlar** | **SD dosya yöneticisi**, hesap makinesi, notlar, kronometre, IMU, klavye kılavuzu, Köprü | Bekliyor | Dosya yöneticisi kartın içindeki tüm dosya türlerini tek klasör seviyesinde gösterir; MP3/WAV başlığını doğrulayıp "Enter: ÇAL" der. |
| **Oyun** | *Çay Molası* (30×14 yılan, ek RAM ayırmadan çizim) | Bekliyor | Yön tuşları / `WASD`; `Enter` başlat/duraklat. |
| **Wi‑Fi & NTP** | Açık tarama/seçme; parola yalnız RAM'de | Bekliyor | **Açılışta Wi‑Fi kapalıdır (`esp_wifi_start` çağrılmaz)**; parola NVS'ye yazılmaz; Mozilla CA paketi. |
| **Pil & Güç** | ADC1_CH4 bölücü okuma + hareketsizlik karartması | Bekliyor | 60 sn'de kısmi karartma, 180 sn'de ekran kapalı; ilk tuş/INT uyanır. |
| **A/B OTA** | Bölüm tablosu + `esp_ota_mark_app_valid_cancel_rollback()` | Bekliyor | `factory` 2 MiB + `ota_0`/`ota_1` 2 MiB + `otadata`; yeni OTA imajı kendini onaylamazsa bootloader geri döner. |
| **Bluetooth / Emülasyon** | **Yok / kapalı** | Kapsam dışı | `CONFIG_BT_ENABLED=n`; ticari ROM/BIOS içerilmez ve emülatör yoktur. |

## Tuş haritası

| Tuş | Menü modunda | Metin modunda |
| --- | --- | --- |
| `Fn` + `,` `;` `.` `/` | Sol / Yukarı / Aşağı / Sağ | İmleç hareketi |
| `Enter` | Aç / Seç / Başlat | Yeni satır |
| `Fn` + `` ` `` (sol üst köşe) | Geri (sonunda ana ekran) | Geri (değiştiyse notu kaydeder) |
| `` ` `` | — | Kesme/ters tırnak (`Shift` ile `~`) |
| `Backspace` / `Fn+Del` | — | Geriye sil / ileriye sil |
| `Alt` veya `Opt` + `c g i o s u` | — | `ç ğ ı ö ş ü` (`Shift`/`Fn` ile büyük) |
| `Fn` + harf (`QWERTY`) | — | Büyük harf / noktalama |
| `Ctrl+S` | — | Parola gönder / Notu hemen kaydet |
| Üst sıra `G0` düğmesi | Kısa: Geri · Uzun (900 ms): iki kez Geri (ana ekran) | Aynı |

## SD kart dizin düzeni

SDSPI (`SPI2_HOST`, MISO 39 / MOSI 14 / SCLK 40 / CS 12 — M5Stack resmî Cardputer ADV PinMap ile aynı) **asla biçimlendirme yapmaz** (`format_if_mount_failed = false`). rc41: her saat hızı denemesinde SPI veri yolu sıfırlanır, başarısız denemede DMA serbest bırakılır, kart sonradan takılırsa 5 sn'de bir (yalnızca başka iş yokken) yeniden denenir. Kart yoksa tüm çevrimdışı ekranlar çalışmaya devam eder.

```text
/sdcard/oguz/
├── muzik/        # .mp3 ve 16-bit PCM .wav
├── notlar/       # .txt (en çok 1536 bayt)
├── kayit/        # otomatik oluşur: kayit_YYYYMMDD_HHMMSS.wav veya zaman yoksa kayit_NNN.wav
├── radyo.m3u     # isteğe bağlı: #EXTM3U / #EXTINF + doğrudan https:// MP3/AAC
├── haber.onbellek  # son başarılı RSS başlıkları (aynı derleme, sınırlı)
└── kopru/        # onaylanmış gelen dosyalar
```

Örnek `radyo.m3u` (yalnız size ait/yetkili doğrudan MP3 akışları):

```m3u
#EXTM3U
#EXTINF:-1,Örnek HTTPS MP3 Akışı
https://ornek-alaniniz.invalid/canli.mp3
```

> **rc41 radyo/haber doğrulaması (2026-12-11):** 37 aday akışın tamamı canlı olarak 200/206 ve geçerli MP3 veya AAC-LC ADTS çerçeve zinciri döndürdü. Buna rağmen 6 HLS kanalı (manifest + segment başına TLS + 21 KiB AAC arenası) ve 5 düz `http://` kanalı bellek/taşıma politikası nedeniyle katalogdan çıkarıldı; **26 kanal kaldı**. HLS kod yolu (`oguz_hls.c`) korunur, ancak yerleşik katalogda kullanılmaz. TRT Haber'in dört RSS kategorisi ve Son Dakika yedeği HTTPS 200 / UTF-8 olarak doğrulandı; ayrıştırıcı ilk 10 başlıkta erken durur.

## Derleme ve ana bilgisayar testleri

Gerekenler: ESP-IDF **5.4.2**, Python 3, Xtensa ESP32-S3 araç zinciri. Türkçe yazı tipini yeniden üretmek için `pillow` ve `fonttools`.

```sh
git submodule update --init --recursive cardputer/components/lvgl
cd cardputer
. "$IDF_PATH/export.sh"
rm -f sdkconfig          # sdkconfig.defaults değişikliklerinin eski sdkconfig tarafından ezilmesini önler
idf.py set-target esp32s3
idf.py build
idf.py size
idf.py merge-bin -f raw -o oguzdows-cep-cardputer-adv.bin
```

Doğrulama araçları (donanım gerektirmez):

```sh
bash cardputer/tools/run_host_tests.sh          # 10 saf-C modül, -Werror -Wshadow -Wconversion + ASan/UBSan
python3 cardputer/tools/generate_tr_font.py --check
python3 cardputer/tools/validate_catalog.py
PYTHONPATH=tests python3 -m unittest test_cardputer test_cardputer_website
```

Doğrulanmış temiz derleme ölçümleri (ESP-IDF 5.4.2, GCC 14.2.0):

- Uygulama imajı: `0x1448e0` bayt (~1,27 MiB); 2 MiB OTA yuvasında **%37 boş**.
- Statik DIRAM: ~239 KB kullanım, **~100 KiB boş** (Wi‑Fi + dinamik mbedTLS tamponu + görev yığınları için).
- Bölümler: `factory` `0x20000` (2 MiB), `ota_0` `0x220000` (2 MiB), `ota_1` `0x420000` (2 MiB), FAT `storage` `0x620000` (1.875 MiB).

## Tarayıcıdan yazma (Web Burner)

OğuzDows sitesinin **Cep / Cardputer** sayfası M5Burner benzeri iki yol sunar:

- **Kendi `.bin` dosyanı yaz:** Bilgisayarınızdaki birleşik `0x0` `.bin` dosyasını seçip doğrudan tarayıcıdan flash'larsınız (`0xE9` başlık kontrolü, ESP32-S3 + 8 MB doğrulaması, yazma sonrası geri-okuma SHA-256). Fiziksel donanım kabulünü yapmak için bu yolu kullanın. Port açılmazsa: yan anahtar **OFF** → **G0** basılıyken USB-C tak → G0'ı bırak.
- **Otomatik doğrulanmış kurulum:** Fiziksel kabul + Ed25519 imzası + bağımsız yayın denetimi tamamlanınca açılır.

Test paketini GitHub Releases'da **Pre-release** olarak paylaşmak için Actions sekmesinden **Publish Cardputer ADV test pre-release** iş akışını `cardputer-v0.2.0-rc1` etiketiyle çalıştırabilirsiniz (imza sırrı gerekmez, resmî Web Serial kapısını açmaz).

## Kurulum ve kurtarma

Genel kullanıcı yolu, OğuzDows sitesinin **Cep / Cardputer** sayfasındaki Web Serial akışıdır (imzalı yayın açıldığında):

1. Masaüstü Chrome/Edge'de **Yayını doğrula** → manifest Ed25519 imzası ve SHA-256 doğrulanır.
2. **Cardputer portunu seç** → tarayıcı yalnız bu tıklamayla port seçicisini açar (arka plan taraması yok).
3. Açık onay kutusunu işaretleyip yazın; bitince kesim cihazdan geri okunup hash'lenir.

Yayınlanmamış bir geliştirme derlemesini kendi sorumluluğunuzda denemek için yalnız ESP32-S3 hedefini kontrol ederek `idf.py -p PORT flash` veya `esptool.py --chip esp32s3 --flash-size 8MB write_flash 0x0 oguzdows-cep-cardputer-adv.bin` kullanılabilir.

Başarısız yazmada kabloyu çıkarmayın; cihazı üreticinin ADV yönergesiyle indirme moduna alın (yan güç anahtarını **OFF** yapın, **G0** basılı tutarken USB‑C kablosunu takın, cihaz enerjilenince G0'ı bırakın) ve aynı imzalı `0x0` birleşik imajı yeniden yazın. Ayrıntılar `docs/CARDPUTER-ADV.md` içindedir.

## Lisanslar

OğuzDows Cep kaynakları proje lisansı altındadır. Üçüncü taraf kaynaklar, sabitlenmiş commit'ler ve SHA-256 özetleri için `THIRD_PARTY.md` dosyasına bakın (LVGL MIT, BMI270 BSD-3-Clause, minimp3 CC0-1.0, Montserrat OFL-1.1).

## Gerçek Doom (PrBoom / GBADoom) Notu

OğuzDows Cep içindeki **Oyunlar 3.0 → Doom** hafif, sıfır-heap bir raycaster'dır (`oguz_doom_t`).
Orijinal WAD tabanlı gerçek Doom portları PSRAM'siz ESP32-S3FN8'de tek başına **5.8–6 MB flash** kapladığından OğuzDows Cep'in (LVGL + Wi-Fi + Radyo + Oğuz AI + OğuzKöprü) 8 MB flash imajının içine sığmaz.
Gerçek Doom oynamak için M5Launcher / ayrı `0x0` `.bin` olarak şu açık kaynak Cardputer ADV projeleri kullanılabilir:

- `MAXXTANG/CardPuterAdvancedDoom` — TCA8418 I2C klavye + ES8311 ses kodeki + 6 MB gömülü IWAD partition
- `therezor/pocket-apocalypse` — Cardputer ADV testli Doom motoru (5.8 MB app alanı)
- `romalik/m5cardputer_doom` — `doomhack` GBA PrBoom tabanlı PSRAM'siz port (`GbaWadUtil` gerektirir)

## rc50 (özel)

- Ana ekran: 9 ikonlu karo (70×27), 7/8/9 artık işlevsel — BELLEK (canlı panel + RAM tazeleme),
  M.LAUNCH (`/sdcard/oguz/magaza.json`), SD APPS (`/sdcard/apps` altındaki `.bin`, OTA yuvasına yazılıp yeniden başlatılır).
- AI: yerel Türkçe kelime-bigram modeli (468 kelime, Flash'ta, internet gerektirmez) + Wi-Fi varsa web özeti.
- Radyo: 30 kanal, codec ilk baytlardan otomatik algılanır (MP3/ADTS), her yayında tampon tazelenir.
- OYUNLAR: 11 oyunluk 4×3 galeri (7 v3 oyunu + 4 klasik).
- Dosya sunucusu AP modu = captive portal (`OguzDows-Cep` / `oguzdows`, DNS yakalama, 192.168.4.1).
- Ayrıntılar, sınırlar ve doğrulanamayanlar: `RC50_NOTLAR.md`.
