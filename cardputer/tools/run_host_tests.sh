#!/bin/sh
# Compile and run all hardware-independent Cardputer ADV modules with strict
# warnings and Address/UndefinedBehavior sanitizers on the build host.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
CC_BIN=${CC:-cc}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT HUP INT TERM

SOURCES=""
for mod in ir_nec keymap m3u path rss shell snake textbuf wav; do
    SOURCES="$SOURCES $ROOT/cardputer/main/oguz_$mod.c"
done

SAN_FLAGS=""
if [ "${OGUZ_NO_SANITIZERS:-0}" != "1" ]; then
    SAN_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
fi

# shellcheck disable=SC2086
"$CC_BIN" -std=c11 -O1 -g -Wall -Wextra -Werror -Wshadow -Wconversion -Wno-sign-conversion \
    $SAN_FLAGS -I "$ROOT/cardputer/main/include" \
    $SOURCES "$ROOT/cardputer/tests/host_tests.c" -o "$TMP/host_tests"
"$TMP/host_tests"
