#!/bin/sh
# rc41: tek-görev oturum yöneticisini ana bilgisayarda ASan/UBSan ile dene.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
CC_BIN=${CC:-cc}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT HUP INT TERM
# shellcheck disable=SC2086
"$CC_BIN" -std=c11 -O1 -g -Wall -Wextra -Werror -Wshadow -Wconversion \
    -Wno-sign-conversion -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie \
    -DOGUZ_SESSION_HOST_TEST -I "$ROOT/cardputer/main/include" \
    "$ROOT/cardputer/main/oguz_session.c" "$ROOT/cardputer/tests/session_tests.c" \
    -o "$TMP/session_tests"
"$TMP/session_tests"
