#!/bin/sh
# rc41 push + GitHub Actions tetikleyicisi. gh CLI gerekmez; yalnizca git + curl.
# Token dosyada/URL'de/komut satirinda yoktur: GH_TOKEN ortam degiskeninden okunur.
# Guvenli bir ortamda GH_TOKEN ayarlayip calistirin; asla sohbete token yapistirmayin.
set -eu

: "${GH_TOKEN:?GH_TOKEN ortam degiskeni gerekli (contents:write + actions:write + pages:write)}"
REPO=${GH_REPO:-PeraPlusbirPasha/OguzDows}
TAG=${RC_TAG:-cardputer-v0.2.0-rc41}
API=https://api.github.com/repos/$REPO
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"

# git, kullanici adi/parolasini bu kucuk yardimcidan ister. Token yalnizca surec
# ortamindan okunur; ne remote URL'sine ne de ps/log ciktsina yazilir.
ASKPASS=$(mktemp)
trap 'rm -f "$ASKPASS"' EXIT HUP INT TERM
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

auth_header="Authorization: Bearer $GH_TOKEN"
accept_header='Accept: application/vnd.github+json'
api_header='X-GitHub-Api-Version: 2022-11-28'

printf 'Pushing main and %s to %s ...\n' "$TAG" "$REPO"
git push origin main
git push origin "$TAG"

printf 'Dispatching cardputer-prerelease.yml ...\n'
code=$(curl -sS -o /tmp/oguz-rc41-dispatch.json -w '%{http_code}' \
    --max-time 30 -X POST "$API/actions/workflows/cardputer-prerelease.yml/dispatches" \
    -H "$auth_header" -H "$accept_header" -H "$api_header" \
    -H 'Content-Type: application/json' \
    -d "{\"ref\":\"main\",\"inputs\":{\"tag\":\"$TAG\"}}")
if [ "$code" != '204' ]; then
    printf 'Workflow dispatch failed (HTTP %s):\n' "$code" >&2
    cat /tmp/oguz-rc41-dispatch.json >&2
    exit 1
fi
rm -f /tmp/oguz-rc41-dispatch.json

# website.yml zaten main push'unda tetiklenir; ek bir Pages build istegi
# yapilandirma izin veriyorsa yayini hizlandirir, vermezse uyari olarak gecilir.
printf 'Requesting GitHub Pages build ...\n'
pages_code=$(curl -sS -o /tmp/oguz-rc41-pages.json -w '%{http_code}' \
    --max-time 30 -X POST "$API/pages/builds" \
    -H "$auth_header" -H "$accept_header" -H "$api_header")
if [ "$pages_code" = '201' ] || [ "$pages_code" = '202' ] || [ "$pages_code" = '204' ]; then
    printf 'Pages build requested (HTTP %s).\n' "$pages_code"
else
    printf 'Pages build istegi HTTP %s dondu; push tetikli website.yml yine de calisacak.\n' "$pages_code" >&2
    cat /tmp/oguz-rc41-pages.json >&2 || true
fi
rm -f /tmp/oguz-rc41-pages.json

printf '\nDurum:\n'
curl -sS --max-time 30 "$API/actions/workflows/cardputer-prerelease.yml/runs?per_page=3" \
    -H "$auth_header" -H "$accept_header" -H "$api_header" \
    | python3 -c 'import json,sys; d=json.load(sys.stdin); [print("  run",r["id"],r["status"],r["conclusion"],r["html_url"]) for r in d.get("workflow_runs",[])]' || true
printf '  Release: https://github.com/%s/releases/tag/%s\n' "$REPO" "$TAG"
printf '  Site:    https://peraplusbirpasha.github.io/OguzDows/cardputer/rc41/\n'
