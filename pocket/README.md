# OğuzDows Pocket — Pi Zero WH için başlangıç sürümü

> **Durum: geliştirme MVP'si; tam SD imajı ve fiziksel donanım kabulü değildir.** Bu klasör ayrı bir ürün koludur; mevcut PC/Pi/Cardputer sürümlerinin dosyalarını değiştirmez. Arayüz Python + Pygame ile, X/SDL tarafından sunulan ekran çözünürlüğüne uyumlu çizilir. 512 MB Pi Zero WH hedeflenir; burada fiziksel Zero WH, dokunmatik panel veya SPI ekran üzerinde boot/FPS/RAM kabulü yapılmadı.

## Şu an çalışan temel

- 2 saniyelik blok/piksel tarzı OğuzDows açılış kartı ve büyük dokunma hedefli koyu-amber ana menü.
- Klavye ve fare/dokunmatik (X input aygıtı tarafından fare olayı olarak sunuluyorsa) gezinme.
- Hava: Istanbul varsayılan koordinatları, anahtarsız Open-Meteo isteği, son başarılı yanıtı yerel önbelleğe alma.
- Takvim: yerel etkinlik kaydı. Takvimde `+` tuşuna bas; `YYYY-MM-DD başlık` yazıp Enter'a bas.
- Not defteri: basılan tuşları kullanıcı hesabındaki metin dosyasına atomik kayıt.
- Dört mini oyun: Yılan, Pong, Hafıza, 2048. Ok tuşları/WASD veya dokunma.
- On ek işlev: hesap makinesi (kısıtlı AST, `eval` yok), 25 dakikalık odak sayacı, ev klasörü dosya gezgini, MP3/OGG/WAV çalma, NetworkManager bağlantı/IP özeti, RAM/SD/model bilgisi, BBC Türkçe RSS ve haber önbelleği, GPIO pin referansı, saat/tarih, F12 ekran görüntüsü.
- Hava ve haber için ağ isteği yalnız ilgili yenileme eyleminde yapılır. Notlar/etkinlikler çevrimdışı çalışır.

Veriler `~/.local/share/oguzdows-pocket/` altında tutulur. Ağ parolası, açık port, uzaktan kabuk, telemetri veya otomatik dosya çalıştırma yoktur. RSS başlıkları/harici bağlantılar otomatik açılmaz.

## Raspberry Pi ekran / driver politikası

“Raspberry Pi'ye bağlanan her ekran için tek driver” diye güvenilir bir paket yoktur. HDMI, resmi DSI ekranlar ve SPI HAT'ler farklı Linux kernel sürücüleri, device-tree overlay'leri, çözünürlük ve dokunmatik eşlemesi kullanır. Bir HAT'in yalnızca aynı kontrolcü adını taşıması bile aynı pin/overlay/rotasyon ayarını garanti etmez.

MVP, ekranı kendi başına sürmeye çalışmaz; Linux'un Xorg/SDL'ye sunduğu çözünürlükte pencereyi tam ekran açar. Bu nedenle:

| Bağlantı | Yaklaşım / sınır |
|---|---|
| HDMI | Raspberry Pi OS kernel/DRM modesetting; en güvenli ilk hedef. |
| Resmi DSI | Üreticinin güncel Raspberry Pi OS kernel ve DSI yapılandırması; model bazlı fiziksel test gerekir. |
| SPI TFT (ILI9341/ILI9486/ILI9488/ST7789 vb.) | Henüz Pocket'a özel otomatik driver/profil yok. Her kartın overlay, SPI pinleri, rotation ve touch eşlemesi ayrıca gerekir. |
| I²C OLED (SSD1306 vb.) | Küçük çözünürlük/renk sınırı nedeniyle bu grafik arayüz için hazır destek iddia edilmez. |

İlk deneme **Zero WH + HDMI** (veya modeli kesin bilinen resmi DSI) olmalı. SPI ekran modelini daha sonra seçici profillere eklemek gerekir; model/üretici sürücüsünü doğrulamadan boot ayarlarını otomatik değiştirmeyin. Bir overlay'i bütün Pi kartlarına zorlamak boot'u bozabilir.

## Yerel kurulum (mevcut Pi OS Lite üzerinde test)

Raspberry Pi OS Lite 32-bit (Bookworm/Trixie uyumlu) üzerine, klavye/ekran bağlıyken:

```sh
# pocket klasörünü Pi'ye kopyala, sonra o klasörde:
sudo sh install.sh
startx /usr/bin/python3 /opt/oguzdows-pocket/app.py
```

`install.sh`, Pygame, Xorg ve Openbox paketlerini APT'den kurar; dosyaları `/opt/oguzdows-pocket` altına kopyalar. Otomatik kullanıcı açma, parolasız sudo veya otomatik giriş etkinleştirmez. Test bitince `Ctrl+C`/masaüstünden çıkıp `sudo poweroff` ile kapat.

## GitHub'a gönderme ve Actions

ZIP'ten çıkarılan klasörde `pocket/GITHUBA-GONDER.bat` (Windows) veya `pocket/GITHUBA-GONDER.sh` (macOS/Linux) çalıştırılabilir. Yardımcı yeni bir clone ve branch oluşturur, dosyaları ekleyip commit/push yapar; mevcut clone'u değiştirmez. Git/Python gerekir; giriş için GitHub CLI'nin tarayıcı oturumunu ya da Git Credential Manager/SSH kullanır, token/parola istemez. Ayrıntı: `UPLOAD-GUIDE-TR.md`.

`.github/workflows/pocket.yml`, kaynak söz dizimini, veri katmanı testlerini ve checksum'lu taşınabilir kaynak arşivini üretir. **Bu ilk workflow `.img.xz` Raspberry Pi işletim sistemi imajı üretmez.** Tam Pocket SD imajı için sonraki entegrasyon işi: ayrı, düşük RAM'li `pi-gen` stage'i (armhf ARMv6; Zero 2 W için ayrıca armhf/arm64 kararı), ilk kullanıcı/ilk boot, Xorg/SDL autostart, HDMI/DSI/SPI profil seçimi ve disk/RAM kabul testleri. Var olan `raspberrypi.yml` imajı ise mevcut Xfce OğuzDows Pi dağıtımıdır; Pocket imajı diye adlandırılmamalıdır.

## Geliştirme / test

```sh
python3 -m pip install -r requirements-dev.txt
cd pocket
python3 -m unittest discover -s tests -v
python3 app.py
```

Pygame uygulaması Pi'de gerçek ekran/girdi ile ayrıca doğrulanmalıdır. GitHub testleri fiziksel Pi, GPU, SPI/DSI, ses, Wi-Fi veya 512 MB bellek kabulü yerine geçmez.
