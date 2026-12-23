#!/usr/bin/env bash
# OğuzDows 3.0 "Devrim" · Raspberry Pi ve ISO Entegre Android Yöneticisi
# Donanım kapasitesine göre Waydroid konteyner katmanını veya ADB/scrcpy uzaktan
# yönetim köprüsünü başlatır.
set -euo pipefail

cmd="${1:-status}"

has_cmd() { command -v "$1" >/dev/null 2>&1; }

mem_mb() {
  if [[ -r /proc/meminfo ]]; then
    awk '/MemTotal/ {print int($2/1024)}' /proc/meminfo
  else
    echo 0
  fi
}

case "$cmd" in
  status)
    echo "=== OğuzDows Android Yönetim Durumu ==="
    echo "Bellek: $(mem_mb) MB"
    if has_cmd waydroid; then
      echo "Waydroid: kurulu"
      waydroid status || true
    else
      echo "Waydroid: kurulu değil (uzaktan ADB/scrcpy köprüsü kullanılabilir)"
    fi
    if has_cmd adb; then
      echo "ADB cihazlar:"
      adb devices -l || true
    else
      echo "ADB: kurulu değil"
    fi
    ;;
  start)
    if has_cmd waydroid && [[ "$(mem_mb)" -ge 3072 ]]; then
      echo "Waydroid konteyneri başlatılıyor..."
      sudo systemctl start waydroid-container || true
      waydroid show-full-ui &
    elif has_cmd scrcpy && has_cmd adb; then
      echo "Düşük bellek veya Waydroid yok: ADB + scrcpy yansıtma başlatılıyor..."
      scrcpy --window-title "OğuzDows Android Yansıtma" &
    else
      echo "HATA: Ne Waydroid (>=3GB RAM) ne de scrcpy/adb bulundu." >&2
      exit 1
    fi
    ;;
  stop)
    if has_cmd waydroid; then
      waydroid session stop || true
    fi
    ;;
  *)
    echo "Kullanım: $0 {status|start|stop}" >&2
    exit 2
    ;;
esac
