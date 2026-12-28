#!/bin/bash
# Dexora yan bağımlılıkları (scrcpy/android-udev-rules) depolarda varsa kur;
# yokluğu imajı düşürmez (bkz. docs/dexora/MIMARI-NOTU.md).
on_chroot < files/dexora-deps.sh
