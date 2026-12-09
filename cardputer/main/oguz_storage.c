#include "oguz_storage.h"
#include "oguz_cardputer_adv.h"
#include "oguz_path.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/sdmmc_host.h"
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

#define NOTES_DIR OGUZ_SD_MOUNT_POINT "/oguz/notlar"
#define M3U_PATH OGUZ_SD_MOUNT_POINT "/oguz/radyo.m3u"

static const char *TAG = "oguz_storage";
static sdmmc_card_t *s_card;
static bool s_bus_ready;
static bool s_mounted;
static esp_err_t s_last_error = ESP_ERR_INVALID_STATE;
static uint32_t s_clock_khz;
static uint8_t s_mount_attempts;

static int compare_entries(const void *a, const void *b) {
    const oguz_file_entry_t *fa = a, *fb = b;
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

esp_err_t oguz_storage_mount(void) {
    if (s_mounted) return ESP_OK;
    s_mount_attempts = 0; s_clock_khz = 0;
    if (!s_bus_ready) {
        /* ADV: CS12, MOSI14, MISO39, CLK40. Deassert CS before the first
         * clocks; weak pullups improve idle stability, never replace hardware. */
        const gpio_config_t cs = {.pin_bit_mask=1ULL<<OGUZ_SD_PIN_CS,
            .mode=GPIO_MODE_OUTPUT,.pull_up_en=GPIO_PULLUP_ENABLE,
            .pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
        esp_err_t setup=gpio_config(&cs);
        if(setup==ESP_OK)setup=gpio_set_level(OGUZ_SD_PIN_CS,1);
        if(setup==ESP_OK)setup=gpio_set_pull_mode(OGUZ_SD_PIN_MISO,GPIO_PULLUP_ONLY);
        if(setup==ESP_OK)setup=gpio_set_pull_mode(OGUZ_SD_PIN_MOSI,GPIO_PULLUP_ONLY);
        if(setup!=ESP_OK){s_last_error=setup;return setup;}
        const spi_bus_config_t bus_cfg = {
            .mosi_io_num = OGUZ_SD_PIN_MOSI,
            .miso_io_num = OGUZ_SD_PIN_MISO,
            .sclk_io_num = OGUZ_SD_PIN_SCLK,
            .quadwp_io_num = -1,
            .quadhd_io_num = -1,
            .max_transfer_sz = 4096,
        };
        esp_err_t err = spi_bus_initialize(OGUZ_SD_SPI_HOST, &bus_cfg, SDSPI_DEFAULT_DMA);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "SD SPI bus init failed: %s", esp_err_to_name(err));
            s_last_error=err;return err;
        }
        s_bus_ready = true;
    }

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = OGUZ_SD_SPI_HOST;
    host.max_freq_khz = 20000; /* conservative ceiling, not 40 MHz */
    sdspi_device_config_t slot_cfg = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_cfg.gpio_cs = OGUZ_SD_PIN_CS;
    slot_cfg.host_id = OGUZ_SD_SPI_HOST;

    const esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false, /* never erase user media */
        .max_files = 4,
        .allocation_unit_size = 16 * 1024,
        .disk_status_check_enable = false,
        .use_one_fat = false,
    };
    static const uint32_t speeds[] = {20000, 10000, 4000};
    esp_err_t err=ESP_FAIL;
    for(size_t attempt=0;attempt<sizeof(speeds)/sizeof(speeds[0]);attempt++) {
        host.max_freq_khz=speeds[attempt];s_mount_attempts++;
        err=esp_vfs_fat_sdspi_mount(OGUZ_SD_MOUNT_POINT,&host,&slot_cfg,&mount_cfg,&s_card);
        if(err==ESP_OK){s_clock_khz=speeds[attempt];break;}
        /* IDF mount failure detaches the sdspi device and frees its card;
         * the application still owns SPI2. Do not double-free or format. */
        s_card=NULL;
        ESP_LOGW(TAG,"SD mount attempt %u at %lu kHz: %s",s_mount_attempts,
                 (unsigned long)speeds[attempt],esp_err_to_name(err));
        if(err==ESP_ERR_NO_MEM || err==ESP_ERR_INVALID_STATE || err==ESP_ERR_INVALID_ARG)break;
        if(attempt+1<sizeof(speeds)/sizeof(speeds[0]))vTaskDelay(pdMS_TO_TICKS(80));
    }
    s_last_error=err;
    if (err != ESP_OK) {
        s_mounted = false;
        s_card = NULL;
        ESP_LOGW(TAG, "no mountable microSD card (%s)", esp_err_to_name(err));
        return err;
    }
    s_mounted = true;
    ensure_dir(OGUZ_SD_MOUNT_POINT "/oguz");
    ensure_dir(NOTES_DIR);
    ESP_LOGI(TAG, "microSD mounted: %s, %llu sectors", s_card->cid.name,
             (unsigned long long)s_card->csd.capacity);
    return ESP_OK;
}

void oguz_storage_unmount(void) {
    if (!s_mounted) return;
    esp_err_t err=esp_vfs_fat_sdcard_unmount(OGUZ_SD_MOUNT_POINT,s_card);
    if(err!=ESP_OK){s_last_error=err;return;}
    s_card = NULL;
    s_mounted = false;
    s_clock_khz=0;
}

esp_err_t oguz_storage_remount(void) {
    oguz_storage_unmount();
    if(s_mounted)return s_last_error;
    return oguz_storage_mount();
}

void oguz_storage_get_info(oguz_storage_info_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->mounted = s_mounted;
    out->last_error=s_last_error;out->clock_khz=s_clock_khz;out->mount_attempts=s_mount_attempts;
    if (!s_mounted || !s_card) return;
    snprintf(out->label, sizeof(out->label), "%s", s_card->cid.name);
    out->total_bytes = (uint64_t)s_card->csd.capacity * (uint64_t)s_card->csd.sector_size;
    uint64_t total=0,free_bytes=0;
    if(esp_vfs_fat_info(OGUZ_SD_MOUNT_POINT,&total,&free_bytes)==ESP_OK) {
        out->total_bytes=total;out->free_bytes=free_bytes;
    }
}

static size_t scan_dir(const char *dir, int kind, oguz_file_entry_t *out, size_t count, size_t max_items) {
    DIR *d = opendir(dir);
    if (!d) return count;
    struct dirent *ent;
    while (count < max_items && (ent = readdir(d)) != NULL) {
        if (!oguz_path_is_safe_name(ent->d_name)) continue;
        if (strlen(ent->d_name) >= OGUZ_STORAGE_NAME_BYTES) continue;
        bool match = false;
        if (kind == 0) match = oguz_path_has_ext(ent->d_name, ".wav") || oguz_path_has_ext(ent->d_name, ".mp3");
        else match = oguz_path_has_ext(ent->d_name, ".txt");
        if (!match) continue;

        char full[OGUZ_STORAGE_PATH_BYTES];
        if (!oguz_path_join(full, sizeof(full), dir, ent->d_name)) continue;
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 || (uint64_t)st.st_size > UINT32_MAX) continue;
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
    size_t count = scan_dir(OGUZ_SD_MOUNT_POINT, 0, out, 0, max_items);
    if (count < max_items) count = scan_dir(OGUZ_SD_MOUNT_POINT "/music", 0, out, count, max_items);
    if (count < max_items) count = scan_dir(OGUZ_SD_MOUNT_POINT "/oguz/medya", 0, out, count, max_items);
    qsort(out, count, sizeof(out[0]), compare_entries);
    return count;
}

size_t oguz_storage_list_notes(oguz_file_entry_t *out, size_t max_items) {
    if (!out || max_items == 0 || !s_mounted) return 0;
    size_t count = scan_dir(NOTES_DIR, 1, out, 0, max_items);
    qsort(out, count, sizeof(out[0]), compare_entries);
    return count;
}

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

static bool browser_text_file(const char *path) {
    struct stat st;
    return oguz_storage_browser_path(path) && oguz_path_has_ext(path, ".txt")
        && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

esp_err_t oguz_storage_read_text(const char *path, char *out, size_t cap, size_t *out_len) {
    if (!browser_text_file(path)) return ESP_ERR_INVALID_ARG;
    if (cap > OGUZ_NOTE_MAX_BYTES + 1) cap = OGUZ_NOTE_MAX_BYTES + 1;
    return read_bounded(path, out, cap, out_len);
}

esp_err_t oguz_storage_save_text(const char *path, const char *text, size_t len) {
    if (!s_mounted || !text || !browser_text_file(path)) return ESP_ERR_INVALID_ARG;
    if (len > OGUZ_NOTE_MAX_BYTES) return ESP_ERR_INVALID_SIZE;
    char temp_path[OGUZ_STORAGE_PATH_BYTES];
    if (snprintf(temp_path, sizeof(temp_path), "%s.tmp", path) >= (int)sizeof(temp_path)) {
        return ESP_ERR_INVALID_SIZE;
    }
    FILE *f = fopen(temp_path, "wb");
    if (!f) return ESP_FAIL;
    const size_t written = len ? fwrite(text, 1, len, f) : 0;
    const int close_rc = fclose(f);
    if (written != len || close_rc != 0) {
        remove(temp_path);
        return ESP_FAIL;
    }
    if (rename(temp_path, path) != 0) {
        remove(temp_path);
        return ESP_FAIL;
    }
    return ESP_OK;
}

bool oguz_storage_browser_path(const char *path) {
    if(!path||strlen(path)>=OGUZ_STORAGE_PATH_BYTES)return false;
    const size_t root=strlen(OGUZ_SD_MOUNT_POINT);
    if(strncmp(path,OGUZ_SD_MOUNT_POINT,root)||(path[root]&&path[root]!='/'))return false;
    const char *part=path+root;
    while(*part) {
        if(*part++!='/')return false;
        const char *end=strchr(part,'/');size_t n=end?(size_t)(end-part):strlen(part);
        if(!n||n>=OGUZ_STORAGE_NAME_BYTES)return false;
        char name[OGUZ_STORAGE_NAME_BYTES];memcpy(name,part,n);name[n]=0;
        if(!oguz_path_is_safe_name(name))return false;
        part+=n;
    }
    return true;
}
size_t oguz_storage_browse(const char *path,uint32_t offset,oguz_browser_entry_t *out,size_t cap,bool *more) {
    if(more)*more=false;
    if(!s_mounted||!out||!cap||!oguz_storage_browser_path(path))return 0;
    if(cap>OGUZ_STORAGE_MAX_ITEMS)cap=OGUZ_STORAGE_MAX_ITEMS;
    DIR *dir=opendir(path);if(!dir)return 0;
    size_t count=0;uint32_t skipped=0;struct dirent *entry;
    while((entry=readdir(dir))) {
        if(!oguz_path_is_safe_name(entry->d_name)||strlen(entry->d_name)>=OGUZ_STORAGE_NAME_BYTES)continue;
        char full[OGUZ_STORAGE_PATH_BYTES];struct stat st;
        if(!oguz_path_join(full,sizeof(full),path,entry->d_name))continue;
#ifdef ESP_PLATFORM
        if(stat(full,&st))continue; /* FAT has no symlinks. */
#else
        if(lstat(full,&st))continue;
#endif
        if(!S_ISDIR(st.st_mode)&&!S_ISREG(st.st_mode))continue;
        if(skipped<offset){skipped++;continue;}
        if(count==cap){if(more)*more=true;break;}
        oguz_browser_entry_t *item=&out[count++];memset(item,0,sizeof(*item));
        strcpy(item->file.name,entry->d_name);strcpy(item->file.path,full);
        item->directory=S_ISDIR(st.st_mode);
        item->file.size_bytes=st.st_size>UINT32_MAX?UINT32_MAX:(st.st_size<0?0:(uint32_t)st.st_size);
    }
    closedir(dir);return count;
}
