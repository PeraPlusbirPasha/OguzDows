# OğuzDows Cep armhf imaj kanıtı

Bu kayıt yalnızca **host/QEMU derleme kanıtıdır**; fiziksel Raspberry Pi, ekran,
Wi-Fi, ses, dokunmatik veya 512 MB RAM/FPS kabulü değildir.

| Alan | Değer |
|---|---|
| Çalışma | [Pocket image run 49395228447](https://github.com/PeraPlusbirPasha/OguzDows/actions/runs/49395228447) |
| Tetik | `pocket-image.yml` → `build=image` (elle) |
| Kaynak commit | `4ba5fe7cb3f102301f0609a430d271fb95b7a2ba` |
| Sonuç | `success` |
| Süre | 55 dk 20 sn (QEMU altında armhf) |
| pi-gen commit | `8b71acc79287392a63985ba383c496d5419426b4` |
| pi-gen arşiv SHA-256 | `6f0e7ad86f6ace638e0601836c64de9434f8c34d438463dca8a96559aff4d256` |
| Çıktı | `OguzDows-Pocket-armhf.img.xz` |
| Sıkıştırılmış boyut | 647.490.068 bayt |
| İmaj SHA-256 | `ad7f5c2f6d8228e05f42491922792fff739c0bdc51f2c8b91744a0260cabf079` |

## Günlükten doğrulananlar

- `pi-upstream-audit.json`: `"errors": []`, `"physical_boot": false`.
- `stage-pocket` sonrası `oguzdows-pocket.service` etkinleştirildi.
- `getty@tty1.service` maskelendi (`/dev/null` bağlantısı).
- `oguz` hesabı/grubu oluşturuldu; `video`, `render`, `audio`, `input`, `gpio`,
  `spi`, `i2c` gruplarına eklendi.
- `python3-pygame 2.1.2+dfsg-5` armhf kuruldu.
- `Build finished` ve imaj sıkıştırma aşaması hatasız tamamlandı.

## Sınırlar

- İmaj hiçbir fiziksel Pi'de açılmadı; boot, KMSDRM, HDMI/DSI/SPI ekran,
  Wi-Fi, ses, SD çıkarma/elektrik kesintisi ve idle/oyun RAM-FPS ölçülmedi.
- GitHub artifact'ı 7 gün saklanır. Yerel kopya `pocket/` altında ignore edilir.
- `arm64` (Zero 2 W) bu kapıya dahil değildir.

## Yeniden üretim

```sh
# Linux + root + QEMU/binfmt + 20 GiB boş alan
sudo ./pocket/build-image.sh armhf
# veya GitHub'da pocket-image.yml → Run workflow → build=image
```
