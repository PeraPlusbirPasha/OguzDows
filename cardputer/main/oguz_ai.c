#include "oguz_ai.h"

#include <stdio.h>
#include <string.h>

/* Türkçe UTF-8 karakterleri arama için ASCII küçük harfe katlar. */
static char fold_utf8_char(const char **p) {
    const unsigned char c0 = (unsigned char)(**p);
    if (c0 < 0x80u) {
        ++(*p);
        if (c0 >= 'A' && c0 <= 'Z') return (char)(c0 + 32u);
        return (char)c0;
    }
    const unsigned char c1 = (unsigned char)((*p)[1]);
    if (c1 == 0) {
        ++(*p);
        return ' ';
    }
    (*p) += 2;
    /* Ç/ç (C3 87 / C3 A7) */
    if (c0 == 0xC3u && (c1 == 0x87u || c1 == 0xA7u)) return 'c';
    /* Ö/ö (C3 96 / C3 B6) */
    if (c0 == 0xC3u && (c1 == 0x96u || c1 == 0xB6u)) return 'o';
    /* Ü/ü (C3 9C / C3 BC) */
    if (c0 == 0xC3u && (c1 == 0x9Cu || c1 == 0xBCu)) return 'u';
    /* Ğ/ğ (C4 9E / C4 9F) */
    if (c0 == 0xC4u && (c1 == 0x9Eu || c1 == 0x9Fu)) return 'g';
    /* İ/ı (C4 B0 / C4 B1) */
    if (c0 == 0xC4u && (c1 == 0xB0u || c1 == 0xB1u)) return 'i';
    /* Ş/ş (C5 9E / C5 9F) */
    if (c0 == 0xC5u && (c1 == 0x9Eu || c1 == 0x9Fu)) return 's';
    return ' ';
}

static bool is_word_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

static void fold_string(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    size_t n = 0;
    const char *p = src ? src : "";
    while (*p && n + 1u < cap) {
        dst[n++] = fold_utf8_char(&p);
    }
    dst[n] = '\0';
}

static uint16_t score_entry(const char *q_folded,
                            const char *title_folded,
                            const char *keys_folded,
                            const char *ans_folded) {
    uint16_t score = 0;
    const char *p = q_folded;
    while (*p) {
        while (*p && !is_word_char(*p)) ++p;
        if (!*p) break;
        char tok[32];
        size_t len = 0;
        while (*p && is_word_char(*p)) {
            if (len + 1u < sizeof(tok)) tok[len++] = *p;
            ++p;
        }
        tok[len] = '\0';
        if (len < 2u) continue;
        if (strstr(title_folded, tok)) score = (uint16_t)(score + 5u);
        if (strstr(keys_folded, tok))  score = (uint16_t)(score + 4u);
        if (strstr(ans_folded, tok))   score = (uint16_t)(score + 1u);
    }
    return score;
}

static void copy_trim(char *dst, size_t cap, const char *src, size_t len) {
    if (!dst || cap == 0) return;
    while (len > 0 && (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n')) {
        ++src;
        --len;
    }
    while (len > 0 && (src[len - 1u] == ' ' || src[len - 1u] == '\t' ||
                       src[len - 1u] == '\r' || src[len - 1u] == '\n')) {
        --len;
    }
    if (len >= cap) len = cap - 1u;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

bool oguz_ai_query_file(const char *kb_path, const char *question, oguz_ai_result_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!kb_path || !kb_path[0] || !question || !question[0]) return false;

    FILE *f = fopen(kb_path, "rb");
    if (!f) return false;

    char q_folded[128];
    fold_string(question, q_folded, sizeof(q_folded));

    char line[640];
    char title_raw[OGUZ_AI_MAX_TITLE_BYTES];
    char keys_raw[160];
    char ans_raw[OGUZ_AI_MAX_ANSWER_BYTES];
    char f_title[OGUZ_AI_MAX_TITLE_BYTES];
    char f_keys[160];
    char f_ans[OGUZ_AI_MAX_ANSWER_BYTES];

    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r' || line[0] == '\0') continue;
        const char *sep1 = strchr(line, '|');
        if (!sep1) continue;
        const char *sep2 = strchr(sep1 + 1, '|');
        if (!sep2) continue;

        copy_trim(title_raw, sizeof(title_raw), line, (size_t)(sep1 - line));
        copy_trim(keys_raw, sizeof(keys_raw), sep1 + 1, (size_t)(sep2 - (sep1 + 1)));
        copy_trim(ans_raw, sizeof(ans_raw), sep2 + 1, strlen(sep2 + 1));

        fold_string(title_raw, f_title, sizeof(f_title));
        fold_string(keys_raw, f_keys, sizeof(f_keys));
        fold_string(ans_raw, f_ans, sizeof(f_ans));

        const uint16_t sc = score_entry(q_folded, f_title, f_keys, f_ans);
        if (sc > out->score) {
            out->score = sc;
            out->found = true;
            copy_trim(out->title, sizeof(out->title), title_raw, strlen(title_raw));
            copy_trim(out->answer, sizeof(out->answer), ans_raw, strlen(ans_raw));
        }
    }
    fclose(f);
    return out->found;
}
