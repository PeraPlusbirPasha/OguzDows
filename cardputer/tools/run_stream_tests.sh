#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT HUP INT TERM
FF=${FFMPEG:-ffmpeg}
"$FF" -v error -f lavfi -i sine=frequency=997:sample_rate=44100:duration=2 -ac 2 -c:a aac -b:a 96k -f adts "$TMP/tone.aac" -y
"$FF" -v error -i "$TMP/tone.aac" -c:a copy -f mpegts "$TMP/tone.ts" -y
SRC=""
for f in "$ROOT"/components/helix_aac/src/*.c; do
    case "$f" in */sbr*) continue;; esac
    SRC="$SRC $f"
done
# Helix is fixed-point DSP with intentional signed shifts/wrap. ASan remains
# active; only those two UBSan classes are disabled for this vendor-code test.
# shellcheck disable=SC2086
cc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize=shift,signed-integer-overflow -fwrapv -no-pie \
    -DUSE_DEFAULT_STDLIB -I "$ROOT/components/helix_aac/src" -I "$ROOT/components/helix_aac/include" -I "$ROOT/main/include" \
    $SRC "$ROOT/components/helix_aac/allocator.c" "$ROOT/main/oguz_hls.c" "$ROOT/main/oguz_rss.c" "$ROOT/tests/stream_tests.c" -o "$TMP/test"
"$TMP/test" "$TMP/tone.aac" "$TMP/tone.ts" "$TMP/direct.pcm" "$TMP/ts.pcm" "$@"
cmp "$TMP/direct.pcm" "$TMP/ts.pcm"
"$FF" -v error -i "$TMP/tone.aac" -f s16le -acodec pcm_s16le "$TMP/reference.pcm" -y
python3 - "$TMP/direct.pcm" "$TMP/reference.pcm" <<'PY'
import array,sys,math
x=array.array('h'); x.frombytes(open(sys.argv[1],'rb').read())
y=array.array('h'); y.frombytes(open(sys.argv[2],'rb').read())
assert len(x)==len(y),(len(x),len(y))
energy=sum(v*v for v in y)
error=sum((a-b)**2 for a,b in zip(x,y))
snr=10*math.log10(energy/max(error,1))
assert snr>35,snr
print(f'PASS: Helix PCM vs FFmpeg reference: {len(x)} samples, SNR {snr:.2f} dB; direct and TS outputs byte-identical')
PY
