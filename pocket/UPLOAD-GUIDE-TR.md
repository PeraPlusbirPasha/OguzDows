# Klasörden GitHub'a gönderme

Bu paketle gelen `GITHUBA-GONDER.py` betiği ayrı bir repo klonu açar, yeni branch oluşturur, Pocket dosyalarını kopyalar, commit eder ve GitHub'a push dener. Mevcut OğuzDows checkout'una dokunmaz. Git parolası/token'ı istemez veya dosyaya yazmaz.

## Windows

1. ZIP'i aç.
2. Açtığın klasördeki `pocket/GITHUBA-GONDER.bat` dosyasına çift tıkla.
3. Sorarsa repo URL'sini yaz. Resmi repoya yazma yetkin varsa Enter ile varsayılanı kullan. Kendi fork'un varsa fork'un URL'sini gir.
4. GitHub CLI (`gh`) kurulu değilse Git Credential Manager/SSH oturumunun hazır olması gerekir. Betik push edemezse terminalde yazan hata ve klasör yolunu takip et; dosyalar silinmez.

## macOS / Linux

1. ZIP'i aç.
2. `pocket` klasörünü terminalde aç ve çalıştır:

```sh
./GITHUBA-GONDER.sh
```

Çalıştırma izni yoksa:

```sh
chmod +x GITHUBA-GONDER.sh
./GITHUBA-GONDER.sh
```

## İlk kez GitHub'a giriş yapıyorsan

Git ve Python 3 gerekir. GitHub CLI kuruluysa betik `gh auth login` başlatmayı teklif eder; tarayıcı/cihaz koduyla giriş yap. CLI yoksa git için Git Credential Manager veya SSH anahtarı kur. **GitHub hesap parolanı veya token'ını terminale/sohbete/betik dosyasına yazma.**

Herkes `PeraPlusbirPasha/OguzDows` ana reposuna yazamaz. Yetkin yoksa kendi GitHub fork'unu oluştur, betiğe fork URL'sini ver. Push başarılı olunca branch ve Pull Request bağlantısı yazdırılır; Actions push sonrasında otomatik tetiklenir.

## GitHub Actions sonucu

Actions run sayfasında `OguzDows-Pocket-source-<commit>` artefact'ini indir. Bu başlangıç workflow'u testli kaynak tarball'ı üretir, **SD kart `.img.xz` imajı üretmez**. Repodaki eski Raspberry Pi imaj workflow'u Xfce'li mevcut dağıtımı üretir; Pocket Lite imajı değildir.
