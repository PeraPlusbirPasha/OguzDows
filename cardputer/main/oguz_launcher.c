#include "oguz_launcher.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#if defined(ESP_PLATFORM)
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
static const char *TAG = "oguz_launcher";
#endif

/* --------------------------------------------------------------------------
 * Saf C yardımcıları (host testli)
 * -------------------------------------------------------------------------- */

static void skip_ws(const char **p, const char *end) {
    while (*p < end && (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r')) ++*p;
}

/* JSON dizesini çözer. \" \\ \/ \n \t \r desteklenir; \uXXXX sessizce atlanır. */
static bool parse_string(const char **p, const char *end, char *out, size_t cap) {
    skip_ws(p, end);
    if (*p >= end || **p != '"') return false;
    ++*p;
    size_t n = 0;
    while (*p < end) {
        const char c = **p;
        ++*p;
        if (c == '"') {
            if (out && cap) out[n < cap ? n : cap - 1u] = '\0';
            return true;
        }
        if (c == '\\') {
            if (*p >= end) return false;
            const char e = **p;
            ++*p;
            char d = 0;
            if (e == 'n') d = '\n';
            else if (e == 't') d = '\t';
            else if (e == 'r') d = '\r';
            else if (e == '"' || e == '\\' || e == '/') d = e;
            else if (e == 'u') {
                /* \uXXXX: yalnız ASCII aralığını koru, kalanı atla. */
                if (end - *p < 4) return false;
                unsigned code = 0;
                for (int i = 0; i < 4; ++i) {
                    const char h = (*p)[i];
                    code <<= 4;
                    if (h >= '0' && h <= '9') code |= (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') code |= (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') code |= (unsigned)(h - 'A' + 10);
                    else return false;
                }
                *p += 4;
                d = (code >= 0x20u && code < 0x7fu) ? (char)code : '?';
            } else {
                d = e;
            }
            if (out && n + 1u < cap) out[n++] = d;
            continue;
        }
        if ((unsigned char)c < 0x20u) return false;
        if (out && n + 1u < cap) out[n++] = c;
    }
    return false;
}

static bool key_is(const char *key, const char *a, const char *b, const char *c) {
    return !strcmp(key, a) || (b && !strcmp(key, b)) || (c && !strcmp(key, c));
}

/* Bir JSON nesnesini (açılış '{' işaretçisinden) çözer ve sonunu döndürür. */
static const char *parse_object(const char *p, const char *end, oguz_launcher_entry_t *out,
                                bool *has_name, bool *has_file) {
    char key[24];
    *has_name = false;
    *has_file = false;
    int depth = 0;
    while (p < end) {
        skip_ws(&p, end);
        if (p >= end) return p;
        if (*p == '{') { ++depth; ++p; continue; }
        if (*p == '}') { return depth > 1 ? (++p, p) : p + 1; }
        if (*p == '{' && depth > 1) { /* iç içe nesne: atla */
            int d = 1; ++p;
            while (p < end && d > 0) { if (*p == '{') ++d; else if (*p == '}') --d; ++p; }
            continue;
        }
        if (*p != '"') { ++p; continue; }
        const char *kstart = p;
        if (!parse_string(&p, end, key, sizeof(key))) { p = kstart + 1; continue; }
        skip_ws(&p, end);
        if (p >= end || *p != ':') continue;
        ++p;
        skip_ws(&p, end);
        if (p >= end) break;
        if (*p == '"') {
            char val[96];
            const char *vstart = p;
            if (!parse_string(&p, end, val, sizeof(val))) { p = vstart + 1; continue; }
            if (key_is(key, "name", "ad", "isim")) {
                snprintf(out->name, sizeof(out->name), "%.*s", (int)(sizeof(out->name) - 1u), val);
                *has_name = true;
            } else if (key_is(key, "file", "dosya", "url")) {
                snprintf(out->file, sizeof(out->file), "%.*s", (int)(sizeof(out->file) - 1u), val);
                *has_file = true;
            } else if (key_is(key, "desc", "aciklama", "description")) {
                snprintf(out->desc, sizeof(out->desc), "%.*s", (int)(sizeof(out->desc) - 1u), val);
            }
            continue;
        }
        /* Dize olmayan değer (sayı, bool, dizi, nesne) atlanır. */
        if (*p == '{' || *p == '[') {
            const char open = *p, close = open == '{' ? '}' : ']';
            int d = 0;
            while (p < end) {
                if (*p == '"') { if (!parse_string(&p, end, NULL, 0)) { ++p; } continue; }
                if (*p == open) ++d;
                else if (*p == close && --d == 0) { ++p; break; }
                ++p;
            }
            continue;
        }
        while (p < end && *p != ',' && *p != '}' && *p != ']') ++p;
    }
    return p;
}

size_t oguz_launcher_parse_manifest(const char *json, size_t len,
                                    oguz_launcher_entry_t *out, size_t max) {
    if (!json || !len || !out || !max) return 0;
    const char *p = json;
    const char *const end = json + len;
    size_t count = 0;
    while (p < end && count < max) {
        /* Nesne başlangıcını bul. */
        while (p < end && *p != '{') ++p;
        if (p >= end) break;
        oguz_launcher_entry_t e;
        memset(&e, 0, sizeof(e));
        bool has_name = false, has_file = false;
        (void)parse_object(p + 1, end, &e, &has_name, &has_file);
        if (has_name && e.name[0] && has_file && e.file[0]
            && oguz_launcher_resolve_path(e.file, e.path, sizeof(e.path))) {
            out[count++] = e;
        }
        /* Bir sonraki '{' aranır: böylece {"apps":[{...}]} gibi iç içe
         * kataloglardaki uygulama nesneleri de bulunur. */
        ++p;
    }
    return count;
}

bool oguz_launcher_resolve_path(const char *file, char *out, size_t cap) {
    if (!file || !file[0] || !out || cap < 16) return false;
    while (*file == ' ' || *file == '\t') ++file;
    if (!file[0]) return false;
    if (strstr(file, "..") || strchr(file, '\\') || strchr(file, '\n') || strchr(file, '\r')) return false;
    int n;
    if (file[0] == '/') {
        if (strncmp(file, "/sdcard/", 8) != 0) return false;
        n = snprintf(out, cap, "%s", file);
    } else {
        const char *rel = file;
        while (*rel == '/') ++rel;
        if (!rel[0] || strchr(rel, ':')) return false;
        n = snprintf(out, cap, "%s/%s", OGUZ_LAUNCHER_APPS_DIR, rel);
    }
    return n > 0 && (size_t)n < cap;
}

bool oguz_launcher_image_size_ok(size_t bytes) {
    /* Uygulama imajı en az 64 KiB; OTA yuvası 2 MiB. */
    return bytes >= OGUZ_LAUNCHER_MIN_IMAGE_BYTES && bytes <= (2u * 1024u * 1024u);
}

/* --------------------------------------------------------------------------
 * Cihaz tarafı: SD tarama + OTA ile başlatma
 * -------------------------------------------------------------------------- */
#if defined(ESP_PLATFORM)

static oguz_launcher_entry_t s_entries[OGUZ_LAUNCHER_MAX_ENTRIES];
static size_t s_count;
static bool s_reboot_pending;

void oguz_launcher_clear(void) {
    s_count = 0;
    memset(s_entries, 0, sizeof(s_entries));
}

size_t oguz_launcher_count(void) { return s_count; }

const oguz_launcher_entry_t *oguz_launcher_entry(size_t index) {
    return index < s_count ? &s_entries[index] : NULL;
}

size_t oguz_launcher_scan_manifest(void) {
    oguz_launcher_clear();
    FILE *f = fopen(OGUZ_LAUNCHER_MANIFEST_PATH, "rb");
    if (!f) return 0;
    /* 6 KiB'lık katalog yeterli; daha büyüğü okunmaz. Statik tampon UI
     * görev yığınından uzak dursun diye BSS'te tutulur. */
    static char buf[6144];
    const size_t n = fread(buf, 1, sizeof(buf) - 1u, f);
    fclose(f);
    buf[n] = '\0';
    s_count = oguz_launcher_parse_manifest(buf, n, s_entries, OGUZ_LAUNCHER_MAX_ENTRIES);
    ESP_LOGI(TAG, "magaza.json: %u uygulama", (unsigned)s_count);
    return s_count;
}

static bool has_bin_ext(const char *name) {
    const size_t n = strlen(name);
    return n > 4 && strcmp(name + n - 4, ".bin") == 0;
}

size_t oguz_launcher_scan_apps(void) {
    oguz_launcher_clear();
    DIR *d = opendir(OGUZ_LAUNCHER_APPS_DIR);
    if (!d) return 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && s_count < OGUZ_LAUNCHER_MAX_ENTRIES) {
        if (!has_bin_ext(ent->d_name)) continue;
        oguz_launcher_entry_t *e = &s_entries[s_count];
        snprintf(e->file, sizeof(e->file), "%s", ent->d_name);
        if (!oguz_launcher_resolve_path(ent->d_name, e->path, sizeof(e->path))) continue;
        struct stat st;
        if (stat(e->path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        /* Ad: uzantısız dosya adı (en çok 27 bayt). */
        size_t n = strlen(ent->d_name) - 4u;
        if (n >= sizeof(e->name)) n = sizeof(e->name) - 1u;
        memcpy(e->name, ent->d_name, n);
        e->name[n] = '\0';
        if (oguz_launcher_image_size_ok((size_t)st.st_size)) {
            snprintf(e->desc, sizeof(e->desc), "%u KiB · başlatmaya hazır",
                     (unsigned)((st.st_size + 1023) / 1024));
        } else {
            snprintf(e->desc, sizeof(e->desc), "%u KiB · geçerli OTA imajı değil",
                     (unsigned)((st.st_size + 1023) / 1024));
        }
        ++s_count;
    }
    closedir(d);
    ESP_LOGI(TAG, "SD apps: %u uygulama", (unsigned)s_count);
    return s_count;
}

esp_err_t oguz_launcher_launch(const char *path, char *msg, size_t cap) {
    s_reboot_pending = false;
    if (msg && cap) msg[0] = '\0';
    if (!path || strncmp(path, "/sdcard/", 8) != 0 || strstr(path, "..")) {
        if (msg && cap) snprintf(msg, cap, "Geçersiz uygulama yolu");
        return ESP_ERR_INVALID_ARG;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (msg && cap) snprintf(msg, cap, "Uygulama SD'de yok");
        return ESP_ERR_NOT_FOUND;
    }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); if (msg && cap) snprintf(msg, cap, "Dosya okunamadı"); return ESP_FAIL; }
    const long fsize = ftell(f);
    rewind(f);
    if (fsize < 0 || !oguz_launcher_image_size_ok((size_t)fsize)) {
        fclose(f);
        if (msg && cap) snprintf(msg, cap, "Geçerli OTA imajı değil (%ld B)", fsize);
        return ESP_ERR_INVALID_SIZE;
    }
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    if (!part) {
        fclose(f);
        if (msg && cap) snprintf(msg, cap, "Boş OTA yuvası yok");
        return ESP_ERR_NOT_FOUND;
    }
    if ((size_t)fsize > part->size) {
        fclose(f);
        if (msg && cap) snprintf(msg, cap, "İmaj OTA yuvasına sığmıyor");
        return ESP_ERR_INVALID_SIZE;
    }
    const esp_partition_t *running = esp_ota_get_running_partition();
    ESP_LOGW(TAG, "OTA başlatma: %s -> %s (%ld B)", path, part->label, fsize);
    esp_ota_handle_t handle = 0;
    esp_err_t err = esp_ota_begin(part, OTA_SIZE_UNKNOWN, &handle);
    if (err != ESP_OK) {
        fclose(f);
        if (msg && cap) snprintf(msg, cap, "OTA başlatılamadı: %s", esp_err_to_name(err));
        return err;
    }
    /* 4 KiB yığın yerine statik akış tamponu (PSRAM yok, UI görev yığını küçük). */
    static uint8_t io[4096];
    size_t remaining = (size_t)fsize;
    while (remaining > 0) {
        const size_t want = remaining < sizeof(io) ? remaining : sizeof(io);
        const size_t got = fread(io, 1, want, f);
        if (got != want) { err = ESP_ERR_INVALID_STATE; break; }
        err = esp_ota_write(handle, io, got);
        if (err != ESP_OK) break;
        remaining -= got;
    }
    fclose(f);
    if (err == ESP_OK) err = esp_ota_end(handle); /* imaj doğrulaması burada */
    else (void)esp_ota_abort(handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OTA yazma/doğrulama hatası: %s", esp_err_to_name(err));
        if (msg && cap) snprintf(msg, cap, "İmaj doğrulanamadı: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_ota_set_boot_partition(part);
    if (err != ESP_OK) {
        if (msg && cap) snprintf(msg, cap, "Önyükleme seçilemedi: %s", esp_err_to_name(err));
        return err;
    }
    s_reboot_pending = true;
    ESP_LOGI(TAG, "İmaj doğrulandı; önyükleme %s yuvasına ayarlandı (şu an %s)",
             part->label, running ? running->label : "?");
    if (msg && cap) snprintf(msg, cap, "İmaj doğrulandı · Enter: yeniden başlat");
    return ESP_OK;
}

bool oguz_launcher_reboot_pending(void) { return s_reboot_pending; }

void oguz_launcher_reboot_now(void) {
    if (!s_reboot_pending) return;
    ESP_LOGW(TAG, "Yeni uygulamaya geçmek için yeniden başlatılıyor");
    esp_restart();
}

#else /* host */

size_t oguz_launcher_scan_manifest(void) { return 0; }
size_t oguz_launcher_scan_apps(void) { return 0; }
size_t oguz_launcher_count(void) { return 0; }
const oguz_launcher_entry_t *oguz_launcher_entry(size_t index) { (void)index; return NULL; }
void oguz_launcher_clear(void) {}
bool oguz_launcher_reboot_pending(void) { return false; }
void oguz_launcher_reboot_now(void) {}

#endif
