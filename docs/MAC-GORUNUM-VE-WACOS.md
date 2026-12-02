# Mac esintili görünüm · uygulama şeridi, müzik adası ve kartlar

> **Kaynak geliştirmesidir; yayımlanmış 2.1 ISO/Pi imajlarının güncellendiği anlamına gelmez.**
> Windows veya macOS kurulmaz. OğuzDows’un Xfce/X11 düzeni geliştirilir.
> PC amd64/i386 ve Pi armhf/arm64 aynı kaynaklardan kendi hedef ABI’lerinde derler.
> Android APK, Pi önyükleme/HDMI ayarları ve mevcut indirme dosyaları değiştirilmez.

## WacOS incelemesi ve lisans kararı

İncelenen depo: [renzyxx/WacOS](https://github.com/renzyxx/WacOS),
referans commit: `db39716a4f381cc67bd7ed52d3bf644dff9f9b7f`.
README, dosya yapısı, lisans ve yayımladığı masaüstü/denetim merkezi/arama/dosya yöneticisi
örnekleri tasarım değerlendirmesi için incelendi.

- WacOS, Windows 11 üzerinde Win32/Direct2D/DirectComposition kullanan bir masaüstü
  kabuğu; Linux/Xfce bileşeni veya kurulabilir bir macOS değildir.
- Bu commit’in [lisansı](https://github.com/renzyxx/WacOS/blob/db39716a4f381cc67bd7ed52d3bf644dff9f9b7f/LICENSE)
  **source-available**: başka projede kod, algoritma, shader, varlık veya ayar
  uyarlaması/kopyası ve yeniden dağıtımı için yazarın önceden yazılı iznini istiyor.
- **WacOS kodu/ikilisi, C++ parçaları, shader’ları, ikonları, fontları, sesleri,
  duvar kâğıtları ve ekran görüntüleri OğuzDows’a alınmadı.** Windows DLL/hook,
  registry, otomatik güncelleyici veya kurucu betiği çalıştırılmadı.
- İnceleme önbelleği ürün değildir. Aşağıdaki uygulama mevcut OğuzDows kodu ile
  GTK3/GIO/Xfce/Wnck API’leri kullanılarak bağımsız yazılmıştır. WacOS portu,
  resmî ortaklık veya Apple ürünü olarak sunulmaz.

Beğenilen ilkeler: ince üst şerit, içerik genişliğinde Dock, dengeli yuvarlak
cam yüzeyler, hızlı klavye araması ve toplu denetimler. WacOS’un kendisini
paketlemek için ayrıca yazılı izin ve gerçek bir Linux portu gerekir.

## Neler değişti?

| Bileşen | Gerçek davranış |
| --- | --- |
| Üst menü | İnce şerit, gerçek etkin uygulama adı, arama, denetimler ve saat. `_GTK_*` ile GMenu/eylem grubu aktaran uygulamaların gerçek menüleri gösterilir. En fazla 16 üst öğe, ilk üçü ve gerçek öğeleri gruplayan Diğer menüsü. Paketlenmiş `appmenu-gtk3-module` ile Thunar gibi GTK3 uygulamalarının menüleri de aktarılır. Aktarmayan uygulamanın yerel menüsü korunur; ad düğmesi Wnck pencere işlemlerini açar. Qt/DBusMenu evrensel desteği iddia edilmez, dekoratif Dosya/Düzen düğmesi yoktur. |
| Hızlı Arama | Üstteki arama simgesi veya `oguzdows-hub --search`. Kurulu, görünür `GAppInfo` uygulamaları ve izin listeli yerel ayarlar. Türkçe karakter, çok sözcüklü sorgu, Tümü/Uygulamalar/Ayarlar filtresi, yön tuşları, Enter ve Esc. |
| Denetim Merkezi | Üstteki denetim simgesi veya `oguzdows-hub --controls`. Ağ, ses, ekran, görünüm, güç, bildirim, kilit ve sistem araçlarına gerçek bağlantılar. NetworkManager/UPower varsa yerel D-Bus durumunu okur. |
| Ses sürgüsü | `pactl` ile mevcut varsayılan çıkışın gerçek yüzdesi okunursa açılır. Fare/klavye bırakıldığında veya tekerlek hareketi bittiğinde 0–100 arası değer uygulanır; aygıt/hizmet yoksa devre dışıdır. Sahte Bluetooth/Wi-Fi/ekran parlaklığı anahtarı gösterilmez. |
| Dock | Mevcut sabitlemeler, çalışan uygulama noktaları, gruplama ve 150ms büyüme korunur. Ayırıcıdan sonra kullanıcının XDG İndirilenler klasörü ve Çöp eklenir. Bunlar yalnız açar; çöp boşaltma/silme/dosya tarama yoktur. Genişlik monitöre sınırlandırılır. |
| Dosya yöneticisi | Gerçek Thunar’ın birleşik araç çubuğu/yan bölümü temalanır; dosya listesi ve yazı alanları opak kalır. Finder klonu veya yeni dosya sistemi katmanı yoktur. |
| Pencere düğmeleri | Mevcut sol trafik ışıkları ve gerçek Xfwm/GTK pencere davranışı korunur. Uygulamaların sürecine kod enjekte edilmez. |

| Müzik adası | İsteğe bağlı, gerçek ekran ortasında kapsül. Kapsülde CPU sürekli gösterilmez; tıklayınca **Oynatıcı / Sistem / Odak / Paylaş** sekmeleri açılır. Sistem sekmesinde yerel CPU ve Caps Lock, Odak sekmesinde altı süre, Paylaş sekmesinde OğuzKöprü özeti yer alır. MPRIS parça/sanatçı/durum değişiklikleri ve Önceki/Oynat-Duraklat/Sonraki eylemleri gerçek oynatıcı yetkilerine bağlıdır; oynatıcı zorla açılmaz. Kapat düğmesi, Esc veya dışarı tıklama adayı kapatır. |
| Ses dalgası | Ayrıca açık onay ister. Varsayılan **çıkışın monitöründen** ölçülen RMS zarfı; sistemde çalan seslerin karışımıdır, tek parça spektrumu değildir. Mikrofon, rastgele/sinüs çubuklar, disk kaydı veya ağ yoktur. Çıkış yoksa düz çizgi; duraklatmada örnekleme kapanır. |
| Sağ kartlar | Bugünün gerçek yerel tarihi, takvim ve İstanbul/Londra/Tokyo saatleri. Saat dilimi veritabanı kullanılır; konum izni veya ağ gerekmez. Masaüstü katmanında, uygulamaların altında. Hava durumu, gün doğumu ve kişisel etkinlik uydurulmaz. |
| Küçült / geri getir | Açık onay + Mac + Aero + Picom 12+ + gerçek hızlandırılmış GLX + kaynak bütçesi: pencere alt-orta Dock yönüne daralarak çekilir, geri açılış tersidir. Aç/kapat ve deneysel Snap ayrı tetikleyicidir. |

Odak sayacı bittiğinde ada altı saniye görünür bir “Süre bitti” uyarısı verir ve
bir kez yerel sistem zili çalar; döngüsel alarm veya arka plan sesi yoktur. Caps
Lock değiştiğinde Sistem sekmesinde kısa, hareket tercihlerine uyan bir bildirim
belirir: açılış yeşil, kapanış gri. PrintScreen yalnız yerel yakalama iletişim
kutusunu **açtığı** anda ada bildirim verir; kaydetme/kopyalama işlemi kullanıcı
ile `xfce4-screenshooter` iletişim kutusunda kalır, iptal edilen işlem başarı
olarak sunulmaz. Üst şeritte ham `welcome.py` / `firefox-esr` sınıf adları yerine
OğuzDows Rehber ve Firefox gibi insan odaklı adlar gösterilir.

**Apple’ın mesh/Genie efekti, evrensel global uygulama menüsü, Siri, Stage Manager,
Apple simgeleri veya canlı kırılma/kromatik ayrışma shader’ı eklendiği iddia edilmez.**
Cam hissi özgün renk/kenar/ışık dengesi ve destekli sistemde mevcut Picom blur’udur.

## Kullanım

Bu kaynak sürümü **kurulmuş/derlenmiş** bir OğuzDows’un açık Xfce/X11 oturumunda,
normal kullanıcı olarak:

```sh
# Paneli yenilemek açık kullanıcı tercihidir; açık uygulamaları kapatmaz.
oguzdows-desktop --profile mac --refresh-panels

oguzdows-hub --search
oguzdows-hub --controls

# Yalnız uygun GPU/bütçede, açık onayla gerçek blur.
oguzdows-desktop --apply --effects aero --blur --motion smooth

# İsteğe bağlı ada ve kartlar. Ses örnekleme ayrıca seçilir.
oguzdows-desktop --apply --dynamic-island --desktop-cards --island-waveform

# Yalnız Mac / hızlandırılmış Picom 12+; destek yoksa statik fallback.
oguzdows-desktop --apply --effects aero --motion smooth --dock-minimize

# Kapat: kalıcı kart/medya işçisi de çıkar.
oguzdows-desktop --apply --no-dynamic-island --no-island-waveform --no-desktop-cards

# Hafif / statik görünüm.
oguzdows-desktop --apply --effects off --no-blur --motion reduced

# Önceki yedekli kişisel düzeni geri al.
oguzdows-desktop --restore
```

GUI: **Masaüstü Merkezi → Görünüm → macOS esintisi · Xfce** seçip uygulayın.
Aynı ekrandaki **Mac düzeni · isteğe bağlı** bölümünden ada, gerçek çıkış dalgası,
kartlar ve Dock küçültmesini ayrı seçin. Hepsi varsayılan kapalıdır.
“Düzen değişirse paneli şimdi yenile” kutusu işaretlenmezse panel sonraki girişte
yüklenir. Eski mac düzeni seçili olsa da aynı ekrandan uygulama, yeni bileşenleri
yedekli işlemle ekler. Sonradan verilen yenileme onayı paneli yükler.

Xfce oturum açılışında, **yalnız boşsa** `Super+Boşluk` aramaya,
`Super+virgül` denetim merkezine atanır. Kişisel atamalar değiştirilmez; çakışıyorsa
üst panel düğmelerini/komutları kullanın veya kendi klavye düzenleyicinizden atayın.
Tema seçmek kısayol kanalını yeniden yazmaz.

Mevcut kurulumda geliştirici yükseltme adımları:
[Modlar ve otomatik renk](MODLAR-VE-OTOMATIK-RENK.md#kaynaktan-mevcut-oğuzdowsa-kurulum).
İndirilen eski imaja yalnız bu komutları yazmak yeni ikilileri kurmaz.

## Kaynak, gizlilik ve geri alma sınırları

- `desktop.json` şema 1’in **yalnız tam/eski biçimi**, dört yeni seçenek kapalı
  olarak şema 2’ye bellekte taşınır. Salt okumak dosyayı değiştirmez; bozuk/eksik/
  yabancı anahtarlı kayıt reddedilir. Başarısız işlem eski baytları korur.
- Ada/kartlar ayrı **tek C/GTK GApplication**: görüntü başına tek örnek, Xfce/X11/
  normal kullanıcı/Mac düzeni ve geri-alma makbuzu kapıları. Kapatma, profil değişimi
  veya geri alma canlı uygulanır; GNOME/Plasma panelleri ve kişisel kısayollar korunur.
  Açık ayar işlemi bitmeden dosya bildirimi commit sanılmaz. Saatler görünürken
  30 saniyede bir yenilenir; dalga yalnız gerçek örnekte en fazla 20 Hz çizilir.
- Çıkış dalgası `libpulse` ile PulseAudio veya PipeWire/Pulse monitöründen alınır.
  Varsayılan kaynak/mikrofon API’si çağrılmaz. Çıkış değişimi olayla takip edilir;
  eski Pulse işlemleri kapatılmadan bağlam serbest bırakılmaz. Tam ekranda veya
  şeritte yer yoksa ada gizlenir ve örnekleme durur. Azaltılmış hareket, kapalı GTK
  animasyonları, ≤2 GiB/mini/light/nomodeset/bilinmeyen GPU da örneklemeyi kapatır.
  Kartlar 720px’den dar / sığ ekranda, ada 1000px’den dar ekranda gizlenir.
- Picom 12, simge hedefini animasyon ifadesine sunmadığından çekilme hedefi
  pencerenin monitörünün **alt ortasıdır**; her simgeye fiziksel mesh bükülmesi
  diye sunulmaz. Dock ayrıca destekleyen WM’ler için gerçek EWMH simge konumunu
  bildirir. Çoklu monitörde Dock olmayan ekranda da hedef o ekranın alt ortasıdır.
  Dört sabit reçete blur/Snap bileşimlerini korur; ikinci kompozitör açılmaz.
- Debian'ın `appmenu-gtk3-module` paketi kendi lisans/telif dosyalarıyla
  kullanılır; modül kaynakları kopyalanmaz. Mac seçiminde `/Gtk/Modules` listesine
  yalnız eksikse `appmenu-gtk-module` jetonu eklenir. Önceki modüller ve günlük
  korunur; başka düzende/geri almada yalnız son değerimiz hâlâ duruyorsa geri alınır.
  OğuzDows yardımcısı `ShellShowsMenubar/AppMenu` değiştirmez ve kendi paneli bir
  canonical AppMenu registrar'ı açmaz; olağan OğuzDows oturumunda yerel menü
  görünür kalır. Kullanıcının zaten çalıştırdığı başka bir registrar, paket modülünün
  GTK kabuk bayraklarını değiştirmesine neden olabilir; o dış servisin tercihi
  korunur ve yerel menünün görünürlüğü zorla vaat edilmez. GTK, zaten yüklediği
  modülü süreç içinde kaldırmaz; yeni profil sonraki uygulama başlangıçları için
  yükleme tercihini geri alır, mevcut yerel menüler kullanılabilir.
- Yeni panel eklentisi yerel C’dir. Etkin pencere değişimini dinler; boşta
  Python çizicisi, HTTP, dosya indeksi, zamanlayıcılı pencere/süreç taraması yoktur.
- Arama/denetim yüzeyleri mevcut tek `GApplication` altında istek üzerine açılır;
  aynı komut açık yüzeyi kapatır. Esc veya başka pencereye odaklanma kapatır;
  son pencere kapanınca uygulama çıkar. Gizli kalıcı arama servisi bırakılmaz.
- Arama en fazla 4096 yerel metadata kaydı ve 24 görünür sonuç kullanır.
  Sorgu bir shell komutu, URL veya uzaktan arama olarak yorumlanmaz.
  Kullanıcının dosyaları/panosu okunmaz, arama geçmişi yazılmaz.
- Durum bilgisi sistem veri yolundan asenkron gelir; hizmetler zorla başlatılmaz.
  Ses alt süreci zaman aşımına sahiptir ve pencere kapanınca iptal edilir.
  Başlat/arama/denetimler arası geçişte eski asenkron yanıtlar yeni ağacı güncellemez.
- Gerçek blur yalnız mevcut **bütçe + GPU + açık kullanıcı tercihi + sahipliği
  doğrulanmış Picom** kapısından geçer. 2GiB ve altı/mini/light/nomodeset/bilinmeyen
  GPU statik kalır. Kompozitör yoksa opak, kare güvenli yüzey kullanılır.
- Yeni `97/98` eklenti yuvaları kişisel kullanımdaysa, eski `layout-v2` sahiplik
  kaydı bulunsa bile **uygulama yazmadan reddedilir**. Diğer profil seçimleri
  yabancı yuvaları korur. Yeni `mac-shell-v1` sahipliği ayrı izlenir.
- İlk değişiklik yedeği ve sürümlü renk temaları silinmez. Hata durumunda tipli
  anahtarlar/roller/panel dizileri geri alınır. Masaüstü seçimi fotoğrafları,
  diğer oturumları, kullanıcı sabitlemelerini veya kurulu uygulamaları değiştirmez.

## Doğrulama zinciri

- `tests/test_mac_shell.py`: profil kapsamı, eski kurulum/yeni yuva çakışması,
  geri alma/hata, kişisel kısayollar, yerel kaynak ve donanım kapısı sözleşmeleri.
- `tests/test_mac_desktop.py`: kapalı varsayılanlar, tam eski şema göçü, başarısız
  commit, oturum/geri-alma sınırları ve tüm Dock/GPU/sürüm bileşimleri.
- `scripts/build-desktop.sh mac-desktop`, `scripts/build-desktop.sh hub` ve `scripts/build-panel.sh`: hedef ABI’de
  `-Wall -Wextra -Werror` ile C/GTK derlemesi; girişte derleyici çalışmaz.
- `tests/smoke-desktop.py`: gerçek GTK’de 1024×768 ve 360×800 arama/denetim
  yüzeyleri, CSS parser, Türkçe arama/filtre, boş sonuç ve ekran sınırı.
  Bu smoke’ta durum hizmetleri özellikle kapalıdır, ses aygıtına dokunulmaz.
- `tests/smoke-desktop-polish.py`: özel normal kullanıcı/Xvfb’de gerçek
  Başlat ↔ Arama ↔ Denetim geçişi, Esc, gerçek `Super+Boşluk` ve tek kullanımlık
  `.desktop` fixture’ının `GAppInfo` ile açılması; gerçek Thunar mac teması.
- `tests/smoke-mac-desktop.py`: özel normal kullanıcı/Xvfb/Xfce, gerçek dışa
  aktarılmış GMenu → GAction, gerçek MPRIS servisine yerel ada düğmesi, merkez
  geometrisi, uygulama altı kartlar, tam ekran, canlı kapatma/geri alma/profil.
  **Ayrı ve ürüne kurulmayan** C probe, aynı medya/ses kaynaklarını özel Pulse
  null sink ve bilinen PCM ile sınar: mikrofon varsayılan olsa da yalnız çıkış
  monitörü, sessizlik=0, duraklatma/izin kapatma ve çıkış değiştirme. Bu, üretim
  GPU kapısını gevşetmek veya fiziksel ses aygıtı testi değildir.
- `tests/smoke-profiles.py`: gerçek Xfce’de yeni modülün iki rolü, üç çözünürlük,
  altı düzen, geometri, açık uygulama ve tipli geri alma.
- PC ISO denetimi iki panel kütüphanesinin hedef ELF ABI’sini ve yeni kaynak
  içeriğini kontrol eder. Yeni Pi sözleşmesi önceki 98 kaynağı koruyup 16 yeni
  yolu ekleyerek **114 birebir hash** ve toplam sekiz hedef ELF’ini zorunlu kılar.
  Yeni `mac_desktop_schema: 1` işareti yoksa önceki yedi/üç ELF kapsamı korunur.
  Aynı 44 yollu Mac kaynak listesi PC/Pi/release denetiminde ortaktır; eski
  2.1/ARM2 raporlarının 77/75 kapsamları değişmez. Mevcut hedef derleme tarifleri ortak kaynakları taşır.

Test kaynaklarının eklenmesi tek başına testlerin geçtiği kanıt değildir.
CI sonucu kaynak commit’iyle ayrıca değerlendirilir. Xvfb/yazılım GPU’su testleri
**fiziksel Pi HDMI’sı, gerçek GPU akıcılığı, pil tüketimi, fiziksel ses aygıtı veya
performans ölçümü değildir**. Önceki sürümlerin kanıtları yeni kod için yeniden
etiketlenmez; mevcut yayın varlıkları korunur.
