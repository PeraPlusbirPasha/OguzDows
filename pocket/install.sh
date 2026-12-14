#!/bin/sh
set -eu

if [ "$(id -u)" -ne 0 ]; then
  echo "Kurulum için: sudo sh install.sh" >&2
  exit 2
fi

apt-get update
DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
  python3 python3-pygame xserver-xorg xinit openbox xserver-xorg-video-fbdev \
  fonts-dejavu-core ca-certificates

install -d -m 0755 /opt/oguzdows-pocket
install -m 0644 app.py core.py /opt/oguzdows-pocket/
install -m 0755 /opt/oguzdows-pocket/app.py /usr/local/bin/oguzdows-pocket

cat <<'EOF'
Kurulum tamamlandı. X oturumunu başlatmak için normal kullanıcı olarak:
  startx /usr/bin/python3 /opt/oguzdows-pocket/app.py

Bu MVP henüz otomatik giriş / otomatik açılış servisi kurmaz.
Ekran türü veya çözünürlüğü uymuyorsa /boot/firmware/config.txt içindeki
üretici/çekirdek ekran yapılandırmasını kontrol edin; rastgele overlay eklemeyin.
EOF
