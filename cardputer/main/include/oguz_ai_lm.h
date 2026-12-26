#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * rc50 · Yerel Türkçe dil modeli (cihaz içi, internet gerektirmez).
 *
 * Bu bir "parametre" modeli değil, küratörlü bir Türkçe derlemden çıkarılmış
 * istatistiksel kelime-bigram modelidir:
 *   - sözlük  : OGUZ_AI_LM_WORDS (468 kelime, Flash .rodata)
 *   - kenarlar: her kelimeden sonra gelen en sık 8 kelime + ağırlık (1..255)
 *   - üretim  : xorshift32 ile ağırlıklı zincir; noktalamada durur, iki
 *               kelimelik döngüyü engeller.
 * Tüm tablo Flash'tadır; çalışma zamanı SRAM gereksinimi birkaç yüz bayttır.
 * Küçük bir sohbet/yardım asistanı için son çare yanıt üretir; genel bilgi
 * sorularında doğruluk garantisi yoktur.
 */

typedef struct {
    uint16_t sentences; /* eğitim derlemindeki cümle sayısı */
    uint16_t vocab;     /* sözlükteki kelime sayısı */
    uint16_t edges;     /* toplam bigram kenarı */
} oguz_ai_lm_info_t;

void oguz_ai_lm_info(oguz_ai_lm_info_t *out);

/* prompt: kullanıcının sorusu (UTF-8). prompt içindeki son bilinen kelimeden
 * devam eder; bilinen kelime yoksa cümlenin başından üretir. Çıktı tek bir
 * cümledir (büyük harfle başlar, . ? ! ile biter). Aynı prompt + aynı seed
 * daima aynı sonucu verir. Başarıda true. */
bool oguz_ai_lm_generate(const char *prompt, char *out, size_t cap, uint32_t seed);
