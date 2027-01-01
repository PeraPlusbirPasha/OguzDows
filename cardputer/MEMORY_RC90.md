# Cardputer rc90 — bellek + radyo/haber gecikme analizi ve düzeltmeleri

Bu not rc90 çalışmasının kanıt kaydidir. Ölçümler host derlemesiyle
(`cc` + üretim başlıkları) ve üretim kodunun aynısını koşan host
testleriyle alındı; fiziksel cihaz bu ortamda yoktur, cihaz doğrulaması
yapılmadı (aşağıdaki "Kalan riskler").

## Ölçülen boyutlar (host `sizeof`)

| Yapı | Bayt | Not |
|---|---:|---|
| `oguz_rss_item_t` | 548 | başlık 128 + tarih 36 + özet 256 + link 128 |
| `oguz_rss_parser_t` | **5632** | 10 öğe + kanal başlığı + durum |
| `oguz_hls_playlist_t` | 4120 | 8 × (40 + 256) + alanlar |
| `oguz_ts_t` | 2560 | |
| net çalışma alanı (union) | 6680 | max(RSS 5632, HLS 4120+2560) — değişmedi |
| `s_io_buf` (net) | 4096 | değişmedi |
| `s_io_buf` (audio) | 2048 | değişmedi |

rc89 öncesi kalıcı BSS kopyaları: RSS parser ×3 (net union + LVGL
`s_app.news` + LVGL `s_pending_news_storage`) ve makale gövdesi
`s_article_buf[3072]`. Bunlardan ikisi yalnız kısa handoff anlarında
yaşıyordu ama 7/24 DIRAM işgal ediyordu.

## Bulgular ve düzeltmeler

### B1 — Radyoda bölüm sayacı şişmesi + dilimleme gecikmesi (kaynak: `ring_emit`)

rc89'da `s_radio_drop_active=false` **her başarılı dilim gönderiminde**
çalışıyordu. Uzun baskı bölümünde kısmi ilerleme bayrağı sıfırladığı için
sonraki her düşüş yeni bölüm sayılıyor ve `ESP_LOGW` tekrarlanıyordu;
`Radio stop` logundaki `dropped=<bayt>/<bölüm>` oranı bu yüzden gerçek
kayıp hızını gizliyordu. Ayrıca bütün parça ilk ~500 ms boyunca dilimlenmeden
yeniden deneniyordu (en büyük parça 5 ek tick kilitli).

Düzeltme (boyutlar birebir aynı, 5 sn üst sınır aynı):
bayrak yalnız parça **tamamen** halkaya girince kapanır; baskı ilk
başarısızlıkta başlar. Kanıt: `cardputer/tests/radio_ring_host.py`
senaryo 6–7 rc89 kodunda `SIGABRT` ile düşüp rc90'da geçiyor
(bölüm=tek, ilk kabul 100 ms).

### B2 — Haber zincirinde yinelenen ikinci tur ("geç yüklenme")

`run_news_job` 6 URL × 2 tur koşuyordu. Bir deneme HTTP yanıtı aldıysa
(200-boş feed, 4xx, 5xx) ikinci tur aynı listeyi yeniden indiriyor;
sunucu yanıtı sabitken bu saf bekleme süresiydi (her deneme 12 sn'ye kadar
zaman aşımı taşıyabilir). Düzeltme: `server_answered` işareti — ikinci tur
yalnız **hiç yanıt alınamayan** (taşıma/TLS kopukluğu) zincire saklanır;
rc55'in parçalı-heap gerekçesi aynen korunur. Yanıt alınan durumda zincir
6 fetch'te biter (önceki 12).

### B3 — Boşta bekleyen iki kalıcı tampon (bellek)

- `s_pending_news_storage` (5632 B BSS): yalnız `on_news_done` →
  `EV_NEWS_DONE` handoff'unda yaşıyordu. → geçici heap
  (`pending_news_ensure`/`pending_news_release`, settle+retry, mutex'li ömür).
  Açılış SD önbellek yolu artık yerel geçici kopyayı kullanıyor.
- `s_article_buf[3072]` (BSS): haber metni çekiminde dolup callback'te
  kopyalanıyordu. → geçici heap (`article_buf_ensure`), callback senkron
  kopyaladığı için ömür güvenli; iş sonunda bırakılır.

Toplam kalıcı BSS kazancı **8704 bayt**. Alloc başarısızlığı çökme değil
graceful düşüş üretir (helper loglar; haber/makale güncellenmez).

### B4 — Bağlantı yolunda NTP'nin net görevini kilitlemesi

`REQ_CONNECT` handler'ı `run_ntp_job()`'u senkron koşar; bu sırada
`enqueue_exclusive` haber/radyo işlerini reddeder ("Ağ meşgul").
HTTP-date (4 sn) + 4 sunucu × `sync_wait` (7 sn) en kötü ~32 sn kilitliyordu.
Ulaşılabilir NTP <1 sn yanıtlar; 7 sn yalnız ölü sunucuda yanıyordu.
Düzeltme: sunucu başına 4000 ms (en kötü ~20 sn, tipik yol değişmez).

### B5 — Uyuyan sözleşme testi onarımı

`cardputer/tests/radio_policy_host.py` CI'da koşulmuyor ve rc56'dan beri
kırıktı (HTTP-date mock'u eksik → link hatası; sayaç beklentileri eski
üretim semantiğine göre; `ms==4000` iddiası üretim 7000 iken sessizce
sapmıştı). Test onarıldı (mock + doğru sayaçlar), 4000 ms sınırı
kontrat olarak korundu ve `run_host_tests.sh` zincirine bağlandı.

## Korunanlar (rc89 sözleşmesi)

- Halka boyutları (HTTP 16 KiB / HTTPS 12 KiB / yedek 8 KiB), `s_io_buf`
  4096, doğrudan akış tamponu 1536, görev yığınları (net 12288, audio 12288),
  HTTP istemci tamponları, MP3 tamponu 8192, AAC arena 21000 — **birebir**.
- `ring_emit` 5 sn üst sınırı, 512 B dilim, abort yollarının katılığı.
- `sdkconfig.defaults` (TCP penceresi, recvmbox, TLS kayıt boyutları) değişmedi.
- `tests/test_cardputer.py::test_rc89_radio_packet_loss_fix_keeps_every_memory_size_unchanged` geçiyor.

## Değiştirilmeyenler ve gerekçe

- **Ön-tampon hedefi (%75 halka / 2.5 sn üst sınır)**: kusur değil ayar;
  kod düzeyinde hata bulunmadığından dokunulmadı.
- **HLS segment başına yeni TLS el sıkışması**: bellek karşılığında bilinçli
  tasarım (rc80 sonrası katalogda HLS yok; SD `.m3u` ile gelen HLS'lerde süre);
  keep-alive değişikliği deneme-yanılma olurdu.
- **12 sn `open_url_once` zaman aşımı**: wttr.in rc57 ölçümüne dayanıyor.

## Doğrulama

- `bash cardputer/tools/run_host_tests.sh` — PASS (2531 assertion +
  rc50 + preferences + ring (rc90 senaryoları dahil) + policy onarımı).
- `PYTHONPATH=tests python3 -m unittest test_cardputer test_cardputer_website test_website_rc29` — PASS.
- Yeni ring senaryoları rc89 koduna karşı başarısız (ayırt edici), rc90'da geçiyor.

## Kalan riskler (cihaz testi yok)

1. B3'teki geçici alloc'lar iş bitiminde TLS çoktan bırakılmışken koşar;
   yine de en parçalı heap anında başarısız olursa haber/makale güncellenmez
   (sessiz çökme yok, log var). Kalıcı BSS sürümünde bu alloc hiç başarısız olamazdı;
   takas: 8.7 KiB boşta heap ↔ nadir düşüş.
2. B2, HTTP yanıtının dakikalar içinde değişmediğini varsayar; değişirse
   kullanıcı yenilemeye basar (taşıma hatası yolu korundu).
3. B4'teki 4 sn, çok yavaş ama canlı bir NTP sunucusunu kaçırabilir; sonraki
   bağlantıda/elle senkronda yeniden denenir, HTTP-date + derleme-tarihi
   yedekleri aynen durur.
4. Radyo paket kaybında tüketici tarafı (MP3/AAC çözücü senkronu, I2S yazma
   bloklaması) kod incelemesinde kusursuz bulundu; cihazda `Radio stop`
   logundaki `dropped=` sayacı ve `RADIO diag` satırlarıyla doğrulanmalı.
