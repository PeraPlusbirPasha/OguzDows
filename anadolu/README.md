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
| 1 | İlk derlenebilir amd64 imajı: kimlik, imzalı özet denemesi, ilk açılış turu | ✅ tamam (CI artefaktı) |
| 2 | Köprü evrimi: pano senkronu, klasör paketi, QR eşleme, bildirim yansıtma | 🔶 8. dilim: klasör gönderim planı (gönderen saf mantığı) |
| 3 | Sistem araçları: Kurtarma Noktası, Eski Donanım Modu, Yükseltici prototipi | 🔶 3. dilim: üç araç da kanıtlı prototip (uygulama yok) |
| 4 | Cihaz matrisi, topluluk testi, Rıfkı rutinleri | 🔶 5. dilim: QEMU koşusu tamam (CI PASS; masaüstü kanıtı değil) |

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
