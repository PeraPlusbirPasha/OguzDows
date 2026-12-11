# rc41 yayın talimatları

> **Güvenlik:** Sohbete yapıştırılan ilk GitHub PAT kullanılmadı; ikinci PAT yayın sırasında tek seferlik olarak komut içinde kullanıldı ve hiçbir dosyaya/log’a yazılmadı. **İkisini de iptal edip yenileyin.** Token’ı bir daha sohbete göndermeyin; `GH_TOKEN` yalnızca güvenli ortam değişkeni/CI secret olarak verilmelidir.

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
- **Tek adımlık yükleyici:** `docs/cardputer/index.html` artık rc41 `.bin` dosyasını içerir; ayrı indirme/dosya seçme yoktur. Onay kutusu → `Portu seç ve rc41 yükle` → port seçimi → yazma + geri okuma SHA-256 doğrulaması → reset. Release’teki `.bin` yalnız M5Burner/esptool içindir.
- **Vercel:** Bağlı hesapta proje bulunmuyor; istenirse yeni bir proje açılıp bu bağımsız `rc41/index.html` production'a alınabilir. Bu, GitHub Pages'in yerine geçmez.

## 5. Yayın öncesi kapanması gerekenler

- [x] ESP-IDF 5.4.2 ile sıfır uyarılı temiz derleme (run 48678233213)
- [x] İki derlemenin bayt-bayt aynı olduğu kanıtı (`build-evidence.json`, SHA256SUMS)
- [ ] Fiziksel Cardputer ADV'de SD, MP3/WAV, radyo, haber, Wi-Fi/TLS kabulü
- [ ] OğuzKöprü canlı aktarımı ve 2.1/2.2/2.3 ISO ile karşılıklı test
- [ ] `oguz_kopru_cert.h` içindeki herkese açık özel anahtarın döndürülmesi / cihaz başına anahtar
- [ ] Sohbete sızan eski PAT'in iptali

## 6. Bellek regresyonu düzeltmesi (yayınlandı)

`6f1b608` ile `oguz_session` çift bellek kapısı, ~9 KiB BSS küçültmesi ve hafif/akıcı tema düzeltmeleri `main`'e, `cardputer-v0.2.0-rc41` etiketine, GitHub Pre-release varlıklarına ve `/cardputer/` tek adımlık yükleyiciye yayınlandı. 60 KiB CI kapısı ve orijinal bütçeler korundu.

- Kaynak commit: `580851eb6033f5799a6c4a0c12c84d07cd55e6bb`
- ESP-IDF CI: https://github.com/PeraPlusbirPasha/OguzDows/actions/runs/48794972324
- Yeni `.bin` SHA-256: `7b24df10f7f4fe5ce3205e84ee0d34c99e3b0c23cf0aa144f16020f12704de22` (1.529.248 bayt)
- Fiziksel Cardputer ADV kabulü ve imzalı kararlı yayın hâlâ açıktır.
