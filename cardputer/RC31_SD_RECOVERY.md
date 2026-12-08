# rc31 · microSD tanıma / yeniden deneme adayı

Kullanıcı cihazında SD görünmediğini bildirdi. Kart kapasitesi/biçimi ve seri log
henüz yok; fiziksel arıza veya tek kesin kök neden tespit edildiği iddia edilmez.

- ADV CS12/MOSI14/MISO39/CLK40 korunur; LCD ayrı SPI3'te kalır.
-40MHz tek deneme yerine20→10→4MHz kontrollü mount; CS başlangıçta high,
  MISO/MOSI idle pull-up. Bellek/çakışan bus hatasında boşuna tekrar yok.
- Başarısız IDF mount'un kendi cleanup akışını takip eder; ikinci kez serbest bırakmaz.
- Halihazırda başkasınca hazırlanmış SPI2'yi kendi bus'ı sanma kaldırıldı.
- FAT uzun dosya adları heap'te96 karakter çalışma alanı ve UTF-8 açıldı.
  Türkçe/uzun dosyalar desteklenir; bu destek exFAT/NTFS desteği değildir.
- Dosya taraması DT_UNKNOWN döndüğünde dosyaları atlamaz; stat ile normal dosya
  olduğunu kontrol eder. Boş .txt notları artık listelenir; dizin .txt diye açılmaz.
- Boş alan hesabı sabit0: yerine mount yoluna bağlı esp_vfs_fat_info kullanır.
- Medya → SD kartı yenile açık remount yapar. Ses çalıyorsa önce durdurur ve
  tekrar seçmenizi ister; kayıt sırasında remount reddedilir.
- Başarısızlıkta gerçek ESP hata adı; Ayarlar → Donanım öz-testi'nde SD
  sonucu/başarılı SPI hızı/boş alan gösterilir. Her hata artık “kart yok” sayılmaz.

Otomatik format yok; mevcut SD dosyaları bilerek silinmez. FAT16/FAT32 destekli;
exFAT/NTFS desteklenmez. Biçim değiştirmeden ÖNCE kartı bilgisayarda yedekleyin.
SPI fiziksel temas/güç sorunu yazılımla garanti edilemez. Çalışırken SD çekmeyin.

rc30 hizalı açılış ve radyo runtime korunur. Önceki geliştirme commit'lerindeki
OğuzKöprü çekirdeği kaynakta bulunur ama henüz UI/TLS ağına bağlanmış değildir.
Bu paket2.3 tamamlandı anlamına gelmez. Donanım testi yapılmadı.

Testler: gerçek storage.c ile sahte GPIO/SDSPI'de ilk denemede başarı, düşük hızda
başarı, üç hata, no-memory erken çıkış, GPIO/bus hatası, remount, boş/Türkçe .txt ve
DT_UNKNOWN taraması. Bu testler fiziksel SD okuma/yazma kanıtı değildir.
