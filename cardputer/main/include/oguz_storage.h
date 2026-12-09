#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define OGUZ_STORAGE_NAME_BYTES 96
#define OGUZ_STORAGE_PATH_BYTES 160
#define OGUZ_STORAGE_MAX_ITEMS 12
#define OGUZ_NOTE_MAX_BYTES 1536

typedef struct {
    char name[OGUZ_STORAGE_NAME_BYTES];
    char path[OGUZ_STORAGE_PATH_BYTES];
    uint32_t size_bytes;
} oguz_file_entry_t;

typedef struct {
    bool mounted;
    esp_err_t last_error;
    uint32_t clock_khz;
    uint8_t mount_attempts;
    char label[24];
    uint64_t total_bytes;
    uint64_t free_bytes;
} oguz_storage_info_t;

/* Never formats the card. Safe to call repeatedly when hot-plugging. */
esp_err_t oguz_storage_mount(void);
void oguz_storage_unmount(void);
bool oguz_storage_is_mounted(void);
/* Explicit refresh only, after stopping audio/recording. Never formats media. */
esp_err_t oguz_storage_remount(void);
void oguz_storage_get_info(oguz_storage_info_t *out);

size_t oguz_storage_list_audio(oguz_file_entry_t *out, size_t max_items);
size_t oguz_storage_list_notes(oguz_file_entry_t *out, size_t max_items);
esp_err_t oguz_storage_read_m3u(char *out, size_t cap, size_t *out_len);
esp_err_t oguz_storage_read_note(const char *path, char *out, size_t cap, size_t *out_len);
esp_err_t oguz_storage_save_note(const char *name, const char *text, size_t len,
                                 char *saved_path, size_t saved_path_cap);
/* Open/save an existing TXT selected by the browser; confined to the SD mount. */
esp_err_t oguz_storage_read_text(const char *path, char *out, size_t cap, size_t *out_len);
esp_err_t oguz_storage_save_text(const char *path, const char *text, size_t len);

/* Read-only, paginated SD browser. Never exposes paths outside the mount. */
typedef struct {
    oguz_file_entry_t file;
    bool directory;
} oguz_browser_entry_t;
bool oguz_storage_browser_path(const char *path);
size_t oguz_storage_browse(const char *path, uint32_t offset,
                            oguz_browser_entry_t *out, size_t cap, bool *more);
