#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OGUZ_AI_MAX_ANSWER_BYTES 1024
#define OGUZ_AI_MAX_TITLE_BYTES  64
#define OGUZ_AI_MAX_QUERY_BYTES  192
#define OGUZ_AI_DEFAULT_KB_PATH  "/sdcard/oguz/ai/bilgi.txt"
/* Yerel eşleşme bu puanın altındaysa ve Wi-Fi bağlıysa internet özeti denenir. */
#define OGUZ_AI_WEB_THRESHOLD    6u

typedef enum {
    OGUZ_AI_SRC_NONE = 0,
    OGUZ_AI_SRC_MATH,     /* yerleşik hesap motoru */
    OGUZ_AI_SRC_UNIT,     /* yerleşik birim dönüştürücü */
    OGUZ_AI_SRC_MATRIX,   /* gömülü mantık matrisi */
    OGUZ_AI_SRC_KB,       /* gömülü Flash rodata bilgi bankası */
    OGUZ_AI_SRC_SD,       /* SD kart /sdcard/oguz/ai/bilgi.txt */
    OGUZ_AI_SRC_WEB,      /* Wi-Fi üzerinden hafif özet yanıt */
} oguz_ai_source_t;

typedef enum {
    OGUZ_AI_INTENT_GENERAL = 0,
    OGUZ_AI_INTENT_MATH,
    OGUZ_AI_INTENT_UNIT,
    OGUZ_AI_INTENT_EMERGENCY,
    OGUZ_AI_INTENT_SYSTEM,
    OGUZ_AI_INTENT_TECH,
    OGUZ_AI_INTENT_SURVIVAL,
    OGUZ_AI_INTENT_GREETING,
    OGUZ_AI_INTENT_WEB,
} oguz_ai_intent_t;

typedef struct {
    char title[OGUZ_AI_MAX_TITLE_BYTES];
    char answer[OGUZ_AI_MAX_ANSWER_BYTES];
    uint16_t score;
    uint8_t confidence;          /* 0..100 */
    oguz_ai_source_t source;
    oguz_ai_intent_t intent;
    bool needs_web;              /* true ise Wi-Fi bağlıyken web özeti çekilmesi önerilir */
    bool found;
} oguz_ai_result_t;

/* Önce gömülü mantık matrisini (hesap, birim dönüşümü, niyet sınıflandırma)
 * ve Flash rodata Türkçe bilgi bankasını (0 bayt ek SRAM/DIRAM) çalıştırır.
 * kb_path NULL değilse ve dosya varsa onu da tarayıp en yüksek puanlı sonucu döndürür. */
bool oguz_ai_query(const char *kb_path, const char *question, oguz_ai_result_t *out);

/* Sadece belirtilen SD dosyasını tarar (host testleri ve doğrudan kullanım için). */
bool oguz_ai_query_file(const char *kb_path, const char *question, oguz_ai_result_t *out);

/* Kaynak rozeti metni (ör. "HESAP", "BİRİM", "MATRİS", "YEREL", "SD", "WEB"). */
const char *oguz_ai_source_label(oguz_ai_source_t src);

/* Hafif Wi-Fi araması için Türkçe Wikipedia REST özet URL'si oluşturur. */
bool oguz_ai_build_wiki_url(const char *question, char *out_url, size_t cap);

/* Sınırlı JSON yanıtından "title" ve "extract" alanlarını sıfır heap ile ayıklar. */
bool oguz_ai_parse_wiki_json(const char *json, size_t len, oguz_ai_result_t *out);

/* HTTP chunked transfer encoding (hex boyut + CRLF) artıklarını güvenli şekilde temizler.
 * Normal JSON ('{', '[' ile başlayan) yanıtlarını olduğu gibi geçirir. */
size_t oguz_ai_strip_chunked(const char *src, size_t len, char *dst, size_t cap);

/* Ekrana basmadan önce UTF-8 doğrulama, Türkçe karakter koruma, kontrol karakteri
 * ve bozuk bayt temizliği uygular. Daima güvenli null-termination garantisi verir. */
size_t oguz_ai_sanitize_utf8(const char *src, char *dst, size_t cap);

/* --- rc50 hibrit çevrimiçi AI (/sdcard/oguz/ai.json) -----------------------
 * Uç nokta, model ve anahtar koda ASLA gömülmez. Dosya yoksa veya eksikse
 * cihaz çevrimdışı moda düşer (yerel KB + hesap + birim). Dosya biçimi:
 *   {"endpoint":"https://…/v1/chat/completions","model":"…","api_key":"…"}
 * api_key boş olabilir (anahtarı uç nokta URL'sine gömen servisler için). */
#define OGUZ_AI_CLOUD_JSON_PATH "/sdcard/oguz/ai.json"
#define OGUZ_AI_CLOUD_MAX_TOKENS 256
#define OGUZ_AI_CLOUD_ENDPOINT_BYTES 160
#define OGUZ_AI_CLOUD_MODEL_BYTES 48
#define OGUZ_AI_CLOUD_KEY_BYTES 72
#define OGUZ_AI_CLOUD_REQ_BYTES 1536

typedef struct {
    char endpoint[OGUZ_AI_CLOUD_ENDPOINT_BYTES]; /* https:// zorunlu */
    char model[OGUZ_AI_CLOUD_MODEL_BYTES];
    char api_key[OGUZ_AI_CLOUD_KEY_BYTES];       /* boş olabilir */
} oguz_ai_cloud_cfg_t;

/* ai.json okur; endpoint+model dolu ve endpoint https ise true. */
bool oguz_ai_load_cloud_config(const char *path, oguz_ai_cloud_cfg_t *out);

/* OpenAI-uyumlu /v1/chat/completions gövdesi kurar (max_tokens<=256,
 * soru JSON-escape edilir). Sığmazsa false. */
bool oguz_ai_build_chat_request(const oguz_ai_cloud_cfg_t *cfg, const char *question,
                                char *out, size_t cap, size_t *out_len);

/* {"choices":[{"message":{"content":"…"}}]} yanıtından metni ayıklar;
 * hata/boş yanıtta false (çağıran çevrimdışı moda düşer). */
bool oguz_ai_parse_chat_json(const char *json, size_t len, oguz_ai_result_t *out);

/* rc55: ceviri/hava icin saf yardimcilar (host testli, heap'siz). */
void oguz_ai_url_encode(char *out, size_t cap, const char *in);
/* Google gtx yaniti [[["<ceviri>",...]]] — ilk anlamli dizeyi coz. */
bool oguz_ai_parse_gtx(const char *json, size_t len, char *out, size_t cap);
/* MyMemory yaniti {"responseData":{"translatedText":"..."}} ayikla. */
bool oguz_ai_parse_mymemory(const char *json, size_t len, char *out, size_t cap);
/* wttr.in duz metni: ilk satir, </s> kokleri kirpilir. */
bool oguz_ai_parse_wttr(const char *body, size_t len, char *out, size_t cap);
/* rc56: agsiz cevrimdisi sozluk (TR<->EN cekirdek kelimeler). Ag hatasinda
 * ceviri ekrani bos kalmasin diye son care olarak kullanilir. Bilinen
 * kelimeler cevrilir, bilinmeyenler oldugu gibi birakilir. */
bool oguz_ai_translate_offline(const char *text, const char *src, const char *dst, char *out, size_t cap);
/* rc57: hava durumu gorseli icin kosul siniflandirici (TR/EN anahtar kelime). */
typedef enum {
    OGUZ_WX_SUN = 0, OGUZ_WX_PARTLY, OGUZ_WX_CLOUD, OGUZ_WX_RAIN,
    OGUZ_WX_SNOW, OGUZ_WX_STORM, OGUZ_WX_FOG, OGUZ_WX_UNKNOWN
} oguz_wx_kind_t;
oguz_wx_kind_t oguz_ai_weather_kind(const char *text);
/* rc57: Open-Meteo current JSON -> "Kosul · 7C · Nem %84 · Ruzgar 19km/sa" */
bool oguz_ai_parse_openmeteo(const char *body, size_t len, char *out, size_t cap);
/* rc57: Open-Meteo geocoding JSON -> ilk sonucun koordinatlari */
bool oguz_ai_parse_geocode(const char *body, size_t len, float *lat, float *lon);
/* rc63: MET Norway compact JSON -> ayni tek satir hava bicimi */
bool oguz_ai_parse_metno(const char *body, size_t len, char *out, size_t cap);
/* rc63: 7Timer civillight JSON -> "Kosul · min..max°C · Ruzgar: kategori" */
bool oguz_ai_parse_7timer(const char *body, size_t len, char *out, size_t cap);
/* rc63: TDK gts JSON -> numarali anlam listesi */
bool oguz_ai_parse_tdk(const char *json, size_t len, char *out, size_t cap);

/* rc51 bulut durumu yardımcıları (ai.json elle düzenleme akışı için). */
bool oguz_ai_cloud_file_exists(const char *path);
/* Yapılandırma hazırsa true; endpoint ana bilgisayar adını doldurur. */
bool oguz_ai_cloud_configured(const char *path, char *endpoint_host, size_t cap);
/* Boş endpoint/model'li başlangıç şablonu yazar. SD yoksa false. */
bool oguz_ai_write_cloud_template(const char *path);
