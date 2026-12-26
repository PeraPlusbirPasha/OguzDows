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
    OGUZ_AI_SRC_LM,       /* cihaz içi Türkçe kelime-bigram modeli (son çare) */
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
 * kb_path NULL değilse ve dosya varsa onu da tarayıp en yüksek puanlı sonucu döndürür.
 * Hiçbiri eşleşmezse rc50 yerel Türkçe bigram modeli (OGUZ_AI_SRC_LM) son çare
 * olarak kısa bir cümle üretir; bu yanıtın needs_web bayrağı yine true kalır. */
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
