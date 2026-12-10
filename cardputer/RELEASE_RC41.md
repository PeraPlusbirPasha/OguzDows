# rc41 yayın talimatları

> **Güvenlik:** Sohbete yapıştırılan GitHub PAT kullanılmadı, saklanmadı ve bu dosyaya yazılmadı. Tekrar göndermeyin; iptal edip yenileyin. Aşağıdaki komutlar `GH_TOKEN` **ortam değişkenini** kullanır; token komut satırına, URL'ye, dosyaya veya log'a yazılmaz.

## 1. Yetkilendirme

Arena'da GitHub bağlayıcısı desteklenmiyor (`unsupported`), sandbox'ta `gh` CLI ve kayıtlı git credential yok. Bu yüzden push / Release / Actions tetikleme, `contents: write` + `actions: write` yetkili bir `GH_TOKEN` ile **sizin güvenli ortamınızda** çalıştırılmalı:

```sh
export GH_TOKEN='<YENİ, GÜVENLİ TOKEN>'
export GH_REPO='PeraPlusbirPasha/OguzDows'
```

## 2. Otomatik yayın

```sh
cd /home/user/OguzDows
./cardputer/tools/publish-rc41.sh
```

Betik şunları yapar:

1. `main` dalını ve `cardputer-v0.2.0-rc41` etiketini `origin`'e push eder.
2. `cardputer-prerelease.yml` iş akışını `workflow_dispatch` ile başlatır.
3. İş akış ESP-IDF 5.4.2 içinde iki temiz derleme yapar, `.bin` + `SHA256SUMS` + build kanıtını üretir ve **imzasız test ön sürümü** olarak GitHub Release'e koyar.

`GIT_ASKPASS` kullanıldığı için token URL'ye veya `git push` argümanına girmez.

## 3. Elle adımlar (betik kullanılmazsa)

```sh
git push origin main
git push origin cardputer-v0.2.0-rc41
gh workflow run cardputer-prerelease.yml \
  --repo PeraPlusbirPasha/OguzDows --ref main \
  -f tag=cardputer-v0.2.0-rc41
gh run list --workflow=cardputer-prerelease.yml --limit 3
gh release view cardputer-v0.2.0-rc41
```

## 4. Site

- **GitHub Pages:** `main:/docs` kaynağıdır. `main` push'u `website.yml` iş akışını tetikler; yeni `docs/cardputer/rc41/` sayfası `https://peraplusbirpasha.github.io/OguzDows/cardputer/rc41/` adresinde yayınlanır.
- **Mevcut yükleyici:** `docs/cardputer/index.html` hâlâ rc40 `.bin` içerir. rc41 Release'indeki `.bin` dosyasını "Kendi .bin dosyanı yaz" alanından seçmek gerekir.
- **Vercel:** Bağlı hesapta proje bulunmuyor; istenirse yeni bir proje açılıp bu bağımsız `rc41/index.html` production'a alınabilir. Bu, GitHub Pages'in yerine geçmez.

## 5. Yayın öncesi kapanması gerekenler

- [ ] ESP-IDF 5.4.2 ile sıfır uyarılı temiz derleme
- [ ] İki derlemenin bayt-bayt aynı olduğu kanıtı
- [ ] Fiziksel Cardputer ADV'de SD, MP3/WAV, radyo, haber, Wi-Fi/TLS kabulü
- [ ] OğuzKöprü canlı aktarımı ve 2.1/2.2/2.3 ISO ile karşılıklı test
- [ ] `oguz_kopru_cert.h` içindeki herkese açık özel anahtarın döndürülmesi / cihaz başına anahtar
- [ ] Sohbete sızan eski PAT'in iptali
