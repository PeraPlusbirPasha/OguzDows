#!/bin/sh
# CI fixture ONLY; never copied into an image or used by session startup.
set -eu
if [ "$#" -ne 1 ]; then echo 'Kullanım: build-mac-media-probe.sh ÇIKTI' >&2; exit 2; fi
base=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
mkdir -p "$(dirname -- "$1")"
# shellcheck disable=SC2046
cc -std=c11 -O2 -Wall -Wextra -Werror -fstack-protector-strong -D_FORTIFY_SOURCE=2 \
    -fPIE -pie -Wl,-z,relro,-z,now -I"$base/native" \
    $(pkg-config --cflags gio-2.0 json-glib-1.0 libpulse-mainloop-glib) \
    "$base/tests/native-mac-media.c" "$base/native/mac-media.c" "$base/native/mac-audio.c" -o "$1" \
    $(pkg-config --libs gio-2.0 json-glib-1.0 libpulse-mainloop-glib) -lm
