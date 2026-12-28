#include "oguz_m3u.h"

#include <ctype.h>
#include <string.h>

bool oguz_m3u_valid_stream_url(const char *url) {
    if (!url) return false;
    const bool https = strncmp(url, "https://", 8) == 0;
    if (!https && strncmp(url, "http://", 7) != 0) return false;
    const size_t scheme = https ? 8u : 7u;
    const size_t len = strlen(url);
    if (len < scheme + 4u || len >= OGUZ_M3U_URL_BYTES) return false;
    const char *host_start = url + scheme;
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
    /* HLS/AAC is accepted. DASH remains unsupported. */
    for (size_t i=0; i+4<=len; ++i)
        if (url[i]=='.' && tolower((unsigned char)url[i+1])=='m'
            && tolower((unsigned char)url[i+2])=='p' && tolower((unsigned char)url[i+3])=='d') return false;
    return true;
}

bool oguz_m3u_valid_https_url(const char *url) {
    return url && strncmp(url, "https://", 8) == 0 && oguz_m3u_valid_stream_url(url);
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
        if (!oguz_m3u_valid_stream_url(url)) {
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

int oguz_m3u_first_url(const char *body, size_t len, char *out, size_t cap) {
    if (!body || !out || cap == 0) return 0;
    out[0] = '\0';
    size_t pos = 0;
    int lines = 0;
    bool hls_body = false;
    char first[320] = "";
    while (pos < len && lines < 400) {
        size_t end = pos;
        while (end < len && body[end] != '\n') ++end;
        const char *line = body + pos;
        size_t llen = end - pos;
        pos = end + 1;
        ++lines;
        while (llen > 0 && isspace((unsigned char)*line)) { ++line; --llen; }
        while (llen > 0 && isspace((unsigned char)line[llen - 1])) --llen;
        if (llen == 0) continue;
        if (line[0] == '#') {
            if ((llen >= 17 && memcmp(line, "#EXT-X-STREAM-INF", 17) == 0) ||
                (llen >= 20 && memcmp(line, "#EXT-X-TARGETDURATION", 20) == 0) ||
                (llen >= 21 && memcmp(line, "#EXT-X-MEDIA-SEQUENCE", 21) == 0))
                hls_body = true;
            continue;
        }
        if (line[0] == '[') continue; /* .pls bolum basligi */
        if (first[0]) continue;
        const char *hit = NULL;
        for (size_t i = 0; i + 4 <= llen; ++i) {
            if ((line[i] == 'h' || line[i] == 'H') && (line[i+1] == 't' || line[i+1] == 'T') &&
                (line[i+2] == 't' || line[i+2] == 'T') && (line[i+3] == 'p' || line[i+3] == 'P')) { hit = line + i; break; }
        }
        const char *src = hit ? hit : line;
        size_t slen = (size_t)((line + llen) - src);
        if (!hit && memchr(line, '=', llen) != NULL) continue; /* File1=... */
        while (slen > 0 && isspace((unsigned char)src[slen - 1])) --slen;
        if (slen == 0) continue;
        if (slen >= sizeof(first)) slen = sizeof(first) - 1;
        memcpy(first, src, slen);
        first[slen] = '\0';
    }
    if (hls_body) return -1;
    if (!first[0]) return 0;
    size_t fl = strlen(first);
    if (fl >= cap) fl = cap - 1;
    memcpy(out, first, fl);
    out[fl] = '\0';
    return 1;
}

bool oguz_icy_title(const char *block, size_t len, char *out, size_t cap) {
    if (!block || !out || cap == 0) return false;
    out[0] = '\0';
    static const char kKey[] = "StreamTitle=";
    const size_t klen = sizeof(kKey) - 1;
    if (len < klen) return false;
    const char *p = NULL;
    for (size_t i = 0; i + klen <= len; ++i) {
        if (memcmp(block + i, kKey, klen) == 0) { p = block + i + klen; break; }
    }
    if (!p) return false;
    const char *end = block + len;
    char quote = 0;
    if (p < end && (*p == '\'' || *p == '"')) quote = *p++;
    const char *stop = p;
    while (stop < end) {
        if (quote && *stop == quote) break;
        if (*stop == ';') break;
        ++stop;
    }
    while (p < stop && (*p == ' ' || *p == '\t')) ++p;
    while (stop > p && (stop[-1] == ' ' || stop[-1] == '\t' || stop[-1] == '\r')) --stop;
    size_t n = (size_t)(stop - p);
    if (n >= cap) n = cap - 1;
    memcpy(out, p, n);
    out[n] = '\0';
    return n > 0;
}
