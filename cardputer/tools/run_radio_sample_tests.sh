#!/bin/sh
# Host decoder test for previously captured public MP3, ADTS or MPEG-TS samples.
# Pass sample path, direct|ts, and mp3|aac. Without args checks flash catalog.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
TMP=$(mktemp -d);trap 'rm -rf "$TMP"' EXIT HUP INT TERM
SRC=""
for f in "$ROOT"/components/helix_aac/src/*.c;do case "$f" in */sbr*) continue;; esac;SRC="$SRC $f";done
cc ${OGUZ_DECODER_FLAGS:-} -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize=shift,signed-integer-overflow -fwrapv -no-pie -DUSE_DEFAULT_STDLIB -I "$ROOT/components/helix_aac/src" -I "$ROOT/components/helix_aac/include" -I "$ROOT/components/minimp3" -I "$ROOT/main/include" $SRC "$ROOT/components/helix_aac/allocator.c" "$ROOT/main/oguz_m3u.c" "$ROOT/main/oguz_hls.c" "$ROOT/main/oguz_radio_catalog.c" "$ROOT/tests/radio_samples.c" -o "$TMP/test"
"$TMP/test" "$@"
