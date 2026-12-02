# Yerel paket ve imaj araçları

OğuzDows iki ayrı, istek üzerine açılan GTK3 aracı sunar. Bunlar oturumda servis,
indeksleyici veya otomatik indirme başlatmaz. Her iki arayüz normal kullanıcıyla
çalışır; yazma/kurma yalnızca ayrı bir Polkit eyleminden sonra başlar.

## Yerel `.deb` paketi

`OğuzDows Yerel Paket`, Dosyalar’dan bir `.deb` dosyasına çift tıklanınca da
açılabilir. Önce `dpkg-deb` ile paket adı, sürüm, mimari, dosya/kurulum boyutu,
kısa açıklama ve **mevcut kurulu** bağımlılık durumu okunur. Bu önizleme depo
çözümü veya paketin güvenliği için bir iddia değildir.

Kullanıcı açık onay verip yönetici kimliğini doğruladığında yalnız şu izinli
çağrı yapılır:

```
pkexec /usr/local/sbin/oguzdows-package-helper install /mutlak/yol/paket.deb
```

Yardımcı son bağa gitmeyen normal dosyayı kendi root-özel dizinine kopyalar,
SHA-256 kaydını root günlükte tutar ve `apt-get --no-install-recommends install`
ile paketi/gerekli bağımlılıkları işler. Eksik bağımlılıklar yalnız etkin, imzalı
APT depolarından çözülebilir; ağ veya paket yöneticisi sorunu varsa işlem hata
olarak görünür. Ayrıntılar katlanabilir arayüz günlüğünde ve
`/var/log/oguzdows/package-installer.log` içindedir.

Yerel bir Debian paketi yönetici betikleri çalıştırabilir. Araç imzalanmamış veya
tanınmayan paketi güvenli ilan etmez: kullanıcı kaynağı doğrulamalı, mimari
uyuşmuyorsa kurulum düğmesi kapalı kalmalıdır.

## İmaj yazıcı

`OğuzDows İmaj Yazıcı` `.iso`, `.img`, `.raw`, `.bin` ve `.dd` biçimindeki ham
imajları seçer. Sıkıştırılmış imajı görünmezce açmaz; önce kullanıcı açıkça ham
imaj hazırlamalıdır. `lsblk --json` üzerinden sadece `TRAN=usb` ve çıkarılabilir/
hotplug USB diskleri gösterilir. İç diskler, MMC aygıtları, bölümler, salt-okunur
aygıtlar ve `/`, `/boot`, `/boot/efi` taşıyan sistem diskleri hedef olmaz.

Yazmadan önce kullanıcı aygıt adını yazar. Polkit yardımcısı aygıt listesini
yeniden alır, imajın sığdığını denetler, bağlı USB bölümlerini zorla ayırmadan
normal biçimde ayırmayı dener ve hedefi `O_EXCL` ile açar. Başarısız ayrılma veya
yeniden takılmış aygıt yazmayı başlatmaz. Yazma tamamlanınca isteğe bağlı (varsayılan
açık) doğrulama, USB’nin yazılan byte sayısını tekrar okuyup SHA-256 ile karşılaştırır.
İlerleme, hız ve tahmini süre root yardımcısının sınırlı olay iletisinden gelir;
veri/aygıt adları gizli bir servise gönderilmez. Root günlüğü:
`/var/log/oguzdows/image-flasher.log`.

## Yetki, bağımlılık ve geri bildirim

Gerekli yerel bileşenler dağıtımın mevcut `python3`, `python3-gi`, GTK3,
`policykit`/`pkexec`, `dpkg`, `apt`, `util-linux` (`lsblk`) ve `umount`
araçlarıdır. Çalışan bir Polkit kimlik doğrulama aracısı gerekir; OğuzDows’un
Xfce oturumu bunu zaten kurar. Yeni bir systemd hizmeti eklenmez.

Yetkiler birbirinden ayrıdır:

- `org.oguzdows.package.install` → `oguzdows-package-helper`
- `org.oguzdows.image-flasher.write` → `oguzdows-image-helper`

Bu eylemler mevcut `oguzdows-maintenance` yardımcısına eklenmez ve o yardımcı
rastgele komut veya blok aygıtı kabul etmez. Yardımcılar/politikalar ISO imaj
oluşturulurken root sahipliğiyle mühürlenir.

Başarı/başarısızlık masaüstü bildirimi ile gösterilir. Ses yalnız Masaüstü
Merkezi’ndeki açık **sesli geri bildirim** tercihi etkinse, `paplay` ve kısa
paketli ses mevcutsa çalınır; ses altyapısı yoksa işlem veya bildirim bozulmaz.
Mac düzenindeki İndirilenler bounce, Caps Lock HUD’u ve ekran yakalama kenar
kartı da azaltılmış hareket tercihi ve GTK animasyon ayarını izler. Ekran
kartı gerçek ekran pikseli toplamaz; yalnız Xfce ekran yakalama iletişim
kutusunun açıldığını doğru biçimde belirtir.

## Geliştirici denetimi

```sh
PYTHONPATH=tests python3 -m unittest test_local_tools test_mac_desktop
python3 scripts/configure.py --arch amd64 --output /tmp/oguzdows-config
```

İkinci komut yalnız overlay üretir; gerçek paket kurulumu veya USB yazma yapmaz.
Gerçek imaj yazma denemesi için boş bir çıkarılabilir USB kullanılmalı, sistem
diski asla test hedefi olmamalıdır.
