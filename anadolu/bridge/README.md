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
| `pairing.py` | QR eşleme yükü `ogzpair1:` üretimi/çözümü (ana hattaki `oguzkopru1:` biçiminin akrabası) | Yeni: eşleme anlatımı |
| `notifications.py` | Bildirim olay şeması + yinelenme/taşkın kapısı | Yeni: Dexora beslemesi adayı |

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

**Durum (2. dilim):** `pairing_store.py` (sır özeti ile saklama, iptal,
sabit zamanlı doğrulama) ve `channel.py` (eşli pano kanalı) yazıldı ve test
edildi. Daemon uçları (gerçek `/v2/clipboard` rotası) sonraki dilimdir.

## Testler

`anadolu/tests/test_anadolu_bridge_proto.py` — soket çifti üstünden iki
süreçli pano aktarımı, yol kaçış saldırıları, sınır değerler ve bayat/yankı
senaryoları.
