#!/usr/bin/env bash
# OğuzDows Cardputer rc50 overlay uygulayıcı.
# Kullanım (A): zip'i repo köküne çıkarın, sonra repo kökünde: bash UYGULA.sh
# Kullanım (B): zip'i ayrı bir klasöre çıkarın, hedef repoyu verin: bash UYGULA.sh /yol/repo
set -euo pipefail
SRC="$(cd "$(dirname "$0")" && pwd)"
DST="${1:-.}"
[ -d "$DST/cardputer/main" ] || { echo "HATA: $DST/cardputer/main bulunamadı. Repo kökünde çalıştırın."; exit 1; }
command -v sha256sum >/dev/null || { echo "HATA: sha256sum gerekli"; exit 1; }
(cd "$SRC" && sha256sum -c --quiet MANIFEST.sha256) || { echo "HATA: overlay bozuk (sha256 uyuşmadı)."; exit 1; }
BAK="$DST/.rc50-yedek"
COUNT=0
while IFS= read -r f; do
  [ -f "$SRC/$f" ] || continue
  if [ -f "$DST/$f" ] && [ "$SRC/$f" -ef "$DST/$f" ]; then COUNT=$((COUNT+1)); continue; fi
  if [ -f "$DST/$f" ] && ! cmp -s "$SRC/$f" "$DST/$f"; then
    mkdir -p "$BAK/$(dirname "$f")"; cp -p "$DST/$f" "$BAK/$f"
  fi
  mkdir -p "$DST/$(dirname "$f")"; cp "$SRC/$f" "$DST/$f"; COUNT=$((COUNT+1))
done < <(cd "$SRC" && find cardputer -type f | sort)
echo "rc50 uygulandı: $COUNT dosya. Değişen dosyaların yedeği: $BAK"
cat <<'MSG'
Sonraki adımlar (coderspace terminalinde, repo kökünde):
  git submodule update --init --recursive cardputer/components/lvgl   # alt modül boşsa
  bash cardputer/tools/run_host_tests.sh                               # host testleri
  python3 cardputer/tools/validate_catalog.py                          # radyo kataloğu
  idf.py -C cardputer set-target esp32s3 && idf.py -C cardputer build  # ESP-IDF 5.4.2
Geri almak için: cp -r .rc50-yedek/cardputer . && rm -f cardputer/main/oguz_ai_lm.c cardputer/main/oguz_launcher.c cardputer/main/oguz_portal.c cardputer/main/oguz_ai_tr_model.h
MSG
