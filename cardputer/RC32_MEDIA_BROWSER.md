# rc32 · SD müzik seçimi ve Araçlar / dosya yöneticisi

> **rc33 ile güncellendi:** Duraklatmanın kod çözücü tarafından ezilmesi düzeltildi; TXT dosyaları artık not editöründe açılır. Güncel davranış ve testler için [RC33_MEDIA_FIXES.md](RC33_MEDIA_FIXES.md) dosyasına bakın.

## Kök neden / düzeltme
Shell SD listesinde Enter'da PLAYER görünümüne geçiyor; HAL aynı MEDIA_PLAY
eylemini PLAYER'da pause/resume sanıyordu. Böylece yeni seçimin dosya yolu
kopyalanmadan eski/boş media_path kullanılıyordu. Yeni MEDIA_OPEN yalnız yeni
parçayı seçer; MEDIA_PLAY oynatıcıda pause/resume/replay için kalır. Radyo işi ve
ses işçisi IDLE olmadan SD dosyası kuyruğa verilmez (20s süre sınırı); geri çıkış
bekleyen seçimi iptal eder. Aynı path tamponuyla replay'deki snprintf örtüşmesi
önlenmiştir. Radyo decoder/istasyon kataloğu değiştirilmedi.

## SD dosya yöneticisi
Araçlar → SD dosya yöneticisi. En fazla12 kayıt/sayfa, klasör içinde gezinme,
üst klasör (` veya ilk satır), sonraki sayfa ve ilk sayfaya dönüş. Dosya adı,
klasör/dosya ayrımı ve dosya boyutu. MP3/WAV Enter ile aynı SD oynatıcıya gider;
oynatıcıdan geri aynı klasöre döner. Diğer dosyalar listelenir, çalıştırılmaz.
Silme/taşıma/yeniden adlandırma yoktur. Not düzenleyicinin dışındaki TXT dosyalarına
buradan yazılmaz. SD root dışı/traversal ve host testinde symlink reddi. Yol üst
sınırı160bayt, ad96bayt, disk LFN96karakter; aşan kayıtlar güvenle atlanır.
SD değişirken sayfa tutarlılığı/sırası garanti edilmez; sayfa1'den yenilenebilir.

## Kanıt / sınır
- Gerçek shell + üretim LVGL media dispatch/request/poll gövdeleri sahte ağ/sesle
  ASan/UBSan testinde: doğru dosya, yeni parça/pause ayrımı, radio/audio idle
  bariyeri, replay ve iptal kontrol edildi.
- Gerçek storage.c sahte GPIO/SDSPI ve host dizininde12+3 sayfalama, alt klasör,
  DT_UNKNOWN, boş/Türkçe dosya, mount retry ve kök dışı/symlink reddi test edildi.
- Donanımdan ses duyulduğu iddia edilmez; fiziksel Cardputer yoktur. MP3/WAV
  dosyasının kendi codec/bit derinliği sınırları sürer. M4A/FLAC/OGG eklenmedi.
- rc30 ay-yıldız ve rc31 düşük hızlı SD/UTF8 düzeltmeleri korunur.

Bu2.3 tam ekosistem sürümü DEĞİLDİR. Cardputer OğuzKöprü TLS/keşif UI entegrasyonu
henüz tamamlanmadı; bu pakette karşılıklı dosya aktarımı aktif diye sunulmaz.
Eski terminal paketi yalnız kendi eski kaynak commit'ini derler. Tam2.3 yayınını
ve site/README güncellemesini bu aşamada yapmak yanıltıcı olur.
