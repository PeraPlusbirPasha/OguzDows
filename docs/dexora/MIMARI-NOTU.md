# Dexora mimari durumu (3.1 · Devrim)

Kural: **yanlış mimari .deb hiçbir imaja konmaz.** Her mimari ya kendi
native paketiyle gelir ya da bağımlılıkları kurulu, uygulaması olmayan
dürüst bir fallback gösterir.

| Mimari | Native Dexora | Nasıl gelir | Fallback |
| --- | --- | --- | --- |
| amd64 (PC ISO) | Var (`oguzdows-dexora_1.0.0_amd64.deb`, x86-64 baseline) | `build.sh` release .deb'ini `packages.chroot`'a gömer; workflow `linux` işi yeniden üretir | — |
| i386 (PC ISO) | Yok | Flutter Linux 32-bit hedefi desteklemez; amd64 .deb'i koymak mimari hatası olurdu | `adb`, `libgtk-3-0`, `libasound2` kurulur; başlatıcı mimari notu gösterir |
| arm64 (Raspberry Pi 64-bit) | Var (workflow üretir) | `.github/workflows/dexora-flutter.yml` → `linux-arm64` işi (`ubuntu-24.04-arm`, `oguzdows-dexora_1.0.0_arm64.deb`) | İmajda otomatik gömme yok; .deb ayrıca stage'e eklenebilir |
| armhf (Raspberry Pi 32-bit / ARMv6) | Yok | Flutter Linux armhf derlemesi yok; Pi OS armhf deposunda güvenilir `scrcpy` karşılığı da yok | `adb` kurulu; telefon bağlantısı Köprü ile |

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
amd64 masaüstü (gömülü), Windows (workflow `windows` işi, gömülü
scrcpy win64 engine) ve Android Köprü.
