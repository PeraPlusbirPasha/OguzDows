#include "oguz_path.h"

#include <ctype.h>
#include <string.h>

bool oguz_path_is_safe_name(const char *name) {
    if (!name || !name[0] || strlen(name) > 96) return false;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return false;
    for (const unsigned char *p = (const unsigned char *)name; *p; ++p) {
        if (*p < 0x20 || *p == 0x7f || *p == '/' || *p == '\\' || *p == ':') return false;
    }
    return true;
}

bool oguz_path_join(char *out, size_t out_cap, const char *dir, const char *name) {
    if (!out || out_cap == 0 || !dir || !oguz_path_is_safe_name(name)) return false;
    if (strstr(dir, "..") != NULL) return false;
    const size_t dl = strlen(dir);
    const bool slash = dl > 0 && dir[dl - 1] != '/';
    if (dl + (slash ? 1u : 0u) + strlen(name) + 1 > out_cap) return false;
    memcpy(out, dir, dl);
    size_t pos = dl;
    if (slash) out[pos++] = '/';
    strcpy(out + pos, name);
    return true;
}

bool oguz_path_has_ext(const char *name, const char *ext) {
    if (!name || !ext) return false;
    const size_t nl = strlen(name), el = strlen(ext);
    if (el == 0 || nl <= el) return false;
    const char *tail = name + nl - el;
    for (size_t i = 0; i < el; ++i) {
        if (tolower((unsigned char)tail[i]) != tolower((unsigned char)ext[i])) return false;
    }
    return true;
}

void oguz_path_basename(const char *path, char *out, size_t out_cap) {
    if (!out || out_cap == 0) return;
    out[0] = '\0';
    if (!path) return;
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    size_t len = strlen(base);
    if (len >= out_cap) len = out_cap - 1;
    memcpy(out, base, len);
    out[len] = '\0';
}
