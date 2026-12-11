# OğuzDows · Cardputer ADV altyapı / OğuzKöprü ISO uyumluluk raporu

> Tarih: 2026-12-11 · Kaynak denetimi + canlı host ağ denetimi. ISO önyükleme, fiziksel Cardputer ve uçtan uca Köprü aktarımı yapılmadı.

## 1. Altyapı özeti

| Katman | Kaynak | Durum |
| --- | --- | --- |
| Donanım | `main/include/oguz_cardputer_adv.h` | ESP32-S3FN8, 8 MiB flash, **PSRAM yok**, 240×135 ST7789V2, TCA8418 56 tuş, ES8311 + NS4150B, BMI270, SDSPI G12/14/40/39, pil ADC G10, IR G44 |
| Önyükleme | `main/app_main.c` | NVS → SPI/klavye/ekran → LVGL; SD ve ağ UI görevi açıldıktan sonra (1,8 sn) bağlanır. `esp_wifi_start()` açılışta çağrılmaz |
| Bölümleme | `main/partitions.csv` | `factory` 2 MiB + `ota_0`/`ota_1` 2 MiB + FAT + NVS; A/B geri alma |
| Grafik | `main/oguz_lvgl.c`, `components/lvgl` | LVGL 9.2.2, 240×8 satır RGB565 = 3840 B tampon, 12 KiB UI görevi |
| Ağ | `main/oguz_net.c` | Wi-Fi, NTP, TRT RSS, doğrudan HTTPS radyo; 16 KiB görev; TLS CA paketi; tek `s_status.job` kapısı |
| Ses | `main/oguz_audio.c` | `minimp3` (8 KiB), Helix AAC-LC (21 KiB arena), PCM WAV, 12 KiB ring, I²S; kayıt 16 kHz mono |
| SD | `main/oguz_storage.c` | SDSPI 20→10→0,4 MHz, FATFS, atomik `tmp+rename+fsync`, 1536 B/not, sınırlı listeler |
| Kabuk | `main/oguz_shell.c` | 7 araç, 12 sabit satır, sayfa/eylem kuyruğu, tema + NVS tercihleri |

Darboğaz hem **toplam boş heap** hem **en büyük bitişik blok**: TLS el sıkışması 30–40 KiB, AAC arenası 21 KiB, radyo ringi 12 KiB, HLS manifesti 2 KiB. rc41 HLS kanallarını kaldırıp bütün ağır işleri tek oturuma bağladı; ilk sürümde bu iki ölçünün karıştırılması tüm işlemleri "Bellek yetersiz" ile reddediyordu, son düzeltmede çift kapıya ayrıldı.

## 2. OğuzKöprü protokolü

Firmware (`main/oguz_kopru.c`) ve PC/Pi/Android tarafı (`system/usr/lib/oguzdows/bridge_nearby.py`) aynı sözleşmeyi kullanır:

| Alan | Değer |
| --- | --- |
| Keşif | UDP multicast `239.255.79.71:49771`, TTL 1, JSON `kind: "cardputer"` |
| Güven | TLS ≥ 1.2, firmware'de gömülü sertifika pin'i, PC/Pi'de `~/.config/oguzdows/kopru/` kimliği |
| Aktarım | `POST /v2/transfers` (meta + SHA-256) → `GET /v2/transfers/{id}` → `PUT` (onay/kabul) → `POST` (iptal) |
| Durum makinesi | `pending → approved → completed`; her dosya **alıcı onayı** ister |
| Cihaz sınırı | 64 MiB/dosya, `/sdcard/oguz/kopru/`, 5120 B dinleme görevi |
| PC/Pi sınırı | 4 GiB/dosya, `~/İndirilenler/OguzKopru` |

`docs/AKINCI-BAGLANTI.md` ve `docs/releases/v2.0.md` hâlâ protokol **1**'i (tek seferlik anahtar, `/v1/...`) anlatır. Kaynak koddaki `/v2/` yolu güncel; belgeler güncellenmeli.

## 3. ISO sürümleriyle veri alıp gönderebilir mi?

| Sürüm | Protokol | Cardputer rc40/rc41 ile | Neden |
| --- | --- | --- | --- |
| **2.0** | 1 | **Hayır** | Farklı keşif alanı / uç noktalar / el sıkışma. Karşılıklı görünmez |
| **2.1** | 2 | **Evet (koşullu)** | `/v2/transfers`, SHA-256, TLS zorunlu, alıcı onayı aynı. PC/Pi sürümünün güncel alt sürümü olmalı |
| **2.2** | 2 | **Evet (koşullu)** | Aynı aktarım yolu; Cardputer `kind` bazı ekranlarda "bilinmeyen cihaz" görünebilir, aktarım engellenmez |
| **2.3** | 2 | **Evet (en uyumlu)** | `cardputer` cihaz türü tanınır; rc40/rc41 firmware'i bu sürümle aynı dönemde |
| Pi imajı (2.3) | 2 | **Evet (koşullu)** | Aynı `bridge_nearby.py` |
| Android launcher | 2 | **Evet (koşullu)** | Köprü servisi aynı JSON/TLS sözleşmesini kullanır |

"Koşullu": (a) cihaz ve ISO aynı yerel ağda, multicast TTL 1 geçebiliyor; (b) firmware'deki pin, ISO'nun sunduğu sertifikayla eşleşiyor; (c) cihazda SD takılı ve `/sdcard/oguz/kopru/` yazılabilir; (d) Wi-Fi bağlı ve başka oturum (radyo/haber) açık değil — rc41 oturum yöneticisi Köprü'ye girince diğerlerini kapatır.

### Bilinen uyuşmazlıklar

1. **64 MiB ↔ 4 GiB**: PC 64 MiB üstü dosyayı göndermeye çalışırsa cihaz reddeder; kullanıcıya anlamlı hata gerekir.
2. **Sertifika + özel anahtar firmware'e gömülü ve depoda herkese açık**: `main/oguz_kopru_cert.h` içinde `BEGIN CERTIFICATE` ile birlikte `BEGIN PRIVATE KEY` bulunur. Bütün Cardputer'lar aynı kimliği kullanır; pin cihazı değil derlemeyi tanımlar ve herkes aynı özel anahtarı okuyabildiği için karşı tarafın "cihaz" doğrulaması zayıftır. ISO sertifikasını yenilerse eski firmware görüşmez; pin yerine NVS'ye ilk eşleştirme (TOFU) + cihaz başına anahtar daha sürdürülebilir. Bu anahtar, sohbete yapıştırılan GitHub PAT'inden ayrı bir sırdır; ikisi de döndürülmelidir.
3. **mDNS/TTL 1**: yönlendirici IGMP snooping'i bozuksa keşif çalışmaz; aktarım TLS'i ayrıdır. Elle IP girişi yok.
4. **2.0 belgeleri** hâlâ `/v1/` diyor; destek matrisi güncellenmezse kullanıcı 2.0 ISO'dan bağlanmayı dener.
5. **Güven kapsamı**: UDP keşif paketi imzalanmadığı için aynı yerel ağdaki bir cihaz `kind:"cardputer"` ilan edebilir. TLS + alıcı onayı aktarımı korur, ama keşif listesi tek başına güvenilir kimlik değildir.

## 4. Doğrulama durumu

Yapılan: kaynak okuma, 37 radyo akışında HTTP + codec zinciri, 5 TRT RSS endpoint'inde HTTPS 200/UTF-8, M5Stack resmî PinMap karşılaştırması, `run_host_tests.sh` (92.562 doğrulama), `run_session_tests.sh` (ASan/UBSan), `validate_catalog.py`.

**Yapılmayan:** ESP-IDF derlemesi, gerçek cihazda SD mount/MP3 dinleme, cihaz TLS/CA doğrulaması, ISO önyükleme, yayınlanmış artifact denetimi, canlı Köprü dosya aktarımı. Bunlar "çalışıyor" değil "kaynak uyumlu" ifadesinin gerekçesidir.
