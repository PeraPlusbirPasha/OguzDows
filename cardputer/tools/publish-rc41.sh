#!/bin/sh
# rc41 push + GitHub Actions tetikleyicisi. Token dosyada/URL'de/komut satırında yoktur.
# Güvenli bir ortamda GH_TOKEN ayarlayıp çalıştırın; asla sohbete token yapıştırmayın.
set -eu

: "${GH_TOKEN:?GH_TOKEN ortam değişkeni gerekli (contents:write + actions:write)}"
REPO=${GH_REPO:-PeraPlusbirPasha/OguzDows}
TAG=${RC_TAG:-cardputer-v0.2.0-rc41}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"

# git, kullanıcı adı/parolasını bu küçük yardımcıdan ister. Token yalnızca süreç
# ortamından okunur; ne remote URL'sine ne de ps/log çıktısına yazılır.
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

printf 'Pushing main and %s to %s ...\n' "$TAG" "$REPO"
git push origin main
git push origin "$TAG"

printf 'Dispatching cardputer-prerelease.yml ...\n'
GH_TOKEN="$GH_TOKEN" gh workflow run cardputer-prerelease.yml \
    --repo "$REPO" --ref main -f tag="$TAG"

printf '\nTetiklendi. Durum:\n'
printf '  gh run list --workflow=cardputer-prerelease.yml --repo %s --limit 3\n' "$REPO"
printf '  gh release view %s --repo %s\n' "$TAG" "$REPO"
