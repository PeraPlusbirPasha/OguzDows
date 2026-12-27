#include "oguz_storage.h"
#include "oguz_cardputer_adv.h"
#include "oguz_path.h"
#include "oguz_rss.h"
#include "oguz_net.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "driver/sdmmc_host.h"
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"

/* Root plus two folder levels are listed; deeper nesting stays untouched. */
#define OGUZ_STORAGE_SCAN_DEPTH 2u

#define NOTES_DIR OGUZ_SD_MOUNT_POINT "/oguz/notlar"
#define M3U_PATH OGUZ_SD_MOUNT_POINT "/oguz/radyo.m3u"
/* Haberler Wi-Fi olmadan da görünsün: son başarılı RSS'in sınırlı kopyası. */
#define NEWS_CACHE_PATH OGUZ_SD_MOUNT_POINT "/oguz/haber.onbellek"
#define NEWS_CACHE_MAGIC "OGUZNEWS1"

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
                      : err == ESP_ERR_NOT_SUPPORTED ? "biçim desteklenmiyor (FAT32 gerekli)"
                      : err == ESP_FAIL ? "biçim FAT32 değil"
                      : esp_err_to_name(err);
    snprintf(s_last_error_text, sizeof(s_last_error_text), "SD: %s", why);
}

/* Her deneme için temiz bir SPI veri yolu. esp_vfs_fat_sdspi_mount() başarısız
 * olduğunda sdspi aygıtını ve bazı IDF sürümlerinde bus'ı da serbest bırakır;
 * eski kod bus'ı yalnızca ilk denemede kuruyor, 2. ve 3. saat hızı denemeleri
 * ölü bir bus'a takılıp "kart yok" sanıyordu. Bu, kart takılıyken SD
 * simgesinin hiç yanmamasının başlıca nedenlerinden biriydi. */
/* rc63: SPI veri yolu bir kez kurulur, frekans denemeleri ayni bus'u
 * kullanir. esp_vfs_fat_sdspi_mount() basarisizlikta cihazi kaldirir ama
 * veri yolunu birakmaz (bus caller sorumlulugundadir); her denemede
 * free+init yapmak parcali heap'te DMA tahsisini riske atiyordu. */
static void storage_heap_settle(void) {
    for (int i = 0; i < 3; ++i) {
        const size_t large = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (large < 8192u) break;
        void *probe = heap_caps_malloc(large - 1024u, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!probe) break;
        heap_caps_free(probe);
    }
    /* rc65: DMA havuzunu da birlestir; spi_bus_initialize DMA ister. */
    for (int i = 0; i < 3; ++i) {
        const size_t large = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
        if (large < 8192u) return;
        void *probe = heap_caps_malloc(large - 1024u, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
        if (!probe) return;
        heap_caps_free(probe);
    }
}

static esp_err_t sd_bus_ensure(void) {
    if (s_bus_ready) return ESP_OK;
    const spi_bus_config_t bus_cfg = {
        .mosi_io_num = OGUZ_SD_PIN_MOSI,
        .miso_io_num = OGUZ_SD_PIN_MISO,
        .sclk_io_num = OGUZ_SD_PIN_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096,
    };
    esp_err_t err = spi_bus_initialize(OGUZ_SD_SPI_HOST, &bus_cfg, SDSPI_DEFAULT_DMA);
    if (err == ESP_ERR_NO_MEM) {
        /* Parcali heap'te DMA kanali acilmayabilir: toparla, bir kez daha dene. */
        storage_heap_settle();
        err = spi_bus_initialize(OGUZ_SD_SPI_HOST, &bus_cfg, SDSPI_DEFAULT_DMA);
    }
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "SD SPI bus init failed: %s", esp_err_to_name(err));
        s_bus_ready = false;
        return err;
    }
    s_bus_ready = true;
    return ESP_OK;
}

static void sd_bus_release(void) {
    if (!s_bus_ready) return;
    (void)spi_bus_free(OGUZ_SD_SPI_HOST);
    s_bus_ready = false;
}

esp_err_t oguz_storage_mount(void) {
    if (s_mounted) return ESP_OK;

    /* 20 MHz is the fastest clock every microSD card accepts over SDSPI.
     * 40 MHz rejected a large share of cards, so the slot stays at 20 MHz and
     * steps down for worn or long-wired cards instead of failing the boot. */
    storage_heap_settle();
    static const uint32_t freqs[] = {SDMMC_FREQ_DEFAULT, 10000, SDMMC_FREQ_PROBING};
    esp_err_t err = ESP_FAIL;
    for (size_t i = 0; i < sizeof(freqs) / sizeof(freqs[0]); ++i) {
        err = sd_bus_ensure();
        if (err != ESP_OK) break;
        s_card = NULL;
        err = mount_at_freq(freqs[i]);
        if (err == ESP_OK) break;
        /* A failed attempt can leave the VFS path bound; free it before retry. */
        (void)esp_vfs_fat_unregister_path(OGUZ_SD_MOUNT_POINT);
        ESP_LOGW(TAG, "microSD mount at %u kHz failed: %s", (unsigned)freqs[i], esp_err_to_name(err));
        if (err == ESP_ERR_INVALID_STATE) {
            /* Bus/aygit takilmasi: yolu bir kez taze kurup ayni frekansi dene. */
            sd_bus_release();
            err = sd_bus_ensure();
            if (err == ESP_OK) {
                s_card = NULL;
                err = mount_at_freq(freqs[i]);
                if (err == ESP_OK) break;
                (void)esp_vfs_fat_unregister_path(OGUZ_SD_MOUNT_POINT);
                ESP_LOGW(TAG, "microSD mount retry at %u kHz failed: %s",
                         (unsigned)freqs[i], esp_err_to_name(err));
            }
        }
        if (i + 1u < sizeof(freqs) / sizeof(freqs[0])) vTaskDelay(pdMS_TO_TICKS(120));
    }
    if (err != ESP_OK) {
        /* rc65: bus kurulu kalir (oguz_storage_unmount birakir). Her
         * basarisizlikta serbest birakip yeniden kurmak, parcali
         * heap'te DMA tahsisini ESP_ERR_NO_MEM ("bellek yetersiz")
         * ile dusuruyordu; 5 sn'lik sondaj ayni DMA kanalini kullanir. */
        s_mounted = false;
        s_card = NULL;
        set_mount_error(err);
        ESP_LOGW(TAG, "no mountable microSD card (%s) heap=%u largest=%u",
                 esp_err_to_name(err), (unsigned)esp_get_free_heap_size(),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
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
    sd_bus_release();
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
        /* kind 2 = dosya yöneticisi: bütün dosyalar, 0 bayt olanlar dahil. */
        if (!S_ISREG(st.st_mode) || (kind != 2 && st.st_size <= 0)) continue;

        bool match = false;
        if (kind == 0) match = oguz_path_has_ext(ent->d_name, ".wav") || oguz_path_has_ext(ent->d_name, ".mp3");
        else if (kind == 1) match = oguz_path_has_ext(ent->d_name, ".txt");
        else match = true;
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

static size_t scan_dir_page(const char *dir, int kind, oguz_file_entry_t *out,
                            size_t max_items, size_t offset, size_t *total_out,
                            bool include_dirs) {
    DIR *d = opendir(dir);
    if (!d) {
        if (total_out) *total_out = 0;
        return 0;
    }
    size_t count = 0;
    size_t total = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (!ent->d_name[0] || ent->d_name[0] == '.') continue;
        if (!oguz_path_is_safe_name(ent->d_name)) continue;
        if (strlen(ent->d_name) >= OGUZ_STORAGE_NAME_BYTES) continue;

        char full[OGUZ_STORAGE_PATH_BYTES];
        if (!oguz_path_join(full, sizeof(full), dir, ent->d_name)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;

        if (S_ISDIR(st.st_mode)) {
            if (!include_dirs) continue;
            if (total >= offset && count < max_items && !already_listed(out, count, full)) {
                oguz_file_entry_t *slot = &out[count++];
                memset(slot, 0, sizeof(*slot));
                memcpy(slot->name, ent->d_name, strlen(ent->d_name) + 1u);
                snprintf(slot->path, sizeof(slot->path), "%s", full);
                slot->is_dir = true;
            }
            ++total;
            continue;
        }
        if (!S_ISREG(st.st_mode) || (kind != 2 && st.st_size <= 0)) continue;
        if (kind == 0 && !oguz_path_has_ext(ent->d_name, ".wav") && !oguz_path_has_ext(ent->d_name, ".mp3")) continue;
        if (kind == 1 && !oguz_path_has_ext(ent->d_name, ".txt")) continue;
        if (total >= offset && count < max_items && !already_listed(out, count, full)) {
            oguz_file_entry_t *slot = &out[count++];
            memset(slot, 0, sizeof(*slot));
            memcpy(slot->name, ent->d_name, strlen(ent->d_name) + 1u);
            snprintf(slot->path, sizeof(slot->path), "%s", full);
            slot->size_bytes = (uint32_t)st.st_size;
        }
        ++total;
    }
    closedir(d);
    if (total_out) *total_out = total;
    return count;
}

size_t oguz_storage_list_all(const char *dir, oguz_file_entry_t *out, size_t max_items) {
    return oguz_storage_list_all_page(dir, out, max_items, 0, NULL);
}

size_t oguz_storage_list_all_page(const char *dir, oguz_file_entry_t *out,
                                  size_t max_items, size_t offset, size_t *total_out) {
    if (total_out) *total_out = 0;
    if (!out || max_items == 0 || !s_mounted || !dir) return 0;
    const size_t root_len = strlen(OGUZ_SD_MOUNT_POINT);
    if (strncmp(dir, OGUZ_SD_MOUNT_POINT, root_len) != 0) return 0;
    if (dir[root_len] && dir[root_len] != '/') return 0;
    if (strstr(dir, "..") || strlen(dir) >= OGUZ_STORAGE_PATH_BYTES) return 0;
    size_t count = scan_dir_page(dir, 2, out, max_items, offset, total_out, true);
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


/* --------------------------------------------------------------------------
 * rc41 · MP3/WAV doğrulama ve çevrimdışı haber önbelleği
 * -------------------------------------------------------------------------- */

static const uint16_t MP3_BITRATES_V1[16] = {
    0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0
};
static const uint16_t MP3_BITRATES_V2[16] = {
    0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0
};
static const uint16_t MP3_RATES[3][4] = {
    {44100,48000,32000,0}, {22050,24000,16000,0}, {11025,12000,8000,0}
};

esp_err_t oguz_storage_probe_media(const char *path, oguz_media_probe_t *out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    snprintf(out->note, sizeof(out->note), "%s", "Bilinmeyen biçim");
    if (!s_mounted || !path || strstr(path, "..")
        || strncmp(path, OGUZ_SD_MOUNT_POINT "/", strlen(OGUZ_SD_MOUNT_POINT) + 1) != 0) {
        return ESP_ERR_INVALID_STATE;
    }
    FILE *f = fopen(path, "rb");
    if (!f) return ESP_ERR_NOT_FOUND;
    uint8_t buf[512];
    size_t got = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    if (got < 12) return ESP_ERR_INVALID_SIZE;

    if (!memcmp(buf, "RIFF", 4) && !memcmp(buf + 8, "WAVE", 4)) {
        out->kind = OGUZ_MEDIA_WAV;
        out->sample_rate = (uint32_t)buf[24] | ((uint32_t)buf[25] << 8)
                         | ((uint32_t)buf[26] << 16) | ((uint32_t)buf[27] << 24);
        out->channels = (uint16_t)(buf[22] | (buf[23] << 8));
        out->playable = out->sample_rate >= 8000 && out->sample_rate <= 48000
                        && (out->channels == 1 || out->channels == 2);
        snprintf(out->note, sizeof(out->note), "PCM WAV · %lu Hz", (unsigned long)out->sample_rate);
        return ESP_OK;
    }

    size_t off = 0;
    if (got >= 10 && !memcmp(buf, "ID3", 3)) {
        off = 10u + ((size_t)(buf[6] & 0x7f) << 21) + ((size_t)(buf[7] & 0x7f) << 14)
                  + ((size_t)(buf[8] & 0x7f) << 7) + (size_t)(buf[9] & 0x7f);
    }
    /* rc64: ID3v2 etiketi 512 bayti asarsa (kapak resmi) ilk kare pencerenin
     * disinda kalir ve gecerli MP3 "desteklenmeyen" gorunurdu; etiketi
     * atlayip ikinci pencereyi oku. */
    if (off >= got && got >= 10 && !memcmp(buf, "ID3", 3)) {
        FILE *f2 = fopen(path, "rb");
        if (f2) {
            if (fseek(f2, (long)off, SEEK_SET) == 0) {
                got = fread(buf, 1, sizeof(buf), f2);
                off = 0;
            }
            fclose(f2);
        }
    }
    for (size_t i = off; i + 4 <= got; ++i) {
        if (buf[i] != 0xff) continue;
        /* ADTS AAC-LC: 0xFFF sync, layer bits 00, profile 01. */
        if ((buf[i+1] & 0xf6u) == 0xf0u && ((buf[i+2] >> 6) & 3u) == 1u) {
            static const uint32_t rates[16] = {
                96000,88200,64000,48000,44100,32000,24000,22050,
                16000,12000,11025,8000,7350,0,0,0
            };
            out->kind = OGUZ_MEDIA_AAC;
            out->sample_rate = rates[(buf[i+2] >> 2) & 15u];
            out->channels = (uint16_t)(((buf[i+2] & 1u) << 2) | (buf[i+3] >> 6));
            /* Helix AAC yalnız canlı radyo akışında kullanılır; SD dosya
             * oynatıcı minimp3 + PCM WAV ile sınırlıdır. */
            out->playable = false;
            snprintf(out->note, sizeof(out->note), "AAC-LC · yalnız radyo akışı");
            return ESP_OK;
        }
        /* MPEG Layer III (minimp3): version!=1, layer==01. */
        const uint8_t ver = (uint8_t)((buf[i+1] >> 3) & 3u);
        const uint8_t layer = (uint8_t)((buf[i+1] >> 1) & 3u);
        if ((buf[i+1] & 0xe0u) == 0xe0u && ver != 1u && layer == 1u) {
            const uint8_t bi = (uint8_t)((buf[i+2] >> 4) & 15u);
            const uint8_t si = (uint8_t)((buf[i+2] >> 2) & 3u);
            if (bi && bi < 15 && si < 3) {
                const bool v1 = ver == 3u;
                out->kind = OGUZ_MEDIA_MP3;
                out->sample_rate = MP3_RATES[v1 ? 0 : (ver == 2u ? 1 : 2)][si];
                out->bitrate_kbps = v1 ? MP3_BITRATES_V1[bi] : MP3_BITRATES_V2[bi];
                out->channels = (buf[i+3] & 0xc0u) == 0xc0u ? 1 : 2;
                out->playable = true;
                snprintf(out->note, sizeof(out->note), "MP3 · %u kbps · %lu Hz",
                         (unsigned)out->bitrate_kbps, (unsigned long)out->sample_rate);
                return ESP_OK;
            }
        }
    }
    snprintf(out->note, sizeof(out->note), "%s", "Desteklenmeyen dosya (MP3/WAV değil)");
    out->kind = OGUZ_MEDIA_OTHER;
    return ESP_OK;
}

static bool cache_string_ok(const char *s, size_t cap) {
    for (size_t i = 0; i < cap; ++i) if (s[i] == '\0') return true;
    return false;
}

esp_err_t oguz_storage_news_cache_save(const oguz_rss_parser_t *feed, uint8_t source) {
    if (!s_mounted || !feed || feed->count > OGUZ_RSS_MAX_ITEMS) return ESP_ERR_INVALID_STATE;
    ensure_dir(OGUZ_SD_MOUNT_POINT "/oguz");
    FILE *f = fopen(NEWS_CACHE_PATH, "wb");
    if (!f) return ESP_FAIL;
    struct { char magic[10]; uint8_t source, version; } head;
    memset(&head, 0, sizeof(head));
    memcpy(head.magic, NEWS_CACHE_MAGIC, 9);
    head.source = source;
    head.version = 1;
    bool ok = fwrite(&head, 1, sizeof(head), f) == sizeof(head)
              && fwrite(feed, 1, sizeof(*feed), f) == sizeof(*feed);
    if (fclose(f) != 0) ok = false;
    if (!ok) (void)remove(NEWS_CACHE_PATH);
    return ok ? ESP_OK : ESP_FAIL;
}

esp_err_t oguz_storage_news_cache_load(oguz_rss_parser_t *feed, uint8_t *source) {
    if (!s_mounted || !feed) return ESP_ERR_INVALID_STATE;
    FILE *f = fopen(NEWS_CACHE_PATH, "rb");
    if (!f) return ESP_ERR_NOT_FOUND;
    struct { char magic[10]; uint8_t source, version; } head;
    oguz_rss_parser_t tmp;
    bool ok = fread(&head, 1, sizeof(head), f) == sizeof(head)
              && fread(&tmp, 1, sizeof(tmp), f) == sizeof(tmp);
    fclose(f);
    if (!ok || memcmp(head.magic, NEWS_CACHE_MAGIC, 9) || head.version != 1
        || head.source >= OGUZ_NEWS_SOURCES || tmp.count > OGUZ_RSS_MAX_ITEMS
        || !cache_string_ok(tmp.channel_title, sizeof(tmp.channel_title))) {
        (void)remove(NEWS_CACHE_PATH);
        return ESP_ERR_INVALID_CRC;
    }
    for (uint8_t i = 0; i < tmp.count; ++i) {
        if (!cache_string_ok(tmp.items[i].title, sizeof(tmp.items[i].title))
            || !cache_string_ok(tmp.items[i].date, sizeof(tmp.items[i].date))
            || !cache_string_ok(tmp.items[i].summary, sizeof(tmp.items[i].summary))
            || !cache_string_ok(tmp.items[i].link, sizeof(tmp.items[i].link))) {
            (void)remove(NEWS_CACHE_PATH);
            return ESP_ERR_INVALID_CRC;
        }
    }
    *feed = tmp;
    if (source) *source = head.source;
    return ESP_OK;
}
