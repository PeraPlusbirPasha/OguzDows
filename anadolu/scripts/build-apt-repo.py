#!/usr/bin/env python3
"""OğuzDows Anadolu ``.deb`` paketi ve düz (flat) apt deposu üretimi.

Anadolu güncellemeleri İSO'yu yeniden kurmadan gelir: overlay ağacı
tek kaynak olarak bir ``oguzdows-anadolu`` paketi hâline getirilir,
paket bir GitHub ön sürümüne yüklenir ve sistemdeki apt kaynağı
(``/etc/apt/sources.list.d/oguzdows-anadolu.list``) düz depo olarak
``Packages``/``Packages.gz`` + ``.deb`` dosyalarından güncelleme çeker.

Kullanım:
  build-apt-repo.py make-deb --version 0.1.0+20270101 --out oguzdows-anadolu_0.1.0+20270101_all.deb
  build-apt-repo.py repo --out apt-repo oguzdows-anadolu_0.1.0+20270101_all.deb

``make-deb`` veri ağacını ``anadolu/overlay/system`` ve
``anadolu/bridge`` tek kaynaklarından kurar. ``/usr/lib/os-release``
doğrudan pakete konmaz (base-files ile çakışırdı); overlay şablonu
``usr/share/oguzdows/os-release`` pakette
``usr/share/oguzdows-anadolu/os-release`` altına taşınır ve
``postinst`` onu uygular. apt kaynağı ``anadolu/apt`` şablonundandır
(İSO'da aynı içerik geç kancayla yazılır).
"""
import argparse
import gzip
import hashlib
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ANADOLU = HERE.parent
OVERLAY_SYSTEM = ANADOLU / "overlay" / "system"
BRIDGE = ANADOLU / "bridge"
APT_DIR = ANADOLU / "apt"


def make_deb(version: str, out: Path) -> Path:
    if shutil.which("dpkg-deb") is None:
        raise SystemExit("hata: dpkg-deb bulunamadı")
    out = Path(out)
    with tempfile.TemporaryDirectory() as td:
        root = Path(td) / "pkg"
        shutil.copytree(OVERLAY_SYSTEM, root, dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns("__pycache__"))
        share = root / "usr/share/oguzdows-anadolu"
        share.mkdir(parents=True, exist_ok=True)
        # os-release şablonu overlay'de ana ağaç yolu olan
        # usr/share/oguzdows/os-release altındadır (0100-branding
        # kancası kurulumda uygular); pakette postinst'in uyguladığı
        # kopyaya taşı.
        os_release = root / "usr/share/oguzdows/os-release"
        if os_release.is_file():
            shutil.move(str(os_release), str(share / "os-release"))
        apt_dest = root / "etc/apt/sources.list.d"
        apt_dest.mkdir(parents=True, exist_ok=True)
        shutil.copy2(APT_DIR / "oguzdows-anadolu.list",
                     apt_dest / "oguzdows-anadolu.list")
        bridge_dest = root / "usr/lib/oguzdows/anadolu_bridge"
        bridge_dest.mkdir(parents=True, exist_ok=True)
        for py in sorted(BRIDGE.glob("*.py")):
            shutil.copy2(py, bridge_dest / py.name)
        debian = root / "DEBIAN"
        debian.mkdir(parents=True, exist_ok=True)
        control = (APT_DIR / "control").read_text(encoding="utf-8")
        (debian / "control").write_text(
            control.replace("__VERSION__", version), encoding="utf-8")
        shutil.copy2(APT_DIR / "postinst", debian / "postinst")
        (debian / "postinst").chmod(0o755)
        subprocess.run(
            ["dpkg-deb", "--build", "--root-owner-group",
             str(root), str(out)],
            check=True, capture_output=True, text=True)
    return out


def _deb_control(deb: Path) -> str:
    res = subprocess.run(["dpkg-deb", "-f", str(deb)],
                         capture_output=True, text=True)
    if res.returncode != 0:
        raise SystemExit(f"hata: {deb} control okunamadı: {res.stderr.strip()}")
    return res.stdout.rstrip("\n")


def make_repo(debs, outdir: Path) -> Path:
    if shutil.which("dpkg-deb") is None:
        raise SystemExit("hata: dpkg-deb bulunamadı")
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    stanzas = []
    for deb in debs:
        deb = Path(deb)
        data = deb.read_bytes()
        extra = (
            f"Filename: ./{deb.name}\n"
            f"Size: {len(data)}\n"
            f"MD5sum: {hashlib.md5(data).hexdigest()}\n"
            f"SHA256: {hashlib.sha256(data).hexdigest()}\n"
        )
        stanzas.append(_deb_control(deb) + "\n" + extra)
    packages = "\n".join(stanzas)
    if packages:
        packages += "\n"
    (outdir / "Packages").write_text(packages, encoding="utf-8")
    with open(outdir / "Packages.gz", "wb") as raw:
        with gzip.GzipFile(filename="", mode="wb", fileobj=raw,
                           compresslevel=9, mtime=0) as gz:
            gz.write(packages.encode("utf-8"))
    return outdir


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="OğuzDows Anadolu .deb + düz apt deposu üretimi")
    sub = parser.add_subparsers(dest="command", required=True)

    p_deb = sub.add_parser("make-deb", help=".deb paketi derle")
    p_deb.add_argument("--version", required=True)
    p_deb.add_argument("--out", required=True)

    p_repo = sub.add_parser("repo", help="Packages/Packages.gz üret")
    p_repo.add_argument("--out", required=True)
    p_repo.add_argument("debs", nargs="+")

    args = parser.parse_args(argv)
    if args.command == "make-deb":
        out = make_deb(args.version, Path(args.out))
        print(f"paket hazır: {out} ({out.stat().st_size} bayt)")
    else:
        outdir = make_repo(args.debs, Path(args.out))
        print(f"depo hazır: {outdir} "
              f"(Packages {len(args.debs)} paket)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
