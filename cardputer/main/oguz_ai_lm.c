#include "oguz_ai_lm.h"
#include "oguz_ai_tr_model.h"

#include <string.h>

#define OGUZ_AI_LM_MAX_WORDS   18u
#define OGUZ_AI_LM_PROMPT_TOKS 8u

typedef struct {
    char text[24];
    uint8_t len;
} lm_tok_t;

void oguz_ai_lm_info(oguz_ai_lm_info_t *out) {
    if (!out) return;
    out->sentences = (uint16_t)OGUZ_AI_LM_CORPUS_SENTENCES;
    out->vocab = (uint16_t)OGUZ_AI_LM_VOCAB_COUNT;
    out->edges = (uint16_t)OGUZ_AI_LM_EDGE_COUNT;
}

/* --------------------------------------------------------------------------
 * UTF-8 Türkçe küçük harf
 * -------------------------------------------------------------------------- */
static size_t append_byte(char *dst, size_t n, size_t cap, unsigned char b) {
    if (n + 1u < cap) dst[n++] = (char)b;
    return n;
}

/* src'yi Türkçe kurallarla küçük harfe çevirir (I→ı, İ→i, Ç→ç ...). */
static size_t tr_lower(const char *src, char *dst, size_t cap) {
    size_t n = 0;
    const unsigned char *p = (const unsigned char *)src;
    while (*p && n + 3u < cap) {
        const unsigned char c = p[0];
        if (c == 0x49u) { /* I -> ı (C4 B1) */
            n = append_byte(dst, n, cap, 0xC4u);
            n = append_byte(dst, n, cap, 0xB1u);
            ++p;
            continue;
        }
        if (c >= 'A' && c <= 'Z') { /* ASCII (I hariç) */
            dst[n++] = (char)(c + 32u);
            ++p;
            continue;
        }
        if (c == 0xC3u && p[1]) { /* Â/Î/Û/Ö/Ü */
            const unsigned char b = p[1];
            unsigned char out = b;
            if (b == 0x87u) out = 0xA7u; /* Ç -> ç */
            else if (b == 0x96u) out = 0xB6u; /* Ö -> ö */
            else if (b == 0x82u) out = 0xA2u; /* Â -> â */
            else if (b == 0x9Cu) out = 0xBCu; /* Ü -> ü */
            else if (b == 0x9Bu) out = 0xBBu; /* Û -> û */
            n = append_byte(dst, n, cap, 0xC3u);
            n = append_byte(dst, n, cap, out);
            p += 2;
            continue;
        }
        if (c == 0xC4u && p[1]) { /* Ğ/İ */
            const unsigned char b = p[1];
            unsigned char out = b;
            if (b == 0x9Eu) out = 0x9Fu; /* Ğ -> ğ */
            else if (b == 0xB0u) out = 0x69u; /* İ -> i (tek bayt) */
            n = append_byte(dst, n, cap, 0xC4u);
            if (out == 0x69u) dst[n - 1u] = 'i';
            else n = append_byte(dst, n, cap, out);
            p += 2;
            continue;
        }
        if (c == 0xC5u && p[1]) { /* Ş */
            const unsigned char b = p[1];
            const unsigned char out = (b == 0x9Eu) ? 0x9Fu : b; /* Ş -> ş */
            n = append_byte(dst, n, cap, 0xC5u);
            n = append_byte(dst, n, cap, out);
            p += 2;
            continue;
        }
        if (c == 0xCEu && p[1] == 0x8Eu) { /* Î -> î */
            n = append_byte(dst, n, cap, 0xC3u);
            n = append_byte(dst, n, cap, 0xAEu);
            p += 2;
            continue;
        }
        dst[n++] = (char)c;
        ++p;
    }
    dst[n] = '\0';
    return n;
}

/* İlk harfi büyütür (ASCII ve yaygın Türkçe küçük harfler). */
static void capitalize_first(char *s) {
    const unsigned char c = (unsigned char)s[0];
    if (!c) return;
    if (c >= 'a' && c <= 'z') { s[0] = (char)(c - 32u); return; }
    if (c == 0xC3u) {
        const unsigned char b = (unsigned char)s[1];
        if (b == 0xA7u) s[1] = (char)0x87u;      /* ç -> Ç */
        else if (b == 0xB6u) s[1] = (char)0x96u; /* ö -> Ö */
        else if (b == 0xBCu) s[1] = (char)0x9Cu; /* ü -> Ü */
        else if (b == 0xA2u) s[1] = (char)0x82u; /* â -> Â */
        else if (b == 0xAEu) s[1] = (char)0x8Eu; /* î -> Î */
        else if (b == 0xBBu) s[1] = (char)0x9Bu; /* û -> Û */
        return;
    }
    if (c == 0xC4u) {
        const unsigned char b = (unsigned char)s[1];
        if (b == 0x9Fu) s[1] = (char)0x9Eu;      /* ğ -> Ğ */
        else if (b == 0xB1u) s[1] = (char)0xB0u; /* ı -> I */
        return;
    }
    if (c == 0xC5u && (unsigned char)s[1] == 0x9Fu) {
        s[1] = (char)0x9Eu;                      /* ş -> Ş */
    }
}

/* --------------------------------------------------------------------------
 * Sözlük araması (468 girdi; doğrusal arama 8 MiB flaş üzerinde hızlıdır)
 * -------------------------------------------------------------------------- */
static bool is_tail_punct(unsigned char c) {
    return c == '.' || c == '?' || c == '!' || c == ',' || c == ';' || c == ':';
}

/* Kelimenin noktalama dışı çekirdek uzunluğu. */
static size_t core_len(const char *w) {
    size_t n = strlen(w);
    while (n > 0 && is_tail_punct((unsigned char)w[n - 1u])) --n;
    return n;
}

static int find_word(const char *tok, bool exact) {
    const size_t tl = strlen(tok);
    if (!tl) return -1;
    const size_t tc = core_len(tok);
    for (int i = 1; i < OGUZ_AI_LM_VOCAB_COUNT; ++i) {
        const char *w = OGUZ_AI_LM_WORDS[i];
        if (exact) {
            if (strcmp(w, tok) == 0) return i;
        } else if (tc > 0 && core_len(w) == tc && strncmp(w, tok, tc) == 0) {
            return i;
        }
    }
    return -1;
}

/* Prompt'u küçük harfe çevirip en çok OGUZ_AI_LM_PROMPT_TOKS kelimeye böler. */
static size_t tokenize_prompt(const char *prompt, lm_tok_t *toks, size_t max) {
    char low[192];
    tr_lower(prompt, low, sizeof(low));
    size_t count = 0;
    const char *p = low;
    while (*p && count < max) {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') ++p;
        size_t len = (size_t)(p - start);
        /* Baştaki ASCII noktalama ve tırnakları atla; çekirdek + sondaki .?! kalsın. */
        size_t lead = 0;
        while (lead < len && (unsigned char)start[lead] < 0x80u
               && !((start[lead] >= 'a' && start[lead] <= 'z')
                    || (start[lead] >= '0' && start[lead] <= '9')
                    || start[lead] == '\'')) {
            ++lead;
        }
        size_t end = len;
        while (end > lead && is_tail_punct((unsigned char)start[end - 1u])) --end;
        /* Sondaki noktalamadan yalnız ilkini (. ? !) tut. */
        char tail = 0;
        for (size_t i = end; i < len; ++i) {
            if (start[i] == '.' || start[i] == '?' || start[i] == '!') { tail = start[i]; break; }
        }
        size_t body = end - lead;
        if (body == 0) continue;
        lm_tok_t *t = &toks[count];
        if (body >= sizeof(t->text) - 1u) body = sizeof(t->text) - 2u;
        memcpy(t->text, start + lead, body);
        t->len = (uint8_t)body;
        if (tail) t->text[t->len++] = tail;
        t->text[t->len] = '\0';
        ++count;
    }
    return count;
}

static uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    if (x == 0) x = 0x6D2B79F5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static uint32_t mix_seed(uint32_t seed, const char *prompt) {
    uint32_t h = seed ? seed : 0x9E3779B9u;
    for (const unsigned char *p = (const unsigned char *)prompt; p && *p; ++p) {
        h ^= (uint32_t)*p;
        h *= 16777619u;
    }
    return h ? h : 0x1234567u;
}

static bool is_sentence_end(const char *w) {
    const size_t n = strlen(w);
    if (!n) return false;
    const char c = w[n - 1u];
    return c == '.' || c == '?' || c == '!';
}

/* Bağlam kelimesinin kenarlarından, son iki kelimeyi tekrar etmeyecek şekilde
 * ağırlıklı seçim yapar. Uygun kenar yoksa -1. */
static int pick_next(int ctx, int prev1, int prev2, uint32_t *rng) {
    const uint8_t cnt = OGUZ_AI_LM_ROW_START[ctx];
    if (!cnt) return -1;
    const uint16_t start = OGUZ_AI_LM_EDGE_START[ctx];
    uint32_t total = 0;
    for (uint8_t i = 0; i < cnt; ++i) {
        const uint16_t next = OGUZ_AI_LM_EDGES[start + i].next;
        if ((int)next == prev1 || (int)next == prev2) continue;
        total += OGUZ_AI_LM_EDGES[start + i].weight;
    }
    if (!total) return -1;
    uint32_t r = xorshift32(rng) % total;
    for (uint8_t i = 0; i < cnt; ++i) {
        const oguz_ai_lm_edge_t *e = &OGUZ_AI_LM_EDGES[start + i];
        if ((int)e->next == prev1 || (int)e->next == prev2) continue;
        if (r < e->weight) return (int)e->next;
        r -= e->weight;
    }
    return -1;
}

bool oguz_ai_lm_generate(const char *prompt, char *out, size_t cap, uint32_t seed) {
    if (!prompt || !out || cap < 16u) return false;
    out[0] = '\0';
    const char *q = prompt;

    lm_tok_t toks[OGUZ_AI_LM_PROMPT_TOKS];
    const size_t ntoks = tokenize_prompt(q, toks, OGUZ_AI_LM_PROMPT_TOKS);

    /* Prompt'taki son bilinen kelimeyi bağlam seç (cümle sonu kelimeler hariç). */
    int ctx = 0; /* 0 = <s> */
    for (size_t i = ntoks; i > 0; --i) {
        const lm_tok_t *t = &toks[i - 1u];
        int idx = find_word(t->text, true);
        if (idx < 0) idx = find_word(t->text, false);
        if (idx > 0 && OGUZ_AI_LM_ROW_START[idx] > 0) {
            ctx = idx;
            break;
        }
    }

    /* Tohum Türkçe küçük harfe çevrilmiş prompt'tan türetilir: "İSTANBUL" ile
     * "istanbul" aynı seed'de aynı sonucu verir. */
    char low_prompt[192];
    tr_lower(q, low_prompt, sizeof(low_prompt));
    uint32_t rng = mix_seed(seed, low_prompt);
    size_t used = 0;
    int prev1 = -1, prev2 = -1;

    /* Bağlam <s> değilse bağlam kelimesini de cümlenin başına koy. */
    if (ctx != 0) {
        const char *w = OGUZ_AI_LM_WORDS[ctx];
        size_t wl = strlen(w);
        if (wl + 2u >= cap) return false;
        memcpy(out, w, wl);
        out[wl] = '\0';
        used = wl;
        if (is_sentence_end(w)) {
            capitalize_first(out);
            return true;
        }
        prev1 = ctx;
    }

    for (unsigned step = 0; step < OGUZ_AI_LM_MAX_WORDS + (ctx != 0 ? 1u : 0u); ++step) {
        const int next = pick_next(ctx, prev1, prev2, &rng);
        if (next < 0) break;
        const char *w = OGUZ_AI_LM_WORDS[next];
        const size_t wl = strlen(w);
        const bool end = is_sentence_end(w);
        /* Ayraç: normalde boşluk; kesme işaretiyle başlayan parça varsa boşluksuz. */
        const bool glue = (w[0] == '\'');
        const size_t need = used + wl + (glue ? 0u : 1u) + 1u;
        if (need > cap) break;
        if (!glue) out[used++] = ' ';
        memcpy(out + used, w, wl);
        used += wl;
        out[used] = '\0';
        prev2 = prev1;
        prev1 = next;
        ctx = next;
        if (end) break;
    }

    if (!out[0]) return false;
    capitalize_first(out);
    return true;
}
