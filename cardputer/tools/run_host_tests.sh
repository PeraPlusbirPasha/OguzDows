#!/bin/sh
# Compile and run all hardware-independent Cardputer ADV modules with strict
# warnings and Address/UndefinedBehavior sanitizers on the build host.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
CC_BIN=${CC:-cc}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT HUP INT TERM

SOURCES=""
for mod in arcade calc hls keymap m3u path rss shell snake textbuf wav; do
    SOURCES="$SOURCES $ROOT/cardputer/main/oguz_$mod.c"
done

SAN_FLAGS=""
if [ "${OGUZ_NO_SANITIZERS:-0}" != "1" ]; then
    # On Linux hosts with 32-bit mmap ASLR entropy (kernel >= 6.6 / Ubuntu 24.04
    # runners), GCC 12's PIE load address can land inside ASan's shadow range and
    # crash before main() with AddressSanitizer:DEADLYSIGNAL. A fixed non-PIE text
    # base keeps full ASan/UBSan instrumentation without shadow collisions.
    PIE_FLAG=""
    if [ "$(uname -s)" = "Linux" ]; then
        PIE_FLAG="-no-pie"
    fi
    SAN_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer $PIE_FLAG"
    ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:halt_on_error=1:print_stacktrace=1}"
    UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}"
    export ASAN_OPTIONS UBSAN_OPTIONS
fi

# shellcheck disable=SC2086
"$CC_BIN" -std=c11 -O1 -g -Wall -Wextra -Werror -Wshadow -Wconversion -Wno-sign-conversion \
    -Wframe-larger-than=65536 \
    $SAN_FLAGS -I "$ROOT/cardputer/main/include" \
    $SOURCES "$ROOT/cardputer/tests/host_tests.c" -o "$TMP/host_tests"
"$TMP/host_tests"

# Compile the real preferences implementation against a deterministic NVS stub.
# shellcheck disable=SC2086
"$CC_BIN" -std=c11 -O1 -g -Wall -Wextra -Werror -Wshadow -Wconversion \
    $SAN_FLAGS -I "$ROOT/cardputer/tests/stubs" -I "$ROOT/cardputer/main/include" \
    "$ROOT/cardputer/main/oguz_preferences.c" "$ROOT/cardputer/tests/preferences_tests.c" \
    -o "$TMP/preferences_tests"
"$TMP/preferences_tests"

# rc50: local Turkish LM, launcher manifest parser, captive-portal policy.
# shellcheck disable=SC2086
"$CC_BIN" -std=c11 -O1 -g -Wall -Wextra -Werror -Wshadow -Wconversion -Wno-sign-conversion \
    -Wframe-larger-than=65536 \
    $SAN_FLAGS -I "$ROOT/cardputer/main/include" \
    "$ROOT/cardputer/main/oguz_ai_lm.c" "$ROOT/cardputer/main/oguz_launcher.c" \
    "$ROOT/cardputer/main/oguz_portal.c" "$ROOT/cardputer/tests/ai_lm_tests.c" \
    -o "$TMP/ai_lm_tests"
"$TMP/ai_lm_tests"
