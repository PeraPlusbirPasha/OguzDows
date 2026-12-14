#!/bin/sh
# OğuzDows Cep launcher: starts the shell directly on the console.
# No Xorg, no XFCE and no display manager are required. SDL tries KMS/DRM
# first, then falls back to X11 only if it is the only working backend.
set -eu

APP_DIR="${OGUZDOWS_POCKET_DIR:-/opt/oguzdows-pocket}"
PYTHON="${PYTHON:-/usr/bin/python3}"

cd "$APP_DIR"

export HOME="${HOME:-$(getent passwd "$(id -un)" | cut -d: -f6)}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-alsa}"
export SDL_RENDER_DRIVER="${SDL_RENDER_DRIVER:-software}"
export SDL_VIDEO_KMSDRM_DEVICE_INDEX="${SDL_VIDEO_KMSDRM_DEVICE_INDEX:-0}"

# Probe the available video backends once, cheapest and most direct first.
if [ -z "${SDL_VIDEODRIVER:-}" ]; then
    for driver in kmsdrm x11; do
        if SDL_VIDEODRIVER="$driver" PYGAME_HIDE_SUPPORT_PROMPT=1 \
            "$PYTHON" -c 'import pygame; pygame.display.init(); pygame.display.quit()' \
            >/dev/null 2>&1; then
            export SDL_VIDEODRIVER="$driver"
            break
        fi
    done
fi

if [ -z "${SDL_VIDEODRIVER:-}" ]; then
    echo "OğuzDows Cep: kullanılabilir SDL video arka ucu bulunamadı (kmsdrm/x11)." >&2
    exit 1
fi

exec "$PYTHON" "$APP_DIR/app.py" "$@"
