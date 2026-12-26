#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "oguz_m3u.h"

/* OğuzDows 3.0 "Devrim": 30 kanallık Flash .rodata katalog (0 bayt SRAM).
 * Yerel + Uluslararası + Hit Listeler + Haber + Tür bazlı kategoriler.
 * İsteğe bağlı SD kart JSON yapılandırması (/sdcard/oguz/radyo.json) ile
 * yerleşik katalog üzerine eklenebilir/güncellenebilir. */
#define OGUZ_RADIO_PRESET_COUNT 30
#define OGUZ_RADIO_CODEC_MP3 1
#define OGUZ_RADIO_CODEC_AAC 2
#define OGUZ_RADIO_CUSTOM_MAX 16
#define OGUZ_RADIO_CUSTOM_JSON_PATH "/sdcard/oguz/radyo.json"

typedef enum {
    OGUZ_RADIO_CAT_ALL = 0,
    OGUZ_RADIO_CAT_TR_POP,
    OGUZ_RADIO_CAT_INTL_HITS,
    OGUZ_RADIO_CAT_NEWS,
    OGUZ_RADIO_CAT_ROCK,
    OGUZ_RADIO_CAT_ELECTRONIC,
    OGUZ_RADIO_CAT_CHILL_JAZZ,
    OGUZ_RADIO_CAT_TURKU_ARABESK,
    OGUZ_RADIO_CAT_COUNT
} oguz_radio_cat_t;

typedef struct {
    oguz_m3u_entry_t stream;
    const char *genre;
    uint16_t kbps;
    uint8_t codec;    /* 1 = MP3, 2 = AAC-LC ADTS (ilk çerçeveden doğrulanmış); çalışma zamanında yine otomatik algılanır */
    uint8_t category; /* oguz_radio_cat_t */
} oguz_radio_preset_t;

const oguz_radio_preset_t *oguz_radio_preset(size_t index);
const char *oguz_radio_category_name(oguz_radio_cat_t cat);
size_t oguz_radio_count_by_category(oguz_radio_cat_t cat);
const oguz_radio_preset_t *oguz_radio_preset_by_category(oguz_radio_cat_t cat, size_t idx);

/* SD karttan /sdcard/oguz/radyo.json yükler; başarısız olursa yerleşik liste kullanılır. */
size_t oguz_radio_load_custom_json(const char *path);
size_t oguz_radio_total_count(void);
const oguz_radio_preset_t *oguz_radio_entry(size_t index);
