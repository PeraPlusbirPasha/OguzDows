#include "oguz_m3u.h"

#include <ctype.h>
#include <string.h>

bool oguz_m3u_valid_https_url(const char *url) {
    if (!url || strncmp(url, "https://", 8) != 0) return false;
    const size_t len = strlen(url);
    if (len < 12 || len >= OGUZ_M3U_URL_BYTES) return false;
    const char *host_start = url + 8;
    const char *host_end = host_start;
    while (*host_end && *host_end != '/' && *host_end != '?' && *host_end != '#') {
        const unsigned char c = (unsigned char)*host_end;
        if (!isalnum(c) && c != '.' && c != '-' && c != ':' && c != '[' && c != ']') return false;
        ++host_end;
    }
    if (host_end == host_start) return false;
    for (const char *p = url; *p; ++p) {
        const unsigned char c = (unsigned char)*p;
        if (c <= 0x20 || c == 0x7f || c == '\\' || c == '"' || c == '\'' || c == '<' || c == '>') return false;
    }
    /* Reject HLS/DASH manifests and local file references: this build decodes MP3 only. */
    for (const char *p = url; *p; ++p) {
        if ((p[0] == '.' && tolower((unsigned char)p[1]) == 'm' && tolower((unsigned char)p[2]) == '3'
             && tolower((unsigned char)p[3]) == 'u' && p[4] == '8')
            || (p[0] == '.' && tolower((unsigned char)p[1]) == 'm' && tolower((unsigned char)p[2]) == 'p'
                && tolower((unsigned char)p[3]) == 'd')
            || (tolower((unsigned char)p[0]) == 'f' && tolower((unsigned char)p[1]) == 'i'
                && tolower((unsigned char)p[2]) == 'l' && tolower((unsigned char)p[3]) == 'e' && p[4] == ':')) {
            return false;
        }
    }
    return true;
}

static void copy_trimmed(char *dst, size_t cap, const char *start, size_t len) {
    while (len > 0 && isspace((unsigned char)*start)) { ++start; --len; }
    while (len > 0 && isspace((unsigned char)start[len - 1])) --len;
    if (len >= cap) len = cap - 1;
    memcpy(dst, start, len);
    dst[len] = '\0';
}

size_t oguz_m3u_parse(const char *text, size_t length, oguz_m3u_entry_t *out, size_t max_entries) {
    if (!text || !out || max_entries == 0) return 0;
    size_t count = 0, pos = 0;
    char pending_name[OGUZ_M3U_NAME_BYTES] = "";
    while (pos < length && count < max_entries) {
        size_t end = pos;
        while (end < length && text[end] != '\n') ++end;
        const char *line = text + pos;
        size_t len = end - pos;
        if (len > 0 && line[len - 1] == '\r') --len;
        while (len > 0 && isspace((unsigned char)*line)) { ++line; --len; }
        pos = end + 1;
        if (len == 0) continue;
        if (line[0] == '#') {
            if (len > 10 && memcmp(line, "#EXTINF:", 8) == 0) {
                const char *comma = memchr(line + 8, ',', len - 8);
                if (comma) copy_trimmed(pending_name, sizeof(pending_name), comma + 1,
                                        (size_t)(line + len - (comma + 1)));
            }
            continue;
        }
        char url[OGUZ_M3U_URL_BYTES];
        copy_trimmed(url, sizeof(url), line, len);
        if (!oguz_m3u_valid_https_url(url)) {
            pending_name[0] = '\0';
            continue;
        }
        oguz_m3u_entry_t *entry = &out[count++];
        memset(entry, 0, sizeof(*entry));
        memcpy(entry->url, url, strlen(url) + 1);
        if (pending_name[0]) {
            memcpy(entry->name, pending_name, strlen(pending_name) + 1);
        } else {
            const char *host = url + 8;
            size_t host_len = strcspn(host, "/:");
            if (host_len >= sizeof(entry->name)) host_len = sizeof(entry->name) - 1;
            memcpy(entry->name, host, host_len);
            entry->name[host_len] = '\0';
        }
        pending_name[0] = '\0';
    }
    return count;
}
