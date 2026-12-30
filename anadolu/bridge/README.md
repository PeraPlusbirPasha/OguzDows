# Anadolu Faz 2 — Köprü Evrimi Prototipleri

Bu paket, OğuzKöprü/2 protokolünün (ana hat `bridge_nearby.py`) üstüne
tasarlanmış **saf protokol mantığını** içerir. Taşıma katmanı bu pakette
yeniden yazılmaz; amaç, fikirlerin iki süreç arasında gerçekten çalıştığını
kanıtlamaktır.

## Modüller

| Modül | Ne yapar | Ana hat karşılığı |
|---|---|---|
| `clipboard_proto.py` | Pano mesajı üretimi/çözümü, yankı ve bayat baskılama, soket çerçeveleme yardımcıları | Yeni: `/v2/clipboard` adayı |
| `folder_proto.py` | Klasör manifestosu üretimi, sıkı doğrulama, güvenli hedef yolu | Yeni: `/v2/folders` adayı (dosyalar mevcut PUT akışıyla) |
| `folder_client.py` | Gönderen planı: manifesto + dosya başına mevcut transfer teklifi | Yeni: klasör gönderiminin gönderen tarafı |
| `pairing.py` | QR eşleme yükü `ogzpair1:` üretimi/çözümü (ana hattaki `oguzkopru1:` biçiminin akrabası) | Yeni: eşleme anlatımı |
| `notifications.py` | Bildirim olay şeması + yinelenme/taşkın kapısı | Yeni: Dexora beslemesi adayı |
| `tls_pin.py` | Kayıtlı pin varsa sertifikayı gövde öncesi doğrulayan HTTPS POST | Ana hat pin deseninin Anadolu karşılığı |

## Güven modeli kararı (önemli)

Protokol/2 bilinçli olarak **kalıcı güven tutmaz**: her dosya aktarımı alıcı
onayıyla olur, keşif kendi beyanıdır. Pano senkronu gibi sürekli akışlar ise
onaysız çalışamazsa kullanılamaz. Faz 2'nin cevabı **eşlenmiş cihazlar**:

1. QR eşleme (`pairing.py`) iki cihazı bir kez tanıştırır; parmak izi iki
   ekranda karşılaştırılır.
2. Eşleme sonrası yerel saklanan bir yetenek (token), pano/bildirim
   kanalını açar. Eşleme yalnızca kullanıcı işlemiyle kurulur/kaldırılır.
3. Eşlenmemiş cihaz pano mesajı gönderemez; dosya aktarımı mevcut onaylı
   akıştan aynen sürer.

Bu karar ileride ana hatta taşınırsa, Protokol/2'nin "kodsuz ama onaylı"
kimliğini bozmadan üçüncü bir kol olarak yaşar — bugünkü dosya akışı aynen kalır.

## Entegrasyon krokisi (sonraki dilim)

- `POST /v2/clipboard` — eşli cihaz token'ıyla, 256 KiB üstü reddedilir.
- `POST /v2/folders` — manifesto (<=256 girdi, <=2 GiB) bir kez onaylanır;
  girdiler mevcut `PUT /v2/transfers/<id>` akışıyla tek tek gider.
- Bildirimler Dexora köprüsünden `notifications.validate_notification`
  şemasıyla beslenir; kapı yinelenenleri eler.

**Durum (3. dilim — tamam):** `daemon_ext.py` köprü rotasına takılır:
`POST /v2/pair` (QR yükü + tarayıcı kaydı, oran sınırlı), `POST /v2/clipboard`
(eşli pano), `POST /v2/folders` (manifesto doğrulama + kayıt), `GET /v2/paired`.
Overlay derlemesinde `bridge_nearby.py` kopyasına korumalı kanca eklenir;
hata durumunda ana hat rotasına düşülür. Masaüstü pano dinleyicisi
(`anadolu-clipboard-watch.py`) ilk dilim olarak yazıldı (pin doğrulaması
sonraki dilimde).

**Durum (4. dilim — tamam):** `POST /v2/notifications` eklendi: eşli kimlik
zorunlu, gövde `notifications.validate_notification` şemasından geçer,
kapı yinelenenleri ve aynı uygulamanın taşkınını bastırır; kabul edilen
olaylar sınırlı son listeye girer. Derleme kopyasındaki kanca, gösterim
geri çağrısı olarak `notify-send` dener. Masaüstü eşleme yardımcısı
(`anadolu-pair.py`) overlay'e girdi: yerel adresi doğrular ve `ogzpair1:`
yükünü GUI metni/kopyalama ya da `--text` ile gösterir. QR resmi ve TLS
pin doğrulaması hâlâ açık işlerdir.

**Durum (5. dilim — tamam):** Derleme kopyasındaki kanca artık pano alıcı
geri çağrısını da bağlar: kabul edilen metin, çalışan köprü sürecinin Gtk
ana döngüsünde `GLib.idle_add` ile panoya uygulanır (iş parçacığından
doğrudan Gtk çağrısı yapılmaz). `anadolu-pair.py --list` sır/özet
göstermeden eşli cihazları listeler; `--revoke <id>` eşlemeyi kaldırır.
Böylece pano yolu iki yönde de masaüstüne bağlanır; QR resmi ve TLS pin
doğrulaması bilinçli olarak hâlâ sonraki dilimlerdir.

**Durum (6. dilim — tamam):** `tls_pin.pinned_https_post` eklendi. Kimlik
parmak izi (`fp`) ile TLS sertifika özeti (`pin`) ayrı tutulur; eşleme
kaydı `pin` taşıyorsa pano gönderen, el sıkışma sonrası ve gövde
gönderilmeden önce sertifikayı doğrular — uyuşmazlıkta istemci kapatır
ve sunucu gövdeyi hiç görmez (yerel TLS sunucu testiyle kanıtlı). Geçersiz
pin ne depoda ne `/v2/pair` ucunda kabul edilir. Pin yoksa eski prototip
sınırı sürer; ana hat sertifikaları oturumluk olduğundan pin değişimi
eşlemeyi yenilemeyi gerektirir. QR resmi hâlâ açık iş.

**Durum (7. dilim — tamam):** Eşleme yardımcısı QR resmi gösterir.
Derleme sarıcısı Anadolu imajında **kopyadaki** `packages/common.list`e
`qrencode` ekler (kaynak liste değişmez; derleme testi doğrular). GUI,
`qrencode`PNG çıktısını GdkPixbuf ile çizer; `--qr` UTF-8 uçbirim QR'ı
basar. Araç yoksa ya da hata verirse iki yol da yapıştırılabilir
`ogzpair1:` metnine düşer — eşleme akışı resme asla bağımlı değildir.

**Durum (8. dilim — tamam):** `folder_client.build_plan` gönderen
tarafını kapatır: gönderici ana hat `descriptor` kurallarıyla doğrulanır,
her girdi mevcut teklif biçimine (`sender` + `file`) çevrilir. Mevcut
akış düz kaydettiğinden aynı dosya adı yinelenirse plan reddeder;
dizin yapısının korunmaması belgeli sınırdır. Plan gönderim yapmaz —
teslim imajda NearbyClient onay akışıyla olur.

## Testler

`anadolu/tests/test_anadolu_bridge_proto.py` — soket çifti üstünden iki
süreçli pano aktarımı, yol kaçış saldırıları, sınır değerler ve bayat/yankı
senaryoları.
