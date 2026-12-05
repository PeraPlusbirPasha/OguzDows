#!/bin/sh
# Build an inspectable candidate only. This script cannot publish, tag, upload,
# sign, or activate a download. Run it from a clean checkout with ESP-IDF 5.4.2.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
PROJECT="$ROOT/cardputer"
LVGL_COMMIT=7f07a129e8d77f4984fff8e623fd5be18ff42e74

if [ -n "$(git -C "$ROOT" status --porcelain --untracked-files=no)" ]; then
    echo "Refusing a candidate from tracked modified source." >&2
    exit 2
fi
if [ ! -f "$PROJECT/components/lvgl/lvgl.h" ] || [ "$(git -C "$PROJECT/components/lvgl" rev-parse HEAD)" != "$LVGL_COMMIT" ]; then
    echo "LVGL 9.2.2 submodule is absent or not at the reviewed commit." >&2
    exit 2
fi
: "${IDF_PATH:?Source ESP-IDF 5.4.2 export.sh before running this command.}"
case "$(idf.py --version 2>&1)" in
  *v5.4.2*) ;;
  *) echo "ESP-IDF v5.4.2 is required for a reproducible candidate." >&2; exit 2 ;;
esac

# ESP-IDF embeds build timestamps in selected places; this makes the source
# timestamp explicit and records it in evidence. A release still needs a
# separate repeat-build comparison before it can be signed.
REVISION=$(git -C "$ROOT" rev-parse HEAD)
export SOURCE_DATE_EPOCH
SOURCE_DATE_EPOCH=$(git -C "$ROOT" show -s --format=%ct "$REVISION")
cd "$PROJECT"
# Always regenerate sdkconfig from sdkconfig.defaults: a stale local sdkconfig
# silently overrides newly added defaults and breaks host-vs-CI reproducibility.
rm -rf build sdkconfig
idf.py set-target esp32s3
idf.py build
# idf.py runs merge-bin from build/, so this output is relative to build/.
idf.py merge-bin -f raw -o oguzdows-cep-cardputer-adv.bin

OUT=build/release-candidate
mkdir -p "$OUT"
cp build/oguzdows-cep-cardputer-adv.bin "$OUT/oguzdows-cep-cardputer-adv.bin"
sha256sum "$OUT/oguzdows-cep-cardputer-adv.bin" > "$OUT/SHA256SUMS"
python3 - "$OUT/build-evidence.json" "$REVISION" "$SOURCE_DATE_EPOCH" <<'PY'
import hashlib, json, pathlib, subprocess, sys
out, revision, epoch = map(str, sys.argv[1:])
binary = pathlib.Path(out).with_name('oguzdows-cep-cardputer-adv.bin')
# out is …/release-candidate/build-evidence.json, binary is in that directory.
binary = pathlib.Path(out).parent / 'oguzdows-cep-cardputer-adv.bin'
data = binary.read_bytes()
evidence = {
    'schema_version': 1,
    'candidate_only': True,
    'product': 'oguzdows-cep',
    'board': 'm5stack-cardputer-adv',
    'chip': 'esp32s3',
    'flash_size_bytes': 8388608,
    'source_revision': revision,
    'source_date_epoch': int(epoch),
    'esp_idf_version': subprocess.check_output(['idf.py', '--version'], text=True).strip(),
    'lvgl_commit': '7f07a129e8d77f4984fff8e623fd5be18ff42e74',
    'artifact': {'name': binary.name, 'offset': 0, 'size': len(data), 'sha256': hashlib.sha256(data).hexdigest()},
}
pathlib.Path(out).write_text(json.dumps(evidence, ensure_ascii=False, sort_keys=True, indent=2) + '\n')
PY
printf '%s\n' "Candidate ready at $PROJECT/$OUT. It is not a release and has no signed firmware manifest."
