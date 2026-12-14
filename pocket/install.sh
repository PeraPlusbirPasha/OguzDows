#!/bin/sh
# Install OğuzDows Cep on an existing Raspberry Pi OS Lite (bookworm/trixie).
# Default is a direct-boot kiosk: no Xorg, no XFCE, no display manager.
set -eu

usage() {
    cat <<'EOF'
Kullanım: sudo sh install.sh [seçenekler]
  --user=AD          Kabuğu çalıştıracak yerel kullanıcı (varsayılan: sudo kullanıcısı)
  --dev              Xorg + Openbox kur, servisi etkinleştirme (masaüstünde pencere testi)
  --no-start         Servisi etkinleştir ama hemen başlatma
  --replace-desktop  lightdm/gdm3/sddm açıksa devre dışı bırak (kiosk için önerilir)
  -h, --help         Bu yardımı göster
EOF
}

if [ "$(id -u)" -ne 0 ]; then
    echo "Kurulum için: sudo sh install.sh" >&2
    exit 2
fi

MODE=kiosk
START_NOW=1
REPLACE_DESKTOP=0
TARGET_USER="${SUDO_USER:-$(id -un)}"
for argument in "$@"; do
    case "$argument" in
        --dev) MODE=dev ;;
        --no-start) START_NOW=0 ;;
        --replace-desktop) REPLACE_DESKTOP=1 ;;
        --user=*) TARGET_USER="${argument#--user=}" ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Bilinmeyen seçenek: $argument" >&2; usage >&2; exit 2 ;;
    esac
done

if ! id "$TARGET_USER" >/dev/null 2>&1; then
    echo "Kullanıcı bulunamadı: $TARGET_USER" >&2
    exit 2
fi
TARGET_UID=$(id -u "$TARGET_USER")
TARGET_GROUP=$(id -gn "$TARGET_USER")
TARGET_HOME=$(getent passwd "$TARGET_USER" | cut -d: -f6)
SOURCE=$(cd -- "$(dirname -- "$0")" && pwd)

apt-get update
DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    python3 python3-pygame libsdl2-2.0-0 libdrm2 libgbm1 \
    fonts-dejavu-core ca-certificates
if [ "$MODE" = dev ]; then
    DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        xserver-xorg xinit openbox xserver-xorg-video-fbdev
fi

install -d -m 0755 /opt/oguzdows-pocket
install -m 0644 "$SOURCE/app.py" "$SOURCE/core.py" "$SOURCE/VERSION" /opt/oguzdows-pocket/
install -m 0755 "$SOURCE/run-pocket.sh" /opt/oguzdows-pocket/
install -m 0644 "$SOURCE/systemd/oguzdows-pocket.service.in" /opt/oguzdows-pocket/

usermod -aG video,render,audio,input "$TARGET_USER" 2>/dev/null || \
    usermod -aG video,audio,input "$TARGET_USER" 2>/dev/null || true

if [ "$MODE" = dev ]; then
    install -m 0755 "$SOURCE/app.py" /usr/local/bin/oguzdows-pocket
    cat <<EOF
Geliştirme kurulumu tamamlandı. X oturumunda pencere olarak başlat:
  SDL_VIDEODRIVER=x11 startx $SOURCE/run-pocket.sh
Masaüstünde test için SDL_VIDEODRIVER=x11 kullanılır.
EOF
    exit 0
fi

sed -e "s|@USER@|$TARGET_USER|g" \
    -e "s|@GROUP@|$TARGET_GROUP|g" \
    -e "s|@UID@|$TARGET_UID|g" \
    -e "s|@HOME@|$TARGET_HOME|g" \
    "$SOURCE/systemd/oguzdows-pocket.service.in" > /etc/systemd/system/oguzdows-pocket.service
chmod 0644 /etc/systemd/system/oguzdows-pocket.service

systemctl daemon-reload
systemctl disable getty@tty1.service >/dev/null 2>&1 || true
systemctl stop getty@tty1.service >/dev/null 2>&1 || true
systemctl enable oguzdows-pocket.service

if [ "$REPLACE_DESKTOP" -eq 1 ]; then
    for display_manager in lightdm gdm3 sddm; do
        systemctl disable --now "$display_manager.service" >/dev/null 2>&1 || true
    done
fi

if [ "$START_NOW" -eq 1 ] && [ -e /dev/tty1 ]; then
    systemctl restart oguzdows-pocket.service || true
fi

cat <<EOF
Kurulum tamamlandı. tty1 doğrudan OğuzDows Cep kabuğuna ayrıldı.
  Durum:   systemctl status oguzdows-pocket
  Günlük:  journalctl -u oguzdows-pocket -b
  Durdur:  sudo systemctl disable --now oguzdows-pocket
Veri: $TARGET_HOME/.local/share/oguzdows-pocket

Not: lightdm/gdm3/sddm açıksa ekranı o da alabilir. Kiosk için
'sudo sh install.sh --replace-desktop' veya ilgili servisi elle kapat.
Ekran/overlay ayarları model bazlıdır; /boot/firmware/config.txt dosyasını
rastgele değiştirmeyin. Fiziksel Pi testi bu betik tarafından yapılmaz.
EOF
