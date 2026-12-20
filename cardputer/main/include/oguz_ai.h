#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OGUZ_AI_MAX_ANSWER_BYTES 384
#define OGUZ_AI_MAX_TITLE_BYTES  64
#define OGUZ_AI_DEFAULT_KB_PATH  "/sdcard/oguz/ai/bilgi.txt"

typedef struct {
    char title[OGUZ_AI_MAX_TITLE_BYTES];
    char answer[OGUZ_AI_MAX_ANSWER_BYTES];
    uint16_t score;
    bool found;
} oguz_ai_result_t;

/* Önce firmware içindeki gömülü bilgi bankasını (Flash rodata, 0 bayt RAM) arar.
 * kb_path NULL değilse ve dosya varsa onu da tarayıp en yüksek puanlı sonucu döndürür. */
bool oguz_ai_query(const char *kb_path, const char *question, oguz_ai_result_t *out);

/* Sadece belirtilen SD dosyasını tarar (host testleri ve doğrudan kullanım için). */
bool oguz_ai_query_file(const char *kb_path, const char *question, oguz_ai_result_t *out);
