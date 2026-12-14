#!/usr/bin/env python3
"""OğuzDows Pocket dosyalarını yeni bir branch olarak GitHub'a gönderir."""
from __future__ import annotations

import datetime as dt
import re
import shutil
import subprocess
import sys
from pathlib import Path

BUNDLE = Path(__file__).resolve().parent.parent
DEFAULT_REPO = "https://github.com/PeraPlusbirPasha/OguzDows.git"
UPSTREAM = "https://github.com/PeraPlusbirPasha/OguzDows"


def run(args: list[str], cwd: Path | None = None, check: bool = True) -> subprocess.CompletedProcess:
    return subprocess.run(args, cwd=cwd, check=check)


def main() -> int:
    print("OğuzDows Pocket → GitHub gönderme yardımcısı")
    print("Mevcut dosyaları silmez/değiştirmez; ayrı klon ve yeni branch oluşturur.\n")
    if not (BUNDLE / ".github/workflows/pocket.yml").is_file() or not (BUNDLE / "pocket/app.py").is_file():
        print("HATA: Bu betik, ZIP'ten çıkarılmış paket kökünde çalıştırılmalı.", file=sys.stderr)
        return 2
    if shutil.which("git") is None:
        print("HATA: Git bulunamadı. Git'i yükleyip terminali yeniden aç.", file=sys.stderr)
        return 2

    repo = input(f"Gönderilecek repo URL'si (Enter = {DEFAULT_REPO}): ").strip() or DEFAULT_REPO
    if not (repo.startswith("https://github.com/") or repo.startswith("git@github.com:")):
        print("HATA: GitHub HTTPS veya SSH repo URL'si gir.", file=sys.stderr)
        return 2

    # Prefer GitHub CLI's browser/device authentication when available. Never ask for a token.
    gh = shutil.which("gh")
    if gh:
        status = subprocess.run([gh, "auth", "status"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if status.returncode != 0:
            answer = input("GitHub CLI oturumu yok. Şimdi 'gh auth login' başlatılsın mı? [E/h]: ").strip().lower()
            if answer not in ("h", "hayır", "n", "no"):
                login = subprocess.run([gh, "auth", "login"])
                if login.returncode != 0:
                    print("Giriş tamamlanmadı. Daha sonra 'gh auth login' çalıştırıp betiği yeniden başlat.")
                    return login.returncode
        if subprocess.run([gh, "auth", "status"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0:
            subprocess.run([gh, "auth", "setup-git"], check=False)
    else:
        print("Not: GitHub CLI yoksa push sırasında yapılandırılmış Git Credential Manager/SSH anahtarı gerekir.")
        print("GitHub hesap parolanı veya erişim token'ını bu betiğe yazma.\n")

    stamp = dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    branch = f"pocket-pi-zero-{stamp}"
    target = BUNDLE.parent / f"OguzDows-pocket-upload-{stamp}"
    print(f"\nYeni çalışma kopyası: {target}")
    print(f"Branch: {branch}\n")
    try:
        run(["git", "clone", repo, str(target)])
        run(["git", "switch", "-c", branch], cwd=target)

        workflow_dest = target / ".github/workflows/pocket.yml"
        pocket_dest = target / "pocket"
        if workflow_dest.exists() or pocket_dest.exists():
            print("HATA: Klonlanan repoda Pocket dosyaları zaten var. Betik bunların üstüne yazmadı.", file=sys.stderr)
            print(f"Çalışma kopyası korunuyor: {target}", file=sys.stderr)
            return 2
        workflow_dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(BUNDLE / ".github/workflows/pocket.yml", workflow_dest)
        shutil.copytree(BUNDLE / "pocket", pocket_dest,
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))

        run(["git", "add", ".github/workflows/pocket.yml", "pocket"], cwd=target)
        diff = subprocess.run(["git", "diff", "--cached", "--quiet"], cwd=target, check=False)
        if diff.returncode == 0:
            print("Eklenecek fark yok; bu repoda Pocket dosyaları zaten aynı.")
            return 0
        run(["git", "-c", "user.name=OğuzDows Pocket", "-c", "user.email=pocket-bot@users.noreply.github.com",
             "commit", "-m", "Add OğuzDows Pocket MVP"], cwd=target)
        print("\nGitHub branch'ine gönderiliyor…")
        run(["git", "push", "-u", "origin", branch], cwd=target)
    except subprocess.CalledProcessError as exc:
        print("\nGönderim tamamlanamadı.", file=sys.stderr)
        print(f"Çalışma kopyası korunuyor: {target}", file=sys.stderr)
        print("Repo sahibi değilsen kendi fork URL'ni girmen gerekir. Kimlik doğrulaması için 'gh auth login' kullanabilirsin.", file=sys.stderr)
        print("GitHub web'de Pull Request aç; Actions push sonrasında otomatik başlar.", file=sys.stderr)
        return exc.returncode or 1

    print("\nBaşarılı. Branch GitHub'a gönderildi.")
    match = re.search(r"github\.com[:/]([^/]+)/OguzDows(?:\.git)?/?$", repo)
    owner = match.group(1) if match else ""
    if owner and owner.lower() != "peraplusbirpasha":
        pr_url = f"{UPSTREAM}/compare/main...{owner}:{branch}?expand=1"
    else:
        pr_url = f"{UPSTREAM}/pull/new/{branch}"
    print(f"Pull Request sayfası: {pr_url}")
    print(f"Actions: {UPSTREAM}/actions")
    print("Actions işinde üretilen dosya kaynak paketi ve checksum'dur; SD .img.xz imajı değildir.")
    print(f"Yerel kopya korunuyor: {target}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
