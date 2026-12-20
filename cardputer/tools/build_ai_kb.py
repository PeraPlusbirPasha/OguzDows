#!/usr/bin/env python3
"""SD karttaki /sdcard/oguz/ai/bilgi.txt dosyasını üretir.
Kullanım:
  python3 cardputer/tools/build_ai_kb.py --out /tmp/bilgi.txt
  python3 cardputer/tools/build_ai_kb.py --dir ./notlarim --out /tmp/bilgi.txt
"""
import argparse
from pathlib import Path

STARTER_ENTRIES = [
    ("Kanama Durdurma", "ilk yardim kanama yara baski turnike 112",
     "Temiz bezle yaraya 10 dk kesintisiz doğrudan baskı uygulayın. Durmazsa ilk bezi kaldırmadan üstüne yenisini ekleyin ve 112 arayın."),
    ("Yanık İlk Yardım", "ilk yardim yanik su buz kabarcik",
     "Yanan bölgeyi 15-20 dk serin (buzsuz) akan su altında tutun. Kabarcıkları patlatmayın, diş macunu veya yağ sürmeyin; temiz bezle örtün."),
    ("Cardputer ADV Donanım", "cardputer adv esp32 s3 ram flash psram pil",
     "ESP32-S3FN8 çift çekirdek 240 MHz, 8 MB Flash, 512 KB SRAM, PSRAM yok. ST7789V2 240x135 ekran, ES8311 ses, BMI270 IMU, 1500 mAh pil."),
    ("Cardputer SD Pinleri", "sd kart spi gpio pin cs miso mosi sclk",
     "SDSPI SPI2_HOST: MISO=39, MOSI=14, SCLK=40, CS=12. OğuzDows dosya yöneticisi rc41+ ile sayfalı okuma yapar (FAT32 önerilir)."),
    ("Git Temel Komutlar", "git status diff commit push pull branch",
     "git status durum, git diff -w --stat gerçek fark, git add . ekle, git commit -m \"mesaj\" kaydet, git push origin main gönder."),
    ("Linux Temel Komutlar", "linux terminal ls cd grep find chmod df",
     "ls -la listele, grep -rn \"ara\" . metin bul, df -h disk alanı, chmod +x çalıştırılabilir yap, cat dosya oku."),
    ("Ohm Kanunu", "elektronik volt amper ohm direnc guc watt",
     "V = I * R (Volt = Amper x Ohm). Güç P = V * I (Watt). LED için seri direnç: R = (V_kaynak - V_led) / I_led."),
    ("Doğada Su Arıtma", "hayatta kalma kamp su kaynatma filtre",
     "Şüpheli suyu önce bez/kumdan süzün, sonra deniz seviyesinde en az 1 dakika (yüksek rakımda 3 dk) fokurdayarak kaynatın."),
]

def add_from_dir(root: Path, entries: list[tuple[str, str, str]]) -> None:
    for path in sorted(root.rglob("*")):
        if not path.is_file() or path.suffix.lower() not in {".txt", ".md"}:
            continue
        text = path.read_text(encoding="utf-8", errors="ignore")
        for para in [p.strip() for p in text.split("\n\n") if p.strip()]:
            clean = " ".join(para.splitlines()).replace("|", "/")
            if len(clean) < 12:
                continue
            title = path.stem.replace("_", " ").replace("-", " ")[:60]
            keys = f"{title} " + " ".join(w for w in clean.split()[:10] if len(w) > 2)
            entries.append((title, keys[:150], clean[:360]))

def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", type=Path, default=None, help="Ek .txt/.md klasörü")
    ap.add_argument("--out", type=Path, default=Path("bilgi.txt"), help="Çıktı dosyası")
    args = ap.parse_args()

    entries = list(STARTER_ENTRIES)
    if args.dir and args.dir.is_dir():
        add_from_dir(args.dir, entries)

    lines = ["# OğuzDows Çevrimdışı Asistan Bilgi Bankası (Konu|anahtar|Cevap)"]
    for t, k, a in entries:
        lines.append(f"{t}|{k}|{a}")
    args.out.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"[OK] {args.out} yazıldı ({len(entries)} kayıt)")

if __name__ == "__main__":
    main()
