# OğuzDows Anadolu — topluluk test programı

Anadolu deneyseldir ve kırılabilir. Bu programın tek amacı, aşağıdaki
matris iddialarını gerçek cihazlarla doldurmaktır:

- Kayıt kaynağı: [`../devices.json`](../devices.json)
- Sayfa tablosu: [`../../docs/anadolu/index.html`](../../docs/anadolu/index.html) (cihaz matrisi bölümü)
- Doğrulama: `python3 anadolu/scripts/check-devices.py`

İddia disiplini: test etmediğin şeyi **test edilmiş yazma**. “Açılış
görülmedi” ise `boot: "untested"` doğrudur ve değerlidir.

## Nasıl test edilir

1. Güncel Anadolu artefaktını (amd64) indir, özetini sayfadaki
   doğrulama kutusuyla karşılaştır.
2. Canlı oturumda sırayla dene, sonucu not et:
   - [ ] Açılış (Plymouth sonrası masaüstü geldi mi?)
   - [ ] İlk açılış turu göründü mü?
   - [ ] OğuzKöprü ile dosyayı karşı cihaza gönderebildin mi?
   - [ ] Eşleme: `anadolu-pair.py` ile kod üret, karşı cihazla eşle,
         pano metni iki yönde de gidiyor mu?
   - [ ] Bildirim: eşli cihazdan bildirim masaüstüne düştü mü?
   - [ ] Kurtarma kaydı: `anadolu-recovery.py --create` sorunsuz mu?
   - [ ] Eski Donanım raporu: `anadolu-legacy.py` makineni doğru mu okudu?
   - [ ] Kurulum denedin mi? (Canlı USB’den kurulum isteğe bağlıdır;
         diskin yedeği olmadan kurma.)
3. Her adımı **pass / fail / denemedim** olarak işaretle.

## Bulguyu bildirirken

- Cihaz modeli, mimari (amd64/arm64/armhf/i386), bellek miktarı.
- Adım adım ne yaptın, ne gördün (ekran görüntüsü kabul edilir).
- **Gizlilik (zorunlu):** eşleme kodu (`ogzpair1:...`), eşleme sırları,
  kişisel dosya yolları ve parmak izi içermeyen günlükler paylaşılır.
  Şüphedeysen o satırı kırp — eksik bilgi, sızan sırdan iyidir.
- Bize ait olmayan sırları (eşleme kodu dahil) hiçbir yere yapıştırma.

## Kaydın matrise işlenmesi (bakımcı adımı)

1. Yeni cihaz için `devices.json`a kayıt ekle:
   - `id`: küçük harf/rakam/tire (örn. `thinkpad-t420`)
   - `arch`: `amd64` | `arm64` | `armhf` | `i386`
   - `build`: `pass` | `fail` | `not-built` | `n-a`
   - `boot`: `pass` | `fail` | `untested` | `planned` | `n-a`
   - `notes`: en çok 200 karakter, sırsız
2. Sayfa tablosuna aynı adı ve durumları taşı.
3. `python3 anadolu/scripts/check-devices.py` yeşil olmalı; değilse
   kaydı yayına alma.
4. Aynı değişiklikte sayfa + JSON birlikte gider (tek gerçek vardır).

İlk gönüllü kaydı bu dosyaya değil, doğrudan `devices.json`a işlenir.
