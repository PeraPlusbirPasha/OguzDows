#!/usr/bin/env python3
"""Anadolu ISO açılış duman aracı (Faz 4, deneysel — CI'a bağlı değildir).

Kanıt sınırı dürüstçe sınırlıdır: seri günlükte ÇEKİRDEK açılış işareti
arar ("Linux version" vb.). Masaüstünün geldiğini kanıtlamaz; imajın
en azından çekirdeği başlatabildiğini gösterir. Canlı imajın seri
konsolu kapalıysa işaret gecikebilir — bu araç olumsuz sonucu "kesin
bozuk" değil "kanıt yok" olarak raporlar.

Varsayılan yol ISO'yu CDROM'dan başlatır (GRUB kanıtı değildir: GRUB'un
seri çıkışı kapalı olabilir). --kernel/--initrd verildiğinde ISO
içindeki çekirdek + canlı initrd doğrudan, seri konsolla başlatılır;
CDROM yine bağlıdır (canlı ortam algılaması için). Bu koşu GRUB
açılışını kanıtlamaz — kanıt yalnızca çekirdek+initrd açılışıdır.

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


def build_argv(iso, serial_log, memory_mb=2048, accel="tcg",
               kernel=None, initrd=None) -> list:
    argv = [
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
    if kernel:
        argv += [
            "-kernel", str(kernel),
            "-initrd", str(initrd),
            "-append", "console=ttyS0 boot=live hostname=anadolu-smoke",
        ]
    return argv


def find_marker_line(text: str):
    for line in text.splitlines():
        if any(marker in line for marker in BOOT_MARKERS):
            return line.strip()
    return None


def has_boot_marker(text: str) -> bool:
    return find_marker_line(text) is not None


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


def run_smoke(iso, timeout=120, memory_mb=2048, accel="auto",
              kernel=None, initrd=None, serial_log=None) -> tuple:
    iso = Path(iso)
    if not iso.is_file():
        raise ValueError(f"ISO bulunamadı: {iso}")
    if bool(kernel) != bool(initrd):
        raise ValueError("--kernel ve --initrd birlikte verilmelidir")
    if kernel and not Path(kernel).is_file():
        raise ValueError(f"çekirdek bulunamadı: {kernel}")
    if initrd and not Path(initrd).is_file():
        raise ValueError(f"initrd bulunamadı: {initrd}")
    if shutil.which("qemu-system-x86_64") is None:
        raise ValueError("qemu-system-x86_64 kurulu değil")
    resolved = choose_accel(accel, Path("/dev/kvm").exists())

    own_tmpdir = None
    if serial_log:
        log_path = Path(serial_log)
        log_path.parent.mkdir(parents=True, exist_ok=True)
    else:
        own_tmpdir = Path(tempfile.mkdtemp(prefix="anadolu-qemu-"))
        log_path = own_tmpdir / "serial.log"

    try:
        argv = build_argv(iso, log_path, memory_mb, resolved,
                          kernel=kernel, initrd=initrd)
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
        return ok, reason, tail, find_marker_line(log_text)
    finally:
        if own_tmpdir is not None:
            shutil.rmtree(own_tmpdir, ignore_errors=True)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Anadolu QEMU açılış duman aracı")
    parser.add_argument("iso", help="denenecek ISO dosyası")
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--memory", type=int, default=2048)
    parser.add_argument("--accel", choices=("auto", "kvm", "tcg"), default="auto")
    parser.add_argument("--kernel", help="doğrudan çekirdek boot (ISO içinden vmlinuz)")
    parser.add_argument("--initrd", help="doğrudan boot initrd'si (ISO içinden initrd.img)")
    parser.add_argument("--serial-log", help="seri günlük yolu (varsayılan: geçici dosya)")
    args = parser.parse_args(argv)

    if bool(args.kernel) != bool(args.initrd):
        parser.error("--kernel ve --initrd birlikte gerekir")

    try:
        ok, reason, tail, marker = run_smoke(
            args.iso, timeout=args.timeout, memory_mb=args.memory,
            accel=args.accel, kernel=args.kernel, initrd=args.initrd,
            serial_log=args.serial_log)
    except ValueError as exc:
        print(f"qemu-smoke: {exc}", file=sys.stderr)
        return 2
    print(f"{'PASS' if ok else 'FAIL'}: {reason}")
    if marker:
        print(f"  | işaret: {marker}")
    for line in tail:
        print(f"  | {line}")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
