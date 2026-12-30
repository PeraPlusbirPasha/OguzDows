#!/usr/bin/env bash
# SHA256SUMS dosyasını minisign ile imzalar (Faz 1).
#
# Ortam değişkenleri:
#   ANADOLU_MINISIGN_SK        gizli anahtar dosya yolu (yoksa imza atlanmaz)
#   ANADOLU_MINISIGN_PASSWORD  gizli anahtar parolası (varsa kullanılır;
#                              yoksa parola istemeyen anahtar varsayılır)
#
# Gizli anahtar olmadan bu betik İMZASIZ çıkar: uyarı basar, çıkış kodu 0'dır.
# Böylece derleme, anahtar tanımlanmadan da tamamlanabilir.
set -euo pipefail

SUMS="${1:?kullanım: sign-sums.sh <SHA256SUMS dosyası>}"
[ -f "$SUMS" ] || { echo "hata: dosya yok: $SUMS" >&2; exit 1; }

if ! command -v minisign >/dev/null 2>&1; then
  echo "::warning title=İmza atlandı::minisign kurulu değil; özetler imzasız bırakıldı."
  exit 0
fi

SK="${ANADOLU_MINISIGN_SK:-}"
if [ -z "$SK" ] || [ ! -f "$SK" ]; then
  echo "::warning title=İmza atlandı::ANADOLU_MINISIGN_SK tanımlı değil; özetler imzasız bırakıldı."
  exit 0
fi

if [ -n "${ANADOLU_MINISIGN_PASSWORD:-}" ]; then
  MINISIGN_PASSWORD="$ANADOLU_MINISIGN_PASSWORD" minisign -Sm "$SUMS" -s "$SK"
else
  minisign -W -Sm "$SUMS" -s "$SK"
fi
echo "imza üretildi: ${SUMS}.minisig"
