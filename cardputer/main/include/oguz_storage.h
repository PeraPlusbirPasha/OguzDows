#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "oguz_rss.h"

#define OGUZ_STORAGE_NAME_BYTES 96
#define OGUZ_STORAGE_PATH_BYTES 160
#define OGUZ_STORAGE_MAX_ITEMS 12
#define OGUZ_NOTE_MAX_BYTES 1536

typedef struct {
    char name[OGUZ_STORAGE_NAME_BYTES];
    char path[OGUZ_STORAGE_PATH_BYTES];
    uint32_t size_bytes;
    bool is_dir;
} oguz_file_entry_t;

typedef struct {
    bool mounted;
    char label[24];
    uint64_t total_bytes;
    uint64_t free_bytes;
} oguz_storage_info_t;

/* rc41: dosya yöneticisi için başlık denetimi sonucu. */
typedef enum {
    OGUZ_MEDIA_OTHER = 0,
    OGUZ_MEDIA_MP3,
    OGUZ_MEDIA_WAV,
    OGUZ_MEDIA_AAC,
} oguz_media_kind_t;

typedef struct {
    oguz_media_kind_t kind;
    uint32_t sample_rate;
    uint16_t channels;
    uint16_t bitrate_kbps;
    bool playable;
    char note[48];
} oguz_media_probe_t;

/* Never formats the card. Safe to call repeatedly when hot-plugging. */
esp_err_t oguz_storage_mount(void);
void oguz_storage_unmount(void);
bool oguz_storage_is_mounted(void);
void oguz_storage_get_info(oguz_storage_info_t *out);

/* Recursive convenience list used by the player queue. */
size_t oguz_storage_list_audio(oguz_file_entry_t *out, size_t max_items);
/* One directory level: folders first, then .mp3/.wav files. Used by the SD
 * browser so a large card never needs a recursive RAM index. */
size_t oguz_storage_list_dir(const char *dir, oguz_file_entry_t *out, size_t max_items);
/* Bütün dosya türleri, tek klasör seviyesi (Dosya yöneticisi). */
size_t oguz_storage_list_all(const char *dir, oguz_file_entry_t *out, size_t max_items);
/* Sayfalı listeleme: offset'ten itibaren max_items kadar öğe doldurur. */
size_t oguz_storage_list_all_page(const char *dir, oguz_file_entry_t *out,
                                  size_t max_items, size_t offset, size_t *total_out);
/* MP3/WAV/AAC başlığını okur; playable yalnızca SD'den çalınabilen
 * MP3/WAV için true'dur. AAC-LC radyo codec'i olarak tanınır, dosya
 * oynatılmaz. Ses açmaz, hoparlöre dokunmaz. */
esp_err_t oguz_storage_probe_media(const char *path, oguz_media_probe_t *out);
/* Son başarılı RSS başlıklarının sınırlı, aynı-derleme önbelleği. */
esp_err_t oguz_storage_news_cache_save(const oguz_rss_parser_t *feed, uint8_t source);
esp_err_t oguz_storage_news_cache_load(oguz_rss_parser_t *feed, uint8_t *source);
size_t oguz_storage_list_notes(oguz_file_entry_t *out, size_t max_items);
/* Last mount failure, shown in the UI without leaking a driver error code. */
esp_err_t oguz_storage_last_error(void);
const char *oguz_storage_last_error_text(void);
esp_err_t oguz_storage_read_m3u(char *out, size_t cap, size_t *out_len);
esp_err_t oguz_storage_read_note(const char *path, char *out, size_t cap, size_t *out_len);
esp_err_t oguz_storage_save_note(const char *name, const char *text, size_t len,
                                 char *saved_path, size_t saved_path_cap);
