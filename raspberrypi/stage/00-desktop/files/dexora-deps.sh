#!/bin/sh
# Chroot içinde: Dexora yan bağımlılıklarını en-iyi-çabayla kur.
# scrcpy/android-udev-rules Pi depolarında bulunamayınca imaj düşmesin
# (2026-12-28 arm64 derlemesi "Unable to locate package" ile düştü).
export DEBIAN_FRONTEND=noninteractive
apt-get update || true
for package in scrcpy android-udev-rules; do
    if apt-get install -y --no-install-recommends "$package"; then
        echo "Dexora: $package kuruldu."
    else
        echo "Dexora: $package bu depolarda yok; atlandı."
    fi
done
true
