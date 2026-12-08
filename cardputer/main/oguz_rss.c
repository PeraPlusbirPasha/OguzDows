#include "oguz_rss.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

enum { CAP_NONE = 0, CAP_CHANNEL = 1, CAP_ITEM_TITLE = 2, CAP_ITEM_DATE = 3, CAP_SUMMARY = 4, CAP_LINK = 5 };

void oguz_rss_init(oguz_rss_parser_t *p) {
    if (p) memset(p, 0, sizeof(*p));
}

static void put_char(oguz_rss_parser_t *p, char c) {
    if (!p->_capture) return;
    char *dst;
    size_t cap;
    if (p->_capture == CAP_CHANNEL) {
        dst = p->channel_title; cap = sizeof(p->channel_title);
    } else if (p->_capture == CAP_ITEM_TITLE && p->count > 0) {
        dst = p->items[p->count - 1].title; cap = OGUZ_RSS_TITLE_BYTES;
    } else if (p->_capture == CAP_ITEM_DATE && p->count > 0) {
        dst = p->items[p->count - 1].date; cap = OGUZ_RSS_DATE_BYTES;
    } else if (p->_capture == CAP_SUMMARY && p->count > 0) {
        dst=p->items[p->count-1].summary; cap=sizeof(p->items[0].summary);
    } else if (p->_capture == CAP_LINK && p->count > 0) {
        dst=p->items[p->count-1].link; cap=sizeof(p->items[0].link);
    } else {
        return;
    }
    size_t len = strlen(dst);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
        if (len == 0 || dst[len - 1] == ' ') return;
        c = ' ';
    } else if ((unsigned char)c < 0x20) {
        return;
    }
    if (len + 1 >= cap) {
        p->truncated = true;
        return;
    }
    dst[len] = c;
    dst[len + 1] = '\0';
}

static void put_codepoint(oguz_rss_parser_t *p, uint32_t cp) {
    if (cp == 0 || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
    if (cp >= 0x10000) { put_char(p, ' '); return; } /* 14px font is BMP-only */
    if (cp < 0x80) {
        put_char(p, (char)cp);
    } else if (cp < 0x800) {
        put_char(p, (char)(0xc0 | (cp >> 6)));
        put_char(p, (char)(0x80 | (cp & 0x3f)));
    } else {
        put_char(p, (char)(0xe0 | (cp >> 12)));
        put_char(p, (char)(0x80 | ((cp >> 6) & 0x3f)));
        put_char(p, (char)(0x80 | (cp & 0x3f)));
    }
}

static void end_entity(oguz_rss_parser_t *p) {
    p->_entity[p->_entity_len] = '\0';
    const char *e = p->_entity;
    p->_in_entity = false;
    p->_entity_len = 0;
    if (strcmp(e, "amp") == 0) put_char(p, '&');
    else if (strcmp(e, "lt") == 0) put_char(p, '<');
    else if (strcmp(e, "gt") == 0) put_char(p, '>');
    else if (strcmp(e, "quot") == 0) put_char(p, '"');
    else if (strcmp(e, "apos") == 0) put_char(p, '\'');
    else if (strcmp(e, "nbsp") == 0) put_char(p, ' ');
    else if (e[0] == '#') {
        const bool hex = e[1] == 'x' || e[1] == 'X';
        char *end = NULL;
        const unsigned long v = strtoul(e + (hex ? 2 : 1), &end, hex ? 16 : 10);
        put_codepoint(p, (end && *end == '\0') ? (uint32_t)v : '?');
    }
}

/* Compose the decomposed Turkish glyphs supported by our UI font. Also drop
 * incomplete/invalid UTF-8 sequences left by a bounded capture at its edge. */
static void normalize_turkish(char *s) {
    size_t read = 0, write = 0;
    const size_t length = strlen(s);
    while (read < length) {
        const unsigned char c = (unsigned char)s[read];
        if (read + 2 < length && (unsigned char)s[read + 1] == 0xcc) {
            const unsigned char mark = (unsigned char)s[read + 2];
            uint16_t composed = 0;
            if (mark == 0xa7) { /* cedilla */
                if (c == 'C') composed = 0x00c7;
                if (c == 'c') composed = 0x00e7;
                if (c == 'S') composed = 0x015e;
                if (c == 's') composed = 0x015f;
            } else if (mark == 0x86) { /* breve */
                if (c == 'G') composed = 0x011e;
                if (c == 'g') composed = 0x011f;
            } else if (mark == 0x87 && c == 'I') composed = 0x0130;
            else if (mark == 0x88) { /* diaeresis */
                if (c == 'O') composed = 0x00d6;
                if (c == 'o') composed = 0x00f6;
                if (c == 'U') composed = 0x00dc;
                if (c == 'u') composed = 0x00fc;
            }
            if (composed) {
                s[write++] = (char)(0xc0u | (composed >> 6));
                s[write++] = (char)(0x80u | (composed & 0x3fu));
                read += 3;
                continue;
            }
        }
        size_t bytes = c < 0x80 ? 1u : c >= 0xc2 && c <= 0xdf ? 2u
            : c >= 0xe0 && c <= 0xef ? 3u : c >= 0xf0 && c <= 0xf4 ? 4u : 0u;
        if (bytes == 0) { ++read; continue; }
        if (read + bytes > length) break;
        bool valid = true;
        for (size_t j = 1; j < bytes; ++j)
            if (((unsigned char)s[read + j] & 0xc0u) != 0x80u) valid = false;
        if (bytes >= 3) {
            const unsigned char second = (unsigned char)s[read + 1];
            if ((c == 0xe0 && second < 0xa0) || (c == 0xed && second >= 0xa0)
                || (c == 0xf0 && second < 0x90) || (c == 0xf4 && second >= 0x90)) valid = false;
        }
        if (!valid) { ++read; continue; }
        memmove(s + write, s + read, bytes); write += bytes; read += bytes;
    }
    s[write] = '\0';
}

static void trim(char *s) {
    normalize_turkish(s);
    size_t len = strlen(s);
    while (len > 0 && s[len - 1] == ' ') s[--len] = '\0';
}

static void format_date(char *s) {
    /* RFC 822: "Sat, 05 Dec 2026 18:51:00 +0300" -> "05 Dec 2026 18:51" */
    const char *start = strstr(s, ", ");
    if (start) start += 2;
    else start = s;
    if (start != s) memmove(s, start, strlen(start) + 1);
    trim(s);
    const size_t len = strlen(s);
    /* DD Mon YYYY HH:MM:SS ... (20+ chars) */
    if (len >= 20 && s[2] == ' ' && s[6] == ' ' && s[11] == ' ' && s[14] == ':' && s[17] == ':') {
        s[17] = '\0';
    } else if (len >= 16 && s[4] == '-' && s[7] == '-' && s[10] == 'T' && s[13] == ':') {
        /* ISO 8601: 2026-12-05T18:51:00Z -> keep YYYY-MM-DD HH:MM */
        s[10] = ' ';
        s[16] = '\0';
    }
}

static void tag_open(oguz_rss_parser_t *p, const char *name) {
    if (strcmp(name, "item") == 0 || strcmp(name, "entry") == 0) {
        if (p->_in_item) return;
        if (p->count >= OGUZ_RSS_MAX_ITEMS) {
            p->truncated = true;
            return;
        }
        memset(&p->items[p->count], 0, sizeof(p->items[0]));
        p->count++;
        p->_in_item = true;
        p->_have_item_title = false;
        p->_have_item_date = false;
        return;
    }
    if (strcmp(name, "title") == 0) {
        if (p->_in_item) {
            if (!p->_have_item_title) p->_capture = CAP_ITEM_TITLE;
        } else if (p->count == 0 && !p->channel_title[0]) {
            p->_capture = CAP_CHANNEL;
        }
    } else if (p->_in_item && (!strcmp(name,"description") || !strcmp(name,"summary"))
        && p->count && !p->items[p->count-1].summary[0]) {
        p->_capture=CAP_SUMMARY;
    } else if (p->_in_item && !strcmp(name,"link") && p->count && !p->items[p->count-1].link[0]) {
        p->_capture=CAP_LINK;
    } else if (p->_in_item && !p->_have_item_date
               && (strcmp(name, "pubdate") == 0 || strcmp(name, "updated") == 0
                   || strcmp(name, "published") == 0 || strcmp(name, "dc:date") == 0)) {
        p->_capture = CAP_ITEM_DATE;
    }
}

static void tag_close(oguz_rss_parser_t *p, const char *name) {
    if (strcmp(name, "item") == 0 || strcmp(name, "entry") == 0) {
        if (p->_in_item && p->count > 0) {
            oguz_rss_item_t *it = &p->items[p->count - 1];
            trim(it->title);
            format_date(it->date);
            if (!it->title[0]) p->count--;
        }
        p->_in_item = false;
        p->_have_item_title = false;
        p->_have_item_date = false;
    } else if (strcmp(name, "title") == 0) {
        if (p->_capture == CAP_ITEM_TITLE) {
            p->_have_item_title = true;
        } else if (p->_capture == CAP_CHANNEL) {
            trim(p->channel_title);
        }
    } else if (p->_capture == CAP_ITEM_DATE
               && (strcmp(name, "pubdate") == 0 || strcmp(name, "updated") == 0
                   || strcmp(name, "published") == 0 || strcmp(name, "dc:date") == 0)) {
        p->_have_item_date = true;
    }
    if ((p->_capture == CAP_SUMMARY && (!strcmp(name,"description") || !strcmp(name,"summary")))
        || (p->_capture == CAP_LINK && !strcmp(name,"link"))
        || (p->_capture == CAP_ITEM_TITLE && strcmp(name, "title") == 0)
        || (p->_capture == CAP_CHANNEL && strcmp(name, "title") == 0)
        || (p->_capture == CAP_ITEM_DATE
            && (strcmp(name, "pubdate") == 0 || strcmp(name, "updated") == 0
                || strcmp(name, "published") == 0 || strcmp(name, "dc:date") == 0))) {
        p->_capture = CAP_NONE;
    }
}

void oguz_rss_feed(oguz_rss_parser_t *p, const char *chunk, size_t length) {
    if (!p || !chunk) return;
    for (size_t i = 0; i < length; ++i) {
        const char c = chunk[i];

        if (p->_in_entity) {
            if (c == ';') {
                end_entity(p);
                continue;
            } else if ((size_t)p->_entity_len + 1u < sizeof(p->_entity)
                       && (isalnum((unsigned char)c) || (c == '#' && p->_entity_len == 0))) {
                p->_entity[p->_entity_len++] = c;
                continue;
            } else {
                put_char(p,'&');
                for (uint8_t j=0;j<p->_entity_len;++j) put_char(p,p->_entity[j]);
                p->_in_entity = false;
                p->_entity_len = 0;
            }
        }

        switch (p->_state) {
            case OGUZ_XML_TEXT:
                if (c == '<') {
                    p->_state = OGUZ_XML_LT;
                    p->_closing = false;
                } else if (c == '&' && p->_capture) {
                    p->_in_entity = true;
                    p->_entity_len = 0;
                } else if (p->_capture) {
                    put_char(p, c);
                }
                break;

            case OGUZ_XML_LT:
                if (c == '/') {
                    p->_closing = true;
                } else if (c == '?') {
                    p->_state = OGUZ_XML_PI;
                } else if (c == '!') {
                    p->_state = OGUZ_XML_BANG;
                    p->_bang_len = 0;
                    p->_brackets = 0;
                } else if (isalpha((unsigned char)c)) {
                    p->_tag_len = 0;
                    p->_tag[p->_tag_len++] = (char)tolower((unsigned char)c);
                    p->_state = OGUZ_XML_TAG_NAME;
                } else {
                    if (p->_capture) put_char(p, '<');
                    p->_state = OGUZ_XML_TEXT;
                    if (c != '<') { if (p->_capture) put_char(p, c); }
                }
                break;

            case OGUZ_XML_TAG_NAME:
                if (c == '>') {
                    p->_tag[p->_tag_len] = '\0';
                    if (p->_closing) tag_close(p, p->_tag);
                    else tag_open(p, p->_tag);
                    p->_state = OGUZ_XML_TEXT;
                } else if (c == '/') {
                    p->_tag[p->_tag_len] = '\0';
                    memcpy(p->_open_tag, p->_tag, (size_t)p->_tag_len + 1);
                    if (!p->_closing) tag_open(p, p->_open_tag);
                    p->_state = OGUZ_XML_TAG_ATTR;
                } else if (isspace((unsigned char)c)) {
                    p->_tag[p->_tag_len] = '\0';
                    memcpy(p->_open_tag, p->_tag, (size_t)p->_tag_len + 1);
                    if (!p->_closing) tag_open(p, p->_open_tag);
                    p->_state = OGUZ_XML_TAG_ATTR;
                } else if ((size_t)p->_tag_len + 1u < sizeof(p->_tag)) {
                    p->_tag[p->_tag_len++] = (char)tolower((unsigned char)c);
                }
                break;

            case OGUZ_XML_TAG_ATTR:
                if (c == '"' || c == '\'') {
                    p->_quote = c;
                    p->_state = OGUZ_XML_TAG_QUOTE;
                    p->_brackets = 0;
                } else if (c == '/') {
                    p->_brackets = 1; /* possible self-closing "/>" */
                } else if (c == '>') {
                    if (p->_open_tag[0] && p->_brackets == 1) {
                        tag_close(p, p->_open_tag);
                    }
                    p->_open_tag[0] = '\0';
                    p->_brackets = 0;
                    p->_state = OGUZ_XML_TEXT;
                } else if (!isspace((unsigned char)c)) {
                    p->_brackets = 0;
                }
                break;

            case OGUZ_XML_TAG_QUOTE:
                if (c == p->_quote) p->_state = OGUZ_XML_TAG_ATTR;
                break;

            case OGUZ_XML_PI:
                if (c == '>') p->_state = OGUZ_XML_TEXT;
                break;

            case OGUZ_XML_BANG:
                if (c == '-' && p->_bang_len == 0) {
                    p->_bang[p->_bang_len++] = '-';
                } else if (c == '-' && p->_bang_len == 1 && p->_bang[0] == '-') {
                    p->_state = OGUZ_XML_COMMENT;
                    p->_brackets = 0;
                } else if (p->_bang_len < 7) {
                    p->_bang[p->_bang_len++] = c;
                    p->_bang[p->_bang_len] = '\0';
                    if (p->_bang_len == 7) {
                        if (memcmp(p->_bang, "[CDATA[", 7) == 0) {
                            p->_state = OGUZ_XML_CDATA;
                            p->_brackets = 0;
                            p->_cdata_html = false;
                        } else {
                            p->_state = OGUZ_XML_PI; /* DOCTYPE etc. */
                        }
                    }
                } else {
                    p->_state = OGUZ_XML_PI;
                }
                break;

            case OGUZ_XML_COMMENT:
                if (c == '-') {
                    p->_brackets = (p->_brackets < 2) ? (uint8_t)(p->_brackets + 1) : 2;
                } else if (c == '>' && p->_brackets >= 2) {
                    p->_state = OGUZ_XML_TEXT;
                } else {
                    p->_brackets = 0;
                }
                break;

            case OGUZ_XML_CDATA_OPEN:
                p->_state = OGUZ_XML_TEXT;
                break;

            case OGUZ_XML_CDATA:
                if (c == ']' && !p->_cdata_html) {
                    p->_brackets = (p->_brackets < 2) ? (uint8_t)(p->_brackets + 1) : 2;
                    break;
                }
                if (p->_brackets >= 2 && c == '>') {
                    p->_state = OGUZ_XML_TEXT;
                    p->_brackets = 0;
                    break;
                }
                while (p->_brackets > 0) {
                    put_char(p, ']');
                    p->_brackets--;
                }
                /* Strip accidental HTML markup inside CDATA titles. */
                if (c == '<') { p->_cdata_html = true; break; }
                if (p->_cdata_html) { if (c == '>') p->_cdata_html = false; break; }
                if (p->_capture && c=='&') { p->_in_entity=true; p->_entity_len=0; }
                else if (p->_capture) put_char(p, c);
                break;
        }
    }
}

void oguz_rss_finish(oguz_rss_parser_t *p) {
    if (!p) return;
    if (p->_in_entity) end_entity(p);
    trim(p->channel_title);
    for (uint8_t i = 0; i < p->count; ++i) {
        trim(p->items[i].title);
        format_date(p->items[i].date);
        trim(p->items[i].summary);
        /* Entities can reveal HTML after XML parsing; render text only. */
        bool tag=false; size_t w=0;
        for (size_t r=0; p->items[i].summary[r]; ++r) {
            char ch=p->items[i].summary[r];
            if (ch=='<') { tag=true; continue; }
            if (ch=='>') { tag=false; continue; }
            if (!tag) p->items[i].summary[w++]=ch;
        }
        p->items[i].summary[w]=0;
        trim(p->items[i].link);
        if (strncmp(p->items[i].link,"https://",8)) p->items[i].link[0]=0;
    }
}
