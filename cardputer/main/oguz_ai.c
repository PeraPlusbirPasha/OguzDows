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
