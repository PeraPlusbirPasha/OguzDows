# Mimari inceleme ve Pocket tasarımı

## Mevcut OguzDows deposundan bulgular

| Katman | Depodaki mevcut çözüm | Pocket kararı |
|---|---|---|
| Cardputer ADV | `cardputer/`: ESP32-S3, ESP-IDF 5.4.x, LVGL 9.2, `oguz_*` saf-C modüller; 8 MiB flash ve PSRAM'siz tasarım. Donanım/SD/NVS kaynakları ve dar bellek bütçeleri için optimize. | Kaynak kodu doğrudan kopyalanmaz. UI fikri ve piksel marka dili alınır; Linux/Python uygulaması ayrı tutulur. |
| Raspberry Pi | `build-pi.sh` + kilitli `pi-gen`; `armhf` ARMv6 Zero/Zero W/WH, `arm64` yeni Pi'ler. `raspberrypi.yml` testleri ve `.img.xz` üretimini zaten yapıyor. | Mevcut release yoluna dokunmadan ayrı ürün ve Actions iş akışı. Zero WH için önce ARMv6 `armhf`. |
| Mevcut Pi oturumu | Xfce tabanlı tam OğuzDows masaüstü; bu 512 MiB elde taşınır ürün için gereğinden ağır. Depodaki `docs/PI-ZERO-OTURUM.md` Zero/Zero W'de ilk oturum sonrası siyah ekran riskini açıkça kaydediyor. | Hafif Pi OS Lite/pi-gen stage + tek tam ekran Pocket kabuğu hedeflenir; sistem masaüstüyle aynı anda çalıştırılmaz. |
| Ekran | Pi firmware/kernel/DTB pi-gen upstream'den; grafik katman X/GTK/Xfce. | Pi kernel sürücüsü ve device-tree yapılandırması ekranı sisteme sunar; Pocket SDL/X üzerinde sadece arayüzü çizer. Bir uygulama içinden tüm ekranların kernel sürücüsü olamaz. |
| CI ve güven | Mevcut Pi workflow kaynak sözleşmesi, QEMU/host GTK kapıları ve gerçek imaj export denetimi kullanıyor; yine de host testleri fiziksel Pi değildir. | `pocket.yml` mevcut işleri değiştirmeden veri katmanı ve SDL headless smoke çalıştırır. İlk paket kaynak arşividir; tam imaj workflow'u henüz ayrı entegrasyon aşamasıdır. |

## Hedef sistemin katmanları

1. **Boot / firmware:** upstream Pi boot zinciri, doğru model DTB/kernel/firmware. `armhf` minimum CPU ARM1176, `arm64` için Zero 2 W gibi ARMv8 hedefleri ayrı test edilir.
2. **Minimal kullanıcı alanı:** pi-gen Lite stage, ilk kullanıcıyı güvenli oluşturma, Türkçe locale/timezone, Wi-Fi arayüzü. Xfce, tarayıcı ve ofis demetleri hedef imaja eklenmez.
3. **Ekran adaptörü:** Xorg/SDL `modesetting`/DRM yolu HDMI ve kernelce desteklenen DSI için; yaygın SPI paneller ayrı profil (controller + overlay + pin + rotasyon + touch) ister. En az bir ekran doğrulanmazsa profile “deneysel” etiketi verilir.
4. **Pocket UI:** Python/Pygame çizimi; cihaz çözünürlüğüne göre uyarlama, klavye ve SDL pointer/touch event. Uygulama donanım sürücüsü, root yetkisi veya ağ servisi yönetmez.
5. **Uygulama modülleri:** hava/haber ağ isteği yalnız kullanıcı yenileyince; takvim/notlar SD karta atomik yazım; oyunlar yerel; müzik pygame mixer; ağ görünümü `nmcli` salt-okunur.
6. **Kalıcı veri:** `~/.local/share/oguzdows-pocket`. SD sökülme/ani güç kesintisi için not ve etkinlik yazımları temp+rename. Hava ve RSS önbelleği sınırlı boyutta tutulmalı.
7. **GitHub Actions:** test → armhf/arm64 paket → pi-gen build → imaj kontrolleri → artefact/checksum → test release. Public CI çıktısı için repo yazma token'ı gerekmez; Release yayımlamak ayrı, kullanıcı onaylı workflow olmalı.

## Bellek bütçesi hedefi (tasarım hedefi, ölçüm değil)

Zero WH 512 MiB RAM'in tamamı işletim sistemine açık değildir. Hedef, idle UI toplamında kernel/firmware dâhil yaklaşık 250 MiB altında kalmak; ağ/haber isteklerini tek iş parçacığı ve küçük yanıt limitiyle yapmak; aynı anda tek ekran/oyun kullanmak; büyük resim ve tarayıcı çalıştırmamaktır. Gerçek `free -m`, boot süresi, FPS ve 30 dakikalık termal test ancak fiziksel Zero WH üzerinde ölçülür. Bu kaynak-only MVP için böyle bir sonuç iddia edilmez.

## Sürüm kapıları

- **MVP (bu dal):** arayüz iskeleti, temel uygulama sayfaları, veri çekirdeği testleri, headless SDL render smoke. Başarılı host testi sadece kodun test ortamında açıldığını gösterir.
- **Pocket 0.1 imajı:** ayrı pi-gen armhf Lite image, güvenli ilk kullanıcı, HDMI otomatik açılış, offline not/takvim, checksum. Public GitHub Actions artifakti.
- **Pocket 0.2 ekran profilleri:** önce resmi DSI ve test edilecek SPI modelleri; model/driver/overlay matrisi, rotasyon ve dokunmatik kabul kaydı.
- **Donanım kabulü:** gerçek Zero WH/Zero 2 W, seçilen ekran, Wi-Fi, ses, SD çıkarma/elektrik kesintisi, idle/oyun RAM-FPS, 30 dakika boot/stabilite. Uygun cihaz yoksa “fiziksel test yapılmadı” açıkça kalır.

## Genişletme ilkeleri

- Tarihsel PC/Pi/Cardputer release dosyaları yeniden adlandırılmaz/değiştirilmez.
- Her ekran modeli ayrı kayda girer: üretici/model, çözünürlük, controller, kernel overlay/module, input mapping, rotasyon, Pi modeli ve kabul tarihi.
- Root daemon, uzaktan shell, otomatik Wi-Fi taraması, parola kayıt/telemetri ve imzasız otomatik güncelleme yok.
- Yalnız APT'nin resmi Pi Debian/Raspberry Pi kaynakları. Bilinmeyen overlay ya da üçüncü taraf binary boot aşamasına eklenmez.
