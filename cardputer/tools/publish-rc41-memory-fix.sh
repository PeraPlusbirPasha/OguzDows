#!/usr/bin/env bash
# Publish the rc41 memory/theme fix in place:
#   main + forced rc41 tag -> cardputer.yml candidate build -> rc41 Release
#   assets -> rc41 one-shot site installer -> GitHub Pages verification.
#
# GH_TOKEN must already be present as a SECURE sandbox/CI environment variable.
# It is never printed, written to a URL, or passed on a command line.
set -euo pipefail

: "${GH_TOKEN:?GH_TOKEN ortam degiskeni gerekli (contents:write + actions:write + pages:write)}"
REPO=${GH_REPO:-PeraPlusbirPasha/OguzDows}
TAG=${RC_TAG:-cardputer-v0.2.0-rc41}
RELEASE_ID=${RC_RELEASE_ID:-477488328}
API="https://api.github.com/repos/$REPO"
UPLOAD="https://uploads.github.com/repos/$REPO/releases/$RELEASE_ID/assets"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"

TMP=$(mktemp -d)
ASKPASS=$(mktemp)
CURL_CFG=$(mktemp)
STAGE="$TMP/stage"
mkdir -p "$STAGE"
cleanup() { rm -rf "$TMP" "$ASKPASS" "$CURL_CFG"; }
trap cleanup EXIT HUP INT TERM

# git asks this helper for credentials; the token stays in the process env.
cat > "$ASKPASS" <<'ASK'
#!/bin/sh
case "$1" in
    *Username*) printf '%s\n' 'x-access-token' ;;
    *) printf '%s' "$GH_TOKEN" ;;
esac
ASK
chmod 700 "$ASKPASS"
export GIT_ASKPASS="$ASKPASS"
export GIT_TERMINAL_PROMPT=0

# curl reads auth headers from a 0600 config file, not from argv/ps output.
{
    printf 'header = "Authorization: Bearer %s"\n' "$GH_TOKEN"
    printf 'header = "Accept: application/vnd.github+json"\n'
    printf 'header = "X-GitHub-Api-Version: 2022-11-28"\n'
} > "$CURL_CFG"
chmod 600 "$CURL_CFG"

api() { curl -sS -K "$CURL_CFG" "$@"; }
api_code() { curl -sS -K "$CURL_CFG" -o "$TMP/response" -w '%{http_code}' "$@"; }

expect_code() {
    local got=$1 want=$2 what=$3
    if [ "$got" != "$want" ]; then
        printf '%s failed: HTTP %s (expected %s)\n' "$what" "$got" "$want" >&2
        head -c 2000 "$TMP/response" >&2 || true
        exit 1
    fi
}

HEAD_SHA=$(git rev-parse HEAD)
printf 'Source commit: %s\n' "$HEAD_SHA"

# ---------------------------------------------------------------- 1. GitHub
printf 'Pushing main and force-updating %s ...\n' "$TAG"
git push origin main
git tag -f "$TAG" "$HEAD_SHA" >/dev/null
git push origin --force "$TAG"

printf 'Dispatching cardputer.yml candidate build ...\n'
code=$(api_code -X POST -H 'Content-Type: application/json' \
    -d '{"ref":"main"}' "$API/actions/workflows/cardputer.yml/dispatches")
expect_code "$code" 204 'workflow dispatch'

sleep 8
api "$API/actions/workflows/cardputer.yml/runs?event=workflow_dispatch&per_page=10" > "$TMP/runs.json"
RUN_ID=$(jq -r --arg sha "$HEAD_SHA" '[.workflow_runs[] | select(.head_sha==$sha and .event=="workflow_dispatch")] | sort_by(.created_at) | last | .id // empty' "$TMP/runs.json")
if [ -z "$RUN_ID" ]; then
    printf 'Could not find dispatched cardputer.yml run for %s\n' "$HEAD_SHA" >&2
    exit 1
fi
api "$API/actions/runs/$RUN_ID" > "$TMP/run.json"
RUN_URL=$(jq -r '.html_url' "$TMP/run.json")
printf 'CI run: %s\n' "$RUN_URL"

conclusion=''
for _ in $(seq 1 90); do
    api "$API/actions/runs/$RUN_ID" > "$TMP/run.json"
    status=$(jq -r '.status' "$TMP/run.json")
    conclusion=$(jq -r '.conclusion // ""' "$TMP/run.json")
    if [ "$status" = 'completed' ]; then break; fi
    printf '  build %s ...\n' "$status"
    sleep 20
done
if [ "$conclusion" != 'success' ]; then
    printf 'cardputer.yml did not succeed (conclusion=%s): %s\n' "$conclusion" "$RUN_URL" >&2
    exit 1
fi

# ---------------------------------------------------------------- 2. artifact
api "$API/actions/runs/$RUN_ID/artifacts?per_page=100" > "$TMP/artifacts.json"
ART_URL=$(jq -r '.artifacts[] | select(.name=="oguzdows-cep-cardputer-adv-candidate") | .archive_download_url // empty' "$TMP/artifacts.json" | head -1)
if [ -z "$ART_URL" ]; then
    printf 'Candidate artifact not found in run %s\n' "$RUN_ID" >&2
    exit 1
fi
# Resolve the artifact redirect with auth, then download the signed blob
# WITHOUT forwarding the Authorization header to the object-storage host.
curl -sS -K "$CURL_CFG" -D "$TMP/art.headers" -o /dev/null "$ART_URL"
ART_REDIRECT=$(awk 'tolower($1)=="location:" {sub(/^[^:]+:[[:space:]]*/,""); print $0}' "$TMP/art.headers" | tail -1 | tr -d '\r')
if [ -z "$ART_REDIRECT" ]; then
    printf 'Artifact redirect missing for run %s\n' "$RUN_ID" >&2
    exit 1
fi
curl -sS -L "$ART_REDIRECT" -o "$TMP/artifact.zip"
unzip -q "$TMP/artifact.zip" -d "$TMP/artifact"
BIN=$(find "$TMP/artifact" -type f -name 'oguzdows-cep-cardputer-adv.bin' | head -1)
EVID=$(find "$TMP/artifact" -type f -name 'build-evidence.json' | head -1)
SUMS=$(find "$TMP/artifact" -type f -name 'SHA256SUMS' | head -1)
[ -n "$BIN" ] && [ -n "$EVID" ] && [ -n "$SUMS" ] || { printf 'Incomplete candidate artifact\n' >&2; exit 1; }
WANT_SHA=$(awk '{print $1; exit}' "$SUMS")
SHA=$(sha256sum "$BIN" | cut -d' ' -f1)
[ "$SHA" = "$WANT_SHA" ] || { printf 'SHA mismatch: %s != %s\n' "$SHA" "$WANT_SHA" >&2; exit 1; }
SIZE=$(stat -c%s "$BIN")
printf 'New firmware: %s bytes, SHA-256 %s\n' "$SIZE" "$SHA"

cp "$BIN" "$STAGE/oguzdows-cep-cardputer-adv.bin"
cp "$SUMS" "$STAGE/SHA256SUMS"
cp "$EVID" "$STAGE/build-evidence.json"
# Replace the checked-in SHA256SUMS with the exact artifact one (same content).
printf '%s  oguzdows-cep-cardputer-adv.bin\n' "$SHA" > "$STAGE/SHA256SUMS"

# ---------------------------------------------------------------- 3. site sources
python3 cardputer/tools/update-rc41-site.py \
    --bin "$BIN" --run-url "$RUN_URL" --commit "$HEAD_SHA"
cp docs/cardputer/rc41/BUILD-NOTES.md "$STAGE/BUILD-NOTES.md"
python3 website/build.py
python3 website/build.py --check
PYTHONPATH=tests python3 -m unittest -q test_website test_website_rc29 test_cardputer
python3 tests/test_readme.py >/dev/null
./cardputer/tools/run_session_tests.sh
./cardputer/tools/run_host_tests.sh
python3 cardputer/tools/validate_catalog.py
git diff --check

# ---------------------------------------------------------------- 4. Release body + assets
python3 - "$SHA" "$SIZE" "$RUN_URL" "$HEAD_SHA" "$TMP/body.json" <<'PY'
import json, sys
sha, size, run_url, commit, out = sys.argv[1:]
size_text = f"{int(size):,}".replace(',', '.')
body = f"""**İmzasız rc41 test ön sürümü · bellek kapısı ve hafif tema düzeltmesi.**

İlk rc41 imajında `oguz_session` iş bütçeleri yanlışlıkla tek bitişik heap bloğu olarak isteniyordu; Wi-Fi/LVGL/FATFS/mbedTLS açıldıktan sonra hiçbir işlem açılamıyordu. Bu sürümde bütçeler azaltılmadı: üstüne 8 KiB sistem rezervi ve ayrı bir bitişik-blok kontrolü eklendi, ~9 KiB kalıcı BSS geri alındı, tema hafifletildi. 60 KiB statik DIRAM CI kapısı korundu.

## Tek adımda indir + kur
1. Masaüstü Chrome/Edge'de https://peraplusbirpasha.github.io/OguzDows/cardputer/#kurulum adresini açın.
2. Firmware sayfaya gömülüdür; ayrı `.bin` indirmeyin, dosya seçmeyin. Sayfa SHA-256 bütünlüğünü kendisi doğrular.
3. Cardputer ADV'yi USB-C veri kablosuyla bağlayın; silme onay kutusunu işaretleyin.
4. **Portu seç ve rc41 yükle** düğmesine basıp **USB JTAG/serial debug unit** portunu seçin.
5. Yazma + tam geri-okuma SHA-256 doğrulaması bitene kadar kabloyu çıkarmayın; otomatik reset uygulanır.
6. Bağlantı kurulamazsa G0 kurtarma: cihazı kapatın, **G0 basılıyken** USB'yi takın, port görününce bırakın.
7. M5Burner/esptool kullananlar `oguzdows-cep-cardputer-adv.bin` ve `SHA256SUMS` dosyalarını bu Release'ten indirip 0x0 adresine yazabilir.

- Kaynak commit: `{commit}`
- ESP-IDF 5.4.2 CI: {run_url}
- `.bin`: {size_text} bayt
- SHA-256: `{sha}`

## Sınırlar
Fiziksel Cardputer ADV'de SD/MP3/radyo/haber/TLS kabulü, ISO önyükleme, canlı OğuzKöprü aktarımı ve imzalı kararlı yayın **yapılmadı**. Bluetooth kapalıdır; yerleşik katalogda 26 doğrudan HTTPS MP3 / AAC-LC ADTS kanalı vardır. SD'deki `.aac` dosyaları oynatılmaz. SHA-256 bütünlük kontrolüdür, imza/kimlik belgesi değildir.
"""
with open(out, 'w', encoding='utf-8') as f:
    json.dump({'target_commitish': commit, 'prerelease': True, 'body': body}, f, ensure_ascii=False)
PY

code=$(api_code -X PATCH -H 'Content-Type: application/json' \
    --data-binary @"$TMP/body.json" "$API/releases/$RELEASE_ID")
expect_code "$code" 200 'release PATCH'

api "$API/releases/$RELEASE_ID/assets?per_page=100" > "$TMP/old-assets.json"
for id in $(jq -r '.[].id' "$TMP/old-assets.json"); do
    code=$(api_code -X DELETE "$API/releases/assets/$id")
    expect_code "$code" 204 "delete asset $id"
done

for name in oguzdows-cep-cardputer-adv.bin SHA256SUMS build-evidence.json BUILD-NOTES.md; do
    code=$(api_code -X POST -H 'Content-Type: application/octet-stream' \
        --data-binary @"$STAGE/$name" "$UPLOAD?name=$name")
    expect_code "$code" 201 "upload $name"
done

api "$API/releases/$RELEASE_ID/assets?per_page=100" > "$TMP/new-assets.json"
printf 'Release assets:\n'
jq -r '.[] | "  \(.name) \(.size) B"' "$TMP/new-assets.json"
DL_URL=$(jq -r '.[] | select(.name=="oguzdows-cep-cardputer-adv.bin") | .browser_download_url' "$TMP/new-assets.json")
curl -sS -L "$DL_URL" -o "$TMP/release.bin"
printf '%s  %s\n' "$SHA" "$TMP/release.bin" | sha256sum -c -

# ---------------------------------------------------------------- 5. site commit + Pages
git add website docs tests cardputer/RELEASE_RC41.md cardputer/RC41_NOTLAR.md \
    cardputer/tools/update-rc41-site.py cardputer/tools/publish-rc41-memory-fix.sh
git -c user.name='Arena Agent' -c user.email='agent@arena.ai' \
    commit -m "Cardputer rc41: publish rebuilt firmware, memory fix notes and one-shot installer" >/dev/null
SITE_SHA=$(git rev-parse HEAD)
git push origin main

sleep 8
api "$API/actions/workflows/website.yml/runs?event=push&per_page=10" > "$TMP/site-runs.json"
SITE_RUN=$(jq -r --arg sha "$SITE_SHA" '[.workflow_runs[] | select(.head_sha==$sha)] | sort_by(.created_at) | last | .id // empty' "$TMP/site-runs.json")
if [ -n "$SITE_RUN" ]; then
    for _ in $(seq 1 40); do
        api "$API/actions/runs/$SITE_RUN" > "$TMP/site-run.json"
        st=$(jq -r '.status' "$TMP/site-run.json")
        co=$(jq -r '.conclusion // ""' "$TMP/site-run.json")
        [ "$st" = 'completed' ] && break
        sleep 15
    done
    printf 'website.yml: %s (%s)\n' "$st" "$co"
    [ "$co" = 'success' ] || { printf 'website.yml did not succeed\n' >&2; exit 1; }
fi

LIVE='https://peraplusbirpasha.github.io/OguzDows/cardputer/'
ok=0
for _ in $(seq 1 20); do
    code=$(curl -sS -L -o "$TMP/live.html" -w '%{http_code}' "$LIVE" || true)
    if [ "$code" = '200' ] && grep -q "$SHA" "$TMP/live.html"; then ok=1; break; fi
    sleep 15
done
[ "$ok" = 1 ] || { printf 'Live /cardputer/ did not show new SHA %s\n' "$SHA" >&2; exit 1; }

printf '\nYAYINLANDI\n'
printf '  main:       %s -> %s\n' "$HEAD_SHA" "$SITE_SHA"
printf '  tag:        %s -> %s\n' "$TAG" "$HEAD_SHA"
printf '  CI:         %s\n' "$RUN_URL"
printf '  Release:    https://github.com/%s/releases/tag/%s\n' "$REPO" "$TAG"
printf '  Site:       %s\n' "$LIVE"
printf '  SHA-256:    %s (%s bayt)\n' "$SHA" "$SIZE"
