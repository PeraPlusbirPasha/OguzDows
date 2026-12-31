# OğuzDows Anadolu — Deneysel Kardeş Sürüm: Boşluk Tablosu ve Yol Haritası

> **Durum:** Faz 0–1 tamam (ilk Anadolu imajı CI artefaktı olarak derlendi), Faz 2 sürüyor (1. dilim: protokol mantığı). Kararlar: yerleşim = bu repo içinde `anadolu/` katmanı; kapsam = Faz 1. Bu belge bir ana sürüm değildir;
> OğuzDows'un **deneysel kardeş sürümü** "Anadolu"nun rakip boşluklarına göre
> tasarlanan yol haritasıdır.
>
> **Temel kural:** Anadolu, ana proje dosyalarına **dokunmaz**. Ana hat olduğu
> gibi kalır; Anadolu onun üstüne binen, ayrı yaşayan bir **overlay
> (kaplama) katmanı**dır. Ana hatta girecek her şey önce Anadolu'da denenir,
> kanıtlanırsa ayrıca kararla ana hatta taşınır.

---

## 1. Anadolu nedir, ne değildir?

| | OğuzDows (ana hat) | OğuzDows Anadolu (deneysel) |
|---|---|---|
| Sürüm kimliği | 3.1.x Devrim | Anadolu 0.x (deneysel kanal) |
| Amaç | Kararlı, herkese açık | Yeni fikirlerin kanıt alanı |
| Dosyalar | Bu repo | Ayrı repo veya `anadolu/` katmanı (karar bekliyor) |
| Yayın | Ana yayın akışı (v3.1.6...) | Kendi prerelease etiketi (`anadolu-0.1` gibi) |
| Kullanıcı vaadi | "Çalışır" | "Dene, geri bildirim ver — kırılabilir" |
| Kararlı kabul | Fiziksel cihaz kanıtı hedefi | Kanıt burada üretilir, ana hatta taşınır |

Anadolu'nun adı bir söz: ana hattın kökü (Anadolu) üstünde, ana hattı
kirletmeden filizlenen deneyler. Slogan adayı: **"Köklerinden dener."**

---

## 2. Rakip boşluk tablosu

Her satır: bir rakibin bizde olmayan güçlü yönü → Anadolu'da kapatma hedefi.

| # | Alan | Rakip referansı | Onlarda var / bizde yok | Anadolu hedefi | Faz |
|---|---|---|---|---|---|
| 1 | Yerinde sürüm yükseltme | LMDE (`mintupgrade`) | Sistem içinden yeni sürüme geçiş | **Anadolu Yükseltici** prototipi (önce tek yön: Anadolu → Anadolu) | 3 |
| 2 | İmzalı indirmeler | MX Linux (imzalı ISO + Secure Boot) | İmzalı checksum zinciri | **minisign imzalı SHA256SUMS** + doğrulama sayfası | 1 |
| 3 | Pano senkronu | KDE Connect | Telefon↔PC pano anında eşitlenir | Köprü protokolüne **pano mesajı** | 2 |
| 4 | Klasör gönderimi | LocalSend (★107k), Syncthing (★92k) | Klasör paketi / senkron klasör | Köprü'de **klasör paketi** (önce tek seferlik gönderim) | 2 |
| 5 | Hızlı eşleme | KDE Connect PIN'ine karşı QR modeli | QR okut → eşle (kodsuz akış korunur) | Bağlantı ekranına **QR eşleme** | 2 |
| 6 | Bildirim köprüsü | KDE Connect | Telefon bildirimi PC'de görünür | Dexora üstünden **bildirim yansıtma** | 2–3 |
| 7 | Sistem alet takımı | MX Tools (MX Linux) | Kurtarma/temizlik/sürücü araçları paketi | **Anadolu Araçları**: Kurtarma Noktası + Eski Donanım Modu | 3 |
| 8 | Kurtarma/geri alma | Timeshift sınıfı (MX/Mint geleneği) | Tek tık geri dönüş noktası | **Kurtarma Noktası** (rsync tabanlı, deneysel kanalın sigortası) | 3 |
| 9 | Cihaz matrisi + tek tık kurulum | Bruce (web flasher), DietPi (cihaz listesi) | Hangi cihazda denendi tablosu | **Anadolu Cihaz Matrisi** sayfası + topluluk test programı | 4 |
| 10 | Hafif Pi profili | DietPi (★6.5k) | ~400 MB sınıfı ultra hafif imaj | **Anadolu Hafif**: Pi'de budanmış profil gözden geçirme | 1–2 |

### Anadolu'nun koruyacağı artılar (ana hattan miras)

| Artı | Kaynağı |
|---|---|
| Kodsuz güven akışı ("cihazı seç, gönder") | OğuzKöprü — KDE Connect PIN modeline karşı bilinçli fark |
| Kurulum engelsiz yaklaşım (disk/RAM şartı yok) | 3.1.5 ana hat kararı |
| i386 hâlâ yaşıyor (LMDE/MX/Pardus bıraktı) | Eski donanım hikâyesi |
| 916 testlik aynı-kaynak yayın disiplini | Ana hat mühendisliği |
| Cardputer "cep arkadaşı" konumlandırması | Bruce'un saldırı aracı nişine karşı günlük arkadaş |

---

## 3. Yepyeni özellik fikirleri (rakip boşluğunun ötesinde)

### Sütun A — Cihazlar arası deneyim (Köprü evrimi)
1. **Pano senkronu** — PC'de kopyala, telefonda yapıştır (ve tersi). Zorluk: Orta.
2. **Klasör paketi + senkron klasör (tek yön)** — "Fotoğraflarım" klasörü PC'ye akar. Zorluk: Orta-Büyük.
3. **QR eşleme** — bağlantı ekranında QR, karşı cihaz okutup eşleşir. Zorluk: Küçük-Orta.
4. **Bildirim yansıtma** — telefon bildirimi PC panelinde, tıklanınca Dexora'da açılır. Zorluk: Orta.

### Sütun B — Sistem olgunluğu (dağıtım dersleri)
5. **İmzalı özetler** — minisign anahtarıyla SHA256SUMS imzası, sitede doğrulama kutusu. Zorluk: Küçük.
6. **İlk açılış turu** — kurulu sistemde 5 adımlık kendini anlatma turu (Köprü/Dexora/Rıfkı keşfi). Zorluk: Küçük-Orta.
7. **Anadolu Yükseltici** — deneysel kanalda, aynı kanaldan bir sonraki yapıya yerinde geçiş. Zorluk: Büyük (sonraki faza bırakılabilir).

### Sütun C — Deneysel yenilikler (hiçbir rakipte yok)
8. **Kurtarma Noktası** — tek tıkla sistem anlık görüntüsü; deneysel kanal kırılgan olduğu için
   "dene, bozulursa dön" güvenliğini kurar. Zorluk: Orta-Büyük.
9. **Eski Donanım Modu** — tek anahtar: animasyonlar kapanır, gereksiz servisler budanır,
   bellek baskısı azalır. i386 ruhunun düğmesi. Zorluk: Orta.
10. **Rıfkı rutinleri** — "gece modu", "toplantı modu" (rahatsız etme + parlaklık +
    pano senkronunu sessize alma gibi). Tamamen yerel, bulutsuz. Zorluk: Küçük-Orta.
11. **Cihaz matrisi + topluluk testi** — hangi donanımda denendiği açık tablo; gönüllü test
    programının tohumu. Zorluk: Küçük (süreç), etkisi: Büyük.

### Sütun D — Cep Anadolu (sonraki faz adayı)
12. **Hava durumu + NTP saat** — Cardputer'da radyo/haber hattının yanına küçük gösteriş.
13. **Cep ↔ Köprü köprü iyileştirmeleri** — zayıf bağlantıda dilimleme (rc89'da gelen) üzerine
    klasör gönderimi denemesi.

---

## 4. Bu yaklaşımın artı/eksisi (kendisi hakkında dürüst tablo)

| Artı | Eksi / risk | Önlem |
|---|---|---|
| Ana hat kirlenmez; deneyler ana sürümü tehlikeye atmaz | İki repo = iki bakım yükü | Faz 0'da overlay mimarisini kilitle; ana hat dosyası değiştirme yasağı testle koru |
| Başarısız fikirler sessizce gömülebilir | Kullanıcı kafası karışabilir ("hangisi güncel?") | Web sayfasında tek cümlelik net konum: "Anadolu deneyseldir, ana sürüm 3.1.x'tir" |
| Web sayfası ayrı kimlik taşır, ana siteyi bozmaz | Overlay zamanla ana hatla sürüklenebilir (drift) | Her Anadolu yapısı sabit bir ana-hat referansına (örn. `v3.1.5` kaynağına) pinlenir |
| Başarılı fikirler kanıtıyla ana hatta taşınır | Küçük ekipte dikkat bölünmesi | Fazlar tek tek; her faz "kabul kriteri" olmadan sonrakine geçilmez |

---

## 5. Mimari: overlay nasıl çalışacak?

```
oguzdows-anadolu/                (önerilen ayrı repo)
├── YOL-HARITASI.md              ← bu belge
├── overlay/                     ← sisteme eklenecek/üstüne yazılacak dosyalar
│   ├── system/                  (product.json kimliği, Anadolu uygulamaları…)
│   └── installer/               (varsa kurulum katmanı dosyaları)
├── hooks/                       ← derleme anında kopyalama/yerleştirme adımları
├── build-anadolu.sh             ← OguzDows'u pinli referanstan çeker,
│                                    overlay'i kopyalar, mevcut build.sh'i koşar
├── docs/                        ← ayrı web sayfası (GitHub Pages)
└── tests/                       ← overlay sağlığı testleri
```

**Kural:** Overlay, ana repo dosyalarını **kopya üstünde** ezer/değiştirir;
ana repo çalışma ağacı asla elenmez. Anadolu yapısı = pinli ana-hat kaynağı +
overlay + mevcut derleme hattı.

---

## 6. Yol haritası (fazlar ve kabul kriterleri)

### Faz 0 — Temel iskeleti (ilk adım)
- Repo yerleşimi kararı (ayrı repo / bu repo içinde katman)
- Overlay iskeleti + `build-anadolu.sh` iskeleti (henüz imaj yok)
- Web sayfası iskeleti (tek sayfa: kimlik, konum cümlesi, faz listesi)
- **Kabul:** iskelet çalışıyor, ana hatta tek dosya değişikliği yok (`git diff --stat` temiz kanıtı)

### Faz 1 — İlk derlenebilir Anadolu (amd64)
- Ürün kimliği overlay'i (Anadolu adı/rozeti, `product.json` kimliği)
- İmzalı özet denemesi + doğrulama kutusu (sayfa)
- İlk açılış turu v1
- **Kabul:** amd64 ISO derleniyor, otomatik testler yeşil, imza doğrulaması sayfadan çalışıyor

### Faz 2 — Köprü evrimi
- Pano mesajı protokol denemesi → klasör paketi → QR eşleme → bildirim yansıtma prototipi
- **Kabul:** iki gerçek süreç/host testinde uçtan uca çalışıyor, geriye uyum (eski Köprü ile) bozulmuyor

**Durum (1. dilim — tamam):** Protokol mantığı `anadolu/bridge/` altına yazıldı ve test edildi: pano mesajı + yankı/bayat baskılama, soket çifti üstünden iki süreçli aktarım, klasör manifestosu (yol kaçışı/yinelenen/öet toplam denetimleri), QR eşleme yük biçimi (`ogzpair1:`) ve bildirim kapısı (yinelenme bastırma + uygulama aralığı). Daemon/UI entegrasyonu (eşlenmiş cihaz kanalı) sonraki dilimdir.

**Durum (2. dilim — tamam):** Eşleme deposu (`pairing_store.py`: sır özeti ile saklama, 0600 izin, atomik yazma, iptal, sabit zamanlı doğrulama) ve eşli pano kanalı (`channel.py`: eşsiz yanlışı sır reddi, köken beyanı denetimi) yazıldı; soket çifti üstünde uçtan uca testli. Sıradaki adım daemon uçlarıdır.

**Durum (3. dilim — tamam):** `daemon_ext.py` yazıldı: `/v2/pair` (oran sınırlı eşleme), `/v2/clipboard` (eşli pano), `/v2/folders` (manifesto + kayıt), `/v2/paired`. Derleme sarıcısı köprü paketini imaj ağacına kopyalar ve kopya `bridge_nearby.py`'ye korumalı kanca ekler (hata ana hat rotasına düşer). Masaüstü pano dinleyicisi prototipi overlay'e girdi; TLS pin doğrulaması ve eşleme UI'ı sonraki dilimdir.

**Durum (4. dilim — tamam):** `/v2/notifications` ucu eklendi (eşli kimlik zorunlu, sıkı bildirim şeması, yinelenme/aralık kapısı; derleme kopyasında `notify-send` geri çağrısıyla masaüstünde gösterilir). Masaüstü eşleme yardımcısı overlay'e girdi (`anadolu-pair.py` + uygulama kaydı): yerel IPv4'ü doğrular, `ogzpair1:` yükünü GUI metni/kopyalama düğmesiyle ya da `--text` ile gösterir. QR resmi üretimi ve TLS pin doğrulaması hâlâ sonraki dilimdir; pin işi, ana hattaki geçici oturum sertifikasıyla kalıcı eşleme kaydı arasındaki kimlik kararını gerektirir.

**Durum (5. dilim — tamam):** Pano alıcı tarafı da masaüstüne bağlandı: derleme kopyasındaki kanca, `/v2/clipboard` kabulünde metni Gtk ana döngüsüne `GLib.idle_add` ile güvenle uygular (gönderen watcher ile çift yönlü yol tamamlanır). Eşleme yardımcısına yönetim geldi: `--list` sır göstermeden eşli cihazları listeler, `--revoke <id>` eşlemeyi kaldırır. QR resmi ve TLS pin hâlâ açık; klasör dosyalarının mevcut transfer akışıyla uçtan uca gönderimi telefon kararına bağlıdır.

**Durum (6. dilim — tamam):** TLS pin altyapısı geldi ve dürüst ayrımı korur: kimlik parmak izi `fp`den ayrı, isteğe bağlı `pin` alanı eşleme kaydında saklanır (geçersiz pin kayıt oluşturmaz). Pano gönderenindeki `pinned_https_post`, kayıt pin taşıyorsa sertifikayı el sıkışma sonrası ve gövde gönderilmeden önce doğrular; uyuşmazlıkta hiçbir şey gitmez (yerel TLS sunucusuyla testli). Pin yoksa eski prototip davranışı sürer — ana hat sertifikaları oturumluk olduğundan pin değişimi eşlemeyi yenilemeyi gerektirir. QR resmi hâlâ sonraki dilimdir.

**Durum (7. dilim — tamam):** QR resmi geldi. Derleme sarıcısı, Anadolu imajı için **kopyadaki** `packages/common.list`e `qrencode` ekler (ana paket listesi değişmez, derleme testi kanıtlar). `anadolu-pair.py` GUI'de PNG QR'ı gösterir, `--qr` uçbirim QR'ı basar; `qrencode` yoksa her iki yol da yapıştırılabilir `ogzpair1:` metnine güvenle düşer. Böylece eşleme kodu artık taranabilir bir resim olarak da verilebilir; telefon tarafının tarayıp kullanması ayrı ana hat kararıdır.

**Durum (8. dilim — tamam):** Klasör gönderiminin gönderen saf mantığı tamamlandı: `folder_client.build_plan`, ana hat tanımlayıcı kurallarıyla doğrulanmış gönderici + manifesto + girdi başına mevcut transfer teklifi üretir. Mevcut akış düz kaydettiği için aynı dosya adı iki klasörde geçerse plan sessizce ezmek yerine reddeder (dizin yapısı sınırı belgelenir). Gerçek teslim NearbyClient onay akışıyla yapılır; karşı tarafın (telefonun) bunu kullanması ayrı karardır.

### Faz 3 — Sistem araçları
- Kurtarma Noktası v1, Eski Donanım Modu, Yükseltici prototipi (yalnız Anadolu içi)
- **Kabul:** geri alma gerçekten geri alıyor (test), Eski Donanım Modu bellek ölçümüyle kanıtlı

**Durum (Faz 3, 1. dilim — kayıt prototipi tamam):** `anadolu-recovery.py` (`--create/--list/--show/--diff`) kurulacak paket sürümleri + izlenen yapılandırma özetleriyle durumu kaydeder; kayıt adı kaçışına karşı korumalıdır. Geri yükleme bilerek YOKTUR — kök yetkisi ve güvenli yazma bütünlüğü sonraki dilimlerin kanıt işidir; sahte geri alma gösterilmez.

**Durum (Faz 3, 2. dilim — Eski Donanım ölçüm prototipi tamam):** `anadolu-legacy.py`, beyan yerine `/proc/meminfo` ölçümünden profil önerir (2 GiB altı ciddi, 4 GiB altı hafif) ve adım planı üretir; hiçbir sistemi değiştirmez. Eşikler sınır değerleriyle testlidir; uygulama adımları ancak geri alma yolu kanıtlanınca gelecektir.

**Durum (Faz 3, 3. dilim — Yükseltici kontrol prototipi tamam):** `anadolu-updater.py` geçerli ve aday `product.json` kayıtlarını sürümce karşılaştırır (available/current/ahead); ağa çıkmaz, indirmez, uygulamaz. Gerçek yükseltme imzalı özet + kurtarma noktası + geri alma kanıtı ister; kontrol prototipi bu kapının ilk şartıdır. Faz 3’ün üç aracı da artık kanıtlı prototip hâlindedir.

### Faz 4 — Kanıt ve topluluk
- Cihaz matrisi sayfası, topluluk test programı duyurusu, Rıfkı rutinleri, Cep fikirleri
- **Kabul:** matris sayfası canlı, ilk gönüllü cihaz kayıtları tabloda

**Durum (Faz 4, 1. dilim — matris başladı):** `anadolu/devices.json` tek kaynak oldu; sayfa tablosu bu kayıttan `check-devices.py` ile doğrulanır (test CI'da). İlk kayıtlar dürüst boşlukları gösterir: amd64 CI derlemesi pass, açılış/gerçek donanım henüz untested; Pi/i386 not-built. İlk gönüllü kaydı bu dosyaya işlenecek.

**Durum (Faz 4, 2. dilim — Rıfkı rutinleri prototipi tamam):** `anadolu-routines.py` sıkı şemalı rutinleri (kimlik/etiket/HH:MM/eylem kümesi) doğrular, vaktinde gelenleri ve sonraki çalışma zamanını hesaplar; hiçbir eylemi çalıştırmaz. Bozuk saat, bilinmeyen eylem ve yinelenen kimlik açıkça reddedilir. Çalıştırma, eylem başına yetki kanıtıyla sonraki dilimdir.

**Durum (Faz 4, 3. dilim — topluluk test programı tamam):** `anadolu/community/TEST-PROGRAMI.md` yayımlandı: adım adım deneme listesi, zorunlu gizlilik kuralı (eşleme kodu/sır asla paylaşılmaz) ve kaydın `devices.json` + sayfa tablosuna tek-gerçekle işlenme adımları. Sayfadaki matris bölümünden bağlantı verildi; denetim testi içeriği kilitler.

**Durum (Faz 4, 4. dilim — QEMU duman aracı tamam):** `anadolu/scripts/qemu-smoke.py` hazır: ISO'yu başsız QEMU ile açar, seri günlükte çekirdek açılış işareti arar; işaret yoksa "kanıt yok" diye dürüstçe başarısız raporlar (masaüstü kanıtı değildir). CI'a koşulmaz; sahte-qemu ile test edilir. Gerçek koşu, gönüllü/yerel makine bekler.

**Durum (Faz 4, 5. dilim — QEMU koşusu tamam):** CI koşusu `52873575480` (2026-12-31) PASS: (1) ISO içinden çekirdek+initrd doğrudan seri konsolla başlatıldı, açılış işareti görüldü; (2) GRUB ekran görüntüsünün OCR’ı “OguzDows Anadolu — Köklerinden güç alır” okudu. Kanıt sınırı: masaüstü kanıtı değildir; kanıt dosyaları koşunun `anadolu-qemu-kaniti` artefaktında. Matris kaydı `qemu-amd64`: boot `pass`.

Her faz sonunda: "Bu fikir ana hatta aday mı?" kararı ayrıca verilir; Anadolu'da kalmak da meşru sonuçtur.

---

## 7. Web sayfası planı (ayrı sayfa)

- **Kimlik:** Ana siteden ayrı ama akraba — açık tema, Anadolu vurgu rengi (toprak/kil tonu adayı).
- **Bölümler:** Hero ("OğuzDows'un deneysel kardeşi") → Neden Anadolu (boşluk tablosu özeti) →
  Özellik sütunları → Yol haritası zaman çizelgesi → İndir/dene (prerelease uyarısıyla) →
  Cihaz matrisi (Faz 4'te) → "Ana sürüm hangisi?" netlik kutusu.
- **Teknik:** Statik tek sayfa + aynı repo Pages; ana site üreteciyle ilişkisiz,
  ana hattaki köprü borcu buraya taşınmaz.

---

## 8. Verilen kararlar

1. **Yerleşim:** bu repo içinde `anadolu/` katmanı + `docs/anadolu/` sayfası (verildi).
2. **Kapsam:** Faz 1 — ilk derlenebilir amd64 imajı (verildi).
3. **İsim/slogan:** "OğuzDows Anadolu", "Köklerinden dener." (uygulandı).
4. **İlk mimari:** amd64; i386/Pi sonraki fazlara bırakıldı (uygulandı).
