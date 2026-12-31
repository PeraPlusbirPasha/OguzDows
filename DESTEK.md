# OğuzDows — Destek ve güncelleme politikası

Bu belge, hangi sürümün ne kadar süre desteklendiğini ve kurulumunuzu
nasıl güncel tutacağınızı açıkça yazar. Söz verilmeyen şey vaat edilmiş
sayılmaz; burada yazmayan destek iddiası yoktur.

## Sürüm modeli

- **Küçük seri** (ör. 3.1.x): düzeltme sürümleri aynı serinin içinde
  yayımlanır; yeni küçük seri (3.2, 3.3…) yeni imajlarla gelir.
- **Aktif seri:** en güncel küçük seri. Düzeltmeler önce buraya işlenir.
- Her sürümün aynen ne içerdiği `CHANGELOG.md` ve sürüm notlarında
  yazılıdır; imajlar geriye dönük olarak arşivde kalır.

Masaüstü sürümleri (Xfce / Plasma / GNOME) aynı destek politikasına
tabidir; masaüstleri arası geçiş temiz kurulum + rehberli taşımayla
yapılır (yerinde masaüstü değiştirme desteklenmez).

## Destek penceresi

- Bir küçük seri, **bir sonraki küçük seri çıkana kadar aktif bakımdadır**
  (kritik düzeltmeler ve güvenlik düzeltmeleri).
- Sürüm sonrası **6 ay ek kritik düzeltme penceresi** uygulanır; bu
  pencerenin bitişi, sürüm notlarıyla **en az 3 ay önceden** duyurulur.
- Debian tabanının (bookworm / trixie) kendi güvenlik desteği sürdükçe,
  o tabanlı kurulumlar **Debian güvenlik hattından** paket güncellemesi
  almaya devam eder (bookworm için ana destek 2028, trixie için 2030
  civarı; kesin takvim Debian’ın duyurularına bağlıdır). Seri desteği
  bitse bile kurulumunuz bir anda “ölmez”; ancak OğuzDows’a özel
  düzeltmeler yeni seriye odaklanır.
- **i386:** bookworm tabanında dondurulmuştur (legacy). Kritik güvenlik
  düzeltmeleri Debian hattından gelir; yeni özellikler i386’ya gelmez.
  i386’nın geleceği kararı ayrıca duyurulacaktır.

## Kurulumunuzu nasıl güncel tutarsınız?

1. **Aynı seri içinde (3.1.x düzeltmeleri):** OğuzDows Güncelleyici ile.
   Önce paket/sürüm planını görürsünüz; açık onay ve yönetici
   doğrulamasıyla ilerlenir. Onaylamadan hiçbir şey uygulanmaz.
2. **Debian güvenlik yamaları:** Güncelleyici ve `apt` üzerinden,
   Debian depoları canlı olduğu sürece.
3. **Büyük sürüm geçişi (3.1 → 3.2 gibi):** OğuzDows Güncelleyici’deki
   **“OğuzDows sürümünü denetle”** denetimi yeni sürüm yayımlanınca
   haber verir (denetim yalnızca okur; indirmez/kurmaz). Geçiş yine
   yeni imajla ve **rehberli taşımayla** yapılır:
   1. **Yedeğinizi alın** (özellikle `/home` içeriği ve tarayıcı profilleri).
   2. Yeni imajı indirip **SHA-256 özetini doğrulayın**.
   3. Canlı ortamda donanımı (görüntü/ağ/ses) **deneyin**.
   4. Kurulumda diski doğru seçin; kişisel dosyalarınızı korumak için
      **elle bölümlemede `/home` bölümünü biçimlendirmeden bağlayın**
      (yeni kök sisteme yazılır, `/home` yerinde kalır).
   Tam otomatik yerinde sürüm yükseltme (Ubuntu’daki release-upgrader
   eşdeğeri) **henüz yoktur**; geldiğinde bu belge güncellenir ve sürüm
   notunda ayrıca duyurulur. Yanıltmamak için mevcut durumu gizlemiyoruz.

## Sorun ve güvenlik bildirimi

- Hata ve öneriler: [GitHub sorun bildirimi](https://github.com/PeraPlusbirPasha/OguzDows/issues).
  Sürümünüzü, mimarinizi ve adımları yazın; kanıt (günlük/ekran görüntüsü)
  mümkünse ekleyin.
- Güvenlik açığı bulursanız kamuya açık sorun açmadan önce bilgileri
  sorumlu biçimde paylaşın; özel veri (parola, anahtar, kişisel yol)
  asla sorun gövdesine yapıştırmayın.

## Bu politikanın değişmesi

Destek penceresi kısalırsa değişiklik **en az 3 ay önceden** sürüm
notu ve bu belgenin güncellenmesiyle duyulur. Pencere uzatılırsa aynı
biçimde belgelenir.
