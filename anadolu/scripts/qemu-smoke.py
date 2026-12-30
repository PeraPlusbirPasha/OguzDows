#!/usr/bin/env python3
"""Anadolu ISO açılış duman aracı (Faz 4, deneysel — CI'a bağlı değildir).

Kanıt sınırı dürüstçe sınırlıdır: seri günlükte ÇEKİRDEK açılış işareti
arar ("Linux version" vb.). Masaüstünün geldiğini kanıtlamaz; imajın
en azından çekirdeği başlatabildiğini gösterir. Canlı imajın seri
konsolu kapalıysa işaret gecikebilir — bu araç olumsuz sonucu "kesin
bozuk" değil "kanıt yok" olarak raporlar.

Kullanım: python3 anadolu/scripts/qemu-smoke.py OguzDows-Anadolu-amd64.iso
"""
from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

BOOT_MARKERS = ("Linux version", "Kernel command line", "Freeing unused kernel",
                "Run /init", "BOOT_IMAGE")


def choose_accel(requested: str, kvm_available: bool) -> str:
    if requested == "auto":
        return "kvm" if kvm_available else "tcg"
    return requested


def build_argv(iso, serial_log, memory_mb=2048, accel="tcg") -> list:
    return [
        "qemu-system-x86_64",
        "-m", str(int(memory_mb)),
        "-accel", accel,
        "-display", "none",
        "-monitor", "none",
        "-nic", "none",
        "-boot", "order=d",
        "-cdrom", str(iso),
        "-serial", f"file:{serial_log}",
    ]


def has_boot_marker(text: str) -> bool:
    return any(marker in text for marker in BOOT_MARKERS)


def classify(exited_code, timed_out: bool, log_text: str):
    """(geçti mi, gerekçe) — kanıt yoksa dürüstçe başarısız sayar."""
    marker = has_boot_marker(log_text)
    if marker:
        return True, "çekirdek açılış işareti görüldü"
    if exited_code not in (None, 0):
        return False, f"qemu açılış işareti olmadan erken çıktı (kod {exited_code})"
    if timed_out:
        return False, "zaman aşımına rağmen açılış işareti yok (kanıt yok)"
    return False, "açılış işareti olmadan çıkış"


def run_smoke(iso, timeout=120, memory_mb=2048, accel="auto") -> tuple:
    iso = Path(iso)
    if not iso.is_file():
        raise ValueError(f"ISO bulunamadı: {iso}")
    if shutil.which("qemu-system-x86_64") is None:
        raise ValueError("qemu-system-x86_64 kurulu değil")
    resolved = choose_accel(accel, Path("/dev/kvm").exists())
    with tempfile.TemporaryDirectory(prefix="anadolu-qemu-") as td:
        log_path = Path(td) / "serial.log"
        argv = build_argv(iso, log_path, memory_mb, resolved)
        proc = subprocess.Popen(argv, stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        timed_out = False
        try:
            proc.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            timed_out = True
            proc.kill()
            proc.wait()
        log_text = log_path.read_text(encoding="utf-8", errors="replace") \
            if log_path.exists() else ""
        ok, reason = classify(proc.returncode, timed_out, log_text)
        tail = [line for line in log_text.splitlines() if line.strip()][-3:]
        return ok, reason, tail


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Anadolu QEMU açılış duman aracı")
    parser.add_argument("iso", help="denenecek ISO dosyası")
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--memory", type=int, default=2048)
    parser.add_argument("--accel", choices=("auto", "kvm", "tcg"), default="auto")
    args = parser.parse_args(argv)

    try:
        ok, reason, tail = run_smoke(args.iso, timeout=args.timeout,
                                     memory_mb=args.memory, accel=args.accel)
    except ValueError as exc:
        print(f"qemu-smoke: {exc}", file=sys.stderr)
        return 2
    print(f"{'PASS' if ok else 'FAIL'}: {reason}")
    for line in tail:
        print(f"  | {line}")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
