#include "oguz_tts.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

/* --------------------------------------------------------------------------
 * Harf → sesbirimi (Türkçe, UTF-8 duyarlı)
 * ------------------------------------------------------------------------ */

static void ph_push(uint8_t *out, size_t cap, size_t *n, uint8_t ph) {
    if (!out || *n >= cap) return;
    out[(*n)++] = ph;
}

static void ph_word(const char *word, uint8_t *out, size_t cap, size_t *n);

/* Bir sonraki UTF-8 kod noktasını çözer; tüketilen bayt sayısını döner. */
static size_t utf8_next(const char *s, uint32_t *cp) {
    const unsigned char c = (unsigned char)s[0];
    if (c < 0x80u) { *cp = c; return 1u; }
    if ((c & 0xE0u) == 0xC0u && s[1] != '\0') {
        *cp = ((uint32_t)(c & 0x1Fu) << 6u) | (uint32_t)((unsigned char)s[1] & 0x3Fu);
        return 2u;
    }
    if ((c & 0xF0u) == 0xE0u && s[1] != '\0' && s[2] != '\0') {
        *cp = ((uint32_t)(c & 0x0Fu) << 12u) |
              ((uint32_t)((unsigned char)s[1] & 0x3Fu) << 6u) |
              (uint32_t)((unsigned char)s[2] & 0x3Fu);
        return 3u;
    }
    *cp = 0xFFFD;
    return 1u;
}

/* Tek kod noktasını sesbirim(ler)e çevirir. */
static void ph_cp(uint32_t cp, uint8_t *out, size_t cap, size_t *n) {
    switch (cp) {
        case 'a': case 'A': ph_push(out, cap, n, OGUZ_TTS_PH_A); break;
        case 'e': case 'E': ph_push(out, cap, n, OGUZ_TTS_PH_E); break;
        case 0x131: /* ı */ case 'I': ph_push(out, cap, n, OGUZ_TTS_PH_I); break;
        case 'i': case 0x130: /* İ */ ph_push(out, cap, n, OGUZ_TTS_PH_IP); break;
        case 'o': case 'O': ph_push(out, cap, n, OGUZ_TTS_PH_O); break;
        case 0xF6: case 0xD6: ph_push(out, cap, n, OGUZ_TTS_PH_OE); break;
        case 'u': case 'U': ph_push(out, cap, n, OGUZ_TTS_PH_U); break;
        case 0xFC: case 0xDC: ph_push(out, cap, n, OGUZ_TTS_PH_UU); break;
        case 'p': case 'P': ph_push(out, cap, n, OGUZ_TTS_PH_P); break;
        case 'b': case 'B': ph_push(out, cap, n, OGUZ_TTS_PH_B); break;
        case 't': case 'T': ph_push(out, cap, n, OGUZ_TTS_PH_T); break;
        case 'd': case 'D': ph_push(out, cap, n, OGUZ_TTS_PH_D); break;
        case 'k': case 'K': case 'q': case 'Q': ph_push(out, cap, n, OGUZ_TTS_PH_K); break;
        case 'g': case 'G': ph_push(out, cap, n, OGUZ_TTS_PH_G); break;
        case 0x11F: case 0x11E: ph_push(out, cap, n, OGUZ_TTS_PH_GH); break;
        case 'f': case 'F': ph_push(out, cap, n, OGUZ_TTS_PH_F); break;
        case 'v': case 'V': case 'w': case 'W': ph_push(out, cap, n, OGUZ_TTS_PH_V); break;
        case 's': case 'S': ph_push(out, cap, n, OGUZ_TTS_PH_S); break;
        case 'z': case 'Z': ph_push(out, cap, n, OGUZ_TTS_PH_Z); break;
        case 0x15F: case 0x15E: ph_push(out, cap, n, OGUZ_TTS_PH_SH); break;
        case 'j': case 'J': ph_push(out, cap, n, OGUZ_TTS_PH_ZH); break;
        case 'h': case 'H': ph_push(out, cap, n, OGUZ_TTS_PH_H); break;
        case 'm': case 'M': ph_push(out, cap, n, OGUZ_TTS_PH_M); break;
        case 'n': case 'N': ph_push(out, cap, n, OGUZ_TTS_PH_N); break;
        case 'l': case 'L': ph_push(out, cap, n, OGUZ_TTS_PH_L); break;
        case 'r': case 'R': ph_push(out, cap, n, OGUZ_TTS_PH_R); break;
        case 'y': case 'Y': ph_push(out, cap, n, OGUZ_TTS_PH_Y); break;
        case 0xE7: case 0xC7: ph_push(out, cap, n, OGUZ_TTS_PH_CH); break;
        case 'c': case 'C': ph_push(out, cap, n, OGUZ_TTS_PH_J); break;
        case 'x': case 'X':
            ph_push(out, cap, n, OGUZ_TTS_PH_K);
            ph_push(out, cap, n, OGUZ_TTS_PH_S);
            break;
        default: break;
    }
}

static const char *const kUnits[10] = {"", "bir", "iki", "üç", "dört", "beş", "altı", "yedi", "sekiz", "dokuz"};
static const char *const kTens[10] = {"", "on", "yirmi", "otuz", "kırk", "elli", "altmış", "yetmiş", "seksen", "doksan"};

static void ph_number(unsigned v, uint8_t *out, size_t cap, size_t *n) {
    if (v >= 1000000u) {
        ph_number(v / 1000000u, out, cap, n);
        ph_word("milyon", out, cap, n);
        v %= 1000000u;
        if (v) ph_push(out, cap, n, OGUZ_TTS_PH_PAUSE);
    }
    if (v >= 1000u) {
        if (v / 1000u > 1u) ph_number(v / 1000u, out, cap, n);
        ph_word("bin", out, cap, n);
        v %= 1000u;
        if (v) ph_push(out, cap, n, OGUZ_TTS_PH_PAUSE);
    }
    if (v >= 100u) {
        if (v / 100u > 1u) ph_number(v / 100u, out, cap, n);
        ph_word("yüz", out, cap, n);
        v %= 100u;
        if (v) ph_push(out, cap, n, OGUZ_TTS_PH_PAUSE);
    }
    if (v >= 10u) {
        ph_word(kTens[v / 10u], out, cap, n);
        v %= 10u;
        if (v) ph_push(out, cap, n, OGUZ_TTS_PH_PAUSE);
    }
    if (v > 0u) ph_word(kUnits[v], out, cap, n);
    if (v == 0u && *n == 0u) ph_word("sıfır", out, cap, n);
}

static void ph_word(const char *word, uint8_t *out, size_t cap, size_t *n) {
    const char *p = word;
    while (p && *p != '\0') {
        uint32_t cp = 0;
        const size_t adv = utf8_next(p, &cp);
        const size_t before = *n;
        ph_cp(cp, out, cap, n);
        /* Çift harfleri tek sese indir (örn. "ww") ama ünlü tekrarını koru. */
        if (*n > before && *n >= 2u && out[*n - 1u] == out[*n - 2u]) {
            const uint8_t id = out[*n - 1u];
            if (id < OGUZ_TTS_PH_A) --(*n);
        }
        p += adv;
    }
}

size_t oguz_tts_to_phonemes(const char *text, uint8_t *out, size_t cap) {
    if (!text || !out || cap == 0u) return 0u;
    size_t n = 0u;
    bool in_word = false;
    const char *p = text;
    while (*p != '\0') {
        uint32_t cp = 0;
        const size_t adv = utf8_next(p, &cp);
        if (cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r') {
            if (in_word) { ph_push(out, cap, &n, OGUZ_TTS_PH_PAUSE); in_word = false; }
        } else if (cp == '.' || cp == '!' || cp == '?' || cp == ':') {
            ph_push(out, cap, &n, OGUZ_TTS_PH_SENT);
            in_word = false;
        } else if (cp == ',' || cp == ';' || cp == '(' || cp == ')') {
            ph_push(out, cap, &n, OGUZ_TTS_PH_COMMA);
            in_word = false;
        } else if (cp >= '0' && cp <= '9') {
            unsigned v = 0u;
            const char *q = p;
            while (*q >= '0' && *q <= '9') { v = v * 10u + (unsigned)(*q - '0'); ++q; }
            if (in_word) ph_push(out, cap, &n, OGUZ_TTS_PH_PAUSE);
            ph_number(v, out, cap, &n);
            in_word = true;
            p = q;
            continue;
        } else {
            const size_t before = n;
            ph_cp(cp, out, cap, &n);
            if (n > before) {
                if (in_word && n >= 2u && out[n - 1u] == out[n - 2u] && out[n - 1u] < OGUZ_TTS_PH_A) --n;
                in_word = true;
            }
        }
        p += adv;
    }
    return n;
}

/* --------------------------------------------------------------------------
 * Formant sentezi (16 kHz)
 * ------------------------------------------------------------------------ */

#define TTS_FS 16000.0f
#define TTS_CHUNK 256u

typedef struct {
    float f1, f2, f3;       /* rezonatör merkez frekansları (Hz) */
    float bw1, bw2, bw3;    /* bant genişlikleri (Hz) */
    float a1, a2, a3;       /* formant kazançları */
    float voiced;           /* 0..1 testere (ses teli) karışımı */
    float noise;            /* 0..1 gürültü karışımı */
    float amp;              /* genel kazanç */
    unsigned dur_ms;
} ph_spec_t;

static void vowel_spec(ph_spec_t *sp, float f1, float f2, float f3) {
    sp->f1 = f1; sp->f2 = f2; sp->f3 = f3;
    sp->bw1 = 90.0f; sp->bw2 = 130.0f; sp->bw3 = 200.0f;
    sp->a1 = 1.0f; sp->a2 = 0.55f; sp->a3 = 0.28f;
    sp->voiced = 1.0f; sp->noise = 0.0f; sp->amp = 0.9f; sp->dur_ms = 95u;
}

static void spec_for(uint8_t id, const float last_vowel[3], ph_spec_t *sp) {
    memset(sp, 0, sizeof(*sp));
    switch (id) {
        case OGUZ_TTS_PH_PAUSE: sp->dur_ms = 45u; return;
        case OGUZ_TTS_PH_COMMA: sp->dur_ms = 130u; return;
        case OGUZ_TTS_PH_SENT: sp->dur_ms = 260u; return;
        case OGUZ_TTS_PH_A: vowel_spec(sp, 730.0f, 1090.0f, 2440.0f); return;
        case OGUZ_TTS_PH_E: vowel_spec(sp, 530.0f, 1840.0f, 2480.0f); return;
        case OGUZ_TTS_PH_I: vowel_spec(sp, 320.0f, 880.0f, 2240.0f); return;
        case OGUZ_TTS_PH_IP: vowel_spec(sp, 280.0f, 2300.0f, 3010.0f); sp->dur_ms = 85u; return;
        case OGUZ_TTS_PH_O: vowel_spec(sp, 570.0f, 850.0f, 2410.0f); sp->dur_ms = 100u; return;
        case OGUZ_TTS_PH_OE: vowel_spec(sp, 440.0f, 1420.0f, 2510.0f); return;
        case OGUZ_TTS_PH_U: vowel_spec(sp, 300.0f, 840.0f, 2240.0f); return;
        case OGUZ_TTS_PH_UU: vowel_spec(sp, 240.0f, 2120.0f, 2810.0f); sp->dur_ms = 85u; return;
        case OGUZ_TTS_PH_GH: /* önceki ünlüyü yumuşak uzat */
            sp->f1 = last_vowel[0]; sp->f2 = last_vowel[1]; sp->f3 = last_vowel[2];
            sp->bw1 = 80.0f; sp->bw2 = 120.0f; sp->bw3 = 200.0f;
            sp->a1 = 0.8f; sp->a2 = 0.4f; sp->a3 = 0.2f;
            sp->voiced = 1.0f; sp->amp = 0.6f; sp->dur_ms = 55u; return;
        case OGUZ_TTS_PH_P: case OGUZ_TTS_PH_T: case OGUZ_TTS_PH_K:
            sp->f1 = 1600.0f; sp->f2 = 2800.0f; sp->f3 = 4200.0f;
            sp->bw1 = 300.0f; sp->bw2 = 400.0f; sp->bw3 = 500.0f;
            sp->a1 = 0.25f; sp->a2 = 0.5f; sp->a3 = 0.4f;
            sp->noise = 1.0f; sp->amp = (id == OGUZ_TTS_PH_T) ? 0.85f : 0.65f;
            sp->dur_ms = 70u; return;
        case OGUZ_TTS_PH_B: case OGUZ_TTS_PH_D: case OGUZ_TTS_PH_G:
            sp->f1 = 1400.0f; sp->f2 = 2400.0f; sp->f3 = 3800.0f;
            sp->bw1 = 250.0f; sp->bw2 = 350.0f; sp->bw3 = 450.0f;
            sp->a1 = 0.35f; sp->a2 = 0.45f; sp->a3 = 0.3f;
            sp->voiced = 0.45f; sp->noise = 0.85f; sp->amp = 0.6f; sp->dur_ms = 60u; return;
        case OGUZ_TTS_PH_F:
            sp->f1 = 5200.0f; sp->f2 = 6800.0f; sp->f3 = 8000.0f;
            sp->bw1 = 600.0f; sp->bw2 = 700.0f; sp->bw3 = 800.0f;
            sp->a1 = 0.7f; sp->a2 = 0.35f; sp->a3 = 0.15f;
            sp->noise = 1.0f; sp->amp = 0.5f; sp->dur_ms = 85u; return;
        case OGUZ_TTS_PH_V:
            sp->f1 = 450.0f; sp->f2 = 5200.0f; sp->f3 = 6800.0f;
            sp->bw1 = 120.0f; sp->bw2 = 600.0f; sp->bw3 = 700.0f;
            sp->a1 = 0.5f; sp->a2 = 0.45f; sp->a3 = 0.2f;
            sp->voiced = 0.5f; sp->noise = 0.9f; sp->amp = 0.5f; sp->dur_ms = 75u; return;
        case OGUZ_TTS_PH_S:
            sp->f1 = 4300.0f; sp->f2 = 6100.0f; sp->f3 = 7900.0f;
            sp->bw1 = 500.0f; sp->bw2 = 700.0f; sp->bw3 = 900.0f;
            sp->a1 = 0.9f; sp->a2 = 0.5f; sp->a3 = 0.25f;
            sp->noise = 1.0f; sp->amp = 0.7f; sp->dur_ms = 95u; return;
        case OGUZ_TTS_PH_Z:
            sp->f1 = 400.0f; sp->f2 = 4300.0f; sp->f3 = 6100.0f;
            sp->bw1 = 120.0f; sp->bw2 = 500.0f; sp->bw3 = 700.0f;
            sp->a1 = 0.45f; sp->a2 = 0.6f; sp->a3 = 0.3f;
            sp->voiced = 0.45f; sp->noise = 0.95f; sp->amp = 0.65f; sp->dur_ms = 85u; return;
        case OGUZ_TTS_PH_SH:
            sp->f1 = 1800.0f; sp->f2 = 2600.0f; sp->f3 = 4600.0f;
            sp->bw1 = 350.0f; sp->bw2 = 450.0f; sp->bw3 = 600.0f;
            sp->a1 = 0.8f; sp->a2 = 0.6f; sp->a3 = 0.35f;
            sp->noise = 1.0f; sp->amp = 0.8f; sp->dur_ms = 105u; return;
        case OGUZ_TTS_PH_ZH:
            sp->f1 = 450.0f; sp->f2 = 1900.0f; sp->f3 = 2700.0f;
            sp->bw1 = 130.0f; sp->bw2 = 400.0f; sp->bw3 = 500.0f;
            sp->a1 = 0.5f; sp->a2 = 0.55f; sp->a3 = 0.3f;
            sp->voiced = 0.5f; sp->noise = 0.9f; sp->amp = 0.65f; sp->dur_ms = 90u; return;
        case OGUZ_TTS_PH_CH:
            sp->f1 = 1900.0f; sp->f2 = 2800.0f; sp->f3 = 4700.0f;
            sp->bw1 = 400.0f; sp->bw2 = 500.0f; sp->bw3 = 650.0f;
            sp->a1 = 0.85f; sp->a2 = 0.6f; sp->a3 = 0.35f;
            sp->noise = 1.0f; sp->amp = 0.85f; sp->dur_ms = 95u; return;
        case OGUZ_TTS_PH_J:
            sp->f1 = 450.0f; sp->f2 = 2000.0f; sp->f3 = 2900.0f;
            sp->bw1 = 140.0f; sp->bw2 = 420.0f; sp->bw3 = 550.0f;
            sp->a1 = 0.55f; sp->a2 = 0.5f; sp->a3 = 0.3f;
            sp->voiced = 0.55f; sp->noise = 0.9f; sp->amp = 0.7f; sp->dur_ms = 80u; return;
        case OGUZ_TTS_PH_H:
            sp->f1 = 730.0f; sp->f2 = 1090.0f; sp->f3 = 2440.0f;
            sp->bw1 = 250.0f; sp->bw2 = 350.0f; sp->bw3 = 500.0f;
            sp->a1 = 0.4f; sp->a2 = 0.25f; sp->a3 = 0.12f;
            sp->noise = 1.0f; sp->amp = 0.35f; sp->dur_ms = 70u; return;
        case OGUZ_TTS_PH_M:
            sp->f1 = 250.0f; sp->f2 = 1000.0f; sp->f3 = 2200.0f;
            sp->bw1 = 90.0f; sp->bw2 = 160.0f; sp->bw3 = 260.0f;
            sp->a1 = 0.9f; sp->a2 = 0.3f; sp->a3 = 0.15f;
            sp->voiced = 1.0f; sp->amp = 0.75f; sp->dur_ms = 75u; return;
        case OGUZ_TTS_PH_N:
            sp->f1 = 260.0f; sp->f2 = 1720.0f; sp->f3 = 2600.0f;
            sp->bw1 = 90.0f; sp->bw2 = 180.0f; sp->bw3 = 280.0f;
            sp->a1 = 0.85f; sp->a2 = 0.35f; sp->a3 = 0.15f;
            sp->voiced = 1.0f; sp->amp = 0.7f; sp->dur_ms = 70u; return;
        case OGUZ_TTS_PH_L:
            sp->f1 = 360.0f; sp->f2 = 1120.0f; sp->f3 = 2580.0f;
            sp->bw1 = 90.0f; sp->bw2 = 150.0f; sp->bw3 = 240.0f;
            sp->a1 = 0.85f; sp->a2 = 0.45f; sp->a3 = 0.2f;
            sp->voiced = 1.0f; sp->amp = 0.8f; sp->dur_ms = 65u; return;
        case OGUZ_TTS_PH_R:
            sp->f1 = 450.0f; sp->f2 = 1220.0f; sp->f3 = 2600.0f;
            sp->bw1 = 100.0f; sp->bw2 = 160.0f; sp->bw3 = 250.0f;
            sp->a1 = 0.85f; sp->a2 = 0.4f; sp->a3 = 0.18f;
            sp->voiced = 1.0f; sp->amp = 0.85f; sp->dur_ms = 85u; return;
        case OGUZ_TTS_PH_Y:
            sp->f1 = 340.0f; sp->f2 = 2050.0f; sp->f3 = 2750.0f;
            sp->bw1 = 100.0f; sp->bw2 = 180.0f; sp->bw3 = 260.0f;
            sp->a1 = 0.8f; sp->a2 = 0.5f; sp->a3 = 0.22f;
            sp->voiced = 1.0f; sp->amp = 0.8f; sp->dur_ms = 60u; return;
        default:
            sp->dur_ms = 45u; return;
    }
}

static bool tts_is_vowel(uint8_t id) {
    return id >= OGUZ_TTS_PH_A && id <= OGUZ_TTS_PH_UU;
}

/* 2 kutuplu rezonatör durumu */
typedef struct { float y1, y2; } reso_t;

static inline float reso_run(reso_t *r, float x, float a1, float a2) {
    const float y = x + a1 * r->y1 + a2 * r->y2;
    r->y2 = r->y1;
    r->y1 = y;
    return y;
}

void oguz_tts_render(const char *text,
                     void (*sink)(const int16_t *samples, size_t count, void *ctx),
                     void *ctx) {
    if (!text) return;
    uint8_t ph[512];
    const size_t nph = oguz_tts_to_phonemes(text, ph, sizeof(ph));
    if (nph == 0u || !sink) return;

    int16_t chunk[TTS_CHUNK];
    size_t cn = 0u;
    reso_t r1 = {0.0f, 0.0f}, r2 = {0.0f, 0.0f}, r3 = {0.0f, 0.0f};
    float last_vowel[3] = {730.0f, 1090.0f, 2440.0f};
    float saw_phase = 0.0f;
    float exc_lp = 0.0f; /* rc60: uyarim dusuk-geciren durumu (spektral egim) */
    uint32_t rng = 22222u;
    unsigned sent_ms = 0u; /* cümle içi konum (ms) — perde düşüşü için */
    float trill_phase = 0.0f;

    for (size_t i = 0u; i < nph; ++i) {
        const uint8_t id = ph[i];
        ph_spec_t sp;
        spec_for(id, last_vowel, &sp);
        if (tts_is_vowel(id)) {
            last_vowel[0] = sp.f1; last_vowel[1] = sp.f2; last_vowel[2] = sp.f3;
        }
        if (id == OGUZ_TTS_PH_SENT) sent_ms = 0u;
        /* rc56: perde cumle boyunca 118 -> 96 Hz yumusakca duser (eski
         * modulo kodu her ~7 fonemde ani ziplama yapip "bozuk" duyuluyordu). */
        const float fall = (float)(sent_ms > 900u ? 900u : sent_ms) / 900.0f;
        const float f0 = 138.0f - 30.0f * fall; /* rc60: daha yuksek, daha dogal perde */
        sent_ms += sp.dur_ms;
        rng = rng * 1103515245u + 12345u;
        const float f0j = f0 * (0.97f + 0.06f * (float)((rng >> 16u) & 0xFFu) / 255.0f); /* rc60: fonem basi kucuk perde titremesi */

        const float pi = 3.14159265f;
        const float fr[3] = {sp.f1, sp.f2, sp.f3};
        const float bw[3] = {sp.bw1, sp.bw2, sp.bw3};
        const float k1 = (fr[0] > 1.0f) ? expf(-pi * bw[0] / TTS_FS) : 0.0f;
        const float k2 = (fr[1] > 1.0f) ? expf(-pi * bw[1] / TTS_FS) : 0.0f;
        const float k3 = (fr[2] > 1.0f) ? expf(-pi * bw[2] / TTS_FS) : 0.0f;
        const float t1 = -k1 * k1;
        const float t2 = -k2 * k2;
        const float t3 = -k3 * k3;
        const float cc1 = (k1 > 0.0f) ? 2.0f * k1 * cosf(2.0f * pi * fr[0] / TTS_FS) : 0.0f;
        const float cc2 = (k2 > 0.0f) ? 2.0f * k2 * cosf(2.0f * pi * fr[1] / TTS_FS) : 0.0f;
        const float cc3 = (k3 > 0.0f) ? 2.0f * k3 * cosf(2.0f * pi * fr[2] / TTS_FS) : 0.0f;

        const unsigned total = (sp.dur_ms * 16u * 118u) / 100u; /* rc60: %18 yavas — daha anlasilir */ /* 16 örnek/ms */
        const unsigned fade = (total / 6u) < 160u ? (total / 6u) : 160u;
        for (unsigned s = 0u; s < total; ++s) {
            float env = 1.0f;
            if (fade > 0u) {
                if (s < fade) env = (float)s / (float)fade;
                else if (s + fade > total) env = (float)(total - s) / (float)fade;
                if (env < 0.0f) env = 0.0f;
                if (env > 1.0f) env = 1.0f;
            }
            float v = 0.0f;
            if (sp.dur_ms > 0u && (sp.voiced > 0.0f || sp.noise > 0.0f)) {
                saw_phase += f0j / TTS_FS;
                if (saw_phase >= 1.0f) saw_phase -= 1.0f;
                rng = rng * 1103515245u + 12345u;
                const float nz = ((float)((rng >> 16u) & 0x7FFFu) / 16383.5f) - 1.0f;
                const float saw = 2.0f * saw_phase - 1.0f;
                /* rc56: kazanc kalibrasyonu — eski (1.0x, normalizasyonsuz)
                 * rezonatorler sinyali buyuk pozitif geri beslemeyle kirpip
                 * RMS=%52 square-wave gurultusune ceviriyordu ("bozuk").
                 * (1-k) normalizasyonu her rezonatorun tepe kazancini ~6x ile
                 * sinirlar; toplam RMS host olcumunde ~0.17 FS olur. */
                float exc = (sp.voiced * saw * 0.55f + sp.noise * nz * 0.45f) * 0.15f;
                exc_lp += 0.38f * (exc - exc_lp); /* rc60: testere buzz'ini yumusat (ses teli egimi) */
                exc = exc_lp;
                float y = 0.0f;
                if (k1 > 0.0f) y += sp.a1 * (1.0f - k1) * 6.0f * reso_run(&r1, exc, cc1, t1);
                if (k2 > 0.0f) y += sp.a2 * (1.0f - k2) * 6.0f * reso_run(&r2, exc, cc2, t2);
                if (k3 > 0.0f) y += sp.a3 * (1.0f - k3) * 6.0f * reso_run(&r3, exc, cc3, t3);
                v = y * sp.amp;
                if (id == OGUZ_TTS_PH_R) {
                    /* titreme: ~28 Hz genlik modülasyonu (durum yerel) */
                    trill_phase += 2.0f * 3.14159265f * 28.0f / TTS_FS;
                    if (trill_phase > 6.2831853f) trill_phase -= 6.2831853f;
                    v *= 0.55f + 0.45f * sinf(trill_phase);
                }
            }
            v *= env;
            /* yumuşak kırpma */
            float ac = v < 0.0f ? -v : v;
            if (ac > 0.95f) { const float over = ac - 0.95f; v = (v > 0.0f ? 1.0f : -1.0f) * (0.95f + (over / (1.0f + over)) * 0.05f); }
            float scaled = v * 27000.0f; /* rc60: kirpma sertligini azalt */
            if (scaled > 32767.0f) scaled = 32767.0f;
            if (scaled < -32768.0f) scaled = -32768.0f;
            chunk[cn++] = (int16_t)scaled;
            if (cn >= TTS_CHUNK) { sink(chunk, cn, ctx); cn = 0u; }
        }
    }
    if (cn > 0u) sink(chunk, cn, ctx);
}
