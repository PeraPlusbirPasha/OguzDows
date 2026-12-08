#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
TEMP=$(mktemp -d)
trap 'rm -rf "$TEMP"' EXIT
cc -std=c11 -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -no-pie -I"$ROOT/tests/bruce_hal/stubs" -I"$ROOT/main/include" "$ROOT/tests/bruce_hal/test.c" "$ROOT/main/oguz_lcd.c" -o "$TEMP/hal-test"
"$TEMP/hal-test"
