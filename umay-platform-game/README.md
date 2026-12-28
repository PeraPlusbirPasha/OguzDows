# UMAY: Virüs Avcıları 💾✨

Umay'a özel, hikâyeli bir 2D piksel-art platform oyunu. Bug'lar bir virüs gibi
dijital dünyada kol geziyor; kahramanımız Umay kodu tek tek temizleyip günü
mutlu sonla kapatıyor.

- **20 bölüm** — 5 biyom × 4 bölüm: Şehir, Buz Diyarı, Volkan, Orman, Çöl.
  Her biyomun 4. bölümü bir **boss** savaşıdır.
- **Bosslar:** NULL POINTER → SEGMENTASYON → STACK OVERFLOW → INFINITE LOOP → **VİRÜS PRİME**
- **Silahlar:** W güçlendiricisiyle 3 seviyeye çıkan lazer tabanca.
- **Booster'lar (araçlar):** 🛹 Hoverboard (B), 🚀 Jetpack (J), 🛡️ Kalkan (D).
- Canlı, çocuksu, techno temalı piksel grafikler ve WebAudio ile sentezlenen
  chiptune müzikler (her biyomun kendi şarkısı var).
- Tamamı tarayıcıda çalışır; sıfır harici bağımlılık (font dahil her şey yerel).

## Nasıl oynanır?

Bir statik sunucuyla açmak yeterli:

```bash
python3 -m http.server 8000
# sonra tarayıcıda: http://localhost:8000
```

### Kontroller

| Tuş | İşlev |
|---|---|
| ← → veya A / D | Hareket |
| Z, ↑, Boşluk | Zıpla (zıplarken basılı tut: daha yükseğe; jetpack ile uçuş) |
| X veya J | Ateş |
| M | Ses aç/kapat |
| P veya Esc | Duraklat |
| Enter | Ekranlar arası ilerle |

Mobilde ekrandaki dokunmatik butonlar kullanılır.

### İpuçları

- Düşmanın üstüne zıplayarak da yok edebilirsin.
- Yaylar (trampolinler) seni yükseğe fırlatır.
- Kalpler can verir, veri bitleri (✦) skor katar.
- Bölümler tamamladıkça açılır; ilerleme tarayıcıya kaydedilir.

## Dosyalar

| Dosya | Açıklama |
|---|---|
| `index.html` | Sayfa, UI ekranları (menü, hikâye kartı, bölüm seçimi, mutlu son...) |
| `css/style.css` | Piksel tema stilleri, CRT görünümü |
| `js/engine.js` | Fizik, oyuncu, girdi, parçacıklar |
| `js/entities.js` | Düşmanlar, bosslar, mermiler, eşyalar, hareketli platformlar |
| `js/levels.js` | 20 bölüm tanımı + deterministik seviye üretici |
| `js/sprites.js` | Kodla çizilen tüm piksel sprite'lar |
| `js/backgrounds.js` | Paralaks arka planlar + ortam parçacıkları (kar, kor, kum...) |
| `js/audio.js` | WebAudio sentez SFX ve chiptune müzikler |
| `js/game.js` | Ana döngü, render, kayıt sistemi, UI geçişleri |
| `assets/fonts/` | Press Start 2P (Latin + Latin-ext) — yerel, çevrimdışı çalışır |

## Hikâye

> Bir yazılımcının en büyük kâbusu: üretimde bir bug.
> Ama bu sefer bug'lar gerçek. "Virüsler" dijital şehrin sokaklarına yayıldı,
> sunucuları ele geçirdi, kodları çürüttü. Umay; lazer tabancası, hoverboard'u
> ve jetpack'iyle her biyomu tek tek temizliyor. Beş boss'u yenip VİRÜS PRİME'ı
> silen, sistemi özgürleştiren yine o olacak. İyi günler, kahraman. 💖
