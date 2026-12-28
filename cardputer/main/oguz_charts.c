#include "oguz_charts.h"

#include <stdio.h>
#include <string.h>

/* Decode one JSON string starting at *p == '"'. Writes decoded bytes to
 * out (NUL-terminated, truncated at cap-1). Advances *p past the closing
 * quote. Returns false on malformed input. */
static bool json_string(const char **pp, const char *end, char *out, size_t cap) {
    const char *p = *pp;
    if (p >= end || *p != '"') return false;
    ++p;
    size_t o = 0;
    while (p < end && *p != '"') {
        unsigned char c = (unsigned char)*p;
        if (c == '\\' && p + 1 < end) {
            ++p;
            char e = *p;
            char simple = 0;
            switch (e) {
                case 'n': simple = '\n'; break;
                case 't': simple = '\t'; break;
                case 'r': simple = '\r'; break;
                case 'b': simple = '\b'; break;
                case 'f': simple = '\f'; break;
                case '"': simple = '"'; break;
                case '\\': simple = '\\'; break;
                case '/': simple = '/'; break;
                case 'u': {
                    if (p + 4 >= end) return false;
                    unsigned cp = 0;
                    for (int i = 1; i <= 4; ++i) {
                        char h = p[i];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                        else return false;
                    }
                    p += 4;
                    if (cp >= 0xD800u && cp <= 0xDBFFu && p + 6 < end && p[1] == '\\' && p[2] == 'u') {
                        unsigned lo = 0;
                        bool ok = true;
                        for (int i = 3; i <= 6; ++i) {
                            char h = p[i];
                            lo <<= 4;
                            if (h >= '0' && h <= '9') lo |= (unsigned)(h - '0');
                            else if (h >= 'a' && h <= 'f') lo |= (unsigned)(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') lo |= (unsigned)(h - 'A' + 10);
                            else { ok = false; break; }
                        }
                        if (ok && lo >= 0xDC00u && lo <= 0xDFFFu) {
                            cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
                            p += 6;
                        }
                    }
                    /* encode cp as UTF-8 (BMP + astral), '?' when hopeless */
                    char enc[4];
                    int elen;
                    if (cp == 0) { enc[0] = '?'; elen = 1; }
                    else if (cp < 0x80u) { enc[0] = (char)cp; elen = 1; }
                    else if (cp < 0x800u) { enc[0] = (char)(0xC0u | (cp >> 6)); enc[1] = (char)(0x80u | (cp & 0x3Fu)); elen = 2; }
                    else if (cp < 0x10000u) { enc[0] = (char)(0xE0u | (cp >> 12)); enc[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu)); enc[2] = (char)(0x80u | (cp & 0x3Fu)); elen = 3; }
                    else { enc[0] = (char)(0xF0u | (cp >> 18)); enc[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu)); enc[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu)); enc[3] = (char)(0x80u | (cp & 0x3Fu)); elen = 4; }
                    for (int i = 0; i < elen; ++i) { if (o + 1u < cap) out[o++] = enc[i]; }
                    ++p;
                    continue;
                }
                default: simple = e; break;
            }
            if (o + 1u < cap) out[o++] = simple;
            ++p;
            continue;
        }
        if (o + 1u < cap) out[o++] = (char)c;
        ++p;
    }
    if (p >= end) return false;
    *pp = p + 1; /* past closing quote */
    if (cap > 0) out[o] = '\0';
    return true;
}

/* Find `"key"` within [p,end), then parse its string/number value. */
static bool obj_string(const char *p, const char *end, const char *key, char *out, size_t cap) {
    size_t klen = strlen(key);
    for (const char *s = p; s + klen + 2 < end; ++s) {
        if (*s != '"') continue;
        const char *q = s + 1;
        size_t i = 0;
        while (q + i < end && q[i] != '"' && i < klen + 8u) ++i;
        if (i != klen || memcmp(q, key, klen) != 0 || q[i] != '"') continue;
        q += i + 1;
        while (q < end && (*q == ' ' || *q == '\t')) ++q;
        if (q >= end || *q != ':') continue;
        ++q;
        while (q < end && (*q == ' ' || *q == '\t')) ++q;
        if (q >= end || *q != '"') return false;
        return json_string(&q, end, out, cap);
    }
    return false;
}

static bool obj_int(const char *p, const char *end, const char *key, long *out) {
    size_t klen = strlen(key);
    for (const char *s = p; s + klen + 2 < end; ++s) {
        if (*s != '"') continue;
        const char *q = s + 1;
        size_t i = 0;
        while (q + i < end && q[i] != '"' && i < klen + 8u) ++i;
        if (i != klen || memcmp(q, key, klen) != 0 || q[i] != '"') continue;
        q += i + 1;
        while (q < end && (*q == ' ' || *q == '\t')) ++q;
        if (q >= end || *q != ':') continue;
        ++q;
        while (q < end && (*q == ' ' || *q == '\t')) ++q;
        if (q >= end || (*q < '0' || *q > '9')) return false;
        long v = 0;
        while (q < end && *q >= '0' && *q <= '9') { v = v * 10 + (*q - '0'); ++q; }
        *out = v;
        return true;
    }
    return false;
}

size_t oguz_charts_parse(const char *json, size_t len, oguz_chart_entry_t *out, size_t cap) {
    if (!json || !out || cap == 0 || len == 0) return 0;
    const char *p = json;
    const char *end = json + len;
    size_t kept = 0;
    while (p < end && kept < cap) {
        /* find next object start */
        while (p < end && *p != '{') ++p;
        if (p >= end) break;
        const char *obj = p;
        /* find matching close, string-aware (flat objects, but be safe) */
        int depth = 0;
        bool in_str = false, esc = false;
        const char *q = p;
        for (; q < end; ++q) {
            char c = *q;
            if (in_str) {
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == '"') in_str = false;
                continue;
            }
            if (c == '"') in_str = true;
            else if (c == '{') ++depth;
            else if (c == '}' && --depth == 0) { ++q; break; }
        }
        if (depth != 0) break;
        char name[48] = "";
        char url[256] = "";
        char codec_s[16] = "";
        long hls = 0;
        (void)obj_string(obj, q, "url_resolved", url, sizeof(url));
        (void)obj_string(obj, q, "name", name, sizeof(name));
        (void)obj_string(obj, q, "codec", codec_s, sizeof(codec_s));
        (void)obj_int(obj, q, "hls", &hls);
        bool playable = strcmp(codec_s, "MP3") == 0 || strcmp(codec_s, "AAC") == 0 ||
                        strcmp(codec_s, "AAC+") == 0 ||
                        (hls == 1 && strcmp(codec_s, "UNKNOWN") == 0);
        bool url_ok = strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0;
        if (playable && url_ok && name[0]) {
            bool dup = false;
            for (size_t i = 0; i < kept; ++i) {
                if (strcmp(out[i].name, name) == 0) { dup = true; break; }
            }
            if (!dup) {
                oguz_chart_entry_t *e = &out[kept++];
                memset(e, 0, sizeof(*e));
                snprintf(e->name, sizeof(e->name), "%s", name);
                snprintf(e->url, sizeof(e->url), "%s", url);
                e->codec = (strcmp(codec_s, "MP3") == 0) ? 1u : (codec_s[0] == 'A') ? 2u : 0u;
            }
        }
        p = q;
    }
    return kept;
}
