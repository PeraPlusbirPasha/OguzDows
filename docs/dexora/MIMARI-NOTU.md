# Dexora mimari durumu (3.1.4 · Devrim)

Kural: **yanlış mimari .deb hiçbir imaja konmaz.** Her mimari ya kendi
native paketiyle gelir ya da mimariden bağımsız Python istemcisini kullanır.

| Mimari | Native Dexora | Evrensel Python Dexora | Fallback davranışı |
| --- | --- | --- | --- |
| amd64 (PC ISO) | Var (`oguzdows-dexora_1.0.0_amd64.deb`, x86-64 baseline) | Var (aynı imajda `/usr/share/oguzdows/dexora/dexora_app.py`) | Başlatıcı önce native paketi açar |
| i386 (PC ISO) | Yok | **Var** — imaja gömülü Python istemcisi | scrcpy yoksa adb özellikleri + screencap önizlemesi |
| arm64 (Raspberry Pi 64-bit) | Var (workflow üretir) | Var (imajda) | Başlatıcı önce native paketi açar; imajda otomatik gömme yok, .deb ayrıca stage'e eklenebilir |
| armhf (Raspberry Pi 32-bit / ARMv6) | Yok | **Var** — imaja gömülü Python istemcisi | scrcpy yoksa adb özellikleri + screencap önizlemesi |

## Evrensel Python istemcisi (her mimari)

- Kaynak: `dexora/dexora_app.py` (yalnız Python 3 standart kitaplığı).
  `scripts/configure.py` (PC ISO) ve `scripts/configure-pi.py` (Pi) bu
  dosyayı `/usr/share/oguzdows/dexora/dexora_app.py` yoluna koyar.
- Başlatıcı `/usr/local/bin/oguzdows-dexora`: önce `/usr/bin/oguzdows-dexora`
  ve `/opt/oguzdows-dexora/oguzdows_dexora` (native, yalnız kendi
  mimarisinde bulunur), sonra Python istemcisini açar.
- Gerekenler: `python3`, `adb` (Debian/Pi depolarında her mimaride var).
- **scrcpy:** Debian depolarında `scrcpy` paketi bulunmaz (bookworm ve
  trixie için de yok); bu yüzden hiçbir imajda zorunlu paket değildir.
  İstemci sırayla şuna bakar: paket içi `engine/`, sistemdeki `scrcpy`.
  - scrcpy varsa: sürümüne uygun bayraklarla tam hızlı yansıtma
    (1.x'te temel bayraklar, 2.x'te `--audio-source=output` vb.).
  - scrcpy yoksa: cihaz/uygulama listesi, pil, tuş gönderimi ve uygulama
    açma `adb` ile çalışır; görüntü `adb exec-out screencap -p`
    önizlemesiyle gösterilir (düşük kare hızı). Ses/sanal ekran modları
    scrcpy ister ve kullanıcıya açıkça söylenir.
- Ayrı dağıtım: `oguzdows-dexora_1.0.0_all.deb` (`Architecture: all`,
  `.github/workflows/dexora-flutter.yml` → `python-all` işi). Herhangi bir
  Linux mimarisine kurulabilir; içinde native ikili yoktur.

Ortak bağımlılıklar (`packages/common.list`, PC ve Pi ortak):
`adb`, `libgtk-3-0`, `libasound2`, `udev`, `alsa-utils`.
Kullanıcı `plugdev` grubuna Calamares `users.conf` varsayılan gruplarıyla eklenir.

`scrcpy` repo paketi hiçbir mimaride zorunlu değildir: 2026-12-28
derlemelerinde Debian depolarında bulunamadığı için `lb`/`pi-gen`
imajların tamamını düşürdü (PC'de ayrıca `android-udev-rules` Pi'de
bulunamadı). Gerek de yok: amd64/arm64 `.deb`'leri scrcpy engine'ini
gömer (`Depends` yalnız `libgtk-3-0`, `libasound2`) ve uygulama önce
kendi `engine/` dizinine bakar. `android-udev-rules` .deb'lerin
`Recommends`'udur ve Pi zorunlu listesinden de çıktı (aynı depo sorunu);
imajda yoksa telefon bağlantısı Köprü ile sürer.

Desteklenen istemciler (fallback metni):
amd64/arm64 masaüstü (native gömülü), her mimaride Python Dexora,
Windows (workflow `windows` işi, gömülü scrcpy win64 engine) ve Android Köprü.
