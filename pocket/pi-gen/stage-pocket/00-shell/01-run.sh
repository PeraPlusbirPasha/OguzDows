#!/bin/bash -e
# Install the direct-boot OğuzDows Cep shell into the Pocket image.
install -d -m 0755 "${ROOTFS_DIR}/opt/oguzdows-pocket"
install -m 0644 files/pocket/app.py files/pocket/core.py files/pocket/VERSION \
    "${ROOTFS_DIR}/opt/oguzdows-pocket/"
install -m 0755 files/pocket/run-pocket.sh "${ROOTFS_DIR}/opt/oguzdows-pocket/"
install -d -m 0755 "${ROOTFS_DIR}/etc/systemd/system"
sed -e 's|@USER@|oguz|g' \
    -e 's|@GROUP@|oguz|g' \
    -e 's|@UID@|1000|g' \
    -e 's|@HOME@|/home/oguz|g' \
    files/pocket/oguzdows-pocket.service.in \
    > "${ROOTFS_DIR}/etc/systemd/system/oguzdows-pocket.service"
chmod 0644 "${ROOTFS_DIR}/etc/systemd/system/oguzdows-pocket.service"

on_chroot <<'EOF'
set -e
id oguz >/dev/null 2>&1 || { echo 'pi-gen did not create the oguz account' >&2; exit 1; }
if ! getent group oguz >/dev/null 2>&1; then
    groupadd --system oguz
fi
usermod -aG video,render,audio,input oguz 2>/dev/null || usermod -aG video,audio,input oguz
passwd -l oguz
rm -f /etc/sudoers.d/010_pi-nopasswd /etc/sudoers.d/010_oguz-nopasswd /etc/sudoers.d/oguz
# Offline systemctl: enable/mask/set-default work in the pi-gen chroot; daemon-reload does not.
systemctl enable oguzdows-pocket.service
systemctl disable getty@tty1.service 2>/dev/null || true
systemctl mask getty@tty1.service
for display_manager in lightdm gdm3 sddm; do
    systemctl disable "${display_manager}.service" 2>/dev/null || true
done
systemctl set-default multi-user.target
if [ -f /etc/systemd/system/userconfig.service ]; then
    systemctl disable userconfig.service 2>/dev/null || true
fi
EOF
