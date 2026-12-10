#include "oguz_storage.h"
#include "oguz_cardputer_adv.h"
#include "oguz_path.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "driver/sdmmc_host.h"
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"

/* Root plus two folder levels are listed; deeper nesting stays untouched. */
#define OGUZ_STORAGE_SCAN_DEPTH 2u

#define NOTES_DIR OGUZ_SD_MOUNT_POINT "/oguz/notlar"
#define M3U_PATH OGUZ_SD_MOUNT_POINT "/oguz/radyo.m3u"

static const char *TAG = "oguz_storage";
static sdmmc_card_t *s_card;
static bool s_bus_ready;
static bool s_mounted;
static esp_err_t s_last_error = ESP_OK;
static char s_last_error_text[64] = "SD kart henüz denenmedi";

static int compare_entries(const void *a, const void *b) {
    const oguz_file_entry_t *fa = a, *fb = b;
    if (fa->is_dir != fb->is_dir) return fa->is_dir ? -1 : 1;
    const unsigned char *pa = (const unsigned char *)fa->name;
    const unsigned char *pb = (const unsigned char *)fb->name;
    while (*pa && *pb) {
        const int da = tolower(*pa), db = tolower(*pb);
        if (da != db) return da - db;
        ++pa; ++pb;
    }
    return (int)*pa - (int)*pb;
}

static void ensure_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) (void)mkdir(path, 0775);
}

bool oguz_storage_is_mounted(void) {
    return s_mounted;
}

/* One mount attempt at one clock. The driver runs card init at 400 kHz and
 * then raises the bus to freq_khz, so a slow first try never fights the card. */
static esp_err_t mount_at_freq(uint32_t freq_khz) {
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = OGUZ_SD_SPI_HOST;
    host.max_freq_khz = freq_khz;
    sdspi_device_config_t slot_cfg = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_cfg.gpio_cs = OGUZ_SD_PIN_CS;
    slot_cfg.host_id = OGUZ_SD_SPI_HOST;

    const esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false, /* never erase user media */
        .max_files = 6,
        .allocation_unit_size = 16 * 1024,
        .disk_status_check_enable = false,
        .use_one_fat = false,
    };
    return esp_vfs_fat_sdspi_mount(OGUZ_SD_MOUNT_POINT, &host, &slot_cfg, &mount_cfg, &s_card);
}

static void set_mount_error(esp_err_t err) {
    s_last_error = err;
    if (err == ESP_OK) {
        snprintf(s_last_error_text, sizeof(s_last_error_text), "SD kart hazır");
        return;
    }
    const char *why = err == ESP_ERR_NOT_FOUND ? "kart takılı değil"
                      : err == ESP_ERR_TIMEOUT ? "kart yanıt vermiyor"
                      : err == ESP_ERR_INVALID_STATE ? "kart biçimi / hat bağlantısı"
                      : err == ESP_ERR_NO_MEM ? "bellek yetersiz"
                      : esp_err_to_name(err);
    snprintf(s_last_error_text, sizeof(s_last_error_text), "SD: %s", why);
}

esp_err_t oguz_storage_mount(void) {
    if (s_mounted) return ESP_OK;
    if (!s_bus_ready) {
        const spi_bus_config_t bus_cfg = {
            .mosi_io_num = OGUZ_SD_PIN_MOSI,
            .miso_io_num = OGUZ_SD_PIN_MISO,
            .sclk_io_num = OGUZ_SD_PIN_SCLK,
            .quadwp_io_num = -1,
            .quadhd_io_num = -1,
            .max_transfer_sz = 4096,
        };
        esp_err_t err = spi_bus_initialize(OGUZ_SD_SPI_HOST, &bus_cfg, SDSPI_DEFAULT_DMA);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            ESP_LOGW(TAG, "SD SPI bus init failed: %s", esp_err_to_name(err));
            set_mount_error(err);
            return err;
        }
        s_bus_ready = true;
    }

    /* 20 MHz is the fastest clock every microSD card accepts over SDSPI.
     * 40 MHz rejected a large share of cards, so the slot stays at 20 MHz and
     * steps down for worn or long-wired cards instead of failing the boot. */
    static const uint32_t freqs[] = {SDMMC_FREQ_DEFAULT, 10000, SDMMC_FREQ_PROBING};
    esp_err_t err = ESP_FAIL;
    for (size_t i = 0; i < sizeof(freqs) / sizeof(freqs[0]); ++i) {
        s_card = NULL;
        err = mount_at_freq(freqs[i]);
        if (err == ESP_OK) break;
        /* A failed attempt can leave the VFS path bound; free it before retry. */
        (void)esp_vfs_fat_unregister_path(OGUZ_SD_MOUNT_POINT);
        ESP_LOGW(TAG, "microSD mount at %u kHz failed: %s", (unsigned)freqs[i], esp_err_to_name(err));
        if (i + 1u < sizeof(freqs) / sizeof(freqs[0])) vTaskDelay(pdMS_TO_TICKS(120));
    }
    if (err != ESP_OK) {
        s_mounted = false;
        s_card = NULL;
        set_mount_error(err);
        ESP_LOGW(TAG, "no mountable microSD card (%s)", esp_err_to_name(err));
        return err;
    }
    s_mounted = true;
    set_mount_error(ESP_OK);
    ensure_dir(OGUZ_SD_MOUNT_POINT "/oguz");
    ensure_dir(NOTES_DIR);
    ESP_LOGI(TAG, "microSD mounted: %s, %llu sectors", s_card->cid.name,
             (unsigned long long)s_card->csd.capacity);
    return ESP_OK;
}

void oguz_storage_unmount(void) {
    if (!s_mounted) return;
    (void)esp_vfs_fat_sdcard_unmount(OGUZ_SD_MOUNT_POINT, s_card);
    s_card = NULL;
    s_mounted = false;
    s_last_error = ESP_ERR_INVALID_STATE;
    snprintf(s_last_error_text, sizeof(s_last_error_text), "SD kart çıkarıldı");
}

void oguz_storage_get_info(oguz_storage_info_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->mounted = s_mounted;
    if (!s_mounted || !s_card) return;
    snprintf(out->label, sizeof(out->label), "%s", s_card->cid.name);
    out->total_bytes = (uint64_t)s_card->csd.capacity * (uint64_t)s_card->csd.sector_size;
    FATFS *fs = NULL;
    DWORD free_clusters = 0;
    if (f_getfree("0:", &free_clusters, &fs) == FR_OK && fs) {
        out->free_bytes = (uint64_t)free_clusters * fs->csize * (uint64_t)s_card->csd.sector_size;
    }
}

/* FATFS does not always fill d_type, so DIR entries are classified with stat.
 * Folders are walked two levels deep: people copy music into subfolders. */
static bool already_listed(const oguz_file_entry_t *out, size_t count, const char *path) {
    for (size_t i = 0; i < count; ++i) {
        if (strcmp(out[i].path, path) == 0) return true;
    }
    return false;
}

static size_t scan_dir(const char *dir, int kind, oguz_file_entry_t *out, size_t count,
                       size_t max_items, unsigned depth, bool include_dirs, bool recursive) {
    DIR *d = opendir(dir);
    if (!d) return count;
    struct dirent *ent;
    while (count < max_items && (ent = readdir(d)) != NULL) {
        if (!ent->d_name[0] || ent->d_name[0] == '.') continue;
        if (!oguz_path_is_safe_name(ent->d_name)) continue;
        if (strlen(ent->d_name) >= OGUZ_STORAGE_NAME_BYTES) continue;

        char full[OGUZ_STORAGE_PATH_BYTES];
        if (!oguz_path_join(full, sizeof(full), dir, ent->d_name)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (include_dirs && !already_listed(out, count, full)) {
                oguz_file_entry_t *slot = &out[count++];
                memset(slot, 0, sizeof(*slot));
                memcpy(slot->name, ent->d_name, strlen(ent->d_name) + 1u);
                snprintf(slot->path, sizeof(slot->path), "%s", full);
                slot->is_dir = true;
            }
            if (recursive && depth < OGUZ_STORAGE_SCAN_DEPTH) {
                count = scan_dir(full, kind, out, count, max_items, depth + 1u, false, true);
            }
            continue;
        }
        if (!S_ISREG(st.st_mode) || st.st_size <= 0) continue;

        bool match = false;
        if (kind == 0) match = oguz_path_has_ext(ent->d_name, ".wav") || oguz_path_has_ext(ent->d_name, ".mp3");
        else match = oguz_path_has_ext(ent->d_name, ".txt");
        if (!match) continue;
        if (already_listed(out, count, full)) continue;

        oguz_file_entry_t *slot = &out[count];
        memset(slot, 0, sizeof(*slot));
        memcpy(slot->name, ent->d_name, strlen(ent->d_name) + 1u);
        snprintf(slot->path, sizeof(slot->path), "%s", full);
        slot->size_bytes = (uint32_t)st.st_size;
        ++count;
    }
    closedir(d);
    return count;
}

size_t oguz_storage_list_audio(oguz_file_entry_t *out, size_t max_items) {
    if (!out || max_items == 0 || !s_mounted) return 0;
    size_t count = scan_dir(OGUZ_SD_MOUNT_POINT, 0, out, 0, max_items, 0, false, true);
    qsort(out, count, sizeof(out[0]), compare_entries);
    return count;
}

size_t oguz_storage_list_dir(const char *dir, oguz_file_entry_t *out, size_t max_items) {
    if (!out || max_items == 0 || !s_mounted || !dir) return 0;
    const size_t root_len = strlen(OGUZ_SD_MOUNT_POINT);
    if (strncmp(dir, OGUZ_SD_MOUNT_POINT, root_len) != 0) return 0;
    if (dir[root_len] && dir[root_len] != '/') return 0;
    if (strstr(dir, "..") || strlen(dir) >= OGUZ_STORAGE_PATH_BYTES) return 0;
    size_t count = scan_dir(dir, 0, out, 0, max_items, 0, true, false);
    qsort(out, count, sizeof(out[0]), compare_entries);
    return count;
}

size_t oguz_storage_list_notes(oguz_file_entry_t *out, size_t max_items) {
    if (!out || max_items == 0 || !s_mounted) return 0;
    size_t count = scan_dir(NOTES_DIR, 1, out, 0, max_items, 0, false, true);
    qsort(out, count, sizeof(out[0]), compare_entries);
    return count;
}

esp_err_t oguz_storage_last_error(void) { return s_last_error; }
const char *oguz_storage_last_error_text(void) { return s_last_error_text; }

static esp_err_t read_bounded(const char *path, char *out, size_t cap, size_t *out_len) {
    if (out_len) *out_len = 0;
    if (!out || cap < 2 || !path) return ESP_ERR_INVALID_ARG;
    out[0] = '\0';
    if (!s_mounted) return ESP_ERR_INVALID_STATE;
    FILE *f = fopen(path, "rb");
    if (!f) return ESP_ERR_NOT_FOUND;
    const size_t got = fread(out, 1, cap - 1, f);
    fclose(f);
    out[got] = '\0';
    if (out_len) *out_len = got;
    return ESP_OK;
}

esp_err_t oguz_storage_read_m3u(char *out, size_t cap, size_t *out_len) {
    return read_bounded(M3U_PATH, out, cap, out_len);
}

esp_err_t oguz_storage_read_note(const char *path, char *out, size_t cap, size_t *out_len) {
    if (!path || strncmp(path, NOTES_DIR "/", strlen(NOTES_DIR) + 1) != 0 || strstr(path, "..")) {
        return ESP_ERR_INVALID_ARG;
    }
    if (cap > OGUZ_NOTE_MAX_BYTES + 1) cap = OGUZ_NOTE_MAX_BYTES + 1;
    return read_bounded(path, out, cap, out_len);
}

esp_err_t oguz_storage_save_note(const char *name, const char *text, size_t len,
                                 char *saved_path, size_t saved_path_cap) {
    if (!s_mounted) return ESP_ERR_INVALID_STATE;
    if (!oguz_path_is_safe_name(name) || !oguz_path_has_ext(name, ".txt") || !text) {
        return ESP_ERR_INVALID_ARG;
    }
    if (len > OGUZ_NOTE_MAX_BYTES) return ESP_ERR_INVALID_SIZE;
    ensure_dir(OGUZ_SD_MOUNT_POINT "/oguz");
    ensure_dir(NOTES_DIR);
    char final_path[OGUZ_STORAGE_PATH_BYTES], temp_path[OGUZ_STORAGE_PATH_BYTES];
    if (!oguz_path_join(final_path, sizeof(final_path), NOTES_DIR, name)) return ESP_ERR_INVALID_ARG;
    if (snprintf(temp_path, sizeof(temp_path), "%s.tmp", final_path) >= (int)sizeof(temp_path)) {
        return ESP_ERR_INVALID_ARG;
    }
    FILE *f = fopen(temp_path, "wb");
    if (!f) return ESP_FAIL;
    const size_t written = len ? fwrite(text, 1, len, f) : 0;
    const int close_rc = fclose(f);
    if (written != len || close_rc != 0) {
        remove(temp_path);
        return ESP_FAIL;
    }
    if (rename(temp_path, final_path) != 0) {
        remove(temp_path);
        return ESP_FAIL;
    }
    if (saved_path && saved_path_cap) snprintf(saved_path, saved_path_cap, "%s", final_path);
    return ESP_OK;
}
