#include "oguz_ai.h"
#include "oguz_calc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *title;
    const char *keys;
    const char *answer;
    oguz_ai_intent_t intent;
    uint8_t priority; /* ek matris öncelik puanı (0..6) */
} oguz_ai_entry_t;

typedef struct {
    oguz_ai_intent_t intent;
    const char *token;
    uint8_t weight;
} oguz_ai_matrix_rule_t;

/* --------------------------------------------------------------------------
 * Gömülü Mantık Matrisi (Flash .rodata — 0 bayt SRAM/DIRAM)
 * Her satır: (niyet, anahtar kök, ağırlık). Soru vektörü bu matrisle çarpılıp
 * en yüksek niyet ve web gereksinimi hesaplanır.
 * -------------------------------------------------------------------------- */
static const oguz_ai_matrix_rule_t LOGIC_MATRIX[] = {
    { OGUZ_AI_INTENT_EMERGENCY, "acil", 6 },
    { OGUZ_AI_INTENT_EMERGENCY, "112", 8 },
    { OGUZ_AI_INTENT_EMERGENCY, "kanama", 6 },
    { OGUZ_AI_INTENT_EMERGENCY, "yanik", 6 },
    { OGUZ_AI_INTENT_EMERGENCY, "bogul", 6 },
    { OGUZ_AI_INTENT_EMERGENCY, "kirik", 5 },
    { OGUZ_AI_INTENT_EMERGENCY, "donma", 5 },
    { OGUZ_AI_INTENT_EMERGENCY, "yardim", 4 },
    { OGUZ_AI_INTENT_EMERGENCY, "zehir", 6 },
    { OGUZ_AI_INTENT_EMERGENCY, "kalp", 5 },
    { OGUZ_AI_INTENT_SYSTEM,    "cardputer", 6 },
    { OGUZ_AI_INTENT_SYSTEM,    "oguzdows", 6 },
    { OGUZ_AI_INTENT_SYSTEM,    "kopru", 5 },
    { OGUZ_AI_INTENT_SYSTEM,    "ram", 4 },
    { OGUZ_AI_INTENT_SYSTEM,    "psram", 5 },
    { OGUZ_AI_INTENT_SYSTEM,    "sd", 4 },
    { OGUZ_AI_INTENT_SYSTEM,    "kisayol", 5 },
    { OGUZ_AI_INTENT_SYSTEM,    "tus", 4 },
    { OGUZ_AI_INTENT_TECH,      "ohm", 6 },
    { OGUZ_AI_INTENT_TECH,      "volt", 4 },
    { OGUZ_AI_INTENT_TECH,      "i2c", 6 },
    { OGUZ_AI_INTENT_TECH,      "spi", 6 },
    { OGUZ_AI_INTENT_TECH,      "uart", 6 },
    { OGUZ_AI_INTENT_TECH,      "git", 5 },
    { OGUZ_AI_INTENT_TECH,      "linux", 5 },
    { OGUZ_AI_INTENT_TECH,      "python", 5 },
    { OGUZ_AI_INTENT_TECH,      "http", 5 },
    { OGUZ_AI_INTENT_TECH,      "wifi", 4 },
    { OGUZ_AI_INTENT_TECH,      "sifre", 4 },
    { OGUZ_AI_INTENT_TECH,      "parola", 4 },
    { OGUZ_AI_INTENT_SURVIVAL,  "su", 3 },
    { OGUZ_AI_INTENT_SURVIVAL,  "kamp", 4 },
    { OGUZ_AI_INTENT_SURVIVAL,  "pusula", 5 },
    { OGUZ_AI_INTENT_SURVIVAL,  "mors", 6 },
    { OGUZ_AI_INTENT_SURVIVAL,  "sos", 6 },
    { OGUZ_AI_INTENT_GREETING,  "merhaba", 6 },
    { OGUZ_AI_INTENT_GREETING,  "selam", 6 },
    { OGUZ_AI_INTENT_GREETING,  "gunaydin", 6 },
    { OGUZ_AI_INTENT_GREETING,  "nasilsin", 6 },
    { OGUZ_AI_INTENT_GREETING,  "kimsin", 6 },
    { OGUZ_AI_INTENT_WEB,       "kimdir", 7 },
    { OGUZ_AI_INTENT_WEB,       "nedir", 4 },
    { OGUZ_AI_INTENT_WEB,       "nerede", 5 },
    { OGUZ_AI_INTENT_WEB,       "zaman", 4 },
    { OGUZ_AI_INTENT_WEB,       "tarih", 4 },
    { OGUZ_AI_INTENT_WEB,       "guncel", 6 },
    { OGUZ_AI_INTENT_WEB,       "wiki", 8 },
    { OGUZ_AI_INTENT_WEB,       "ara", 5 },
    { OGUZ_AI_INTENT_WEB,       "internet", 6 },
    { OGUZ_AI_INTENT_WEB,       "web", 6 },
};
#define LOGIC_MATRIX_COUNT (sizeof(LOGIC_MATRIX) / sizeof(LOGIC_MATRIX[0]))

/* Türkçe dolgu / etkisiz kelimeler (Flash .rodata). */
static const char *const STOPWORDS[] = {
    "ve", "ile", "bir", "bu", "su", "o", "da", "de", "mi", "mu", "mı", "mü",
    "icin", "gibi", "daha", "cok", "ama", "veya", "ya", "ne", "nasil", "kac",
    "bana", "sen", "ben", "biz", "siz", "var", "yok", "olan", "olur",
};
#define STOPWORDS_COUNT (sizeof(STOPWORDS) / sizeof(STOPWORDS[0]))

/* Firmware içine gömülü Türkçe bilgi bankası (Flash rodata — 0 bayt SRAM/DIRAM). */
static const oguz_ai_entry_t BUILTIN_KB[] = {
    { "Acil Numaralar", "acil 112 polis ambulans itfaiye jandarma orman afad",
      "Türkiye'de tek acil çağrı numarası 112'dir (ambulans, polis, itfaiye, jandarma, AFAD, orman). Arama ücretsizdir, kilitli telefondan da yapılır.",
      OGUZ_AI_INTENT_EMERGENCY, 3 },
    { "Kanama Durdurma", "ilk yardim kanama yara baski turnike bez",
      "Temiz bezle yaraya 10 dk kesintisiz doğrudan baskı uygulayın. Kanama durmazsa ilk bezi kaldırmadan üstüne yenisini ekleyin ve 112 arayın.",
      OGUZ_AI_INTENT_EMERGENCY, 3 },
    { "Yanık İlk Yardım", "ilk yardim yanik su buz kabarcik",
      "Yanan bölgeyi 15-20 dk serin (buzsuz) akan su altında tutun. Kabarcıkları patlatmayın; diş macunu, yoğurt veya yağ sürmeyin.",
      OGUZ_AI_INTENT_EMERGENCY, 3 },
    { "Boğulma Heimlich", "ilk yardim bogulma heimlich oksurme nefes",
      "Kişi konuşamıyor veya öksüremiyorsa arkasına geçin, yumruğunuzu göbek üstüne koyup içe ve yukarı doğru 5 kez güçlü baskı (Heimlich) uygulayın.",
      OGUZ_AI_INTENT_EMERGENCY, 3 },
    { "Kırık ve Burkulma", "ilk yardim kirik burkulma cikik buz atel",
      "Kırık şüpheli bölgeyi hareket ettirmeyin, yerine oturtmaya çalışmayın. Şişliğe bez üzerinden buz uygulayıp sabitleyin ve 112/sağlık ekibi bekleyin.",
      OGUZ_AI_INTENT_EMERGENCY, 2 },
    { "Hipotermi / Donma", "ilk yardim donma soguk hipotermi titreme kamp",
      "Kişiyi rüzgardan koruyup ıslak giysileri değiştirin. Ilık (sıcak değil) içecek verin. Donmuş bölgeyi ovmayın veya doğrudan ateşe tutmayın.",
      OGUZ_AI_INTENT_EMERGENCY, 2 },
    { "Doğada Su Arıtma", "hayatta kalma kamp su kaynatma filtre aritma",
      "Şüpheli suyu önce bez veya ince kumdan süzün, ardından deniz seviyesinde en az 1 dakika (yüksek rakımda 3 dk) fokurdayarak kaynatın.",
      OGUZ_AI_INTENT_SURVIVAL, 1 },
    { "Yön Bulma", "pusula kuzey guney yildiz gunes kamp yon",
      "Kuzey Yarımküre'de öğle güneşi güneyi gösterir; gölge doğudan batıya döner. Gece Küçük Ayı ucundaki Kutup Yıldızı kuzeyi gösterir.",
      OGUZ_AI_INTENT_SURVIVAL, 1 },
    { "Cardputer ADV Donanım", "cardputer adv esp32 s3 ram flash psram pil islemci",
      "ESP32-S3FN8 çift çekirdek 240 MHz, 8 MB Flash, 512 KB SRAM, PSRAM yok. ST7789V2 240x135 ekran, ES8311 ses, BMI270 IMU, 1500 mAh pil.",
      OGUZ_AI_INTENT_SYSTEM, 2 },
    { "Cardputer SD Pinleri", "sd kart spi gpio pin cs miso mosi sclk fat32",
      "SDSPI SPI2_HOST: MISO=39, MOSI=14, SCLK=40, CS=12. MicroSD kart için FAT32 biçimi önerilir.",
      OGUZ_AI_INTENT_SYSTEM, 2 },
    { "OğuzDows Kısayollar", "oguzdows kisayol tus ctrl backspace enter geri yardim",
      "Gezinme: oklar / WASD. Seç: Enter. Geri/Dur: ` (backtick). Yazı temizleme: Ctrl+Backspace. Yardım: ? tuşu. Fn kapalıdır.",
      OGUZ_AI_INTENT_SYSTEM, 2 },
    { "OğuzKöprü Nedir", "oguzkopru kopru dosya gonder al wifi lan tls",
      "OğuzKöprü/2 aynı Wi-Fi ağındaki PC, Pi, Android ve Cardputer arasında TLS şifreli ve SHA-256 doğrulamalı dosya aktarır. Gelen dosyalar /sdcard/oguz/kopru/ altına iner.",
      OGUZ_AI_INTENT_SYSTEM, 2 },
    { "Oğuz AI Hakkında", "asistan ai yapay zeka bilgi txt sd kart wifi matris",
      "Önce Flash içindeki mantık matrisi ve bilgi bankasını (0 bayt ek RAM) kullanır; hesap ve birim dönüşümü yapar. Wi-Fi bağlıysa eksik sorularda Wikipedia TR özeti çeker.",
      OGUZ_AI_INTENT_SYSTEM, 2 },
    { "Ohm Kanunu", "elektronik volt amper ohm direnc guc watt formul",
      "V = I * R (Volt = Amper x Ohm). Güç: P = V * I (Watt). LED seri direnci: R = (V_kaynak - V_led) / I_led (5V kırmızı LED için ~150-220 ohm).",
      OGUZ_AI_INTENT_TECH, 1 },
    { "I2C SPI UART Farkı", "elektronik i2c spi uart protokol sda scl miso mosi",
      "UART: 2 hat (TX/RX), noktadan noktaya. I2C: 2 hat (SDA/SCL), adresli çoklu cihaz. SPI: 4 hat (MISO/MOSI/SCLK/CS), en hızlı.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Git Temel Komutlar", "git status diff commit push pull branch merge log",
      "git status durum, git diff fark, git add . ekle, git commit -m \"not\" kaydet, git pull çek, git push gönder, git checkout -b yeni branch.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Linux Temel Komutlar", "linux terminal ls cd grep find chmod df free top",
      "ls -la listele, grep -rn \"ara\" . bul, df -h disk, free -h bellek, chmod +x çalıştırılabilir yap, cat dosya oku, rm -rf sil (dikkat).",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Python Temel", "python liste sozluk dongu fonksiyon venv pip",
      "Sanallaştırma: python3 -m venv .venv && source .venv/bin/activate. Dosya oku: Path(\"a.txt\").read_text(encoding=\"utf-8\").",
      OGUZ_AI_INTENT_TECH, 1 },
    { "HTTP Durum Kodları", "http 200 301 400 401 403 404 500 api web",
      "200 Tamam, 301 Kalıcı yönlendirme, 400 Hatalı istek, 401 Kimlik yok, 403 Yetki yok, 404 Bulunamadı, 500 Sunucu hatası.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "IP ve Ağ", "ip port tcp udp dns dhcp subnet wifi ag",
      "TCP güvenilir/sıralı, UDP hızlı/bağlantısızdır. DNS alan adını IP'ye çevirir. Varsayılan: HTTP 80, HTTPS 443, SSH 22, DNS 53.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Matematik Temel", "matematik alan cevre daire ucgen pisagor yuzde",
      "Daire alanı: pi*r^2, çevre: 2*pi*r. Pisagor: a^2+b^2=c^2. Üçgen alanı: (taban*yükseklik)/2. Yüzde: (parça/bütün)*100.",
      OGUZ_AI_INTENT_MATH, 1 },
    { "Fizik Hız Enerji", "fizik hiz ivme kuvvet enerji basinc formul",
      "Hız: v = x/t. Kuvvet: F = m*a. Kinetik enerji: 1/2*m*v^2. Potansiyel: m*g*h. Basınç: P = F/A.",
      OGUZ_AI_INTENT_MATH, 1 },
    { "Mors Alfabesi Temel", "mors sos alfabe sinyal isik dudak yardim",
      "SOS: ... --- ... (3 kısa, 3 uzun, 3 kısa). Kısa (nokta)=1 birim, uzun (çizgi)=3 birim, harf arası=3 birim, kelime arası=7 birim.",
      OGUZ_AI_INTENT_SURVIVAL, 1 },
    { "Birim Dönüşümleri", "donusum km mil kg libre litre inch celsius fahrenheit",
      "1 mil = 1.609 km. 1 inch = 2.54 cm. 1 kg = 2.205 lb. 1 galon (ABD) = 3.785 L. F = (C*9/5)+32. Doğrudan ör: '10 km' yazabilirsiniz.",
      OGUZ_AI_INTENT_UNIT, 1 },
    { "Merhaba / Selam", "merhaba selam nasilsin kimsin ne yapabilirsin gunaydin",
      "Merhaba! Ben Oğuz AI. Çevrimdışı olarak hesap, birim dönüşümü, ilk yardım, elektronik ve yazılım yanıtlarım; Wi-Fi bağlıysa eksik soruları internetten özetlerim.",
      OGUZ_AI_INTENT_GREETING, 2 },
    { "Şifre Güvenliği", "sifre parola guvenlik 2fa phishing oltalama siber",
      "Her hesap için ayrı, en az 12 karakterlik parola ve parola yöneticisi kullanın. Kritik hesaplarda 2FA açın, şüpheli linklere tıklamayın.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Türkiye Cumhuriyeti Kuruluşu", "cumhuriyet turkiye kurulus 1923 ataturk tarih",
      "Türkiye Cumhuriyeti 29 Ekim 1923'te Mustafa Kemal Atatürk önderliğinde kuruldu. Başkenti Ankara'dır; ilk cumhurbaşkanı Atatürk'tür (1923-1938).",
      OGUZ_AI_INTENT_GENERAL, 2 },
    { "İstanbulun Fethi", "istanbul fetih 1453 fatih tarih",
      "İstanbul, 29 Mayıs 1453'te Fatih Sultan Mehmet tarafından fethedildi. Şahi toplarıyla surlar aşıldı; fetih Orta Çağ'ın sonu kabul edilir.",
      OGUZ_AI_INTENT_GENERAL, 2 },
    { "Atatürk Kimdir", "atatürk kimdir mustafa kemal hayati lider",
      "Mustafa Kemal Atatürk (1881-1938), Kurtuluş Savaşı'nın lideri ve Türkiye Cumhuriyeti'nin kurucusudur. 10 Kasım 1938'de Dolmabahçe Sarayı'nda hayatını kaybetmiştir.",
      OGUZ_AI_INTENT_GENERAL, 2 },
    { "Kurtuluş Savaşı", "kurtulus savasi tarihi isgal samsun ataturk",
      "1919'da Samsun'a çıkışla başlayan mücadele 1922'de zaferle sonuçlandı; işgal sona erdi. Cumhuriyet 29 Ekim 1923'te ilan edildi.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Çanakkale Savaşı", "canakkale savasi 1915 gecilemez tarih",
      "Çanakkale Savaşı (1915-1916) İttifak donanmasının boğazı geçememesiyle sonuçlanan savunmadır. 'Çanakkale geçilmez' sözü bu savaştan gelir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Başkentler", "baskent ulke ankara paris londra tokyo berlin roma",
      "Türkiye: Ankara. Fransa: Paris. İngiltere: Londra. Almanya: Berlin. Japonya: Tokyo. İtalya: Roma. İspanya: Madrid. ABD: Washington DC.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "En Büyükler Coğrafya", "en buyuk dag nehir okyanus col en yuksek",
      "En yüksek dağ Everest (8848 m). En uzun nehir Nil'dir. En büyük okyanus Pasifik'tir. En büyük sıcak çöl Sahra; en büyük toplam çöl Antarktika'dır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Gezegenler Sırası", "gezegen sira merkur venus mars jupiter gunes sistemi",
      "Sıra: Merkür, Venüs, Dünya, Mars, Jüpiter, Satürn, Uranüs, Neptün. En büyük Jüpiter, en sıcak Venüs, kızıl gezegen Mars'tır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Kimya Sembolleri", "kimya sembol su h2o oksijen altin element",
      "Su: H2O. Oksijen: O. Altın: Au. Demir: Fe. Gümüş: Ag. Yemek tuzu: NaCl. Su 100°C'de kaynar, 0°C'de donar (deniz seviyesinde).",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Işık Hızı ve Ay Uzaklığı", "isik hizi ay uzaklik km uzay",
      "Işık hızı saniyede yaklaşık 300.000 km'dir. Ay Dünya'ya ortalama 384.000 km uzaklıktadır; kendi ışığı yoktur, Güneş ışığını yansıtır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "İnternet Tarihi", "internet www kim icat etti web tarihi ne zaman",
      "İnternet'in temelleri 1969'da ARPANET ile atıldı. Web'i (WWW) 1989'da Tim Berners-Lee CERN'de icat etti; ilk web sitesi 1991'de açıldı.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Wi-Fi ve IP Adresi", "wifi ip adresi nedir internet baglanti router modem",
      "Wi-Fi cihazları kablo olmadan ağa bağlar. IP adresi cihazın ağ numarasıdır; evde modem DHCP ile 192.168.x.x aralığından adres dağıtır.",
      OGUZ_AI_INTENT_TECH, 2 },
    { "Bluetooth Hoparlör Olur Mu", "bluetooth hoparlor kulaklik a2dp ses baglanir mi",
      "Cardputer ADV'deki ESP32-S3'te Klasik Bluetooth (A2DP) ve LE Audio yoktur; donanım desteklemez. Bluetooth hoparlör/kulaklık bağlanamaz, ses dahili hoparlörden çıkar.",
      OGUZ_AI_INTENT_TECH, 3 },
    { "Radyo Nasıl Açılır", "radyo nasil acilir kanal dinle istasyon cal",
      "Ana ekranda RADYO'yu açın, kanal satırında ENTER ile çalın; Sol/Sağ kategori değiştirir. İnternet radyosu için önce Ayarlar > Wi-Fi ile bağlanın. Özel kanal /sdcard/oguz/radyo.json'a eklenir.",
      OGUZ_AI_INTENT_SYSTEM, 2 },
    { "Dosya Nasıl Aktarılır", "dosya yukleme sd karta dosya atma aktarim paylas",
      "Dosya Yöneticisi'nden SD'de gezebilirsiniz; Dosya Paylaş ekranı SoftAP açar, telefon tarayıcısından 192.168.4.1 adresine yükleme/indirme yapar. SD kart FAT32 olmalıdır.",
      OGUZ_AI_INTENT_SYSTEM, 2 },
    { "Deprem Anında Yapılacaklar", "deprem bina yikildi ne yapmaliyim guvenlik aninda",
      "Sarsıntı anında çök-kapan-tutun: sağlam masa altına girin, başınızı koruyun, asansör kullanmayın. Çıktıktan sonra toplanma alanına gidin; artçılara karşı hasarlı binaya girmeyin.",
      OGUZ_AI_INTENT_SURVIVAL, 2 },
    { "Deprem Çantası", "deprem cantasi hazirlik su fener yiyecek hazirlik",
      "Çantaya su, konserve gıda, el feneri, pil, ilk yardım kiti, düdük, powerbank, kimlik kopyaları ve az nakit koyun. İçeriği her 6 ayda yenileyin.",
      OGUZ_AI_INTENT_SURVIVAL, 1 },
    { "Yangın Anında", "yangin cikarsa ne yapmali itfaiye 112 duman",
      "Yangını fark edince 112'yi arayın; asansör kullanmayın. Dumanlı ortamda eğilerek ve ıslak bezle ilerleyin. Asla geriye dönmeyin, kapıları kapatın.",
      OGUZ_AI_INTENT_EMERGENCY, 2 },
    { "Burun Kanaması", "burun kanamasi ilk yardim tasma egil basi",
      "Başınızı hafifçe öne eğin, burun kanatlarını 10 dakika sıkıca bastırın. Arkaya yaslanmayın ve kanı yutmayın. 20 dakikada durmazsa sağlık kuruluşuna başvurun.",
      OGUZ_AI_INTENT_EMERGENCY, 1 },
    { "Güneş Çarpması", "gunes carpma sicak bayginlik ilk yardim serinlet",
      "Kişiyi gölgeye alıp sırtüstü yatırın, bacaklarını yükseltin. Ilık su içirin ve ıslak bezle serinletin. Bilinç kaybı varsa 112 arayın.",
      OGUZ_AI_INTENT_EMERGENCY, 1 },
    { "Zehirlenme", "zehirlenme ilac icme kustur ilk yardim",
      "Zehirlenmede kusturmaya çalışmayın; zehir/ilaç kutusunu yanınıza alıp hemen 112'yi arayın. Madde cilde bulaştıysa bol suyla yıkayın.",
      OGUZ_AI_INTENT_EMERGENCY, 1 },
    { "Sel Anında Güvenlik", "sel baskin tasgin ne yapilmali yuksek yer",
      "Selde yüksek yere çıkın, sel sularına girmeyin; 15 cm akan su bile insanı sürükleyebilir. Elektrik ana şalterini kapatın ve 112'yi arayın.",
      OGUZ_AI_INTENT_SURVIVAL, 1 },
    { "Yıldırımdan Korunma", "yildirim dogada korunma metal agac firtina",
      "Gök gürültüsü duyunca açık alandan uzaklaşın; tek başına ağaç altına ve metal eşyalara yaslanmayın. İç mekânda prizlerden uzak durun, duş almayın.",
      OGUZ_AI_INTENT_SURVIVAL, 1 },
    { "Kaybolursan Ne Yapmalı", "kaybolursan ne yapmali dogada isaret duduk",
      "Kaybolunca sakin kalıp oturun ve hareket etmeyin; arama ekipleri son görüldüğünüz yerde yoğunlaşır. Düdük çalın, parlak giyinin, gölgede dinlenin ve suyu azar azar için.",
      OGUZ_AI_INTENT_SURVIVAL, 1 },
    { "Enflasyon ve Faiz", "enflasyon faiz nedir ekonomi merkez bankasi",
      "Enflasyon fiyatların genel seviyesindeki artıştır; alım gücü düşer. Faiz borç vermenin bedelidir; merkez bankası politika faizini enflasyona göre belirler.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Para Birimi Kodları", "para birimi dolar euro yen pound sterlin doviz kodu",
      "ABD doları USD, euro EUR, Japon yeni JPY, İngiliz poundu GBP, İsviçre frangı CHF. Döviz kuru bir para biriminin başka para cinsinden fiyatıdır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Para Biriktirme", "para biriktirme tasarruf butce ayirma birikim",
      "Gelirin belirli bölümünü maaş günü ayırmak (önce birikim) bütçeyi korur. Küçük tutarların düzenli birikimi uzun vadede büyür.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Kredi Kartı Güvenliği", "kredi karti dolandiricilik guvenlik kart bilgisi 3d secure",
      "Kart bilgisini sadece güvenilir sitelere girin, 3D Secure kullanın. Ekstreleri düzenli kontrol edin; şüpheli harcamayı derhal bankaya bildirin.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Yapay Zeka Nedir", "yapay zeka ai nedir makine ogrenmesi dil modeli",
      "Yapay zekâ veriden öğrenerek tahmin/üretim yapan sistemlerdir. Makine öğrenmesi ve derin öğrenme (sinir ağları) temel yaklaşımlardır; dil modelleri metin üretir.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "RAM ve CPU Farkı", "ram cpu islemci bellek farki depolama",
      "CPU (işlemci) hesapları yapar. RAM çalışırken kullanılan geçici bellektir ve elektrik kesilince silinir. SSD/HDD kalıcı depolama sağlar.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Türkçe Alfabe", "turkce alfabe kac harf dil harf sayisi",
      "Türk alfabesinde 29 harf vardır: 8 ünlü (a e ı i o ö u ü) ve 21 ünsüz. Q, W, X harfleri Türkçede kullanılmaz.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Pi Sayısı", "pi sayisi 3.14 sabiti daire matematik",
      "Pi (π) yaklaşık 3,14159'dur; dairenin çevresinin çapına oranıdır. Çevre = 2πr, alan = πr². Ondalık kısmı sonsuza dek sürer.",
      OGUZ_AI_INTENT_MATH, 1 },
    { "Dünya Dönüşü ve Yıl", "dunya donusu bir gun bir yil kac saat",
      "Dünya kendi ekseninde 24 saatte döner (bir gün), Güneş etrafında 365 gün 6 saatte dolanır (bir yıl). 6 saatlik farklar 4 yılda bir artık gün yapar.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "En Hızlı Hayvanlar", "en hizli hayvan cita kus kosu",
      "Karada en hızlı çita (~100 km/sa), gökte dalışta alaca doğan (320 km/sa üzeri) rekor kırar. En büyük kara hayvanı Afrika filidir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Arılar ve Bal Yapımı", "ari bal nasil yapar kovan polen nektar",
      "Arılar nektarı peteklerde bala çevirir. Kolonide kraliçe, işçi ve erkek arı bulunur; işçi arılar polen ve nektar taşır, çiçekleri tozlaştırır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Olimpiyat Oyunları", "olimpiyat oyunlari kac yilda bir spor atina",
      "Yaz Olimpiyatları 4 yılda bir yapılır; ilk modern oyunlar 1896'da Atina'dadır. Beş halka beş kıtayı simgeler. Kış oyunları da 4 yılda birdir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Nobel Ödülü", "nobel odulu kim verir ne odulu baris",
      "Nobel Ödülleri Alfred Nobel'in vasiyetine dayanır; fizik, kimya, tıp, edebiyat ve barış dallarında her yıl verilir. Barış ödülü Norveç'te açıklanır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Türkiye Nüfusu ve Şehirleri", "turkiye nufus en kalabalik sehir istanbul ankara izmir",
      "Türkiye nüfusu yaklaşık 85 milyondur. En kalabalık il İstanbul (~16 milyon), başkent Ankara, üçüncü büyük şehir İzmir'dir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Saat Dilimi UTC", "saat dilimi utc turkiye saat farki londra",
      "Türkiye yıl boyunca UTC+3 kullanır, yaz saati geçişleri yoktur. Londra kışın UTC, yazın UTC+1'dir; fark kışın 3, yazın 2 saattir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Artık Yıl Nedir", "artik yil 366 gun subat 29 gun",
      "Dünya'nın Güneş turu yaklaşık 365 gün 6 saattir. 6 saatler 4 yılda birikince yıl 366 gün olur; Şubat 29 gün çeker. 2024 artık yıldı.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Türk Kahvesi", "turk kahvesi nasil yapilir unesco cezve",
      "Türk kahvesi ince çekilmiş kahvenin cezvede yavaş pişirilmesiyle yapılır ve köpüklü servis edilir. 2013'te UNESCO kültürel miras listesine girmiştir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Çay Tüketimi", "cay turkiye tuketim demleme ince belli",
      "Türkiye kişi başı çay tüketiminde ilk sıralardadır. Çay demlikle demlenip ince belli bardakta içilir; koyuluğu damak tadına göre ayarlanır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Futbol Dünya Kupası", "futbol dunya kupasi kac yilda bir fifa brezilya",
      "FIFA Dünya Kupası 4 yılda bir düzenlenir; ilk organizasyon 1930 Uruguay'dadır. En çok kazanan Brezilya'dır (5 kez). Türkiye 2002'de üçüncü olmuştur.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Volt Amper Watt", "volt amper watt elektrik guc pil gerilim",
      "Volt (V) gerilim, amper (A) akım şiddeti, watt (W) güçtür: P = V × A. Pil kapasitesi genelde mAh ile belirtilir.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Pil Şarj Ömrü", "pil sarj batarya omru lityum uzun omur ipucu",
      "Lityum piller için en sağlıklı aralık %20-%80 arasıdır. Tam dolu uzun bekletmek ve aşırı ısı ömrü kısaltır; orijinal şarj kablosu kullanın.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "SD Kart Seçimi", "sd kart secimi sinif hiz uhs microsd kapasite",
      "MicroSD seçerken kapasite (GB) ve hız sınıfına (Class 10, U1/U3, A1/A2) bakın. Uygulama için A1, 4K video için U3/V30 önerilir.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Yazılım Güncelleme", "yazilim guncelleme neden guvenlik yamasi hata duzeltme",
      "Güncellemeler güvenlik açıklarını kapatır ve hataları düzeltir. Özellikle tarayıcı ve işletim sistemi güncellemelerini ertelemeyin.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "E-posta Güvenliği", "e posta spam phishing oltalama guvenlik mail",
      "Spam istenmeyen kitlesel e-postadır. Phishing (oltalama) sahte maille şifre çalmaya çalışır; gönderen adresini ve linkleri hep kontrol edin.",
      OGUZ_AI_INTENT_TECH, 1 },
    { "Klavye Kısayolları", "klavye kisayol ctrl c kopyala yapistir tuslar",
      "Ctrl+C kopyala, Ctrl+V yapıştır, Ctrl+X kes, Ctrl+Z geri al, Ctrl+A tümünü seç, Ctrl+F ara. Bu cihazda Ctrl+Q çıkar, Ctrl+Backspace yazıyı temizler.",
      OGUZ_AI_INTENT_SYSTEM, 1 },
    { "Bulut AI Kurulumu", "bulut ai api anahtari ai.json nasil kurulur openai baglanti",
      "AI ekranında PageDown tuşu /sdcard/oguz/ai.json şablonu yazar. endpoint, model ve api_key alanlarını doldurun; anahtarınızı kimseyle paylaşmayın. Dosya yokken cihaz çevrimdışı + Wikipedia özetiyle çalışır.",
      OGUZ_AI_INTENT_SYSTEM, 2 },
    { "Rönesans Dönemi", "ronesans italya sanat bilim tarihi yenilenme",
      "Rönesans 14.-17. yüzyıllarda İtalya'da başlayıp Avrupa'ya yayılan sanat/bilim yenilenmesidir. Hümanizm, matbaa ve coğrafi keşifler dönemi şekillendirdi.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Matbaa Tarihi", "matbaa gutemberg icat baski kitap tarih",
      "Matbaayı yaklaşık 1440'ta Johannes Gutenberg geliştirdi. Osmanlı'da ilk Türkçe matbaa 1727'de İbrahim Müteferrika tarafından kuruldu.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "İlk Uçak Uçuşu", "ilk ucak ucusu wright kardesler 1903 havacilik",
      "İlk motorlu uçak uçuşunu 17 Aralık 1903'te Wright kardeşler yaptı (Kitty Hawk, 12 saniye). Modern yolcu uçakları saatte yaklaşık 900 km hızla uçar.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Yerçekimi Newton", "yercekimi newton elma gravitasyon 9.81",
      "Isaac Newton yerçekimini 1687'de Principia'da tanımladı: kütleler birbirini çeker. Günlük hesapta g = 9,81 m/s² kullanılır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Evrim ve Darwin", "evrim darwin dogal secilim turlerin kokeni",
      "Charles Darwin 1859'da doğal seçilimle evrimi açıkladı. Canlılar ortak atadan değişerek çeşitlenir; ortama en uyumlu olan hayatta kalır ve ürer.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "DNA Nedir", "dna genetik kalitim gen hucre molekul",
      "DNA kalıtım bilgisini taşıyan çift sarmallı moleküldür. Genler protein yapım talimatlarını verir; her insanın DNA'sı (tek yumurta ikizleri hariç) benzersizdir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Kan Grupları", "kan grubu 0 a b ab rh kan bagisi verici",
      "0 Rh- genel vericidir; AB Rh+ genel alıcıdır. Bağışlanan kan alyuvar ve plazma gibi bileşenlere ayrılır. Düzenli kan bağışı hayat kurtarır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Aşı Nedir", "asi ne ise yarar bagisiklik cocukluk hastalik koruma",
      "Aşı bağışıklık sistemini hastalık etkenine karşı eğitir; hastalık oluşmadan koruma sağlar. Çocukluk aşıları birçok ciddi enfeksiyonu büyük ölçüde azalttı.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Uyku Düzeni", "uyku duzeni kac saat kaliteli uyku ipucu ekran",
      "Yetişkin için 7-9 saat uyku önerilir. Yatmadan 1 saat önce ekran ışığını azaltmak, düzenli saatlerde uyuyup uyanmak uyku kalitesini artırır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Diş Sağlığı", "dis firca macun dis ipi disci kontrol",
      "Günde iki kez ikişer dakika florlu diş macunuyla fırçalayın; günde bir kez diş ipi kullanın. Yılda bir diş hekimi kontrolü önerilir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "20-20-20 Göz Kuralı", "goz 20-20-20 ekrana bakma yorgunluk miyop",
      "20-20-20 kuralı: her 20 dakikada 20 saniye boyunca yaklaşık 6 metre uzağa bakın. Ekrana sürekli yakın bakış göz yorgunluğunu artırır.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Yürüyüş Faydaları", "yuruyus faydasi spor saglik gunluk adim",
      "Düzenli yürüyüş kalp sağlığını, ruh halini ve kan şekerini olumlu etkiler. Günde 7000-10000 adım birçok kılavuzda hedef olarak verilir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
    { "Günlük Su İhtiyacı", "su ne kadar icmeli gunluk litre ihtiyaci",
      "Çoğu yetişkin günde yaklaşık 2-2,5 litre su içmelidir; sıcak havada ve sporda ihtiyaç artar. Susamayı beklemeden düzenli içmek en iyisidir.",
      OGUZ_AI_INTENT_GENERAL, 1 },
};
#define BUILTIN_KB_COUNT (sizeof(BUILTIN_KB) / sizeof(BUILTIN_KB[0]))

static char fold_utf8_char(const char **p) {
    const unsigned char c0 = (unsigned char)(**p);
    if (c0 < 0x80u) {
        ++(*p);
        if (c0 >= 'A' && c0 <= 'Z') return (char)(c0 + 32u);
        return (char)c0;
    }
    const unsigned char c1 = (unsigned char)((*p)[1]);
    if (c1 == 0) {
        ++(*p);
        return ' ';
    }
    (*p) += 2;
    if (c0 == 0xC3u && (c1 == 0x87u || c1 == 0xA7u)) return 'c';
    if (c0 == 0xC3u && (c1 == 0x96u || c1 == 0xB6u)) return 'o';
    if (c0 == 0xC3u && (c1 == 0x9Cu || c1 == 0xBCu)) return 'u';
    if (c0 == 0xC4u && (c1 == 0x9Eu || c1 == 0x9Fu)) return 'g';
    if (c0 == 0xC4u && (c1 == 0xB0u || c1 == 0xB1u)) return 'i';
    if (c0 == 0xC5u && (c1 == 0x9Eu || c1 == 0x9Fu)) return 's';
    return ' ';
}

static bool is_word_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

static void fold_string(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    size_t n = 0;
    const char *p = src ? src : "";
    while (*p && n + 1u < cap) {
        dst[n++] = fold_utf8_char(&p);
    }
    dst[n] = '\0';
}

static bool is_stopword(const char *tok) {
    for (size_t i = 0; i < STOPWORDS_COUNT; ++i) {
        if (strcmp(tok, STOPWORDS[i]) == 0) return true;
    }
    return false;
}

static oguz_ai_intent_t eval_logic_matrix(const char *q_folded, bool *web_hint) {
    uint16_t scores[OGUZ_AI_INTENT_WEB + 1u];
    memset(scores, 0, sizeof(scores));

    const char *p = q_folded;
    while (*p) {
        while (*p && !is_word_char(*p)) ++p;
        if (!*p) break;
        char tok[32];
        size_t len = 0;
        while (*p && is_word_char(*p)) {
            if (len + 1u < sizeof(tok)) tok[len++] = *p;
            ++p;
        }
        tok[len] = '\0';
        if (len < 2u) continue;
        for (size_t i = 0; i < LOGIC_MATRIX_COUNT; ++i) {
            if (strstr(tok, LOGIC_MATRIX[i].token) || strstr(LOGIC_MATRIX[i].token, tok)) {
                const unsigned idx = (unsigned)LOGIC_MATRIX[i].intent;
                if (idx <= (unsigned)OGUZ_AI_INTENT_WEB) {
                    scores[idx] = (uint16_t)(scores[idx] + LOGIC_MATRIX[i].weight);
                }
            }
        }
    }

    if (web_hint) *web_hint = (scores[OGUZ_AI_INTENT_WEB] >= 4u);
    oguz_ai_intent_t best = OGUZ_AI_INTENT_GENERAL;
    uint16_t best_sc = 0;
    for (unsigned i = 1; i <= (unsigned)OGUZ_AI_INTENT_WEB; ++i) {
        if (scores[i] > best_sc) {
            best_sc = scores[i];
            best = (oguz_ai_intent_t)i;
        }
    }
    return best;
}

static bool try_math_eval(const char *question, oguz_ai_result_t *out) {
    if (!question || !question[0]) return false;
    bool has_digit = false, has_op = false;
    for (const char *p = question; *p; ++p) {
        if (*p >= '0' && *p <= '9') has_digit = true;
        else if (*p == '+' || *p == '-' || *p == '*' || *p == '/') has_op = true;
        else if (*p != ' ' && *p != '.' && *p != ',' && *p != '(' && *p != ')') return false;
    }
    if (!has_digit || !has_op) return false;

    char norm[OGUZ_AI_MAX_QUERY_BYTES];
    size_t n = 0;
    for (const char *p = question; *p && n + 1u < sizeof(norm); ++p) {
        norm[n++] = (*p == ',') ? '.' : *p;
    }
    norm[n] = '\0';

    double val = 0;
    if (!oguz_calc_eval(norm, &val)) return false;
    out->found = true;
    out->source = OGUZ_AI_SRC_MATH;
    out->intent = OGUZ_AI_INTENT_MATH;
    out->score = 100;
    out->confidence = 100;
    out->needs_web = false;
    snprintf(out->title, sizeof(out->title), "Hesap");
    snprintf(out->answer, sizeof(out->answer), "%s = %.10g", norm, val);
    return true;
}

static bool try_unit_convert(const char *q_folded, oguz_ai_result_t *out) {
    double val = 0;
    char unit[16] = {0};
    if (sscanf(q_folded, "%lf %15s", &val, unit) < 2) {
        /* "10km" gibi bitişik yazım desteği */
        char *end = NULL;
        val = strtod(q_folded, &end);
        if (end == q_folded || !end || !*end) return false;
        while (*end == ' ') ++end;
        size_t i = 0;
        while (*end && is_word_char(*end) && i + 1u < sizeof(unit)) unit[i++] = *end++;
        unit[i] = '\0';
        if (!i) return false;
    }

    const char *label = NULL;
    char buf[160];
    if (!strcmp(unit, "km")) {
        snprintf(buf, sizeof(buf), "%.4g km = %.4g mil (%.0f m)", val, val / 1.609344, val * 1000.0);
        label = "Uzunluk";
    } else if (!strcmp(unit, "mil") || !strcmp(unit, "mi")) {
        snprintf(buf, sizeof(buf), "%.4g mil = %.4g km", val, val * 1.609344);
        label = "Uzunluk";
    } else if (!strcmp(unit, "m")) {
        snprintf(buf, sizeof(buf), "%.4g m = %.4g ft (%.4g cm)", val, val * 3.28084, val * 100.0);
        label = "Uzunluk";
    } else if (!strcmp(unit, "cm")) {
        snprintf(buf, sizeof(buf), "%.4g cm = %.4g inç", val, val / 2.54);
        label = "Uzunluk";
    } else if (!strcmp(unit, "in") || !strcmp(unit, "inc") || !strcmp(unit, "inch")) {
        snprintf(buf, sizeof(buf), "%.4g inç = %.4g cm", val, val * 2.54);
        label = "Uzunluk";
    } else if (!strcmp(unit, "kg")) {
        snprintf(buf, sizeof(buf), "%.4g kg = %.4g lb (%.0f g)", val, val * 2.20462, val * 1000.0);
        label = "Ağırlık";
    } else if (!strcmp(unit, "lb") || !strcmp(unit, "lbs") || !strcmp(unit, "libre")) {
        snprintf(buf, sizeof(buf), "%.4g lb = %.4g kg", val, val / 2.20462);
        label = "Ağırlık";
    } else if (!strcmp(unit, "c") || !strcmp(unit, "celsius")) {
        snprintf(buf, sizeof(buf), "%.4g C = %.4g F (%.4g K)", val, (val * 9.0 / 5.0) + 32.0, val + 273.15);
        label = "Sıcaklık";
    } else if (!strcmp(unit, "f") || !strcmp(unit, "fahrenheit")) {
        snprintf(buf, sizeof(buf), "%.4g F = %.4g C", val, (val - 32.0) * 5.0 / 9.0);
        label = "Sıcaklık";
    } else if (!strcmp(unit, "lt") || !strcmp(unit, "l") || !strcmp(unit, "litre")) {
        snprintf(buf, sizeof(buf), "%.4g L = %.4g galon (ABD)", val, val / 3.78541);
        label = "Hacim";
    } else if (!strcmp(unit, "gal") || !strcmp(unit, "galon")) {
        snprintf(buf, sizeof(buf), "%.4g galon (ABD) = %.4g L", val, val * 3.78541);
        label = "Hacim";
    }
    if (!label) return false;

    out->found = true;
    out->source = OGUZ_AI_SRC_UNIT;
    out->intent = OGUZ_AI_INTENT_UNIT;
    out->score = 90;
    out->confidence = 95;
    out->needs_web = false;
    snprintf(out->title, sizeof(out->title), "%s", label);
    snprintf(out->answer, sizeof(out->answer), "%s", buf);
    return true;
}

static uint16_t score_entry(const char *q_folded,
                            const char *title_folded,
                            const char *keys_folded,
                            const char *ans_folded) {
    uint16_t score = 0;
    const char *p = q_folded;
    while (*p) {
        while (*p && !is_word_char(*p)) ++p;
        if (!*p) break;
        char tok[32];
        size_t len = 0;
        while (*p && is_word_char(*p)) {
            if (len + 1u < sizeof(tok)) tok[len++] = *p;
            ++p;
        }
        tok[len] = '\0';
        if (len < 2u || is_stopword(tok)) continue;
        if (strstr(title_folded, tok)) score = (uint16_t)(score + 5u);
        if (strstr(keys_folded, tok))  score = (uint16_t)(score + 4u);
        if (strstr(ans_folded, tok))   score = (uint16_t)(score + 1u);
    }
    return score;
}

static void copy_trim(char *dst, size_t cap, const char *src, size_t len) {
    if (!dst || cap == 0) return;
    while (len > 0 && (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n')) {
        ++src;
        --len;
    }
    while (len > 0 && (src[len - 1u] == ' ' || src[len - 1u] == '\t' ||
                       src[len - 1u] == '\r' || src[len - 1u] == '\n')) {
        --len;
    }
    if (len >= cap) len = cap - 1u;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void search_builtin(const char *q_folded, oguz_ai_intent_t intent, oguz_ai_result_t *out) {
    char f_title[OGUZ_AI_MAX_TITLE_BYTES];
    char f_keys[160];
    char f_ans[OGUZ_AI_MAX_ANSWER_BYTES];
    for (size_t i = 0; i < BUILTIN_KB_COUNT; ++i) {
        fold_string(BUILTIN_KB[i].title, f_title, sizeof(f_title));
        fold_string(BUILTIN_KB[i].keys, f_keys, sizeof(f_keys));
        fold_string(BUILTIN_KB[i].answer, f_ans, sizeof(f_ans));
        uint16_t sc = score_entry(q_folded, f_title, f_keys, f_ans);
        if (sc > 0 && BUILTIN_KB[i].intent == intent) {
            sc = (uint16_t)(sc + BUILTIN_KB[i].priority);
        }
        if (sc > out->score) {
            out->score = sc;
            out->found = true;
            out->source = (BUILTIN_KB[i].intent == intent && intent != OGUZ_AI_INTENT_GENERAL)
                              ? OGUZ_AI_SRC_MATRIX
                              : OGUZ_AI_SRC_KB;
            out->intent = BUILTIN_KB[i].intent;
            copy_trim(out->title, sizeof(out->title), BUILTIN_KB[i].title, strlen(BUILTIN_KB[i].title));
            copy_trim(out->answer, sizeof(out->answer), BUILTIN_KB[i].answer, strlen(BUILTIN_KB[i].answer));
        }
    }
}

static void search_file(const char *kb_path, const char *q_folded, oguz_ai_result_t *out) {
    if (!kb_path || !kb_path[0]) return;
    FILE *f = fopen(kb_path, "rb");
    if (!f) return;

    /* Single small stack buffer (avoids ~1.8 KiB stack spike on 12 KiB UI task). */
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r' || line[0] == '\0') continue;
        char *sep1 = strchr(line, '|');
        if (!sep1) continue;
        char *sep2 = strchr(sep1 + 1, '|');
        if (!sep2) continue;
        *sep1 = '\0';
        *sep2 = '\0';
        char *t_raw = line;
        char *k_raw = sep1 + 1;
        char *a_raw = sep2 + 1;

        char f_tmp[OGUZ_AI_MAX_ANSWER_BYTES];
        uint16_t sc = 0;
        fold_string(t_raw, f_tmp, sizeof(f_tmp));
        sc = (uint16_t)(sc + score_entry(q_folded, f_tmp, "", ""));
        fold_string(k_raw, f_tmp, sizeof(f_tmp));
        sc = (uint16_t)(sc + score_entry(q_folded, "", f_tmp, ""));
        fold_string(a_raw, f_tmp, sizeof(f_tmp));
        sc = (uint16_t)(sc + score_entry(q_folded, "", "", f_tmp));

        if (sc > out->score) {
            out->score = sc;
            out->found = true;
            out->source = OGUZ_AI_SRC_SD;
            copy_trim(out->title, sizeof(out->title), t_raw, strlen(t_raw));
            copy_trim(out->answer, sizeof(out->answer), a_raw, strlen(a_raw));
        }
    }
    fclose(f);
}

bool oguz_ai_query_file(const char *kb_path, const char *question, oguz_ai_result_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!question || !question[0]) return false;
    char q_folded[256];
    fold_string(question, q_folded, sizeof(q_folded));
    search_file(kb_path, q_folded, out);
    return out->found;
}

bool oguz_ai_query(const char *kb_path, const char *question, oguz_ai_result_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!question || !question[0]) return false;

    /* 1. Doğrudan hesap ifadesi (en hızlı, tam sonuç). */
    if (try_math_eval(question, out)) return true;

    char q_folded[256];
    fold_string(question, q_folded, sizeof(q_folded));

    /* 2. Doğrudan birim dönüştürücü. */
    if (try_unit_convert(q_folded, out)) return true;

    /* 3. Gömülü mantık matrisi -> niyet sınıflandırması. */
    bool web_hint = false;
    const oguz_ai_intent_t intent = eval_logic_matrix(q_folded, &web_hint);
    out->intent = intent;

    /* 4. Flash rodata bilgi bankası + opsiyonel SD dosyası. */
    search_builtin(q_folded, intent, out);
    search_file(kb_path, q_folded, out);

    if (out->found) {
        uint16_t conf = (uint16_t)(out->score * 10u);
        if (conf > 95u) conf = 95u;
        out->confidence = (uint8_t)conf;
        out->needs_web = (out->score < OGUZ_AI_WEB_THRESHOLD) || (web_hint && out->score < 10u);
    } else {
        out->confidence = 0;
        out->needs_web = true;
    }
    return out->found;
}

const char *oguz_ai_source_label(oguz_ai_source_t src) {
    switch (src) {
        case OGUZ_AI_SRC_MATH:   return "HESAP";
        case OGUZ_AI_SRC_UNIT:   return "BİRİM";
        case OGUZ_AI_SRC_MATRIX: return "MATRİS";
        case OGUZ_AI_SRC_KB:     return "YEREL";
        case OGUZ_AI_SRC_SD:     return "SD";
        case OGUZ_AI_SRC_WEB:    return "WEB";
        default:                 return "HAZIR";
    }
}

static bool is_unreserved_url(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~';
}

bool oguz_ai_build_wiki_url(const char *question, char *out_url, size_t cap) {
    if (!question || !out_url || cap < 80) return false;
    while (*question == ' ') ++question;
    size_t qlen = strlen(question);
    while (qlen > 0 && (question[qlen - 1u] == ' ' || question[qlen - 1u] == '?')) --qlen;
    if (qlen == 0) return false;

    const char *prefix = "https://tr.wikipedia.org/w/api.php?action=query&generator=search&gsrlimit=1&prop=extracts&exintro=1&explaintext=1&format=json&gsrsearch=";
    size_t pos = strlen(prefix);
    if (pos + 4 >= cap) return false;
    memcpy(out_url, prefix, pos);

    static const char HEX[] = "0123456789ABCDEF";
    for (size_t i = 0; i < qlen; ++i) {
        const unsigned char c = (unsigned char)question[i];
        if (c == ' ') {
            if (pos + 1 >= cap) break;
            out_url[pos++] = '_';
        } else if (is_unreserved_url(c)) {
            if (pos + 1 >= cap) break;
            out_url[pos++] = (char)c;
        } else {
            if (pos + 3 >= cap) break;
            out_url[pos++] = '%';
            out_url[pos++] = HEX[(c >> 4) & 0xFu];
            out_url[pos++] = HEX[c & 0xFu];
        }
    }
    out_url[pos] = '\0';
    return pos > strlen(prefix);
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return (int)(c - '0');
    if (c >= 'a' && c <= 'f') return (int)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (int)(c - 'A' + 10);
    return -1;
}

static size_t encode_utf8_cp(uint32_t cp, char *dst, size_t rem) {
    if (rem == 0) return 0;
    if (cp == 0 || cp == 0xFEFFu) return 0;
    /* Kontrol karakterlerini boşluğa çevir */
    if (cp < 0x20u || cp == 0x7Fu) {
        if (cp == '\n' || cp == '\r' || cp == '\t') {
            dst[0] = ' ';
            return 1;
        }
        return 0;
    }
    /* Sık rastlanan tipografik karakterleri Cardputer fontuyla uyumlu ASCII karşılıklarına eşle */
    if (cp == 0x2013u || cp == 0x2014u || cp == 0x2212u) { dst[0] = '-'; return 1; }
    if (cp == 0x2018u || cp == 0x2019u) { dst[0] = '\''; return 1; }
    if (cp == 0x201Cu || cp == 0x201Du) { dst[0] = '"'; return 1; }
    if (cp == 0x2026u) {
        if (rem >= 3u) { dst[0] = '.'; dst[1] = '.'; dst[2] = '.'; return 3; }
        dst[0] = '.'; return 1;
    }
    if (cp == 0x00A0u) { dst[0] = ' '; return 1; } /* NBSP */

    if (cp < 0x80u) {
        dst[0] = (char)cp;
        return 1;
    }
    /* Türkçe ve temel Latin-1 / Latin-Ext-A aralığı (oguz_font_tr_10 tam destek) */
    const bool is_tr_or_latin =
        (cp == 0x00C7u || cp == 0x00E7u || /* Ç ç */
         cp == 0x00D6u || cp == 0x00F6u || /* Ö ö */
         cp == 0x00DCu || cp == 0x00FCu || /* Ü ü */
         cp == 0x011Eu || cp == 0x011Fu || /* Ğ ğ */
         cp == 0x0130u || cp == 0x0131u || /* İ ı */
         cp == 0x015Eu || cp == 0x015Fu || /* Ş ş */
         cp == 0x00B0u || cp == 0x00D7u || /* ° × */
         (cp >= 0x00C0u && cp <= 0x00FFu) ||
         (cp >= 0x0100u && cp <= 0x017Fu));

    if (!is_tr_or_latin) {
        /* Desteklenmeyen yüksek Unicode gliflerini (ör. CJK, emoji, birleşik işaret) atla */
        if (cp >= 0x0300u && cp <= 0x036Fu) return 0; /* combining marks */
        return 0;
    }
    if (cp < 0x800u && rem >= 2u) {
        dst[0] = (char)(0xC0u | (cp >> 6));
        dst[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2;
    }
    if (cp < 0x10000u && rem >= 3u) {
        dst[0] = (char)(0xE0u | (cp >> 12));
        dst[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        dst[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3;
    }
    return 0;
}

static bool parse_u16_hex(const char *p, const char *end, uint16_t *out) {
    if (p + 4 > end) return false;
    uint16_t v = 0;
    for (int i = 0; i < 4; ++i) {
        const int d = hex_val(p[i]);
        if (d < 0) return false;
        v = (uint16_t)((v << 4) | (uint16_t)d);
    }
    *out = v;
    return true;
}

size_t oguz_ai_sanitize_utf8(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return 0;
    dst[0] = '\0';
    if (!src) return 0;

    size_t n = 0;
    bool prev_space = true;
    const unsigned char *p = (const unsigned char *)src;
    while (*p && n + 1u < cap) {
        uint32_t cp = 0;
        if (p[0] < 0x80u) {
            cp = p[0];
            ++p;
        } else if ((p[0] & 0xE0u) == 0xC0u && p[1] && (p[1] & 0xC0u) == 0x80u) {
            cp = ((uint32_t)(p[0] & 0x1Fu) << 6) | (uint32_t)(p[1] & 0x3Fu);
            if (cp < 0x80u) cp = 0; /* overlong */
            p += 2;
        } else if ((p[0] & 0xF0u) == 0xE0u && p[1] && p[2] &&
                   (p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u) {
            cp = ((uint32_t)(p[0] & 0x0Fu) << 12) |
                 ((uint32_t)(p[1] & 0x3Fu) << 6) |
                 (uint32_t)(p[2] & 0x3Fu);
            if (cp < 0x800u) cp = 0;
            p += 3;
        } else if ((p[0] & 0xF8u) == 0xF0u && p[1] && p[2] && p[3] &&
                   (p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u && (p[3] & 0xC0u) == 0x80u) {
            p += 4;
            continue; /* 4-byte emoji/sembolleri atla */
        } else {
            ++p; /* bozuk / yarım kalmış UTF-8 baytını güvenle atla */
            continue;
        }

        if (cp == 0) continue;
        char tmp[4];
        const size_t w = encode_utf8_cp(cp, tmp, cap - 1u - n);
        if (w == 0) continue;
        if (w == 1u && tmp[0] == ' ') {
            if (prev_space) continue;
            prev_space = true;
        } else {
            prev_space = false;
        }
        memcpy(dst + n, tmp, w);
        n += w;
    }
    while (n > 0 && dst[n - 1u] == ' ') --n;
    dst[n] = '\0';
    return n;
}

size_t oguz_ai_strip_chunked(const char *src, size_t len, char *dst, size_t cap) {
    if (!dst || cap == 0) return 0;
    dst[0] = '\0';
    if (!src || len == 0) return 0;

    /* Başlangıç boşluklarını atla; normal JSON ise doğrudan kopyala */
    size_t i = 0;
    while (i < len && (src[i] == ' ' || src[i] == '\t' || src[i] == '\r' || src[i] == '\n')) ++i;
    if (i < len && (src[i] == '{' || src[i] == '[')) {
        const size_t copy = (len - i) < (cap - 1u) ? (len - i) : (cap - 1u);
        memcpy(dst, src + i, copy);
        dst[copy] = '\0';
        return copy;
    }

    size_t out = 0;
    bool decoded_any = false;
    while (i < len && out + 1u < cap) {
        /* Hex chunk boyut satırını oku (isteğe bağlı ;ext ile) */
        size_t j = i;
        uint32_t chunk_sz = 0;
        size_t hex_digits = 0;
        while (j < len) {
            const int d = hex_val(src[j]);
            if (d < 0) break;
            if (hex_digits < 8u) chunk_sz = (chunk_sz << 4) | (uint32_t)d;
            ++hex_digits;
            ++j;
        }
        if (hex_digits == 0) break;
        while (j < len && src[j] != '\r' && src[j] != '\n') ++j; /* ;chunk-ext atla */
        if (j < len && src[j] == '\r') ++j;
        if (j < len && src[j] == '\n') ++j;
        else break;

        decoded_any = true;
        if (chunk_sz == 0) break; /* son chunk */
        const size_t avail = len - j;
        const size_t take = (chunk_sz < avail) ? (size_t)chunk_sz : avail;
        const size_t fit = (take < cap - 1u - out) ? take : (cap - 1u - out);
        memcpy(dst + out, src + j, fit);
        out += fit;
        i = j + take;
        if (i < len && src[i] == '\r') ++i;
        if (i < len && src[i] == '\n') ++i;
    }

    if (!decoded_any) {
        /* Chunked değilse orijinal veriyi güvenli şekilde kopyala */
        const size_t copy = len < (cap - 1u) ? len : (cap - 1u);
        memcpy(dst, src, copy);
        dst[copy] = '\0';
        return copy;
    }
    dst[out] = '\0';
    return out;
}

static bool extract_json_str(const char *json, size_t len, const char *key, char *dst, size_t cap) {
    if (!json || !key || !dst || cap == 0) return false;
    dst[0] = '\0';
    char pat[36];
    const size_t klen = strlen(key);
    if (klen + 4u >= sizeof(pat)) return false;
    int pn = snprintf(pat, sizeof(pat), "\"%s\"", key);
    if (pn <= 0 || (size_t)pn >= sizeof(pat)) return false;

    const char *p = NULL;
    const char *end = json + len;
    for (size_t i = 0; i + (size_t)pn < len; ++i) {
        if (memcmp(json + i, pat, (size_t)pn) == 0) {
            const char *q = json + i + (size_t)pn;
            while (q < end && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) ++q;
            if (q >= end || *q != ':') continue;
            ++q;
            while (q < end && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) ++q;
            if (q < end && *q == '"') {
                p = q + 1;
                break;
            }
        }
    }
    if (!p) return false;

    char raw[OGUZ_AI_MAX_ANSWER_BYTES];
    const size_t rcap = sizeof(raw) < cap ? sizeof(raw) : cap;
    size_t n = 0;
    while (p < end && *p != '"' && n + 1u < rcap) {
        if (*p == '\\' && p + 1 < end) {
            ++p;
            switch (*p) {
                case 'n':  raw[n++] = ' '; ++p; break;
                case 'r':  ++p; break;
                case 't':  raw[n++] = ' '; ++p; break;
                case '"':  raw[n++] = '"'; ++p; break;
                case '\\': raw[n++] = '\\'; ++p; break;
                case '/':  raw[n++] = '/'; ++p; break;
                case 'b': case 'f': ++p; break;
                case 'u': {
                    uint16_t u1 = 0;
                    if (parse_u16_hex(p + 1, end, &u1)) {
                        p += 5;
                        uint32_t cp = u1;
                        /* UTF-16 vekil çifti (surrogate pair) atla */
                        if (u1 >= 0xD800u && u1 <= 0xDBFFu) {
                            uint16_t u2 = 0;
                            if (p + 6 <= end && p[0] == '\\' && p[1] == 'u' &&
                                parse_u16_hex(p + 2, end, &u2) && u2 >= 0xDC00u && u2 <= 0xDFFFu) {
                                p += 6;
                            }
                            cp = 0;
                        } else if (u1 >= 0xDC00u && u1 <= 0xDFFFu) {
                            cp = 0;
                        }
                        if (cp) {
                            n += encode_utf8_cp(cp, raw + n, rcap - 1u - n);
                        }
                    } else {
                        ++p;
                    }
                    break;
                }
                default:
                    ++p;
                    break;
            }
        } else {
            raw[n++] = *p++;
        }
    }
    raw[n] = '\0';
    return oguz_ai_sanitize_utf8(raw, dst, cap) > 0;
}

bool oguz_ai_parse_wiki_json(const char *json, size_t len, oguz_ai_result_t *out) {
    if (!json || !len || !out) return false;
    memset(out, 0, sizeof(*out));
    if (!extract_json_str(json, len, "extract", out->answer, sizeof(out->answer))) return false;
    (void)extract_json_str(json, len, "title", out->title, sizeof(out->title));
    if (!out->title[0]) snprintf(out->title, sizeof(out->title), "Wikipedia");
    out->source = OGUZ_AI_SRC_WEB;
    out->intent = OGUZ_AI_INTENT_WEB;
    out->confidence = 80;
    out->score = 80;
    out->found = true;
    out->needs_web = false;
    return true;
}

/* --- rc50: ai.json tabanlı çevrimiçi AI (uç nokta/model/anahtar gömülmez) --- */
static bool ai_extract_cfg_field(const char *line, const char *key, char *dst, size_t cap) {
    char pat[20];
    const int pn = snprintf(pat, sizeof(pat), "\"%s\"", key);
    if (pn <= 0 || (size_t)pn >= sizeof(pat)) return false;
    const char *p = strstr(line, pat);
    if (!p) return false;
    p += (size_t)pn;
    while (*p == ' ' || *p == '\t' || *p == ':') ++p;
    if (*p != '"') return false;
    ++p;
    size_t n = 0;
    while (*p && *p != '"' && n + 1u < cap) {
        if (*p == '\\' && p[1]) ++p;
        dst[n++] = *p++;
    }
    dst[n] = '\0';
    return n > 0;
}

bool oguz_ai_load_cloud_config(const char *path, oguz_ai_cloud_cfg_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!path || !path[0]) path = OGUZ_AI_CLOUD_JSON_PATH;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char line[512];
    bool have_endpoint = false;
    bool have_model = false;
    while (fgets(line, sizeof(line), f) != NULL) {
        if (ai_extract_cfg_field(line, "endpoint", out->endpoint, sizeof(out->endpoint))) {
            have_endpoint = true;
        }
        if (ai_extract_cfg_field(line, "model", out->model, sizeof(out->model))) {
            have_model = true;
        }
        (void)ai_extract_cfg_field(line, "api_key", out->api_key, sizeof(out->api_key));
    }
    fclose(f);
    return have_endpoint && have_model &&
           strncmp(out->endpoint, "https://", 8) == 0;
}

static bool ai_append_json_escaped(char *out, size_t cap, size_t *pos, const char *src) {
    for (const unsigned char *p = (const unsigned char *)src; *p; ++p) {
        char esc[2] = {0, 0};
        const char *rep = NULL;
        char one[2];
        switch (*p) {
            case '"': rep = "\\\""; break;
            case '\\': rep = "\\\\"; break;
            case '\n': rep = "\\n"; break;
            case '\r': rep = "\\r"; break;
            case '\t': rep = "\\t"; break;
            default:
                if (*p < 0x20u) {
                    esc[0] = '?';
                    rep = esc;
                } else {
                    one[0] = (char)*p;
                    one[1] = '\0';
                    rep = one;
                }
                break;
        }
        const size_t rlen = strlen(rep);
        if (*pos + rlen + 1u > cap) return false;
        memcpy(out + *pos, rep, rlen);
        *pos += rlen;
    }
    out[*pos] = '\0';
    return true;
}

static bool ai_append_literal(char *out, size_t cap, size_t *pos, const char *lit) {
    const size_t llen = strlen(lit);
    if (*pos + llen + 1u > cap) return false;
    memcpy(out + *pos, lit, llen);
    *pos += llen;
    out[*pos] = '\0';
    return true;
}

bool oguz_ai_build_chat_request(const oguz_ai_cloud_cfg_t *cfg, const char *question,
                                char *out, size_t cap, size_t *out_len) {
    if (!cfg || !question || !out || cap < 64u) return false;
    if (strncmp(cfg->endpoint, "https://", 8) != 0 || !cfg->model[0]) return false;
    size_t pos = 0;
    out[0] = '\0';
    const char *head = "{\"model\":\"";
    if (!ai_append_literal(out, cap, &pos, head)) return false;
    if (!ai_append_json_escaped(out, cap, &pos, cfg->model)) return false;
    const char *mid = "\",\"messages\":[{\"role\":\"system\",\"content\":\""
                      "Sen OguzDows Cep asistanisin. Kisa, dogal ve yardimci Turkce yanit ver.\"},"
                      "{\"role\":\"user\",\"content\":\"";
    if (!ai_append_literal(out, cap, &pos, mid)) return false;
    if (!ai_append_json_escaped(out, cap, &pos, question)) return false;
    const char *tail = "\"}],\"max_tokens\":256,\"temperature\":0.4}";
    if (!ai_append_literal(out, cap, &pos, tail)) return false;
    if (out_len) *out_len = pos;
    return true;
}

bool oguz_ai_parse_chat_json(const char *json, size_t len, oguz_ai_result_t *out) {
    if (!json || !len || !out) return false;
    memset(out, 0, sizeof(*out));
    size_t body_len = len;
    if (body_len >= sizeof(out->answer)) body_len = sizeof(out->answer) - 1u;
    /* extract_json_str içerik alanını ilk "content"ten okur; yanıt gövdesi
     * extract_json_str'in kendi sınırlarıyla işlenir. */
    (void)body_len;
    if (!extract_json_str(json, len, "content", out->answer, sizeof(out->answer))) return false;
    if (!out->answer[0]) return false;
    (void)extract_json_str(json, len, "title", out->title, sizeof(out->title));
    if (!out->title[0]) snprintf(out->title, sizeof(out->title), "Çevrimiçi AI");
    out->source = OGUZ_AI_SRC_WEB;
    out->intent = OGUZ_AI_INTENT_WEB;
    out->confidence = 85;
    out->score = 85;
    out->found = true;
    out->needs_web = false;
    return true;
}

/* --- rc51: bulut yapılandırma durumu + şablon ------------------------------ */
bool oguz_ai_cloud_file_exists(const char *path) {
    if (!path || !path[0]) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

bool oguz_ai_cloud_configured(const char *path, char *endpoint_host, size_t cap) {
    oguz_ai_cloud_cfg_t cfg;
    if (endpoint_host && cap > 0u) endpoint_host[0] = '\0';
    if (!oguz_ai_load_cloud_config(path, &cfg)) return false;
    if (endpoint_host && cap > 1u) {
        const char *p = cfg.endpoint;
        if (strncmp(p, "https://", 8u) == 0) p += 8;
        size_t n = 0u;
        while (p[n] && p[n] != '/' && n + 1u < cap) { endpoint_host[n] = p[n]; ++n; }
        endpoint_host[n] = '\0';
    }
    return true;
}

bool oguz_ai_write_cloud_template(const char *path) {
    if (!path || !path[0]) return false;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fputs("{\n"
          "  \"endpoint\": \"\",\n"
          "  \"model\": \"\",\n"
          "  \"api_key\": \"\",\n"
          "  \"not\": \"endpoint/model/api_key alanlarini doldurun\"\n"
          "}\n", f);
    return fclose(f) == 0;
}

/* rc55: ceviri/hava saf yardimcilari -------------------------------------- */

void oguz_ai_url_encode(char *out, size_t cap, const char *in) {
    static const char HEX[] = "0123456789ABCDEF";
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!in) return;
    size_t o = 0u;
    for (size_t i = 0u; in[i] != '\0' && o + 3u < cap; ++i) {
        const unsigned char c = (unsigned char)in[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out[o++] = (char)c;
        } else if (c == ' ') {
            out[o++] = '%'; out[o++] = '2'; out[o++] = '0';
        } else {
            out[o++] = '%'; out[o++] = HEX[c >> 4u]; out[o++] = HEX[c & 15u];
        }
    }
    out[o] = '\0';
}

/* JSON dizesini coz: \uXXXX (BMP) → UTF-8, basit kacislar tek karakter. */
static size_t ai_json_decode(const char *s, size_t len, char *out, size_t cap) {
    if (!out || cap == 0u) return 0u;
    size_t o = 0u;
    size_t i = 0u;
    while (i < len && o + 1u < cap) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x20u) { ++i; continue; }
        if (c == '\\' && i + 1u < len) {
            const char n = s[i + 1u];
            if (n == 'u' && i + 5u < len) {
                unsigned cp = 0u;
                bool ok = true;
                for (int k = 0; k < 4; ++k) {
                    const char h = s[i + 2u + (size_t)k];
                    cp <<= 4u;
                    if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                    else { ok = false; break; }
                }
                if (ok) {
                    if (cp >= 0x80u && cp < 0x800u && o + 2u < cap) {
                        out[o++] = (char)(0xC0u | (cp >> 6u));
                        out[o++] = (char)(0x80u | (cp & 0x3Fu));
                    } else if (cp >= 0x800u && cp < 0x10000u && o + 3u < cap) {
                        out[o++] = (char)(0xE0u | (cp >> 12u));
                        out[o++] = (char)(0x80u | ((cp >> 6u) & 0x3Fu));
                        out[o++] = (char)(0x80u | (cp & 0x3Fu));
                    } else if (cp >= 0x20u && cp < 0x80u && o + 1u < cap) {
                        out[o++] = (char)cp;
                    }
                    i += 6u;
                    continue;
                }
            }
            if (n == 'n') out[o++] = '\n';
            else if (n == 't') out[o++] = ' ';
            else if (n == 'r') out[o++] = ' ';
            else out[o++] = n;
            i += 2u;
            continue;
        }
        out[o++] = (char)c;
        ++i;
    }
    out[o] = '\0';
    return o;
}

/* Acilstan sonraki dizenin [start,end) sinirlarini bul (kacis duyarli). */
static bool ai_json_string_bounds(const char *json, size_t len, size_t from,
                                  size_t *start, size_t *end) {
    size_t i = from;
    while (i < len && json[i] != '"') ++i;
    if (i >= len) return false;
    ++i;
    *start = i;
    while (i < len) {
        if (json[i] == '\\' && i + 1u < len) { i += 2u; continue; }
        if (json[i] == '"') { *end = i; return true; }
        ++i;
    }
    return false;
}

bool oguz_ai_parse_gtx(const char *json, size_t len, char *out, size_t cap) {
    if (!json || !out || cap == 0u) return false;
    out[0] = '\0';
    /* rc56: gtx yaniti [[[parca, kaynak, ...],[parca2, ...]], null, "tr"].
     * Her segment dizisinin ILK dizesi ceviri parcasidir; oncesindeki ilk
     * anlamli karakter '[' olur. Kaynak dizeler ',' sonrasi gelir ve
     * atlanir. Eski kod yalniz ilk parcayi aliyordu (uzun metin kesiliyordu). */
    size_t appended = 0u;
    size_t pos = 0u;
    bool any_piece = false;
    while (pos < len) {
        size_t st = 0u, en = 0u;
        if (!ai_json_string_bounds(json, len, pos, &st, &en)) break;
        long back = (long)st - 2;
        while (back >= 0 && (json[back] == ' ' || json[back] == '\t')) --back;
        const bool is_piece = back >= 0 && json[back] == '[';
        if (is_piece && en > st) {
            const size_t got = ai_json_decode(json + st, en - st, out + appended, cap - appended);
            if (got > 0u) { appended += got; any_piece = true; }
        }
        pos = en + 1u;
    }
    if (any_piece && appended > 0u) { if (appended < cap) out[appended] = '\0'; return true; }
    /* Yedek: ilk anlamli dizeyi (eski davranis) al. */
    pos = 0u;
    while (pos < len) {
        size_t st = 0u, en = 0u;
        if (!ai_json_string_bounds(json, len, pos, &st, &en)) break;
        if (en > st) {
            const size_t got = ai_json_decode(json + st, en - st, out, cap);
            if (got >= 2u) return out[0] != '\0';
        }
        pos = en + 1u;
    }
    return false;
}

bool oguz_ai_parse_mymemory(const char *json, size_t len, char *out, size_t cap) {
    if (!json || !out || cap == 0u) return false;
    out[0] = '\0';
    const char *key = "\"translatedText\"";
    const size_t klen = 16u;
    for (size_t i = 0u; i + klen <= len; ++i) {
        if (memcmp(json + i, key, klen) == 0) {
            size_t st = 0u, en = 0u;
            if (ai_json_string_bounds(json, len, i + klen, &st, &en) && en > st) {
                (void)ai_json_decode(json + st, en - st, out, cap);
                return out[0] != '\0';
            }
            return false;
        }
    }
    return false;
}


/* rc63: TDK sozluk (sozluk.gov.tr/gts) -> ilk ucu kadar "anlam" alani,
 * numarali liste olarak. "anlam_id"/"anlam_html" alanlari anahtar
 * esi olmadan atlanir; ornek cumleler ayristirilip listeye alinmaz. */
bool oguz_ai_parse_tdk(const char *json, size_t len, char *out, size_t cap) {
    if (!json || !out || cap == 0u) return false;
    out[0] = '\0';
    static const char key[] = "\"anlam\":\"";
    const size_t klen = sizeof(key) - 1u;
    size_t o = 0u;
    int count = 0;
    for (size_t i = 0u; i + klen <= len && count < 3; ++i) {
        if (memcmp(json + i, key, klen) != 0) continue;
        size_t st = 0u, en = 0u;
        if (!ai_json_string_bounds(json, len, i + klen - 1u, &st, &en) || en <= st) continue;
        char meaning[256];
        (void)ai_json_decode(json + st, en - st, meaning, sizeof(meaning));
        if (meaning[0] && o + 1u < cap) {
            const int n = snprintf(out + o, cap - o, "%s%d) %s",
                                   count ? "\n" : "", count + 1, meaning);
            if (n < 0) break;
            if ((size_t)n >= cap - o) { o = cap - 1u; break; }
            o += (size_t)n;
            ++count;
        }
        i = en;
    }
    out[o < cap ? o : cap - 1u] = '\0';
    return count > 0;
}

bool oguz_ai_parse_wttr(const char *body, size_t len, char *out, size_t cap) {
    if (!body || !out || cap == 0u) return false;
    /* rc56: "Kosul,+18°C,%65,12km/sa" -> "Kosul · 18C · Nem %65 · Ruzgar 12km/sa".
     * Virgulle ayrilmis alan yoksa ilk satir oldugu gibi (</s> kirpilir).
     * Unicode oklar (↙ gibi 3 baytliklar) fontta olmadigi icin atlanir. */
    size_t line_len = 0u;
    while (line_len < len && body[line_len] != '\n' && body[line_len] != '\r' && body[line_len] != '<') ++line_len;
    while (line_len > 0u && (body[line_len - 1u] == ' ' || body[line_len - 1u] == '\t')) --line_len;
    if (line_len < 2u) { out[0] = '\0'; return false; }
    unsigned commas = 0u;
    for (size_t i = 0u; i < line_len; ++i) if (body[i] == ',') ++commas;
    size_t o = 0u;
    const char *sep = (commas >= 3u) ? " · " : NULL;
    const char *labels[4] = {"", "", "Nem ", "Ruzgar "};
    unsigned field = 0u;
    for (size_t i = 0u; i < line_len && o + 1u < cap; ++i) {
        const unsigned char c = (unsigned char)body[i];
        if (c == ',') {
            ++field;
            if (sep && o + 4u < cap) { memcpy(out + o, sep, 4u); o += 4u; }
            const char *lab = (field < 4u) ? labels[field] : "";
            while (*lab && o + 1u < cap) out[o++] = *lab++;
            continue;
        }
        if (c >= 0x80u) {
            /* 2 baytlik UTF-8 (örn. °, ş) korunur; 3+ baytlik oklar atlanir */
            if ((c & 0xE0u) == 0xC0u && i + 1u < line_len && o + 2u < cap) {
                out[o++] = (char)c; out[o++] = body[i + 1u]; ++i; continue;
            }
            continue;
        }
        out[o++] = (char)c;
    }
    while (o > 0u && out[o - 1u] == ' ') --o;
    out[o] = '\0';
    return o >= 2u;
}

/* rc56: çevrimdışı çekirdek sözlük (TR <-> EN). Ağ/TLS tamamen düşse bile
 * çeviri ekranı boş kalmaz; bilinen kelimeler çevrilir, geri kalanı aynen
 * bırakılır. Kelime biçimi: küçük harf, Türkçe karakterler UTF-8. */
typedef struct { const char *tr; const char *en; } oguz_offline_word_t;
static const oguz_offline_word_t OFFLINE_WORDS[] = {
    {"merhaba", "hello"}, {"günaydın", "good morning"}, {"iyi", "good"},
    {"kötü", "bad"}, {"teşekkür", "thank"}, {"evet", "yes"}, {"hayır", "no"},
    {"dünya", "world"}, {"güneş", "sun"}, {"ay", "moon"}, {"yıldız", "star"},
    {"gökyüzü", "sky"}, {"bulut", "cloud"}, {"yağmur", "rain"}, {"kar", "snow"},
    {"rüzgar", "wind"}, {"hava", "weather"}, {"deniz", "sea"}, {"dağ", "mountain"},
    {"orman", "forest"}, {"ağaç", "tree"}, {"çiçek", "flower"}, {"toprak", "earth"},
    {"ateş", "fire"}, {"su", "water"}, {"ev", "house"}, {"şehir", "city"},
    {"köy", "village"}, {"ülke", "country"}, {"yol", "road"}, {"araba", "car"},
    {"uçak", "plane"}, {"tren", "train"}, {"gemi", "ship"}, {"kitap", "book"},
    {"okul", "school"}, {"öğretmen", "teacher"}, {"öğrenci", "student"},
    {"arkadaş", "friend"}, {"dost", "friend"}, {"aile", "family"}, {"çocuk", "child"},
    {"insan", "person"}, {"kişi", "person"}, {"adam", "man"}, {"kadın", "woman"},
    {"gün", "day"}, {"gece", "night"}, {"sabah", "morning"}, {"akşam", "evening"},
    {"bugün", "today"}, {"yarın", "tomorrow"}, {"dün", "yesterday"}, {"zaman", "time"},
    {"yıl", "year"}, {"saat", "clock"}, {"para", "money"}, {"fiyat", "price"},
    {"iş", "work"}, {"yemek", "food"}, {"ekmek", "bread"}, {"süt", "milk"},
    {"çay", "tea"}, {"kahve", "coffee"}, {"şeker", "sugar"}, {"tuz", "salt"},
    {"hayvan", "animal"}, {"köpek", "dog"}, {"kedi", "cat"}, {"kuş", "bird"},
    {"balık", "fish"}, {"sıcak", "hot"}, {"soğuk", "cold"}, {"büyük", "big"},
    {"küçük", "small"}, {"yeni", "new"}, {"eski", "old"}, {"hızlı", "fast"},
    {"yavaş", "slow"}, {"güçlü", "strong"}, {"zayıf", "weak"}, {"güzel", "beautiful"},
    {"mutlu", "happy"}, {"üzgün", "sad"}, {"hasta", "sick"}, {"sağlıklı", "healthy"},
    {"aç", "hungry"}, {"susuz", "thirsty"}, {"sevgi", "love"}, {"aşk", "love"},
    {"şans", "luck"}, {"barış", "peace"}, {"savaş", "war"}, {"özgürlük", "freedom"},
    {"bilgi", "knowledge"}, {"sorun", "problem"}, {"yardım", "help"},
    {"tehlike", "danger"}, {"güven", "trust"}, {"umut", "hope"},
    {"şimdi", "now"}, {"sonra", "later"}, {"önce", "before"},
    {"nerede", "where"}, {"nasıl", "how"}, {"neden", "why"}, {"kim", "who"},
    {"ne", "what"}, {"kaç", "how much"}, {"her", "every"}, {"bir", "one"},
    {"ve", "and"}, {"veya", "or"}, {"ama", "but"}, {"çok", "very"},
    {"ben", "I"}, {"sen", "you"}, {"biz", "we"}, {"siz", "you"},
};

/* Kelimeyi karşılaştırma için katlar: ASCII küçük harf + İ->i, I->ı ve
 * çok baytlı Türkçe harflerin ikinci baytını korur, nokta birleştirici
 * işaretleri (U+0300..U+036F, C3 80..BF bölgesi) atar. */
static size_t ai_fold_word(const char *in, size_t len, char *out, size_t cap) {
    size_t o = 0u;
    for (size_t i = 0u; i < len && o + 1u < cap;) {
        const unsigned char c = (unsigned char)in[i];
        if (c >= 0x80u && i + 1u < len) {
            const unsigned char n = (unsigned char)in[i + 1u];
            if (c == 0xC4u && n == 0xB0u) { out[o++] = 'i'; i += 2u; continue; }        /* İ -> i */
            if (c == 0xC5u && n == 0x9Eu) { out[o++] = (char)0xC5u; out[o++] = (char)0x9Fu; i += 2u; continue; } /* Ş -> ş */
            if (c == 0xC4u && n == 0x9Eu) { out[o++] = (char)0xC4u; out[o++] = (char)0x9Fu; i += 2u; continue; } /* Ğ -> ğ */
            if (c == 0xC3u && n == 0x87u) { out[o++] = (char)0xC3u; out[o++] = (char)0xA7u; i += 2u; continue; } /* Ç -> ç */
            if (c == 0xC3u && n == 0x96u) { out[o++] = (char)0xC3u; out[o++] = (char)0xB6u; i += 2u; continue; } /* Ö -> ö */
            if (c == 0xC3u && n == 0x9Cu) { out[o++] = (char)0xC3u; out[o++] = (char)0xBCu; i += 2u; continue; } /* Ü -> ü */
            if (c == 0xCCu && n >= 0x80u && n <= 0xBFu) { i += 2u; continue; }          /* birleştirici */
            if (o + 2u < cap) { out[o++] = in[i]; out[o++] = in[i + 1u]; }
            i += 2u; continue;
        }
        if (c >= 0x80u) { ++i; continue; }
        char l = (char)c;
        if (l >= 'A' && l <= 'Z') l = (char)(l - 'A' + 'a');
        out[o++] = l;
        ++i;
    }
    if (o < cap) out[o] = '\0';
    return o;
}

/* i <-> ı varyantını dener (ASCII klavyeden yazılan Türkçe): ilk eşleşeni döner. */
static const char *ai_dict_lookup(const char *folded, bool en_to_tr) {
    for (size_t k = 0u; k < sizeof(OFFLINE_WORDS) / sizeof(OFFLINE_WORDS[0]); ++k) {
        const char *key = en_to_tr ? OFFLINE_WORDS[k].en : OFFLINE_WORDS[k].tr;
        if (strcmp(folded, key) == 0) return en_to_tr ? OFFLINE_WORDS[k].tr : OFFLINE_WORDS[k].en;
    }
    /* i -> ı (çok baytlı) varyantı */
    char variant[40];
    size_t o = 0u;
    for (size_t i = 0u; folded[i] && o + 2u < sizeof(variant); ++i) {
        if (folded[i] == 'i') { variant[o++] = (char)0xC4u; variant[o++] = (char)0xB1u; }
        else variant[o++] = folded[i];
    }
    variant[o] = '\0';
    for (size_t k = 0u; k < sizeof(OFFLINE_WORDS) / sizeof(OFFLINE_WORDS[0]); ++k) {
        const char *key = en_to_tr ? OFFLINE_WORDS[k].en : OFFLINE_WORDS[k].tr;
        if (strcmp(variant, key) == 0) return en_to_tr ? OFFLINE_WORDS[k].tr : OFFLINE_WORDS[k].en;
    }
    /* ucuncu gecis: ASCII katlanmis yazim (soguk -> soguk anahtari) */
    {
        char skel[40];
        size_t so = 0u;
        for (size_t i = 0u; folded[i] && so + 1u < sizeof(skel);) {
            const unsigned char c = (unsigned char)folded[i];
            unsigned char n = 0u;
            if (c >= 0x80u && folded[i + 1u]) n = (unsigned char)folded[i + 1u];
            char mapped = 0;
            if (c == 0xC3u && (n == 0xA7u || n == 0x87u)) mapped = 'c';
            else if (c == 0xC3u && (n == 0xB6u || n == 0x96u)) mapped = 'o';
            else if (c == 0xC3u && (n == 0xBCu || n == 0x9Cu)) mapped = 'u';
            else if (c == 0xC4u && (n == 0x9Fu || n == 0x9Eu)) mapped = 'g';
            else if (c == 0xC4u && (n == 0xB1u || n == 0xB0u)) mapped = 'i';
            else if (c == 0xC5u && (n == 0x9Fu || n == 0x9Eu)) mapped = 's';
            if (mapped) { skel[so++] = mapped; i += 2u; }
            else if (c >= 0x80u) { ++i; }
            else { skel[so++] = (char)c; ++i; }
        }
        skel[so] = '\0';
        for (size_t k = 0u; k < sizeof(OFFLINE_WORDS) / sizeof(OFFLINE_WORDS[0]); ++k) {
            const char *key = en_to_tr ? OFFLINE_WORDS[k].en : OFFLINE_WORDS[k].tr;
            /* anahtarin iskeletini de katla (yalnizca ilk bayt ciftlerini) */
            char kskel[40]; size_t ko = 0u;
            for (size_t i = 0u; key[i] && ko + 1u < sizeof(kskel);) {
                const unsigned char c = (unsigned char)key[i];
                unsigned char n = 0u;
                if (c >= 0x80u && key[i + 1u]) n = (unsigned char)key[i + 1u];
                char mapped = 0;
                if (c == 0xC3u && (n == 0xA7u || n == 0x87u)) mapped = 'c';
                else if (c == 0xC3u && (n == 0xB6u || n == 0x96u)) mapped = 'o';
                else if (c == 0xC3u && (n == 0xBCu || n == 0x9Cu)) mapped = 'u';
                else if (c == 0xC4u && (n == 0x9Fu || n == 0x9Eu)) mapped = 'g';
                else if (c == 0xC4u && (n == 0xB1u || n == 0xB0u)) mapped = 'i';
                else if (c == 0xC5u && (n == 0x9Fu || n == 0x9Eu)) mapped = 's';
                if (mapped) { kskel[ko++] = mapped; i += 2u; }
                else if (c >= 0x80u) { ++i; }
                else { kskel[ko++] = (char)c; ++i; }
            }
            kskel[ko] = '\0';
            if (strcmp(skel, kskel) == 0) return en_to_tr ? OFFLINE_WORDS[k].tr : OFFLINE_WORDS[k].en;
        }
    }
    return NULL;
}

bool oguz_ai_translate_offline(const char *text, const char *src, const char *dst, char *out, size_t cap) {
    if (!text || !out || cap == 0u) return false;
    out[0] = '\0';
    const bool en_to_tr = src && dst && strcmp(src, "en") == 0 && strcmp(dst, "tr") == 0;
    size_t o = 0u;
    size_t i = 0u;
    bool any = false;
    while (text[i] != '\0' && o + 1u < cap) {
        const unsigned char c = (unsigned char)text[i];
        const bool word_start = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80u;
        if (!word_start) { out[o++] = (char)c; ++i; continue; }
        size_t j = i;
        while (text[j] != '\0') {
            const unsigned char w = (unsigned char)text[j];
            if ((w >= 'A' && w <= 'Z') || (w >= 'a' && w <= 'z') || w >= 0x80u) ++j;
            else break;
        }
        char folded[32];
        (void)ai_fold_word(text + i, j - i, folded, sizeof(folded));
        const char *repl = ai_dict_lookup(folded, en_to_tr);
        const char *emit = repl ? repl : (text + i);
        size_t emit_len = repl ? strlen(repl) : (j - i);
        if (repl) any = true;
        for (size_t t = 0u; t < emit_len && o + 1u < cap; ++t) out[o++] = emit[t];
        i = j;
    }
    out[o] = '\0';
    (void)src; (void)dst;
    return any && o > 0u;
}

/* rc57: hava durumu kosul siniflandirici + Open-Meteo ayristiricilari.
 * wttr.in bazi sehirlerde yavas/hatali donunce Open-Meteo yedegi kullanilir;
 * iki saglayicinin da metni ayni bicime cevrilir ki ekran tek yoldan cizilsin. */
static bool wx_contains(const char *hay, const char *needle) {
    return hay && needle && strstr(hay, needle) != NULL;
}

oguz_wx_kind_t oguz_ai_weather_kind(const char *text) {
    if (!text || !text[0]) return OGUZ_WX_UNKNOWN;
    char f[160];
    ai_fold_word(text, strlen(text) < sizeof(f) - 1u ? strlen(text) : sizeof(f) - 1u, f, sizeof(f));
    /* ai_fold_word yalnizca ilk kelimeyi katlar; kalan Turkce karakterler icin
     * ham metinde de ara (kucuk/büyük harf duyarli ikinci gecis asagida). */
    const char *raws[3] = {text, f, NULL};
    for (int pass = 0; pass < 2; ++pass) {
        const char *t = raws[pass];
        if (!t) break;
        if (wx_contains(t, "firtina") || wx_contains(t, "Fırtına") || wx_contains(t, "FIRTINA") ||
            wx_contains(t, "gokgurultu") || wx_contains(t, "Thunder") || wx_contains(t, "thunder") ||
            wx_contains(t, "Storm") || wx_contains(t, "storm")) return OGUZ_WX_STORM;
        if (wx_contains(t, "kar yag") || wx_contains(t, "Karlı") || wx_contains(t, "karli") ||
            wx_contains(t, "KAR") || wx_contains(t, "Kar ") || wx_contains(t, "kar ") ||
            wx_contains(t, "Snow") || wx_contains(t, "snow") ||
            wx_contains(t, "saganak kar") || wx_contains(t, "blizzard")) return OGUZ_WX_SNOW;
        if (wx_contains(t, "yagmur") || wx_contains(t, "Yağmur") || wx_contains(t, "YAGMUR") ||
            wx_contains(t, "saganak") || wx_contains(t, "Sağanak") || wx_contains(t, "drizzle") ||
            wx_contains(t, "Rain") || wx_contains(t, "rain") || wx_contains(t, "shower")) return OGUZ_WX_RAIN;
        if (wx_contains(t, "sisli") || wx_contains(t, "Sisli") || wx_contains(t, "SIS") ||
            wx_contains(t, "fog") || wx_contains(t, "Fog") || wx_contains(t, "mist") || wx_contains(t, "haze")) return OGUZ_WX_FOG;
        if (wx_contains(t, "parcali") || wx_contains(t, "Parçalı") || wx_contains(t, "PARCALI") ||
            wx_contains(t, "partly") || wx_contains(t, "Partly")) return OGUZ_WX_PARTLY;
        if (wx_contains(t, "bulut") || wx_contains(t, "Bulut") || wx_contains(t, "kapali") ||
            wx_contains(t, "Kapalı") || wx_contains(t, "cloud") || wx_contains(t, "Cloud") ||
            wx_contains(t, "overcast") || wx_contains(t, "Overcast")) return OGUZ_WX_CLOUD;
        if (wx_contains(t, "gunes") || wx_contains(t, "Güneş") || wx_contains(t, "acik") ||
            wx_contains(t, "Açık") || wx_contains(t, "sunny") || wx_contains(t, "Sunny") ||
            wx_contains(t, "clear") || wx_contains(t, "Clear")) return OGUZ_WX_SUN;
    }
    return OGUZ_WX_UNKNOWN;
}

/* JSON'da "key":<sayi> alanini bulup double degerini doner (ilk gecis). */
static bool wx_json_num_from(const char *body, size_t len, const char *key,
                               size_t start, float *out, size_t *next) {
    if (!body || !key || !out) return false;
    const size_t klen = strlen(key);
    for (size_t i = start; i + klen < len; ++i) {
        if (memcmp(body + i, key, klen) != 0) continue;
        size_t j = i + klen;
        while (j < len && (body[j] == ' ' || body[j] == '\t')) ++j;
        if (j >= len || body[j] != ':') continue;
        ++j;
        while (j < len && (body[j] == ' ' || body[j] == '\t')) ++j;
        bool neg = false;
        if (j < len && body[j] == '-') { neg = true; ++j; }
        double v = 0.0;
        bool any = false;
        while (j < len && body[j] >= '0' && body[j] <= '9') { v = v * 10.0 + (double)(body[j] - '0'); ++j; any = true; }
        if (j < len && body[j] == '.') {
            ++j;
            double frac = 0.1;
            while (j < len && body[j] >= '0' && body[j] <= '9') { v += (double)(body[j] - '0') * frac; frac *= 0.1; ++j; any = true; }
        }
        if (!any) continue;
        *out = (float)(neg ? -v : v);
        if (next) *next = j;
        return true;
    }
    return false;
}

static bool wx_json_num(const char *body, size_t len, const char *key, float *out) {
    return wx_json_num_from(body, len, key, 0u, out, NULL);
}

/* JSON'da "key":"metin" alanini bulup kopyalar (basit kacislar cozulu). */
static bool wx_json_str(const char *body, size_t len, const char *key, char *out, size_t cap) {
    if (!body || !key || !out || cap == 0u) return false;
    out[0] = '\0';
    const size_t klen = strlen(key);
    for (size_t i = 0u; i + klen < len; ++i) {
        if (memcmp(body + i, key, klen) != 0) continue;
        size_t j = i + klen;
        while (j < len && (body[j] == ' ' || body[j] == '\t')) ++j;
        if (j >= len || body[j] != ':') continue;
        ++j;
        while (j < len && (body[j] == ' ' || body[j] == '\t')) ++j;
        if (j >= len || body[j] != '"') continue;
        ++j;
        size_t o = 0u;
        while (j < len && body[j] != '"') {
            char c = body[j];
            if (c == '\\' && j + 1u < len) {
                ++j;
                c = body[j];
                if (c == 'n' || c == 't' || c == 'r') c = ' ';
            }
            if (o + 1u < cap) out[o++] = c;
            ++j;
        }
        if (j >= len) return false;
        out[o] = '\0';
        return o > 0u;
    }
    return false;
}

static const char *wx_wmo_text(int code) {
    switch (code) {
        case 0: case 1: return "Açık";
        case 2: return "Parçalı bulutlu";
        case 3: return "Kapalı";
        case 45: case 48: return "Sisli";
        case 51: case 53: case 55: case 56: case 57: return "Yağmurlu";
        case 61: case 63: case 65: case 66: case 67: return "Yağmurlu";
        case 71: case 73: case 75: case 77: return "Karlı";
        case 80: case 81: case 82: return "Sağanak";
        case 85: case 86: return "Kar yağışı";
        case 95: case 96: case 99: return "Fırtınalı";
        default: return "Bilinmiyor";
    }
}

bool oguz_ai_parse_openmeteo(const char *body, size_t len, char *out, size_t cap) {
    if (!body || !out || cap < 16u) return false;
    float temp = 0.0f, hum = 0.0f, code = -1.0f, wind = 0.0f;
    if (!wx_json_num(body, len, "\"temperature_2m\"", &temp)) return false;
    (void)wx_json_num(body, len, "\"relative_humidity_2m\"", &hum);
    (void)wx_json_num(body, len, "\"weather_code\"", &code);
    (void)wx_json_num(body, len, "\"wind_speed_10m\"", &wind);
    const int ti = (int)(temp >= 0.0f ? temp + 0.5f : temp - 0.5f);
    const int wi = (int)(wind + 0.5f);
    snprintf(out, cap, "%s · %d°C · Nem %%%d · Ruzgar %dkm/sa",
             wx_wmo_text((int)code), ti, (int)(hum + 0.5f), wi);
    return out[0] != '\0';
}

bool oguz_ai_parse_geocode(const char *body, size_t len, float *lat, float *lon) {
    if (!body || !lat || !lon) return false;
    /* Sonuclar icinde ilk latitude/longitude cifti (results[0]). */
    return wx_json_num(body, len, "\"latitude\"", lat) &&
           wx_json_num(body, len, "\"longitude\"", lon);
}

/* rc63: MET Norway "symbol_code" -> Turkce kosul adi. Siralamada uzun
 * kodlar once: "rainshowers", genel "rain"den once gelir. */
static const char *wx_met_text(const char *sym) {
    if (!sym || !sym[0]) return "Bulutlu";
    if (strstr(sym, "thunder")) return "Fırtınalı";
    if (strstr(sym, "snowshowers")) return "Kar sağanağı";
    if (strstr(sym, "heavysnow")) return "Yoğun kar";
    if (strstr(sym, "snow")) return "Karlı";
    if (strstr(sym, "rainshowers")) return "Sağanak yağmur";
    if (strstr(sym, "heavyrain")) return "Şiddetli yağmur";
    if (strstr(sym, "rain")) return "Yağmurlu";
    if (strstr(sym, "fog")) return "Sisli";
    if (strstr(sym, "partlycloudy")) return "Parçalı bulutlu";
    if (strstr(sym, "fair")) return "Parçalı bulutlu";
    if (strstr(sym, "cloudy")) return "Bulutlu";
    if (strstr(sym, "clearsky")) return "Açık";
    return "Bulutlu";
}

static const char *wx_compass8(float deg) {
    static const char *const dirs[8] = {"K", "KD", "D", "GD", "G", "GB", "B", "KB"};
    float d = deg;
    while (d < 0.0f) d += 360.0f;
    while (d >= 360.0f) d -= 360.0f;
    return dirs[((int)(d + 22.5f) / 45) & 7];
}

bool oguz_ai_parse_metno(const char *body, size_t len, char *out, size_t cap) {
    if (!body || !out || cap < 16u) return false;
    float temp = 0.0f, hum = 0.0f, wind = 0.0f, dir = 0.0f, press = 0.0f;
    /* Ilk timeseries'in instant detaylari JSON'in basina yakin; 4 KiB'lik
     * okuma tamponunda da ilk "air_temperature" sayisi (birim alanlarindaki
     * dize degerler sayisal arama tarafindan atlanir). */
    if (!wx_json_num(body, len, "\"air_temperature\"", &temp)) return false;
    const bool have_hum = wx_json_num(body, len, "\"relative_humidity\"", &hum);
    const bool have_wind = wx_json_num(body, len, "\"wind_speed\"", &wind);
    const bool have_dir = wx_json_num(body, len, "\"wind_from_direction\"", &dir);
    const bool have_press = wx_json_num(body, len, "\"air_pressure_at_sea_level\"", &press);
    char sym[48];
    (void)wx_json_str(body, len, "\"symbol_code\"", sym, sizeof(sym));
    const char *cond = wx_met_text(sym);
    const int ti = (int)(temp >= 0.0f ? temp + 0.5f : temp - 0.5f);
    const int wi = have_wind ? (int)(wind * 3.6f + 0.5f) : 0;
    const int hi = (int)(hum + 0.5f);
    if (have_hum && have_wind && have_dir && have_press) {
        snprintf(out, cap, "%s · %d°C · Nem %%%d · Ruzgar %d km/sa %s · Basınç %.0f hPa",
                 cond, ti, hi, wi, wx_compass8(dir), (double)press);
    } else if (have_hum && have_wind) {
        snprintf(out, cap, "%s · %d°C · Nem %%%d · Ruzgar %d km/sa",
                 cond, ti, hi, wi);
    } else if (have_hum) {
        snprintf(out, cap, "%s · %d°C · Nem %%%d", cond, ti, hi);
    } else if (have_wind) {
        snprintf(out, cap, "%s · %d°C · Ruzgar %d km/sa", cond, ti, wi);
    } else {
        snprintf(out, cap, "%s · %d°C", cond, ti);
    }
    return out[0] != '\0';
}

/* rc63: 7Timer civillight "weather" kodu -> Turkce kosul adi. */
static const char *wx_7t_text(const char *w) {
    if (!w || !w[0]) return "Bilinmiyor";
    if (strstr(w, "thunder")) return "Fırtınalı";
    if (strstr(w, "tsrain")) return "Gökgürültülü yağmur";
    if (strstr(w, "snow")) return "Karlı";
    if (strstr(w, "rain")) return "Yağmurlu";
    if (strstr(w, "fog")) return "Sisli";
    if (strstr(w, "pcloudy") || strstr(w, "mcloudy")) return "Parçalı bulutlu";
    if (strstr(w, "cloudy")) return "Bulutlu";
    if (strstr(w, "clear")) return "Açık";
    return "Bilinmiyor";
}

/* 7Timer wind10m_max 1..8 Beaufort kategorisidir (hiz degil). */
static const char *wx_wind_word(float v) {
    if (v < 1.5f) return "Sakin";
    switch ((int)(v + 0.5f)) {
        case 2: return "Hafif";
        case 3: return "Orta";
        case 4: return "Sert";
        case 5: return "Kuvvetli";
        case 6: return "Fırtına";
        case 7: return "Şiddetli";
        default: return "Kasırga";
    }
}

bool oguz_ai_parse_7timer(const char *body, size_t len, char *out, size_t cap) {
    if (!body || !out || cap < 16u) return false;
    float mx = 0.0f, mn = 0.0f, wind = 0.0f;
    if (!wx_json_num(body, len, "\"max\"", &mx)) return false;
    if (!wx_json_num(body, len, "\"min\"", &mn)) mn = mx;
    char w[48];
    (void)wx_json_str(body, len, "\"weather\"", w, sizeof(w));
    const bool have_wind = wx_json_num(body, len, "\"wind10m_max\"", &wind);
    const int hi = (int)(mx >= 0.0f ? mx + 0.5f : mx - 0.5f);
    const int lo = (int)(mn >= 0.0f ? mn + 0.5f : mn - 0.5f);
    if (have_wind) {
        snprintf(out, cap, "%s · %d..%d°C · Ruzgar: %s",
                 wx_7t_text(w), lo, hi, wx_wind_word(wind));
    } else {
        snprintf(out, cap, "%s · %d..%d°C", wx_7t_text(w), lo, hi);
    }
    return out[0] != '\0';
}
