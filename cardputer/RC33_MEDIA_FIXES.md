# rc33 — SD duraklatma ve TXT/not açma düzeltmesi

Bu aday, rc32'de kullanıcı tarafından bildirilen iki Cardputer ADV sorununu düzeltir.

## Davranış değişiklikleri

- SD Medya veya Araçlar → SD dosya yöneticisi üzerinden açılan MP3'te Enter artık duraklatma işlemini kaybetmez. MP3 ve AAC kod çözücü ilerleme bilgilerini güncellerken `PAUSED` durumunu yeniden `PLAYING`/`STREAMING` yapmaz. Duraklatma sırasında yeni PCM parçası yazılmaz; tekrar Enter kaldığı yerden devam ettirir. WAV da aynı duraklatma kapısını kullanır.
- Dosya yöneticisinde `.txt` seçilip Enter'a basılınca dosya Not editöründe açılır. İmleç dosyanın başındadır; uzun bir not doğrudan son satırda açılmaz.
- Tarayıcıdan açılan not değiştirilirse Ctrl+S veya çıkış sırasında **aynı dosyaya** kaydedilir. Geçici dosya ve yeniden adlandırma kullanılır; yazma hatasında eski dosya korunur ve editörden çıkılmaz. Kayıt yalnızca SD bağlama noktası içindeki, var olan normal bir `.txt` dosyası için geçerlidir.
- Geri tuşı notu kapattığında aynı klasör ve sayfa korunacak şekilde SD dosya yöneticisine dönülür. Normal Notlar uygulamasının kendi liste/düzenleme akışı korunur.
- Dosya listeleme/gezinme hâlâ silme, taşıma veya yeniden adlandırma yapmaz. Diğer uzantılar yalnızca listelenir.

## ISO/PC/Pi workflow düzeltmesi

Kullanıcı tarafından gönderilen Actions günlüğündeki 8 hata yerel olarak yeniden üretildi:

1. `build.yml`, `.github/workflows/main.yml` dosyasının birebir kopyası olmalıdır. Eklenen `libcjson-dev` ve `libssl-dev` bağımlılıkları yalnızca workflow'a girmişti; kök kopya eşitlendi.
2. rc20/rc29 sonrası eski kalan test sabitleri güncellendi: onaylı LCD ofsetleri `40/53`, IR yerine mevcut G0 pini ve rc29'un heap MP3 scratch yaması. Ekran sürümü geri alınmadı; rc29 bellek güvenliği korundu.
3. rc33 açılış metni, açılış seslerinin korunduğu ve radyo/RF'nin boot'ta başlamadığı şekilde netleştirildi.

## Gerçekleştirilen ana bilgisayar testleri

- Üretim `oguz_audio.c` içindeki duraklatma ve ilerleme fonksiyonları sahte FreeRTOS kilidiyle derlenip ASan/UBSan altında çalıştırılır.
- Üretim `oguz_lvgl.c` TXT açma/kaydetme/dönüş fonksiyonları sahte SD ile test edilir; okuma hatası ve yazma hatası yolları dahildir.
- Gerçek `oguz_storage.c` ve `oguz_path.c`, sahte GPIO/SDSPI ile derlenir. Güvenli yol, klasör reddi ve aynı dosyaya Türkçe UTF-8 yazma test edilir.
- C host paketi: **92.570 assertion**; NVS testleri başarılı.
- Kartputer kaynak/testleri ve yayın/workflow testleri ayrıca çalıştırılır. Sonuçlar paketteki `TEST-KANITLARI.zip` içindedir.

Bunlar yazılım regresyon testleridir; **fiziksel hoparlör, SD kart veya Cardputer kabul testi değildir**.

## Sınırlar

- Notlar en fazla `OGUZ_NOTE_MAX_BYTES` (1536 bayt) olacak şekilde açılır/kaydedilir. UTF-8 ve mevcut 160 baytlık yol sınırı korunur.
- Bu sürüm tam OğuzKöprü 2.3 entegrasyonu değildir. Cardputer tarafında gerçek TLS keşfi ve cihazlar arası onaylı aktarım henüz aktif değildir.
- PC/Pi imaj kimliği 2.2 kalır; ayrı aday branch/Artifact yaklaşımı ve ana depo/site/Release üzerinde yayın yapılmaması korunur.
