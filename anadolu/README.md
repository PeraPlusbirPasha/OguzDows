# OğuzDows Anadolu — deneysel kardeş sürüm

**"Köklerinden dener."**

Anadolu, OğuzDows'un deneysel kardeş sürümüdür: rakip boşluklarından doğan
yeni fikirler burada, ana hattı hiç kirletmeden denenir. Kanıtlanan fikir,
ayrıca bir kararla ana hatta taşınır; taşınmayan Anadolu'da kalmaya devam eder.

> Bu bir ana sürüm değildir. Kararlı sürüm **3.1.x Devrim**'dir.
> Anadolu `0.x` serisi deneyseldir ve kırılabilir.

## Mimari: overlay (ana hatta dokunmadan)

Anadolu'nun bütün varlığı yeni dosyalardır; mevcut hiçbir proje dosyası
değişmez. Derleme şöyle çalışır:

1. `build-anadolu.sh` kaynak ağacı **geçici bir kopyaya** aktarır.
2. `anadolu/overlay/` ağacı kopyanın üstüne yazılır (ürün kimliği, ilk açılış
   turu, kurulum ürünü adı...).
3. Kopya içindeki `build.sh`'e küçük kimlik düzenlemeleri yapılır
   (ISO hacmi/uygulaması ve çıktı adı).
4. Mevcut derleme hattı (`build.sh` → live-build) kopya içinden koşar.

Ana repo çalışma ağacı boyunca **hiçbir dosya değişmez**; kontrol için
`anadolu/tests/` içindeki "kaynağa dokunulmadı" testi vardır.

## Kullanım

```bash
# yalnızca kopya + overlay kurulumu (ISO yok, root gerekmez):
anadolu/build-anadolu.sh amd64 --assemble-only

# tam ISO derlemesi (root/sudo ister, live-build araçları gerekir):
anadolu/build-anadolu.sh amd64            # -> OguzDows-Anadolu-amd64.iso + SHA256SUMS
```

## Faz durumu

| Faz | İçerik | Durum |
|---|---|---|
| 0 | İskelet: overlay, sarıcı, web sayfası, testler | ✅ tamam |
| 1 | İlk derlenebilir amd64 imajı (KDE Plasma): kimlik, imzalı özet denemesi, ilk açılış turu, GitHub ön sürümü + apt güncellemesi | ✅ tamam (deneysel ön sürüm) |
| 2 | Köprü evrimi: pano senkronu, klasör paketi, QR eşleme, bildirim yansıtma | 🔶 8. dilim: klasör gönderim planı (gönderen saf mantığı) |
| 3 | Sistem araçları: Kurtarma Noktası, Eski Donanım Modu, Yükseltici prototipi | 🔶 3. dilim: üç araç da kanıtlı prototip (uygulama yok) |
| 4 | Cihaz matrisi, topluluk testi, Rıfkı rutinleri | 🔶 5. dilim: QEMU koşusu tamam (CI PASS; masaüstü kanıtı değil) |

## Güncelleme (apt — GitHub deposundan)

Anadolu tamamen **KDE Plasma** sürümüdür; Xfce isteyen 3.1 Devrim'i indirir.
Plasma görünümü Breeze + OğuzDows renk düzeni üzerindedir; Aero camı, KWin'in
kendi bulanıklık + karşıtlık etkileriyle gelir (ek yük yok).

Güncellemeler İSO'yu yeniden kurmadan, sistemdeki apt kaynağından gelir:

    sudo apt update && sudo apt upgrade

Kaynak (`/etc/apt/sources.list.d/oguzdows-anadolu.list`), `oguzdows-anadolu`
paketini ve düz depo dosyalarını (Packages, Packages.gz) GitHub'ın
`anadolu-apt-latest` ön sürümünden çeker. Depo deneysel kanalda imzasızdır
(`trusted=yes`); paket, overlay kimliğini ve Plasma varsayılanlarını taşır.
`anadolu-updater.py --apt-plan` yükseltmeyi uygulamadan önce simüle eder.

**Faz 2 sınırı (dürüst not):** Eşleme kodu GUI'de QR resmî (imajdaki `qrencode` ile) ve her zaman yapıştırılabilir `ogzpair1:` metni olarak gösterilir; `--qr` uçbirim QR'ı basar, araç yoksa metne düşülür. Pano dinleyicisi, kayıtta TLS `pin` varsa sertifikayı gönderim öncesi doğrular (uyuşmazlıkta hiçbir şey gitmez); pin yoksa kimlik eşleme sırrıyla sağlanır ve bağlantı doğrulanmaz — yeni eşlemelerde pin verilmesi beklenir. Bildirim ucu masaüstünde `notify-send` varsa gösterir; eşlemeler `anadolu-pair.py --list/--revoke` ile yönetilir; telefon tarafının Anadolu yükünü kullanması ayrı bir ana hat kararı ister.

Ayrıntı ve rakip boşluk tablosu: [`../ANADOLU-YOL-HARITASI.md`](../ANADOLU-YOL-HARITASI.md)

## Faz 1 sınırları (dürüst notlar)

- Önyükleme (Plymouth) ve kurulum karşılama görsellerindeki ürün yazısı
  "OğuzDows Anadolu" olarak üretilir (küçük, kopya üstünde render düzenlemesi).
- Anadolu CI'ı QEMU açılış duman testini koşmaz; ISO, ana hattın
  `verify-iso.py` denetiminden geçer.
- İmza anahtarı tanımlanana kadar yapılar imzasızdır (sarıcı uyarır).
  Anahtar üretimi: [`keys/README.md`](keys/README.md).
- İlk açılış turu canlı oturumda her açılışta görünür (canlı profil sıfırlanır);
  kurulu sistemde bir kez gösterilir.
