#include "oguz_mlaunch.h"

#include <stdio.h>
#include <string.h>

/* Yerleşik kürasyon (rc51): M5Launcher'ın Cardputer ADV sürümü gerçek
 * sürüm adresiyle doğrudan indirilebilir kayıt olarak durur; diğer
 * oyunlar için .bin adresi uydurulmuyor, kullanıcı magaza.json'a yazar. */
static const oguz_mlaunch_entry_t kBuiltin[] = {
    {"M5Launcher (Cardputer ADV)",
     "https://github.com/bmorcelli/Launcher/releases/download/3.1.0/Launcher-m5stack-cardputer.bin",
     "Ayrı firmware · USB/web ile flaşla"},
    {"Cardputer Doom (MAX)", "https://github.com/MAXXTANG/CardPuterAdvancedDoom/releases",
     ".bin URL'sini magaza.json'a ekle"},
    {"Pocket Apocalypse", "https://github.com/therezor/pocket-apocalypse/releases",
     "therezor portu; .bin URL ekle"},
    {"M5Cardputer Doom", "https://github.com/romalik/m5cardputer_doom/releases",
     "romalik portu; .bin URL ekle"},
};

size_t oguz_mlaunch_builtin(oguz_mlaunch_entry_t *out, size_t max_entries) {
    if (!out || max_entries == 0) return 0;
    size_t n = sizeof(kBuiltin) / sizeof(kBuiltin[0]);
    if (n > max_entries) n = max_entries;
    memcpy(out, kBuiltin, n * sizeof(out[0]));
    return n;
}

bool oguz_mlaunch_is_bin_url(const char *url) {
    if (!url || strncmp(url, "https://", 8) != 0) return false;
    const size_t len = strlen(url);
    return len > 12u && strcmp(url + len - 4u, ".bin") == 0;
}

bool oguz_mlaunch_dest_path(const char *url, char *out, size_t cap) {
    if (!out || cap < 16u || !oguz_mlaunch_is_bin_url(url)) return false;
    if (strstr(url, "..") != NULL) return false;
    const char *file = strrchr(url, '/');
    if (!file || !file[1]) return false;
    ++file;
    /* Sorgu/yol ayırıcıları hedefe sızmasın: yalnız dosya adı kullanılır. */
    char cleaned[64];
    size_t len = 0;
    for (const char *p = file; *p && *p != '?' && *p != '#'; ++p) {
        const unsigned char c = (unsigned char)*p;
        if (c <= 0x20u || c == '/' || c == '\\') return false;
        if (len + 1u >= sizeof(cleaned)) return false;
        cleaned[len++] = (char)c;
    }
    cleaned[len] = '\0';
    if (strstr(cleaned, "..") != NULL) return false;
    const int n = snprintf(out, cap, "%s/%s", OGUZ_SD_APPS_DIR, cleaned);
    return n > 0 && (size_t)n < cap;
}

static bool extract_field(const char *line, const char *key, char *dst, size_t cap) {
    char pat[16];
    const int n = snprintf(pat, sizeof(pat), "\"%s\"", key);
    if (n <= 0 || (size_t)n >= sizeof(pat)) return false;
    const char *p = strstr(line, pat);
    if (!p) return false;
    p += (size_t)n;
    while (*p == ' ' || *p == '\t' || *p == ':') ++p;
    if (*p != '"') return false;
    ++p;
    size_t out_len = 0;
    while (*p && *p != '"' && out_len + 1u < cap) {
        if (*p == '\\' && p[1]) ++p;
        dst[out_len++] = *p++;
    }
    dst[out_len] = '\0';
    return out_len > 0;
}

size_t oguz_mlaunch_load_json(const char *path, oguz_mlaunch_entry_t *out, size_t max_entries) {
    if (!out || max_entries == 0) return 0;
    if (!path || !path[0]) path = OGUZ_MLAUNCH_JSON_PATH;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t count = 0;
    char line[384];
    while (fgets(line, sizeof(line), f) && count < max_entries) {
        if (!strstr(line, "\"url\"")) continue;
        oguz_mlaunch_entry_t *e = &out[count];
        memset(e, 0, sizeof(*e));
        if (!extract_field(line, "name", e->name, sizeof(e->name))) continue;
        if (!extract_field(line, "url", e->url, sizeof(e->url))) continue;
        if (strncmp(e->url, "https://", 8) != 0) continue;
        if (!extract_field(line, "note", e->note, sizeof(e->note))) {
            snprintf(e->note, sizeof(e->note), "%s", "SD .bin paketi");
        }
        bool duplicate = false;
        for (size_t i = 0; i < count; ++i) {
            if (strcmp(out[i].url, e->url) == 0 || strcmp(out[i].name, e->name) == 0) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            memset(e, 0, sizeof(*e));
            continue;
        }
        ++count;
    }
    fclose(f);
    return count;
}
