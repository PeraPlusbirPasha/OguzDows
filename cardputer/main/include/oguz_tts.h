#pragma once

#include <stddef.h>
#include <stdint.h>

/*
 * rc55: hafif Türkçe formant-bazlı konuşma sentezleyicisi (16 kHz mono).
 *
 * Harf → sesbirimi (fonem) çevirimi Türkçe yazım kurallarına göredir
 * (ğ uzatma, ş/ç/c/j karşılıkları, rakamlar sayı sözcüklerine açılır).
 * oguz_tts_render() metni formant senteziyle PCM'e çevirir; çıkış sink
 * üzerinden verilir (cihazda I2S, testte bellek tamponu olabilir).
 * Durum: sentezleyici tek iş parçalığı içindir (ses görevi çağırır).
 */

enum {
    OGUZ_TTS_PH_PAUSE = 0, /* sözcük arası kısa boşluk */
    OGUZ_TTS_PH_SENT,      /* cümle sonu uzun boşluk */
    OGUZ_TTS_PH_COMMA,     /* virgül boşluğu */
    OGUZ_TTS_PH_A,
    OGUZ_TTS_PH_E,
    OGUZ_TTS_PH_I,  /* ı */
    OGUZ_TTS_PH_IP, /* i */
    OGUZ_TTS_PH_O,
    OGUZ_TTS_PH_OE, /* ö */
    OGUZ_TTS_PH_U,
    OGUZ_TTS_PH_UU, /* ü */
    OGUZ_TTS_PH_P,
    OGUZ_TTS_PH_B,
    OGUZ_TTS_PH_T,
    OGUZ_TTS_PH_D,
    OGUZ_TTS_PH_K,
    OGUZ_TTS_PH_G,
    OGUZ_TTS_PH_GH, /* ğ: önceki ünlüyü uzatır */
    OGUZ_TTS_PH_F,
    OGUZ_TTS_PH_V,
    OGUZ_TTS_PH_S,
    OGUZ_TTS_PH_Z,
    OGUZ_TTS_PH_SH, /* ş */
    OGUZ_TTS_PH_ZH, /* j */
    OGUZ_TTS_PH_H,
    OGUZ_TTS_PH_M,
    OGUZ_TTS_PH_N,
    OGUZ_TTS_PH_L,
    OGUZ_TTS_PH_R,
    OGUZ_TTS_PH_Y,
    OGUZ_TTS_PH_CH, /* ç */
    OGUZ_TTS_PH_J,  /* c */
    OGUZ_TTS_PH_COUNT
};

/* UTF-8 metni sesbirim dizisine çevirir; yazılan sayısı döner (cap ile sınırlı). */
size_t oguz_tts_to_phonemes(const char *text, uint8_t *out, size_t cap);

/* Metni 16 kHz mono PCM olarak sink'e akıtır. sink NULL olabilir (süre testi). */
void oguz_tts_render(const char *text,
                     void (*sink)(const int16_t *samples, size_t count, void *ctx),
                     void *ctx);
