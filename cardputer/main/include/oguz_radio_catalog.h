#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "oguz_m3u.h"

/* OğuzDows 3.0 "Devrim": 32 kanallık Flash .rodata katalog (0 bayt SRAM).
 * rc87: AAC-LC ONLY (MP3 presetler cikarildi; Elektronik kategorisi kaldirildi).
 * Yerel + Uluslararası + Hit Listeler + Haber + Tür bazlı kategoriler.
 * İsteğe bağlı SD kart JSON yapılandırması (/sdcard/oguz/radyo.json) ile
 * yerleşik katalog üzerine eklenebilir/güncellenebilir. */
#define OGUZ_RADIO_PRESET_COUNT 32 /* rc87: AAC-only 32 (rc85 77 karisik) */
#define OGUZ_RADIO_CODEC_MP3 1
#define OGUZ_RADIO_CODEC_AAC 2
#define OGUZ_RADIO_CUSTOM_MAX 24 /* rc80: JSON + station_list.txt ortak havuz */
#define OGUZ_RADIO_CUSTOM_JSON_PATH "/sdcard/oguz/radyo.json"
#define OGUZ_RADIO_TXT_PATH "/sdcard/station_list.txt" /* rc80: Archy Radio formati */

typedef enum {
    OGUZ_RADIO_CAT_ALL = 0,
    OGUZ_RADIO_CAT_TR_POP,
    OGUZ_RADIO_CAT_INTL_HITS,
    OGUZ_RADIO_CAT_NEWS,
    OGUZ_RADIO_CAT_ROCK,
    OGUZ_RADIO_CAT_CHILL_JAZZ, /* rc87: ELECTRONIC kaldirildi (AAC-only'de bos) */
    OGUZ_RADIO_CAT_TURKU_ARABESK,
    OGUZ_RADIO_CAT_COUNT
} oguz_radio_cat_t;

typedef struct {
    oguz_m3u_entry_t stream;
    const char *genre;
    uint16_t kbps;
    uint8_t codec;    /* 1 = MP3, 2 = AAC / AAC+ / HE-AAC ADTS */
    uint8_t category; /* oguz_radio_cat_t */
} oguz_radio_preset_t;

const oguz_radio_preset_t *oguz_radio_preset(size_t index);
const char *oguz_radio_category_name(oguz_radio_cat_t cat);
size_t oguz_radio_count_by_category(oguz_radio_cat_t cat);
const oguz_radio_preset_t *oguz_radio_preset_by_category(oguz_radio_cat_t cat, size_t idx);

/* SD karttan /sdcard/oguz/radyo.json yükler; başarısız olursa yerleşik liste kullanılır. */
size_t oguz_radio_load_custom_json(const char *path);
/* rc80: tek kayit ekle (top-liste kaydetme); URL/isim cakismasi ve havuz
 * dolulugunda false doner. Kayit yalnizca RAM'dedir; cagiran isterse
 * station_list.txt dosyasina da ekleyebilir. */
bool oguz_radio_add_custom(const char *name, const char *url);
size_t oguz_radio_total_count(void);
const oguz_radio_preset_t *oguz_radio_entry(size_t index);
