# OğuzDows Cep — Pi Zero WH için doğrudan açılan kabuk

> **Durum: 0.2.0 kaynak sürümü; armhf imajı QEMU'da başarıyla derlendi, fiziksel donanım kabulü yapılmadı** (bkz. [IMAGE-EVIDENCE.md](IMAGE-EVIDENCE.md)). Bu klasör ayrı bir ürün koludur; mevcut PC/Pi/Cardputer sürümlerinin dosyalarını değiştirmez. Hedef **Raspberry Pi Zero WH (512 MB, ARMv6/armhf)** ve benzeri düşük bellekli kartlardır.

OğuzDows Cep, bir masaüstü ortamı değildir. **Xorg, XFCE, LightDM veya başka bir masaüstü oturumu açmaz.** Cihaz açıldığında tty1 üzerinde doğrudan kendi tam ekran kabuğunu başlatır; SDL önce **KMS/DRM** video arka ucunu dener. Arayüz dili, M5Stack Cardputer ADV çalışmasının geliştirilmiş halidir: koyu zeytin zemin, metal çerçeve, iki satırlı durum çubuğu, gölge/parlaklık yerine düz renk, amber seçim köşeleri ve tek görevli oturum.

## 0.2.0'da ne var?

- **Cardputer ADV dilinde kabuk:** metal çerçeveli üst panel (sol logo + `OĞUZDOWS`, orta saat/tarih, sağda SD/NET/pil rozetleri), alt eylem çubuğu, ok tuşları/WASD ve fare-dokunmatik gezinme.
- **Takvim:** gerçek ay ızgarası (Pazartesi başlangıçlı), bugün ve seçili gün vurgusu, etkinlik noktaları, gün bazlı etkinlik listesi, `+` ile ekleme, `Del` ile silme, ay/tarih gezinmesi.
- **Hava durumu:** anahtarsız Open-Meteo; güncel sıcaklık, hissedilen, nem, rüzgâr ve **3 günlük tahmin** (en yüksek/en düşük, yağış yüzdesi). Başarısız istekte son iyi yanıt **önbellekten** gösterilir ve `ÖNBELLEK` etiketiyle ayrılır. `C` ile şehir seçimi.
- **Çevrimdışı öncelik:** notlar, takvim ve hava/haber önbelleği SD karta **fsync + geçici dosya + atomik rename** ile yazılır; ani güç kesintisi yarım dosya bırakmaz.
- **Araçlar:** not defteri, hesap makinesi (kısıtlı AST, `eval` yok), 25 dakikalık Pomodoro, dosya gezgini/önizleme, MP3/OGG/WAV çalma, `nmcli` ağ özeti, RAM/SD/model bilgisi, BBC Türkçe RSS önbelleği, GPIO pin rehberi, ekran görüntüsü.
- **Oyunlar:** Yılan, Pong, Hafıza ve 2048; klavye veya dokunma.
- **Doğrudan açılış:** `run-pocket.sh` + `systemd/oguzdows-pocket.service.in`; tty1 getty'si yerine kabuk. Masaüstü yöneticisi (lightdm/gdm3/sddm) kapatılırsa cihaz hiçbir masaüstüne düşmez.
- **Deneysel imaj akışı:** `pi-gen/stage-pocket` ve `build-image.sh` ile armhf Lite tabanlı SD imajı. `.github/workflows/pocket-image.yml` yalnız elle `build=image` seçilince çalışır. İlk deneysel armhf derlemesi 14 Aralık 2026'da QEMU'da **başarılı** oldu (55 dk, sıkıştırılmış ~647 MB, SHA-256 `ad7f5c2f…`); ayrıntı ve sınırlar [IMAGE-EVIDENCE.md](IMAGE-EVIDENCE.md).

Veriler `~/.local/share/oguzdows-pocket/` altında tutulur (`notes.txt`, `events.json`, `weather.json`, `news.json`, `screenshots/`). Ağ parolası, açık port, uzaktan kabuk, telemetri veya otomatik dosya çalıştırma yoktur. Hava/haber isteği yalnız ilgili yenileme eyleminde yapılır.

## Kurulum

### Mevcut Raspberry Pi OS Lite üzerinde (önerilen ilk deneme)

```sh
# bu pocket klasörünü Pi'ye kopyala, sonra:
sudo sh install.sh --user=oguz --replace-desktop
sudo reboot
```

`install.sh`; Pygame/SDL2, DRM/GBM ve DejaVu yazı tiplerini APT'den kurar, dosyaları `/opt/oguzdows-pocket` altına kopyalar, `oguzdows-pocket.service` birimini oluşturur, tty1 getty'sini kapatır ve `--replace-desktop` verildiyse masaüstü yöneticisini devre dışı bırakır. **Parolasız sudo, ortak hesap veya otomatik WiFi parolası oluşturmaz.** Giriş hesabı `oguz` (veya `--user=` ile verdiğin kullanıcı) olur.

Masaüstünde pencere olarak denemek için:

```sh
sudo sh install.sh --dev
SDL_VIDEODRIVER=x11 startx /usr/bin/python3 /opt/oguzdows-pocket/app.py
```

### Kaynaktan geliştirme / test (X gerekmez)

```sh
python3 -m pip install -r pocket/requirements-dev.txt
cd pocket
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy python3 -m unittest discover -s tests -v
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy python3 tests/smoke_ui.py
SDL_VIDEODRIVER=dummy python3 app.py        # penceresiz doğrulama
OGUZDOWS_POCKET_WINDOWED=1 python3 app.py   # masaüstünde pencere
```

## SD imajı (deneysel)

```sh
# yalnız yapılandırma, root gerekmez:
./pocket/build-image.sh armhf --configure-only

# gerçek imaj: Linux + root + QEMU/binfmt + yeterli disk
sudo ./pocket/build-image.sh armhf
```

Çıktı `pocket/OguzDows-Pocket-armhf.img.xz` ve `.sha256` olur. 16 GB+ SD/USB karta Raspberry Pi Imager → özel imaj ile yaz. **Imager kullanıcı/SSH özelleştirmesi uygulama.** İmaj ilk açılışta kilitli `oguz` hesabıyla tty1'e doğrudan kabuğu açar; SSH kapalıdır. Fiziksel Pi, ekran, Wi-Fi, ses ve 512 MB bellek kabulü bu depoda yapılmadı. Başarılı ilk host/QEMU derlemesinin çalışma bağlantısı, günlük bulguları ve checksum'ı [IMAGE-EVIDENCE.md](IMAGE-EVIDENCE.md) dosyasındadır; GitHub artifact'ı 7 gün saklanır.

## Ekran / driver politikası

“Her Raspberry Pi ekranı için tek driver” güvenilir bir varsayım değildir. HDMI, resmi DSI ve SPI HAT'ler farklı kernel sürücüleri, device-tree overlay'leri, çözünürlük ve dokunmatik eşlemesi kullanır.

| Bağlantı | Yaklaşım / sınır |
|---|---|
| **HDMI** | Pi kernel/DRM modesetting; ilk ve en güvenli hedef. |
| **Resmi DSI** | Üreticinin güncel Pi OS kernel/DSI yapılandırması; model bazlı fiziksel test gerekir. |
| **SPI TFT** (ILI9341/ILI9486/ST7789 vb.) | Pocket'a özel otomatik profil yok. Overlay, pin, rotation ve touch ayrıca gerekir. |
| **I²C OLED** (SSD1306 vb.) | Küçük çözünürlük/renk sınırı nedeniyle bu grafik arayüz için destek iddia edilmez. |

`run-pocket.sh` sırasıyla `kmsdrm` ve `x11` arka uçlarını dener. **KMS/DRM kullanılamıyorsa** SDL2'nin X11 desteği gerekir; bu durumda “X yok” hedefi tutmaz. Pi OS Lite'ta `python3-pygame`/`libsdl2` KMSDRM ile derlenmiş olmalıdır; `kmsdrm` erişimi için servis `video`/`render` gruplarındadır. Ekranı zorla değiştiren overlay eklemeyin; modeli ve üretici yapılandırmasını doğrulayın.

## Bellek ve kabul sınırları

- Hedef: boşta kabuk + kernel/firmware toplamında yaklaşık 250 MiB altında kalmak. Bu bir **tasarım hedefidir, ölçüm değildir.**
- Aynı anda tek ekran/oyun; arka planda sürekli ağ, tarayıcı veya görsel efekt yoktur.
- Hava/haber tek iş parçacığında ve küçük yanıt sınırıyla çekilir.
- Gerçek `free -m`, boot süresi, FPS, termal ve 30 dakika stabilite ancak fiziksel Zero WH üzerinde ölçülür; burada iddia edilmez.
- 512 MB'de modern tarayıcı/ofis çalıştırmak hedeflenmez.

## Yol haritası / kapılar

- **MVP (bu dal):** arayüz, veri katmanı, doğrudan açılış birimi, pi-gen aşaması, host testleri ve başsız SDL smoke.
- **Pocket 0.2 imajı:** gerçek armhf Lite imajı, kilitli hesap, tty1 kabuğu, checksum; fiziksel HDMI testi.
- **Ekran profilleri:** resmi DSI ve test edilecek SPI modelleri için model/driver/overlay/rotation/touch matrisi.
- **Donanım kabulü:** Zero WH/Zero 2 W, seçilen ekran, Wi-Fi, ses, SD çıkarma/elektrik kesintisi, idle/oyun RAM-FPS, 30 dakika boot/stabilite.

## Bilinçli sınırlar

- Tarihsel PC/Pi/Cardputer yayın dosyaları yeniden adlandırılmaz/değiştirilmez.
- Root daemon, uzaktan shell, otomatik Wi-Fi taraması, parola kaydı/telemetri ve imzasız otomatik güncelleme yoktur.
- Yalnız APT'nin resmi Raspberry Pi/Debian kaynakları kullanılır; bilinmeyen overlay veya üçüncü taraf binary boot aşamasına eklenmez.
- Bu ürün bir Linux dağıtımı değil, Pi OS üzerinde çalışan tek amaçlı bir kabuktur. “Linux yok” iddiası, kernel/firmware'in olmadığı anlamına gelmez; masaüstü ortamının olmadığı anlamına gelir.
