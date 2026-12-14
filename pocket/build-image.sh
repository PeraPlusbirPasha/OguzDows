#!/usr/bin/env bash
# Build a minimal OğuzDows Cep (Pocket) armhf SD image with pi-gen.
# This is separate from build-pi.sh (the Xfce desktop image) and only targets
# Raspberry Pi Zero / Zero W / Zero WH class boards (ARMv6, armhf).
set -euo pipefail

ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
POCKET="$ROOT/pocket"
ARCH=armhf
MODE=build

usage() {
    cat <<'EOF'
Kullanım: ./pocket/build-image.sh [armhf] [--configure-only]
  armhf             Pi Zero / Zero W / Zero WH için ARMv6 Lite imaj (varsayılan)
  --configure-only  Root/ağ olmadan pi-gen yapılandırmasını hazırla ve doğrula
Gerçek derleme root + Linux + QEMU/binfmt ve yeterli disk alanı gerektirir.
Bu imaj fiziksel Pi üzerinde test edilmemiştir; çıktı deneyseldir.
EOF
}

for argument in "$@"; do
    case "$argument" in
        armhf) ARCH=armhf ;;
        --configure-only) MODE=configure ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Bilinmeyen argüman: $argument" >&2; usage >&2; exit 2 ;;
    esac
done

if [ "$ARCH" != armhf ]; then
    echo 'Pocket imajı şimdilik yalnız armhf/ARMv6 hedefler; arm64 ayrı bir kapıdır.' >&2
    exit 2
fi

WORK="$POCKET/build-pocket-$ARCH"
if [ -e "$WORK/pi-gen" ]; then
    echo "$WORK/pi-gen zaten var; önceki derleme otomatik silinmez." >&2
    exit 1
fi

python3 "$POCKET/tools/compose-image.py" --arch "$ARCH" --work "$WORK"

if [ "$MODE" = configure ]; then
    echo
    echo "Yapılandırma hazır: $WORK/configuration"
    echo "Gerçek imaj için (root): ./pocket/build-image.sh $ARCH"
    exit 0
fi

if [ "$(id -u)" -ne 0 ]; then
    echo 'Gerçek imaj derlemesi için sudo gerekli.' >&2
    exit 1
fi
for command in python3 curl tar sha256sum debootstrap arch-test losetup sfdisk mount udevadm xz xxd file; do
    command -v "$command" >/dev/null || { echo "Derleme aracı eksik: $command" >&2; exit 1; }
done
if [ "$(getconf PAGESIZE)" != 4096 ]; then
    echo 'ARMv6/armhf derlemesi 4 KiB sayfalı host kernel gerektirir.' >&2
    exit 1
fi
arch-test "$ARCH" || { echo 'ARM çalıştırma desteği yok; QEMU/binfmt kaydını kontrol edin.' >&2; exit 1; }
FREE_KIB=$(df -Pk "$POCKET" | awk 'END { print $4 }')
[ "$FREE_KIB" -ge 20971520 ] || { echo 'En az 20 GiB boş çalışma alanı gerekli; 30 GiB önerilir.' >&2; exit 1; }

read -r COMMIT ARCHIVE_SHA < <(python3 - "$ROOT/raspberrypi/pi-gen.lock.json" "$ARCH" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as stream:
    source = json.load(stream)[sys.argv[2]]
print(source["commit"], source["archive_sha256"])
PY
)

ARCHIVE="$WORK/pi-gen-source.tar.gz"
curl --fail --location --retry 3 --proto '=https' --tlsv1.2 \
    "https://codeload.github.com/RPi-Distro/pi-gen/tar.gz/$COMMIT" -o "$ARCHIVE"
printf '%s  %s\n' "$ARCHIVE_SHA" "$ARCHIVE" | sha256sum --check --strict

mkdir "$WORK/pi-gen"
tar -xzf "$ARCHIVE" --strip-components=1 --no-same-owner -C "$WORK/pi-gen"
# Pinned upstream boot/kernel/DTB sözleşmesini derlemeden önce doğrula.
python3 "$ROOT/scripts/audit-pi-upstream.py" --arch "$ARCH" --source "$WORK/pi-gen" \
    --output "$WORK/pi-upstream-audit.json"
# Resmî Raspbian aynası erişilemezse APT'nin kendi failover'ı; paket/anahtar değişmez.
python3 "$ROOT/scripts/prepare-pi-apt.py" --arch "$ARCH" --source "$WORK/pi-gen" \
    --output "$WORK/pi-apt-adaptation.json"
cp -a "$WORK/configuration/stage-pocket" "$WORK/pi-gen/"
cp "$WORK/configuration/config" "$WORK/pi-gen/config"
# Only the final Pocket stage exports an image; the intermediate Lite stage does not.
touch "$WORK/pi-gen/stage2/SKIP_IMAGES"
# Do not rename the locked build account on first boot.
if [ -d "$WORK/pi-gen/export-image/01-user-rename" ]; then
    touch "$WORK/pi-gen/export-image/01-user-rename/SKIP"
fi

(
    cd "$WORK/pi-gen"
    export ARCH="$ARCH"
    ./build.sh
) 2>&1 | tee "$WORK/build.log"

RAW="$WORK/pi-gen/work/OguzDows-Pocket-$ARCH/export-image/OguzDows-Pocket-$ARCH.img"
if [ ! -f "$RAW" ]; then
    echo "Beklenen imaj bulunamadı: $RAW" >&2
    exit 1
fi
DEPLOY="$WORK/pi-gen/deploy"
(
    cd "$DEPLOY"
    sha256sum "OguzDows-Pocket-$ARCH.img.xz" > "OguzDows-Pocket-$ARCH.img.xz.sha256"
)
cp "$DEPLOY/OguzDows-Pocket-$ARCH.img.xz" "$DEPLOY/OguzDows-Pocket-$ARCH.img.xz.sha256" "$POCKET/"
cp "$WORK/configuration/pi-gen.lock.json" "$DEPLOY/pi-gen.lock.json"
cp "$WORK/pi-upstream-audit.json" "$WORK/pi-apt-adaptation.json" "$DEPLOY/"
echo "OğuzDows Cep $ARCH imajı hazır: $POCKET/OguzDows-Pocket-$ARCH.img.xz"
echo "Fiziksel Pi/ekran/Wi-Fi/RAM kabulü bu betikte yapılmaz."
