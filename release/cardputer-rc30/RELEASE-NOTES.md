# OğuzDows rc30 · Açılış Ay-Yıldız Hizalama

Cardputer ADV için deneysel ön sürüm. rc29 varlıkları değiştirilmez, PC/Pi/Android
kararlı yayınının latest durumu değiştirilmez. Fiziksel cihaz testi yapılmadı.

## Değişiklik
- Açılıştaki hilalin iç kesiti, hilal ve yıldız ortak yatay eksene hizalandı.
- Ay-yıldız grubu ekrana ortalandı. Logo/slogan ve alt çizginin pikselleri aynen korundu.
-32 renk /8040bayt görsel tablosu aynı boyutta; yeni kalıcı ekran tamponu yok.
- rc29 MP3 stack düzeltmesi,20 Türk radyosu, tek seçili ağ işi, düşük RAM ayarları,
  hesap makinesi, notlar ve oyunlar korunur. Radyo/ağ/UI runtime kodu rc29 ile aynı.

## Tek indirme/kurulum alanı

https://peraplusbirpasha.github.io/OguzDows/cardputer/#kurulum

İndir ve cihaz seçenekleri aynı alana gider. Ayrı/eski kurulum panelleri yoktur.
Eski rc29/kur.html adresi uyumluluk yönlendirmesidir. Rehber/teknik dosya/log aynı
alanın içindedir. Firmware sitede gömülüdür, BIN seçme gereği yoktur.

## Assets ile çevrimdışı kurulum
1. `OguzDows-Cardputer-ADV-rc30-Ay-Yildiz-Hiza.html` indir; masaüstü Chrome/Edge’de aç.
2. ADV’yi USB veri kablosuyla bağla; SHA-256 kontrolünü bekle.
3. Tam flash silme onayını ver, USB portunu seç ve geri-okuma doğrulamasını bekle.
4. Ayarlar → Wi-Fi ağı ile2,4GHz ağa bağlan. Radyo’dan tek kanal seç.

**Tam flash/NVS silinir; Launcher/Bruce/eski firmware ve Wi-Fi ayarları kaybolur.
SD kart dosyaları silinmez.** Sadece M5Stack Cardputer ADV için; PC ISO’su değildir.

## Tuşlar
`;` yukarı, `.` aşağı, `,` sol, `/` sağ; Enter seç, sol üst ters tırnak geri.
Radyo: sol/sağ istasyon, yukarı/aşağı ses; Enter liste, geri durdur.
Notlar: Ctrl+S kaydet, Ctrl+Q çık; metin imleci Ctrl+ok.
Hesap makinesi: Enter/= hesapla, Ctrl+Backspace temizle. Fn/Bluetooth/IR yoktur.
Ayrıntılar `KURULUM-VE-TUSLAR.md` dosyasında ve sitedeki açılır rehberde.

## Doğrulama ve sınırlar
- Ay-yıldız maskesinin tam yatay ayna simetrisi ve merkez sınırları test edildi.
- Logo/slogan pikselleri rc29 ile birebir aynı; üretici betik deterministik.
- Son8040bayt açılış piksel dizisi derlenen birleşik BIN’in içinde doğrulandı.
- Host92557+NVS, LCD HAL, Wi-Fi/ağ politikası ve35 site testi geçti.
- Tek dosya/sitedeki yükleyici: gerçek gömülü dosya hash’i, onay kapısı, taklit
  yazma/geri-okuma, yanlış çip, bozuk geri-okuma ve iptal testleri geçti.
- `boot-aligned.png` bilgisayarda firmware piksel dizisinden büyütülen önizlemedir;
  fiziksel cihaz fotoğrafı değildir. Sıfır reset/kesinti veya kayıpsız radyo garantisi yok.

Firmware kaynak commit’i: `8924adfc868851bf99a7e18461f8e98554dd7d15`.
BIN1476224bayt, ofset0x0.
SHA-256: `d85b95871d0c71d7acae2def710522c6059cd97a39f645ca24ccb696d4d15928`.
