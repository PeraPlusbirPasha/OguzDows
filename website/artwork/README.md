# İstanbul web detayları: köken ve dönüşüm

Bu dizindeki sarı **İstanbul sarmanı**, bu site düzenlemesi için AI ile üretilmiş gerçekçi bir görseldir. Gerçek bir hayvanın fotoğrafı, videosu veya 3B taraması değildir. Mevcut ürünün Van kedisi Rıfkı değiştirilmemiştir. Ham yeşil fonlu çıktıdan yüksek kaliteli WebP kaynak tutulur; ziyaretçiye bu kaynak gönderilmez.

Bakır çaydanlık, önceden açıklanmış `artwork/rifki/teapot.png` AI kaynağındaki **sol** nesnenin tek kırpımıdır. Bardak `artwork/rifki/tea-glass.png` kaynağından alınır. Yeni ürün özelliği, gerçek su simülasyonu veya hayvan videosu iddiası yoktur.

`website/prepare-atmosphere.py` geliştirme sırasında Pillow ile yeşil fonu anahtarlar, renk yansımasını temizler, kedinin baş ve gövdesini boyunda yumuşak bindirmeyle ayırır; çaydanlık ve bardağı ayrı saydam WebP olarak küçültür. En-boy oranları korunur. Başın dönme noktası katman üzerinde **%70,25 / %39,2** boyun konumudur. Tarayıcıda ince imlece göre sınırlı perspektif/rotasyon ve yumuşak hedefleme, CSS nefes/buhar vardır; sürekli video/canvas/model yoktur. Buhar çaydanlığın üst ibriği ve bardak hizasından yükselir.

```sh
.venv/bin/python website/prepare-atmosphere.py
python3 website/build.py
python3 website/build.py --check
```

Pillow/WebP kodlayıcı sürümü yeni dışa aktarımın baytlarını değiştirebilir; sabit site oluşturucusu görselleri tekrar kodlamaz, bu repodaki kabul edilmiş küçük dosyaları aynen kopyalar. Bu script `system/`, Android, Pi veya Release makbuzlarına yazmaz. Çalışma zamanı ve etkileşim sınırları [site README’sinde](../README.md).

## Dönüşüm kaynakları / SHA-256

- `website/artwork/istanbul-sarman-source.webp` — `e38b827ef032a09747a84be2eebec1d86cdf0456670d158e9ca8bf7ecdc6603c`
- `artwork/rifki/teapot.png` — `b5ced0349782200129504086bfcb25127de705d1446d5d5843078137dd42937b`
- `artwork/rifki/tea-glass.png` — `60d765cf1115bfcbb761346d5ce6503ea4124da63e567c4e899d34d9a1b5dda8`

## Sunulan dosyalar

- `copper-teapot.webp` — 24,858 bayt · `16583fb78f5f9c2afa0bf186d34e6f92b5e1021988d44bb66e9e2f7ec0d97cdf`
- `istanbul-cat-body.webp` — 20,332 bayt · `bee23f69c9e6208b42cfd49b1a3b6ef6097d945cf947f488d3ea0cb1c9a7870e`
- `istanbul-cat-head.webp` — 9,008 bayt · `e378a388ea41ca17998074e065e7438cdc90f6d0981db44fdb6f5d9dcacf792b`
- `tea-glass.webp` — 8,624 bayt · `704fd65c34493b8cf9c36e76406d41390da36829e2f6854a46224f9e9dd8cf2b`
