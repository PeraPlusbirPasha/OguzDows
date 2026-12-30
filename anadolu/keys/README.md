# Anadolu imza anahtarları

Faz 1 itibarıyla Anadolu yapıları minisign ile imzalanabilir; imza anahtarı
tanımlanana kadar derleme **imzasız** sürer ve sarıcı bunu açıkça uyarır.

## Anahtar üretimi (bir kez, proje sahibinde)

```bash
minisign -G -p anadolu/keys/anadolu-minisign.pub -s anadolu-minisign.sk
```

- `anadolu-minisign.pub` → **repo'da** kalır (herkese açık genel anahtar).
- `anadolu-minisign.sk` → **asla repo'ya girmez.** GitHub Actions secret'ı
  (`ANADOLU_MINISIGN_SK`, dosya içeriği) + parola yöneticisindeki yedeği ile saklanır.
- Parola kullanıldıysa CI secret'ı olarak `ANADOLU_MINISIGN_PASSWORD` de tanımlanır.

## Doğrulama (kullanıcı tarafı)

```bash
minisign -Vm SHA256SUMS -P <anadolu-minisign.pub içeriğindeki anahtar> -x SHA256SUMS.minisig
sha256sum -c SHA256SUMS
```

Genel anahtarın tek satırlık "işaretli" hâli, `anadolu-minisign.pub` dosyasında
yorum satırının altındaki base64 satırıdır.
