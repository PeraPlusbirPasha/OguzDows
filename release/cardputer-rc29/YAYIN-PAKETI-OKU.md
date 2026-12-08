# rc29 yayın paketi — henüz yayımlanmış değildir

Bu oturumda GitHub yazma yetkisi yoktu. Release ve Pages değişiklikleri hazırlandı
ve yerelde test edildi; **remote release/main/site değiştirilmedi**. Token veya
şifreyi sohbete yapıştırma. Bilgisayarında GitHub CLI ile güvenli oturum aç.

## Bir kere yayınlama

1. [Git](https://git-scm.com/downloads), [Python3](https://www.python.org/downloads/)
   ve [GitHub CLI](https://cli.github.com/) kurulu olmalı. Windows’ta Python komutu
   `python` çalışmıyorsa `py` kullan.
2. Bu ZIP’i yeni bir klasöre **tamamen çıkar**. ZIP içinden çalıştırma.
3. Terminali bu klasörde aç. Yetkili hesabınla:

```sh
gh auth login
python YAYINLA.py
```

İkinci komut yalnız yerel bütünlüğü ve planı gösterir; GitHub’a yazmaz. Plan doğruysa:

```sh
python YAYINLA.py --yayinla
```

Araç önce yetkini, paket hash’lerini ve uzak main commit’ini kontrol eder.
`cardputer-rc29-publication` dalını gönderir, firmware’in özgün kaynak commit’ine
`cardputer-v0.2.0-rc29` tag’i koyar. Draft ön sürüme dosyaları yükler, GitHub’dan
yeniden indirip SHA-256 doğrular; sonra **prerelease=true, latest=false** ile
yayınlar ve site commit’ini main’e yalnız fast-forward gönderir. Son olarak canlı
Pages HTML hash’ini bekler. Mevcut PC/Pi/Android2.2 varlıklarını veya latest durumunu değiştirmez.

`gh auth login` sırasında HTTPS/GitHub.com ve tarayıcıyla giriş seçebilirsin.
GitHub hesabının bu repoya Contents yazma yetkisi olmalı. Kurumsal kurallar,
main koruması, özel onay veya eksik OAuth kapsamı varsa araç bunları aşmaz.
Branch protection push’u reddederse hazırlanmış dal için Pull Request açıp
inceleyerek birleştir. CI/Pages dağıtımı tamamlanmadan siteyi yayında sayma.

## Güvenli durma ve yeniden deneme

- main `47e431040a33031b2bd9ce18f8a8678446dc95a0` sonrasında değiştiyse araç
  **yazmadan durur**; paketi yeni main üzerine inceleyerek bazlamak gerekir.
- Tag/yayın dalı/work-repo zaten varsa otomatik üzerine yazmaz. Hangi aşamanın
  tamamlandığını önce GitHub Releases ve branch/tag sayfalarında kontrol et.
- Draft doğrulaması başarısızsa draft yayınlanmaz, site main’i değiştirilmez.
- Release yayınlandıktan sonra main koruması reddederse release açık, site eski
  kalabilir: yayın dalını PR ile birleştir. Mevcut yayını körlemesine silme/tekrarlama.
- Site `main:/docs` GitHub Pages kaynağını kullanır. Settings → Pages veya Actions
  üzerinden kontrol et. Araç Pages ayarlarını veya branch protection’ı değiştirmez.
- Hiçbir force-push, geçmiş yayın silme, PAT kaydetme veya gizli log yükleme yok.

## Paketin içindekiler

- `release-assets/`: Yayına yüklenecek tam HTML, BIN, kaynak ZIP, kurulum/tuş
  rehberi, sürüm notları, SHA256SUMS, derleme kanıtı ve seçili test kayıtları.
- `OguzDows-rc29.bundle`: Hazırlanmış firmware geçmişi ve site commit’i. Sadece
  patch değil, tam commit’ler; kullanıcıya tekrar firmware derletmez.
- `paket-sha256.json`: Paket doğrulama listesi. İmza değildir; yayıncı kimliğinin
  kriptografik kanıtı olarak sunulmaz.
- `YAYINLA.py`: İncelenebilir, standart Python kütüphanesi ve Git/gh kullanan araç.
- `RELEASE-NOTES.md`, `KURULUM-VE-TUSLAR.md`: GitHub’da da yer alacak belgeler.

Beklenen adresler (yayından sonra):
- https://github.com/PeraPlusbirPasha/OguzDows/releases/tag/cardputer-v0.2.0-rc29
- https://peraplusbirpasha.github.io/OguzDows/cardputer/#rc29
- https://peraplusbirpasha.github.io/OguzDows/cardputer/rc29/kur.html
- https://peraplusbirpasha.github.io/OguzDows/cardputer/rc29/rehber.html

Fiziksel donanım testi yapılmadı. Kararlı/Ed25519 imzalı resmî firmware akışı
site üzerinde ayrı ve değişmeden kalır. rc29 ayrı deneysel yükleyici olarak sunulur.
