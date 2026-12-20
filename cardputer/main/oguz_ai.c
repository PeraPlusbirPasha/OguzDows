#include "oguz_ai.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    const char *title;
    const char *keys;
    const char *answer;
} oguz_ai_entry_t;

/* Firmware içine gömülü Türkçe bilgi bankası (Flash rodata — 0 bayt SRAM/DIRAM).
 * SD kart olmasa ve hiçbir dosya kopyalanmasa bile kutudan çıktığı gibi çalışır. */
static const oguz_ai_entry_t BUILTIN_KB[] = {
    { "Acil Numaralar", "acil 112 polis ambulans itfaiye jandarma orman afad",
      "Türkiye'de tek acil çağrı numarası 112'dir (ambulans, polis, itfaiye, jandarma, AFAD, orman). Arama ücretsizdir, kilitli telefondan da yapılır." },
    { "Kanama Durdurma", "ilk yardim kanama yara baski turnike bez",
      "Temiz bezle yaraya 10 dk kesintisiz doğrudan baskı uygulayın. Kanama durmazsa ilk bezi kaldırmadan üstüne yenisini ekleyin ve 112 arayın." },
    { "Yanık İlk Yardım", "ilk yardim yanik su buz kabarcik",
      "Yanan bölgeyi 15-20 dk serin (buzsuz) akan su altında tutun. Kabarcıkları patlatmayın; diş macunu, yoğurt veya yağ sürmeyin." },
    { "Boğulma Heimlich", "ilk yardim bogulma heimlich oksurme nefes",
      "Kişi konuşamıyor veya öksüremiyorsa arkasına geçin, yumruğunuzu göbek üstüne koyup içe ve yukarı doğru 5 kez güçlü baskı (Heimlich) uygulayın." },
    { "Kırık ve Burkulma", "ilk yardim kirik burkulma cikik buz atel",
      "Kırık şüpheli bölgeyi hareket ettirmeyin, yerine oturtmaya çalışmayın. Şişliğe bez üzerinden buz uygulayıp sabitleyin ve 112/sağlık ekibi bekleyin." },
    { "Hipoterapi / Donma", "ilk yardim donma soguk hipotermi titreme kamp",
      "Kişiyi rüzgardan koruyup ıslak giysileri değiştirin. Ilık (sıcak değil) içecek verin. Donmuş bölgeyi ovmayın veya doğrudan ateşe tutmayın." },
    { "Doğada Su Arıtma", "hayatta kalma kamp su kaynatma filtre aritma",
      "Şüpheli suyu önce bez veya ince kumdan süzün, ardından deniz seviyesinde en az 1 dakika (yüksek rakımda 3 dk) fokurdayarak kaynatın." },
    { "Yön Bulma", "pusula kuzey guney yildiz gunes kamp yon",
      "Kuzey Yarımküre'de öğle güneşi güneyi gösterir; gölge doğudan batıya döner. Gece Küçük Ayı ucundaki Kutup Yıldızı kuzeyi gösterir." },
    { "Cardputer ADV Donanım", "cardputer adv esp32 s3 ram flash psram pil islemci",
      "ESP32-S3FN8 çift çekirdek 240 MHz, 8 MB Flash, 512 KB SRAM, PSRAM yok. ST7789V2 240x135 ekran, ES8311 ses, BMI270 IMU, 1500 mAh pil." },
    { "Cardputer SD Pinleri", "sd kart spi gpio pin cs miso mosi sclk fat32",
      "SDSPI SPI2_HOST: MISO=39, MOSI=14, SCLK=40, CS=12. MicroSD kart için FAT32 biçimi önerilir. OğuzDows rc42 tüm dosyaları sayfalı listeler." },
    { "OğuzDows Kısayollar", "oguzdows kisayol tus ctrl backspace enter geri yardim",
      "Gezinme: oklar / WASD. Seç: Enter. Geri/Dur: ` (backtick). Yazı temizleme: Ctrl+Backspace. Yardım: ? tuşu. Fn kapalıdır." },
    { "OğuzKöprü Nedir", "oguzkopru kopru dosya gonder al wifi lan tls",
      "OğuzKöprü/2 aynı Wi-Fi ağındaki PC, Pi, Android ve Cardputer arasında TLS şifreli ve SHA-256 doğrulamalı dosya aktarır. Gelen dosyalar /sdcard/oguz/kopru/ altına iner." },
    { "Çevrimdışı Asistan", "asistan ai yapay zeka bilgi txt sd kart",
      "Bu asistan internetsiz çalışır: önce firmware içindeki gömülü Türkçe bilgi bankasını, varsa /sdcard/oguz/ai/bilgi.txt dosyasını tarar." },
    { "Ohm Kanunu", "elektronik volt amper ohm direnc guc watt formul",
      "V = I * R (Volt = Amper x Ohm). Güç: P = V * I (Watt). LED seri direnci: R = (V_kaynak - V_led) / I_led (ör. 5V kırmızı LED için ~150-220 ohm)." },
    { "I2C SPI UART Farkı", "elektronik i2c spi uart protokol sda scl miso mosi",
      "UART: 2 hat (TX/RX), noktadan noktaya. I2C: 2 hat (SDA/SCL), adresli çoklu cihaz. SPI: 4 hat (MISO/MOSI/SCLK/CS), en hızlı." },
    { "Git Temel Komutlar", "git status diff commit push pull branch merge log",
      "git status durum, git diff fark, git add . ekle, git commit -m \"not\" kaydet, git pull çek, git push gönder, git checkout -b yeni branch." },
    { "Linux Temel Komutlar", "linux terminal ls cd grep find chmod df free top",
      "ls -la listele, grep -rn \"ara\" . bul, df -h disk, free -h bellek, chmod +x çalıştırılabilir yap, cat dosya oku, rm -rf sil (dikkat)." },
    { "Python Temel", "python liste sozluk dongu fonksiyon venv pip",
      "Sanallaştırma: python3 -m venv .venv && source .venv/bin/activate. Dosya oku: Path(\"a.txt\").read_text(encoding=\"utf-8\")." },
    { "HTTP Durum Kodları", "http 200 301 400 401 403 404 500 api web",
      "200 Tamam, 301 Kalıcı yönlendirme, 400 Hatalı istek, 401 Kimlik yok, 403 Yetki yok, 404 Bulunamadı, 500 Sunucu hatası." },
    { "IP ve Ağ", "ip port tcp udp dns dhcp subnet wifi ag",
      "TCP güvenilir/sıralı, UDP hızlı/bağlantısızdır. DNS alan adını IP'ye çevirir. Varsayılan: HTTP 80, HTTPS 443, SSH 22, DNS 53." },
    { "Matematik Temel", "matematik alan cevre daire ucgen pisagor yuzde",
      "Daire alanı: pi*r^2, çevre: 2*pi*r. Pisagor: a^2+b^2=c^2. Üçgen alanı: (taban*yükseklik)/2. Yüzde: (parça/bütün)*100." },
    { "Fizik Hız Enerji", "fizik hiz ivme kuvvet enerji basinc formul",
      "Hız: v = x/t. Kuvvet: F = m*a. Kinetik enerji: 1/2*m*v^2. Potansiyel: m*g*h. Basınç: P = F/A." },
    { "Mors Alfabesi Temel", "mors sos alfabe sinyal isik dudak yardim",
      "SOS: ... --- ... (3 kısa, 3 uzun, 3 kısa). Kısa (nokta)=1 birim, uzun (çizgi)=3 birim, harf arası=3 birim, kelime arası=7 birim." },
    { "Birim Dönüşümleri", "donusum km mil kg libre litre inch celsius fahrenheit",
      "1 mil = 1.609 km. 1 inch = 2.54 cm. 1 kg = 2.205 lb. 1 galon (ABD) = 3.785 L. Fahrenheit = (C * 9/5) + 32." },
    { "Merhaba / Selam", "merhaba selam nasilsin kimsin ne yapabilirsin gunaydin",
      "Merhaba! Ben OğuzDows çevrimdışı asistanıyım. İnternetsiz olarak ilk yardım, elektronik, yazılım, kamp, formüller ve Cardputer konularını yanıtlarım." },
    { "Şifre Güvenliği", "sifre parola guvenlik 2fa phishing oltalama siber",
      "Her hesap için ayrı, en az 12 karakterlik parola ve parola yöneticisi kullanın. Kritik hesaplarda 2FA açın, şüpheli linklere tıklamayın." },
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
        if (len < 2u) continue;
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

static void search_builtin(const char *q_folded, oguz_ai_result_t *out) {
    char f_title[OGUZ_AI_MAX_TITLE_BYTES];
    char f_keys[160];
    char f_ans[OGUZ_AI_MAX_ANSWER_BYTES];
    for (size_t i = 0; i < BUILTIN_KB_COUNT; ++i) {
        fold_string(BUILTIN_KB[i].title, f_title, sizeof(f_title));
        fold_string(BUILTIN_KB[i].keys, f_keys, sizeof(f_keys));
        fold_string(BUILTIN_KB[i].answer, f_ans, sizeof(f_ans));
        const uint16_t sc = score_entry(q_folded, f_title, f_keys, f_ans);
        if (sc > out->score) {
            out->score = sc;
            out->found = true;
            copy_trim(out->title, sizeof(out->title), BUILTIN_KB[i].title, strlen(BUILTIN_KB[i].title));
            copy_trim(out->answer, sizeof(out->answer), BUILTIN_KB[i].answer, strlen(BUILTIN_KB[i].answer));
        }
    }
}

static void search_file(const char *kb_path, const char *q_folded, oguz_ai_result_t *out) {
    if (!kb_path || !kb_path[0]) return;
    FILE *f = fopen(kb_path, "rb");
    if (!f) return;

    char line[640];
    char title_raw[OGUZ_AI_MAX_TITLE_BYTES];
    char keys_raw[160];
    char ans_raw[OGUZ_AI_MAX_ANSWER_BYTES];
    char f_title[OGUZ_AI_MAX_TITLE_BYTES];
    char f_keys[160];
    char f_ans[OGUZ_AI_MAX_ANSWER_BYTES];

    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r' || line[0] == '\0') continue;
        const char *sep1 = strchr(line, '|');
        if (!sep1) continue;
        const char *sep2 = strchr(sep1 + 1, '|');
        if (!sep2) continue;

        copy_trim(title_raw, sizeof(title_raw), line, (size_t)(sep1 - line));
        copy_trim(keys_raw, sizeof(keys_raw), sep1 + 1, (size_t)(sep2 - (sep1 + 1)));
        copy_trim(ans_raw, sizeof(ans_raw), sep2 + 1, strlen(sep2 + 1));

        fold_string(title_raw, f_title, sizeof(f_title));
        fold_string(keys_raw, f_keys, sizeof(f_keys));
        fold_string(ans_raw, f_ans, sizeof(f_ans));

        const uint16_t sc = score_entry(q_folded, f_title, f_keys, f_ans);
        if (sc > out->score) {
            out->score = sc;
            out->found = true;
            copy_trim(out->title, sizeof(out->title), title_raw, strlen(title_raw));
            copy_trim(out->answer, sizeof(out->answer), ans_raw, strlen(ans_raw));
        }
    }
    fclose(f);
}

bool oguz_ai_query_file(const char *kb_path, const char *question, oguz_ai_result_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!question || !question[0]) return false;
    char q_folded[128];
    fold_string(question, q_folded, sizeof(q_folded));
    search_file(kb_path, q_folded, out);
    return out->found;
}

bool oguz_ai_query(const char *kb_path, const char *question, oguz_ai_result_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!question || !question[0]) return false;
    char q_folded[128];
    fold_string(question, q_folded, sizeof(q_folded));
    search_builtin(q_folded, out);
    search_file(kb_path, q_folded, out);
    return out->found;
}
