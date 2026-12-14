# Mimari inceleme ve OğuzDows Cep tasarımı

## Depodaki mevcut çözümlerden bulgular

| Katman | Depodaki mevcut çözüm | Cep (Pocket) kararı |
|---|---|---|
| Cardputer ADV | `cardputer/`: ESP32-S3, ESP-IDF 5.4.x, LVGL 9.2, `oguz_*` saf-C modüller; 8 MiB flash ve PSRAM'siz tasarım. Donanım/SD/NVS ve dar bellek bütçesi için optimize. | Kaynak kodu kopyalanmaz. **Arayüz dili ve piksel marka kimliği** alınır: koyu zeytin, metal çerçeve, iki satırlı durum çubuğu, amber seçim köşeleri, tek görevli oturum. Uygulama ayrı bir Python/Pygame ürünüdür. |
| Raspberry Pi | `build-pi.sh` + kilitli `pi-gen`; `armhf` ARMv6 Zero/Zero W/WH ve `arm64` yeni Pi'ler. Xfce masaüstü imajı üretir. | Mevcut yayın yoluna dokunulmaz. Pocket için ayrı **Lite tabanlı `stage-pocket`** ve ayrı `build-image.sh`/iş akışı. Hedef önce ARMv6 `armhf`. |
| Mevcut Pi oturumu | Xfce tabanlı tam OğuzDows masaüstü; 512 MiB taşınabilir ürün için ağır. `docs/PI-ZERO-OTURUM.md` Zero/Zero W'de ilk oturum sonrası siyah ekran riskini açıkça kaydediyor. | **Xorg/XFCE/LightDM yok.** tty1 üzerinde systemd servisi doğrudan kabuğu başlatır; SDL önce KMS/DRM dener. Masaüstüyle aynı anda çalışmaz. |
| Ekran | Pi firmware/kernel/DTB pi-gen upstream'den; grafik katman X/GTK/Xfce. | Pi kernel sürücüsü ve device-tree yapılandırması ekranı sisteme sunar; kabuk SDL/KMS üzerinde yalnız arayüzü çizer. Kabuk tek başına kernel sürücüsü değildir. |
| CI ve güven | Mevcut Pi iş akışı kaynak sözleşmesi, QEMU/host GTK kapıları ve gerçek imaj export denetimi kullanıyor; host testleri fiziksel Pi değildir. | `pocket.yml` hızlı test/paket üretir. `pocket-image.yml` **yalnız elle** `build=image` seçilince armhf imajı derler. Fiziksel doğrulama iddia edilmez. |

## Hedef sistemin katmanları

1. **Boot/firmware:** upstream Pi boot zinciri, model DTB/kernel/firmware. `armhf` minimum CPU ARM1176; Zero 2 W/arm64 ayrı kapı.
2. **Minimal kullanıcı alanı:** pi-gen Lite stage; kilitli `oguz` hesabı, Türkçe locale/timezone, SSH kapalı. Xfce, tarayıcı ve ofis demetleri yok.
3. **Ekran adaptörü:** SDL2 `kmsdrm` (tercih) → `x11` (yalnız son çare). HDMI ilk hedef; DSI/SPI profilleri model bazlı ayrı kapı.
4. **Kabuk (`pocket/app.py`):** Pygame çizimi; çözünürlüğe uyarlanan düzen, klavye ve SDL pointer/touch olayları. Donanım sürücüsü, root yetkisi veya ağ servisi yönetmez.
5. **Uygulama modülleri:** hava/tahmin ve haber ağ isteği yalnız kullanıcı yenileyince; takvim/notlar SD karta atomik yazım; oyunlar yerel; müzik pygame mixer; ağ görünümü `nmcli` salt-okunur.
6. **Kalıcı veri (`core.py`):** `~/.local/share/oguzdows-pocket`. Not/etkinlik/hava/haber yazımları **geçici dosya + fsync + atomik rename**. Hava/haber önbelleği sınırlı boyutta.
7. **Doğrudan açılış:** `run-pocket.sh` + `oguzdows-pocket.service`; tty1 getty yerine kabuk. `PAMName=login`, `video/render/audio/input` grupları, `Restart=on-failure`.
8. **GitHub Actions:** `pocket.yml` (test + paket + pi-gen compose doğrulaması) her PR'da; `pocket-image.yml` yalnız elle imaj. Public CI çıktısı için repo yazma token'ı gerekmez.

## Bellek bütçesi hedefi (tasarım hedefi, ölçüm değil)

Zero WH 512 MiB RAM'in tamamı kullanıcı alanına açık değildir. Hedef, boşta kabuk + kernel/firmware toplamında yaklaşık 250 MiB altında kalmak; ağ/haber isteklerini tek iş parçacığı ve küçük yanıt sınırıyla yapmak; aynı anda tek ekran/oyun kullanmak; büyük resim ve tarayıcı çalıştırmamaktır. Gerçek `free -m`, boot süresi, FPS ve 30 dakikalık termal test ancak fiziksel Zero WH üzerinde ölçülür. Bu kaynak-only sürüm böyle bir sonuç iddia etmez.

## Sürüm kapıları

- **MVP (bu dal):** arayüz iskeleti, Cardputer ADV dilinde ana menü, ay ızgaralı takvim, 3 günlük hava tahmini, veri çekirdeği testleri, başsız SDL render smoke, doğrudan açılış birimi, pi-gen aşaması.
- **Pocket 0.2 imajı:** ayrı pi-gen armhf Lite imajı, kilitli hesap, tty1 kabuğu, checksum. **Host/QEMU derlemesi başarılı** (55 dk, `ad7f5c2f…`, [IMAGE-EVIDENCE.md](IMAGE-EVIDENCE.md)); yalnız HDMI/DSI profilinde fiziksel kabul hâlâ bekliyor.
- **Pocket 0.3 ekran profilleri:** resmi DSI ve test edilecek SPI modelleri; model/driver/overlay matrisi, rotasyon ve dokunmatik kabul kaydı.
- **Donanım kabulü:** gerçek Zero WH/Zero 2 W, seçilen ekran, Wi-Fi, ses, SD çıkarma/elektrik kesintisi, idle/oyun RAM-FPS, 30 dakika boot/stabilite. Uygun cihaz yoksa “fiziksel test yapılmadı” açıkça kalır.

## Genişletme ilkeleri

- Tarihsel PC/Pi/Cardputer release dosyaları yeniden adlandırılmaz/değiştirilmez.
- Her ekran modeli ayrı kayda girer: üretici/model, çözünürlük, controller, kernel overlay/module, input mapping, rotasyon, Pi modeli ve kabul tarihi.
- Root daemon, uzaktan shell, otomatik Wi-Fi taraması, parola kayıt/telemetri ve imzasız otomatik güncelleme yok.
- Yalnız APT'nin resmi Pi Debian/Raspberry Pi kaynakları. Bilinmeyen overlay ya da üçüncü taraf binary boot aşamasına eklenmez.
- “Linux yok” hedefi **masaüstü ortamının yokluğu** olarak yorumlanır; kernel/firmware zorunludur ve bir SDL video arka ucu (KMS/DRM) gerekir.
