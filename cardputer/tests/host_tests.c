/*
 * Host-side unit tests for every hardware-independent Cardputer ADV module.
 * Build & run: cardputer/tools/run_host_tests.sh
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oguz_battery.h"
#include "oguz_keymap.h"
#include "oguz_m3u.h"
#include "oguz_path.h"
#include "oguz_rss.h"
#include "oguz_shell.h"
#include "oguz_snake.h"
#include "oguz_arcade.h"
#include "oguz_calc.h"
#include "oguz_hls.h"
#include "oguz_cardputer_adv.h"
#include "oguz_textbuf.h"
#include "oguz_wav.h"

static unsigned g_checks;
#define CHECK(cond) do { \
    ++g_checks; \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

static void test_path(void) {
    CHECK(oguz_path_is_safe_name("sarki.mp3"));
    CHECK(oguz_path_is_safe_name("Türkçe not_01.txt"));
    CHECK(!oguz_path_is_safe_name(""));
    CHECK(!oguz_path_is_safe_name(NULL));
    CHECK(!oguz_path_is_safe_name("."));
    CHECK(!oguz_path_is_safe_name(".."));
    CHECK(!oguz_path_is_safe_name("../etc/passwd"));
    CHECK(!oguz_path_is_safe_name("a/b.mp3"));
    CHECK(!oguz_path_is_safe_name("a\\b.mp3"));
    CHECK(!oguz_path_is_safe_name("bad\nname.txt"));
    CHECK(oguz_path_has_ext("KAYIT.WAV", ".wav"));
    CHECK(!oguz_path_has_ext("wav", ".wav"));
    CHECK(!oguz_path_has_ext("a.wav.bak", ".wav"));

    char joined[32], base[32];
    CHECK(oguz_path_join(joined, sizeof(joined), "/sdcard", "a.mp3"));
    CHECK(strcmp(joined, "/sdcard/a.mp3") == 0);
    CHECK(!oguz_path_join(joined, 8, "/sdcard", "a.mp3"));
    CHECK(!oguz_path_join(joined, sizeof(joined), "/sdcard", "../x"));
    oguz_path_basename("/sdcard/oguz/notlar/gunluk.txt", base, sizeof(base));
    CHECK(strcmp(base, "gunluk.txt") == 0);
}

static void test_battery(void) {
    CHECK(oguz_battery_percent(3200) == 0);
    CHECK(oguz_battery_percent(4200) == 100);
    CHECK(oguz_battery_percent(4300) == 100);
    CHECK(oguz_battery_percent(3900) > oguz_battery_percent(3800));
    uint8_t prev = 0;
    for (uint16_t mv = 3300; mv <= 4200; mv += 10) {
        const uint8_t pct = oguz_battery_percent(mv);
        CHECK(pct >= prev && pct <= 100);
        prev = pct;
    }
    CHECK(!oguz_battery_is_plausible(0));    /* floating divider on USB */
    CHECK(!oguz_battery_is_plausible(2200));
    CHECK(oguz_battery_is_plausible(3700));
    CHECK(oguz_battery_is_low(3400));
    CHECK(!oguz_battery_is_low(3900));
    CHECK(oguz_wifi_bars(-40, false) == 0);
    CHECK(oguz_wifi_bars(-50, true) == 4);
    CHECK(oguz_wifi_bars(-60, true) == 3);
    CHECK(oguz_wifi_bars(-70, true) == 2);
    CHECK(oguz_wifi_bars(-85, true) == 1);
}

static void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void test_wav(void) {
    uint8_t hdr[44];
    oguz_wav_info_t info;
    CHECK(oguz_wav_write_header(hdr, 16000, 1, 32000) == 44);
    CHECK(oguz_wav_parse(hdr, sizeof(hdr), &info) == OGUZ_WAV_OK);
    CHECK(info.channels == 1 && info.sample_rate == 16000 && info.bits_per_sample == 16);
    CHECK(info.data_offset == 44 && info.data_bytes == 32000 && info.duration_ms == 1000);
    CHECK(oguz_wav_parse(hdr, 20, &info) == OGUZ_WAV_ERR_TRUNCATED);
    hdr[0] = 'X';
    CHECK(oguz_wav_parse(hdr, sizeof(hdr), &info) == OGUZ_WAV_ERR_NOT_RIFF);

    /* Stereo 44.1 kHz with odd-sized JUNK chunk + pad byte before fmt. */
    uint8_t buf[128];
    memset(buf, 0, sizeof(buf));
    memcpy(buf, "RIFF", 4); put_le32(buf + 4, 100); memcpy(buf + 8, "WAVE", 4);
    memcpy(buf + 12, "JUNK", 4); put_le32(buf + 16, 3);
    buf[20] = 'a'; buf[21] = 'b'; buf[22] = 'c'; /* pad at 23 */
    memcpy(buf + 24, "fmt ", 4); put_le32(buf + 28, 16);
    buf[32] = 1; buf[33] = 0;       /* PCM */
    buf[34] = 2; buf[35] = 0;       /* stereo */
    put_le32(buf + 36, 44100);
    put_le32(buf + 40, 44100 * 4);
    buf[44] = 4; buf[46] = 16; buf[47] = 0;
    memcpy(buf + 48, "data", 4); put_le32(buf + 52, 44100 * 4 / 2);
    CHECK(oguz_wav_parse(buf, 100, &info) == OGUZ_WAV_OK);
    CHECK(info.data_offset == 56 && info.channels == 2 && info.sample_rate == 44100);
    CHECK(info.duration_ms == 500);

    buf[32] = 3; /* IEEE float */
    CHECK(oguz_wav_parse(buf, 100, &info) == OGUZ_WAV_ERR_FORMAT);
    buf[32] = 1; put_le32(buf + 36, 96000);
    CHECK(oguz_wav_parse(buf, 100, &info) == OGUZ_WAV_ERR_UNSUPPORTED);
    put_le32(buf + 36, 22050); buf[34] = 3;
    CHECK(oguz_wav_parse(buf, 100, &info) == OGUZ_WAV_ERR_UNSUPPORTED);
    buf[34] = 1; buf[46] = 24;
    CHECK(oguz_wav_parse(buf, 100, &info) == OGUZ_WAV_ERR_UNSUPPORTED);
}

static void test_m3u(void) {
    CHECK(oguz_m3u_valid_https_url("https://stream.example.com:8443/live.mp3"));
    CHECK(!oguz_m3u_valid_https_url("http://stream.example.com/live.mp3"));
    CHECK(!oguz_m3u_valid_https_url("https://user:pass@stream.example.com/live.mp3"));
    CHECK(oguz_m3u_valid_https_url("https://radio-trtfm.live.trt.com.tr/master.m3u8"));
    CHECK(oguz_m3u_valid_https_url("https://example.com/MASTER.M3U8?token=1"));
    CHECK(!oguz_m3u_valid_https_url("https://example.com/manifest.mpd"));
    CHECK(!oguz_m3u_valid_https_url("https://example.com/a b.mp3"));
    CHECK(!oguz_m3u_valid_https_url("https:///nohost"));

    static const char m3u[] =
        "#EXTM3U\r\n"
        "#EXTINF:-1,TRT Test MP3\r\n"
        "https://stream.example.com/trt.mp3\r\n"
        "#EXTINF:-1,HLS AAC\r\n"
        "https://example.com/master.m3u8\r\n"
        "http://insecure.example.com/x.mp3\r\n"
        "#EXTINF:-1,İkinci İstasyon\n"
        "https://radio2.example.org:9000/stream\n";
    oguz_m3u_entry_t entries[OGUZ_M3U_MAX_ENTRIES];
    CHECK(oguz_m3u_parse(m3u, strlen(m3u), entries, OGUZ_M3U_MAX_ENTRIES) == 3);
    CHECK(strcmp(entries[0].name, "TRT Test MP3") == 0);
    CHECK(strcmp(entries[2].name, "İkinci İstasyon") == 0);
    CHECK(oguz_m3u_parse(m3u, strlen(m3u), entries, 1) == 1);
}

static void test_rss_turkish(void) {
    const char *xml = "<rss><channel><title>I\xcc\x87stanbul</title><item><title>"
        "C\xcc\xa7 c\xcc\xa7 G\xcc\x86 g\xcc\x86 I\xcc\x87 "
        "O\xcc\x88 o\xcc\x88 S\xcc\xa7 s\xcc\xa7 U\xcc\x88 u\xcc\x88"
        "</title></item></channel></rss>";
    for (size_t split = 0; split <= strlen(xml); ++split) {
        oguz_rss_parser_t p;
        oguz_rss_init(&p);
        oguz_rss_feed(&p, xml, split);
        oguz_rss_feed(&p, xml + split, strlen(xml) - split);
        oguz_rss_finish(&p);
        CHECK(p.count == 1);
        CHECK(strcmp(p.channel_title, "İstanbul") == 0);
        CHECK(strcmp(p.items[0].title, "Ç ç Ğ ğ İ Ö ö Ş ş Ü ü") == 0);
    }
    oguz_rss_parser_t p;
    oguz_rss_init(&p);
    const char *open = "<rss><channel><item><title>";
    oguz_rss_feed(&p, open, strlen(open));
    for (size_t i = 0; i < OGUZ_RSS_TITLE_BYTES - 2; ++i) oguz_rss_feed(&p, "a", 1);
    oguz_rss_feed(&p, "ü</title></item></channel></rss>", strlen("ü</title></item></channel></rss>"));
    oguz_rss_finish(&p);
    CHECK(p.truncated);
    CHECK(strlen(p.items[0].title) == OGUZ_RSS_TITLE_BYTES - 2);
}

static void test_textbuf(void) {
    char storage[32], line[32];
    oguz_textbuf_t b;
    oguz_textbuf_init(&b, storage, sizeof(storage));
    CHECK(oguz_textbuf_insert(&b, "a"));
    CHECK(oguz_textbuf_insert(&b, "\xc3\xa7")); /* ç */
    CHECK(oguz_textbuf_insert(&b, "\xc4\xb0")); /* İ */
    CHECK(strcmp(b.data, "a\xc3\xa7\xc4\xb0") == 0);
    CHECK(b.length == 5 && oguz_textbuf_columns(&b) == 3);
    oguz_textbuf_left(&b);
    CHECK(b.cursor == 3); /* before İ */
    CHECK(oguz_textbuf_backspace(&b)); /* removes whole ç (2 bytes) */
    CHECK(strcmp(b.data, "a\xc4\xb0") == 0 && b.cursor == 1);
    oguz_textbuf_home(&b);
    CHECK(b.cursor == 0);
    CHECK(oguz_textbuf_delete(&b));
    CHECK(strcmp(b.data, "\xc4\xb0") == 0 && b.cursor == 0);
    oguz_textbuf_end(&b);
    CHECK(b.cursor == 2);
    CHECK(oguz_textbuf_insert(&b, "bcde"));
    bool at_end = false;
    oguz_textbuf_render_line(&b, 5, false, line, sizeof(line), &at_end);
    CHECK(strchr(line, '_') != NULL);
    CHECK(strlen(line) <= 8);
    oguz_textbuf_render_line(&b, 8, true, line, sizeof(line), &at_end);
    CHECK(strchr(line, (char)0xc4) == NULL && strchr(line, '*') != NULL);

    /* Capacity guard: never overflow or split at non-boundary on backspace. */
    oguz_textbuf_init(&b, storage, 6);
    CHECK(oguz_textbuf_insert(&b, "abc"));
    CHECK(oguz_textbuf_insert(&b, "\xc3\xbc")); /* ü = 2 bytes -> total 5 + NUL = 6 */
    CHECK(!oguz_textbuf_insert(&b, "x"));
    CHECK(oguz_textbuf_backspace(&b));
    CHECK(strcmp(b.data, "abc") == 0 && b.cursor == 3);

    oguz_textbuf_init(&b, storage, sizeof(storage));
    const char *lines = "bir\niki\nüç";
    for (const char *q = lines; *q;) {
        char tmp[4] = {0};
        size_t n = ((unsigned char)*q & 0x80u) ? 2u : 1u;
        memcpy(tmp, q, n);
        CHECK(oguz_textbuf_insert(&b, tmp));
        q += n;
    }
    CHECK(b.cursor == b.length);
    oguz_textbuf_up(&b); /* last line col 2 -> line 1 col 2 ("iki") */
    CHECK(b.cursor == 7);
    oguz_textbuf_up(&b); /* line 0 */
    CHECK(b.cursor == 3);
    oguz_textbuf_up(&b); /* already first line -> 0 */
    CHECK(b.cursor == 0);
    oguz_textbuf_down(&b);
    CHECK(b.cursor == 4);
    oguz_textbuf_down(&b);
    CHECK(b.cursor == 8);
    oguz_textbuf_down(&b); /* last line -> end */
    CHECK(b.cursor == b.length);
}

static const char TRT_SAMPLE[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!-- yorum <item><title>SAHTE</title></item> -->\n"
    "<rss version=\"2.0\" xmlns:media=\"http://search.yahoo.com/mrss/\">\n"
    "<channel>\n"
    "<title>TRT Haber - Son Dakika</title>\n"
    "<link>https://www.trthaber.com</link>\n"
    "<item>\n"
    "<title>İstanbul &amp; Ankara &#351;artlar&#x131; güncel</title>\n"
    "<link>https://www.trthaber.com/haber/1.html</link>\n"
    "<description><![CDATA[<img src=\"https://cdn.trthaber.com/x.jpg\" />Özet metin]]></description>\n"
    "<media:content url=\"https://cdn.trthaber.com/a>b.jpg\" medium=\"image\"/>\n"
    "<pubDate>Sat, 05 Dec 2026 18:51:00 +0300</pubDate>\n"
    "<enclosure url=\"https://cdn.trthaber.com/x.jpg\" type=\"image/jpeg\"/>\n"
    "</item>\n"
    "<item>\n"
    "<title><![CDATA[İkinci & <b>kalın</b> \"başlık\"]]></title>\n"
    "<pubDate>Sat, 05 Dec 2026 19:05:42 +0300</pubDate>\n"
    "</item>\n"
    "</channel></rss>\n";

static void test_rss(void) {
    oguz_rss_parser_t p;
    const size_t len = strlen(TRT_SAMPLE);

    /* Whole buffer + 1-byte + 2..17-byte + pseudo-random chunk splits. */
    const size_t steps[] = {len, 1, 2, 3, 5, 7, 13, 17};
    for (size_t k = 0; k < sizeof(steps) / sizeof(steps[0]); ++k) {
        oguz_rss_init(&p);
        for (size_t off = 0; off < len;) {
            size_t n = steps[k];
            if (n > len - off) n = len - off;
            oguz_rss_feed(&p, TRT_SAMPLE + off, n);
            off += n;
        }
        oguz_rss_finish(&p);
        CHECK(strcmp(p.channel_title, "TRT Haber - Son Dakika") == 0);
        CHECK(p.count == 2);
        CHECK(strcmp(p.items[0].title, "İstanbul & Ankara şartları güncel") == 0);
        CHECK(strcmp(p.items[0].date, "05 Dec 2026 18:51") == 0);
        CHECK(strcmp(p.items[1].title, "İkinci & kalın \"başlık\"") == 0);
        CHECK(strcmp(p.items[1].date, "05 Dec 2026 19:05") == 0);
    }

    /* Random chunk boundaries across 200 seeds. */
    uint32_t rng = 12345;
    for (unsigned seed = 0; seed < 200; ++seed) {
        oguz_rss_init(&p);
        for (size_t off = 0; off < len;) {
            rng = rng * 1664525u + 1013904223u;
            size_t n = 1u + (rng % 23u);
            if (n > len - off) n = len - off;
            oguz_rss_feed(&p, TRT_SAMPLE + off, n);
            off += n;
        }
        oguz_rss_finish(&p);
        CHECK(p.count == 2);
        CHECK(strcmp(p.items[0].title, "İstanbul & Ankara şartları güncel") == 0);
        CHECK(strcmp(p.items[1].date, "05 Dec 2026 19:05") == 0);
    }

    /* Atom feed + item cap. */
    oguz_rss_init(&p);
    for (unsigned i = 0; i < 13; ++i) {
        char entry[192];
        snprintf(entry, sizeof(entry),
                 "<entry><title>Haber %u</title><updated>2026-12-05T18:%02u:30Z</updated></entry>", i, i);
        oguz_rss_feed(&p, entry, strlen(entry));
    }
    oguz_rss_finish(&p);
    CHECK(p.count == OGUZ_RSS_MAX_ITEMS && p.truncated);
    CHECK(strcmp(p.items[9].title, "Haber 9") == 0);
    CHECK(strcmp(p.items[9].date, "2026-12-05 18:09") == 0);
}

/* Build the TCA8418 raw press/release event for printed (row, col). */
static uint8_t raw_for(uint8_t row, uint8_t col, bool press) {
    for (uint8_t code = 1; code <= 80; ++code) {
        uint8_t r, c; bool p;
        if (oguz_keymap_position(code | 0x80u, &r, &c, &p) && r == row && c == col) {
            return (uint8_t)(code | (press ? 0x80u : 0u));
        }
    }
    return 0;
}

static void tap(oguz_keymap_state_t *km, uint8_t row, uint8_t col, bool text, oguz_key_output_t *out) {
    CHECK(oguz_keymap_feed(km, raw_for(row, col, true), text, out));
    oguz_key_output_t rel;
    CHECK(!oguz_keymap_feed(km, raw_for(row, col, false), text, &rel));
}

static void hold(oguz_keymap_state_t *km, uint8_t row, uint8_t col, bool down) {
    oguz_key_output_t out;
    CHECK(oguz_keymap_feed(km, raw_for(row, col, down), true, &out));
    CHECK(out.action == OGUZ_KEY_ACTION_MODIFIER);
}

static void test_keymap(void) {
    /* All 56 physical positions bijectively cover the 4x14 matrix. */
    uint8_t seen[4][14];
    memset(seen, 0, sizeof(seen));
    unsigned found = 0;
    for (uint8_t code = 1; code <= 80; ++code) {
        uint8_t r = 0, c = 0; bool pressed = false;
        if (oguz_keymap_position(code | 0x80u, &r, &c, &pressed)) {
            CHECK(pressed && r < 4 && c < 14 && !seen[r][c]);
            seen[r][c] = 1;
            ++found;
        }
    }
    CHECK(found == 56);
    CHECK(!oguz_keymap_position(0, &(uint8_t){0}, &(uint8_t){0}, &(bool){false}));
    CHECK(!oguz_keymap_position(81, &(uint8_t){0}, &(uint8_t){0}, &(bool){false}));

    oguz_keymap_state_t km;
    oguz_key_output_t out;
    oguz_keymap_init(&km);

    /* Menu/game mode: bare WASD moves direction (snake + focus) without confirming. */
    const struct { uint8_t r, c; oguz_shell_key_t nav; } wasd[] = {
        {1, 2, OGUZ_SHELL_KEY_UP},    /* w */
        {2, 2, OGUZ_SHELL_KEY_LEFT},  /* a */
        {2, 3, OGUZ_SHELL_KEY_DOWN},  /* s */
        {2, 4, OGUZ_SHELL_KEY_RIGHT}, /* d */
    };
    for (size_t i = 0; i < sizeof(wasd) / sizeof(wasd[0]); ++i) {
        oguz_keymap_init(&km);
        tap(&km, wasd[i].r, wasd[i].c, false, &out);
        CHECK(out.action == OGUZ_KEY_ACTION_NAV && out.nav == wasd[i].nav && out.repeatable);
    }
    oguz_keymap_init(&km);
    hold(&km, 3, 2, true); /* Alt must not turn Alt+S into navigation outside text mode */
    CHECK(!oguz_keymap_feed(&km, raw_for(2, 3, true), false, &out));
    CHECK(out.action == OGUZ_KEY_ACTION_NONE);
    oguz_keymap_init(&km);

    /* Turkish Alt + letter (lowercase) and Shift+Alt (uppercase), Opt too. */
    const struct { uint8_t r, c; const char *lo, *hi; } tr[] = {
        {3, 5, "\xc3\xa7", "\xc3\x87"}, /* c -> ç Ç */
        {2, 6, "\xc4\x9f", "\xc4\x9e"}, /* g -> ğ Ğ */
        {1, 8, "\xc4\xb1", "\xc4\xb0"}, /* i -> ı İ */
        {1, 9, "\xc3\xb6", "\xc3\x96"}, /* o -> ö Ö */
        {2, 3, "\xc5\x9f", "\xc5\x9e"}, /* s -> ş Ş */
        {1, 7, "\xc3\xbc", "\xc3\x9c"}, /* u -> ü Ü */
    };
    for (size_t i = 0; i < sizeof(tr) / sizeof(tr[0]); ++i) {
        oguz_keymap_init(&km);
        hold(&km, 3, 2, true); /* Alt */
        tap(&km, tr[i].r, tr[i].c, true, &out);
        CHECK(out.action == OGUZ_KEY_ACTION_TEXT && strcmp(out.text, tr[i].lo) == 0);
        hold(&km, 2, 1, true); /* Shift */
        tap(&km, tr[i].r, tr[i].c, true, &out);
        CHECK(out.action == OGUZ_KEY_ACTION_TEXT && strcmp(out.text, tr[i].hi) == 0);
        hold(&km, 3, 2, false);
        hold(&km, 2, 1, false);
        hold(&km, 3, 1, true); /* Opt also produces Turkish */
        tap(&km, tr[i].r, tr[i].c, true, &out);
        CHECK(out.action == OGUZ_KEY_ACTION_TEXT && strcmp(out.text, tr[i].lo) == 0);
    }

    /* Shift remains available; Fn and every Fn combination are suppressed. */
    oguz_keymap_init(&km);
    hold(&km,2,1,true);
    tap(&km,2,2,true,&out);
    CHECK(strcmp(out.text,"A")==0);
    hold(&km,2,1,false);
    for (unsigned mode=0;mode<2;++mode) {
        for(uint8_t r=0;r<4;++r) for(uint8_t c=0;c<14;++c) {
            oguz_keymap_init(&km);
            CHECK(!oguz_keymap_feed(&km,raw_for(2,0,true),mode,&out));
            CHECK(km.fn_down && out.action==OGUZ_KEY_ACTION_NONE);
            CHECK(!oguz_keymap_feed(&km,raw_for(r,c,true),mode,&out));
            CHECK(out.action==OGUZ_KEY_ACTION_NONE);
            CHECK(!oguz_keymap_repeat(&km,mode,&out));
            CHECK(!oguz_keymap_feed(&km,raw_for(r,c,false),mode,&out));
            CHECK(!oguz_keymap_feed(&km,raw_for(2,0,false),mode,&out));
            CHECK(!km.fn_down && !(km.modifiers&(OGUZ_MOD_FN|OGUZ_MOD_CAPS)));
        }
    }
    /* Fn cancels a held key, and release never replays a suppressed key. */
    oguz_keymap_init(&km);
    CHECK(oguz_keymap_feed(&km,raw_for(1,2,true),false,&out));
    CHECK(!oguz_keymap_feed(&km,raw_for(2,0,true),false,&out));
    CHECK(!oguz_keymap_repeat(&km,false,&out));
    CHECK(!oguz_keymap_feed(&km,raw_for(2,0,false),false,&out));
    CHECK(!oguz_keymap_repeat(&km,false,&out));
    /* Releasing a modifier under Fn must not leave it stuck. */
    hold(&km,2,1,true);
    CHECK(!oguz_keymap_feed(&km,raw_for(2,0,true),true,&out));
    CHECK(!oguz_keymap_feed(&km,raw_for(2,1,false),true,&out));
    CHECK(!oguz_keymap_feed(&km,raw_for(2,0,false),true,&out));
    CHECK(!km.modifiers);
    tap(&km,2,2,true,&out);CHECK(strcmp(out.text,"a")==0);
    tap(&km,0,0,false,&out);CHECK(out.nav==OGUZ_SHELL_KEY_BACK);
    tap(&km,0,0,true,&out);CHECK(strcmp(out.text,"`")==0);

    /* All editor navigation remains reachable without Fn. */
    const struct {uint8_t r,c;oguz_shell_key_t nav;} ctrl_nav[]={
        {1,8,OGUZ_SHELL_KEY_UP},{2,8,OGUZ_SHELL_KEY_LEFT},
        {2,9,OGUZ_SHELL_KEY_DOWN},{2,10,OGUZ_SHELL_KEY_RIGHT},
        {1,7,OGUZ_SHELL_KEY_PAGE_UP},{1,9,OGUZ_SHELL_KEY_PAGE_DOWN},
        {2,7,OGUZ_SHELL_KEY_HOME},{1,3,OGUZ_SHELL_KEY_END}};
    for(unsigned n=0;n<sizeof(ctrl_nav)/sizeof(ctrl_nav[0]);++n){
        oguz_keymap_init(&km);hold(&km,3,0,true);
        tap(&km,ctrl_nav[n].r,ctrl_nav[n].c,true,&out);
        CHECK(out.action==OGUZ_KEY_ACTION_NAV && out.nav==ctrl_nav[n].nav);
    }
    oguz_keymap_init(&km);

    /* Tab / Shift+Tab in nav mode; Enter is never auto-repeated. */
    oguz_keymap_init(&km);
    tap(&km, 1, 0, false, &out);
    CHECK(out.action == OGUZ_KEY_ACTION_NAV && out.nav == OGUZ_SHELL_KEY_DOWN);
    hold(&km, 2, 1, true);
    tap(&km, 1, 0, false, &out);
    CHECK(out.action == OGUZ_KEY_ACTION_NAV && out.nav == OGUZ_SHELL_KEY_UP);
    hold(&km, 2, 1, false);
    CHECK(oguz_keymap_feed(&km, raw_for(2, 13, true), false, &out));
    CHECK(out.action == OGUZ_KEY_ACTION_NAV && out.nav == OGUZ_SHELL_KEY_ENTER);
    CHECK(!oguz_keymap_repeat(&km, false, &out));
}

static void test_snake(void) {
    oguz_snake_t g;
    oguz_snake_init(&g, 42, 100);
    CHECK(g.status == OGUZ_SNAKE_READY && g.length == 4 && g.high_score == 100);
    CHECK(oguz_snake_step(&g) == 0); /* not started yet */
    oguz_snake_key(&g, OGUZ_SHELL_KEY_ENTER);
    CHECK(g.status == OGUZ_SNAKE_RUNNING);
    oguz_snake_key(&g, OGUZ_SHELL_KEY_LEFT); /* 180-degree reversal ignored */
    CHECK(g.queued_dir == OGUZ_SHELL_KEY_RIGHT);
    g.food_x = 0; g.food_y = 0; /* move food out of the straight path */
    CHECK(oguz_snake_step(&g) == 0 && g.x[0] == 11);

    /* Eat food placed directly ahead. */
    oguz_snake_init(&g, 7, 0);
    oguz_snake_key(&g, OGUZ_SHELL_KEY_ENTER);
    g.food_x = 11; g.food_y = g.y[0];
    CHECK(oguz_snake_step(&g) == 1);
    CHECK(g.length == 5 && g.score == 10 && g.high_score == 10);

    /* Wall collision. */
    oguz_snake_init(&g, 7, 0);
    oguz_snake_key(&g, OGUZ_SHELL_KEY_ENTER);
    g.food_x = 0; g.food_y = 0;
    int rc = 0;
    for (unsigned i = 0; i < 40 && g.status == OGUZ_SNAKE_RUNNING; ++i) rc = oguz_snake_step(&g);
    CHECK(rc == 2 && g.status == OGUZ_SNAKE_OVER);

    /* Moving into the cell vacated by the tail this tick is legal. */
    oguz_snake_init(&g, 7, 0);
    g.length = 4;
    g.x[0] = 5; g.y[0] = 5; /* head */
    g.x[1] = 5; g.y[1] = 4; /* neck */
    g.x[2] = 4; g.y[2] = 4;
    g.x[3] = 4; g.y[3] = 5; /* tail (vacates this tick) */
    g.dir = OGUZ_SHELL_KEY_DOWN; g.queued_dir = OGUZ_SHELL_KEY_LEFT;
    g.status = OGUZ_SNAKE_RUNNING;
    g.food_x = 29; g.food_y = 13;
    CHECK(oguz_snake_step(&g) == 0 && g.status == OGUZ_SNAKE_RUNNING);
    CHECK(g.x[0] == 4 && g.y[0] == 5);

    /* Self collision into non-tail body kills. */
    g.x[0] = 5; g.y[0] = 5;
    g.x[1] = 5; g.y[1] = 4;
    g.x[2] = 4; g.y[2] = 4;
    g.x[3] = 4; g.y[3] = 5;
    g.x[4] = 3; g.y[4] = 5; g.length = 5;
    g.dir = OGUZ_SHELL_KEY_DOWN; g.queued_dir = OGUZ_SHELL_KEY_LEFT;
    g.status = OGUZ_SNAKE_RUNNING;
    CHECK(oguz_snake_step(&g) == 2 && g.status == OGUZ_SNAKE_OVER);
    CHECK(oguz_snake_tick_ms(&g) >= 70 && oguz_snake_tick_ms(&g) <= 160);
}

static void test_shell(void) {
    oguz_shell_state_t s;
    oguz_shell_init(&s, OGUZ_THEME_NIGHT);
    CHECK(s.page == OGUZ_SHELL_HOME && !s.wifi_connected && !s.sd_mounted);
    CHECK(oguz_shell_take_action(&s) == OGUZ_ACTION_NONE);

    CHECK(s.key_sound); /* rc24 boot default */
    oguz_shell_handle_key(&s,OGUZ_SHELL_KEY_RIGHT);
    CHECK(oguz_shell_take_action(&s)==OGUZ_ACTION_BEEP);
    s.home_selection=0;s.key_sound=false; /* isolate action/navigation cases */
    /* Cycle all 6 home tiles. */
    for (unsigned i = 0; i < OGUZ_SHELL_HOME_ITEM_COUNT; ++i) {
        oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_RIGHT);
    }
    CHECK(s.home_selection == 0);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_DOWN);
    CHECK(s.home_selection == 3); /* 2x3 grid: down jumps one row */
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_UP);
    CHECK(s.home_selection == 0);

    /* Settings: all 9 themes + brightness/volume clamps + SAVE/BACKLIGHT/VOLUME actions. */
    s.home_selection = 5; /* AYARLAR */
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_ENTER);
    CHECK(s.page == OGUZ_SHELL_SETTINGS);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_RIGHT);
    CHECK(s.theme == OGUZ_THEME_PARCHMENT && oguz_shell_take_action(&s) == OGUZ_ACTION_SAVE_PREFS);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_RIGHT);
    CHECK(s.theme == OGUZ_THEME_COPPER && oguz_shell_take_action(&s) == OGUZ_ACTION_SAVE_PREFS);
    for (unsigned theme = 3; theme < OGUZ_THEME_COUNT; ++theme) {
        oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_RIGHT);
        CHECK((unsigned)s.theme == theme);
        CHECK(strlen(oguz_shell_theme_name(s.theme)) > 0);
        CHECK(oguz_shell_take_action(&s) == OGUZ_ACTION_SAVE_PREFS);
    }
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_RIGHT);
    CHECK(s.theme == OGUZ_THEME_NIGHT && oguz_shell_take_action(&s) == OGUZ_ACTION_SAVE_PREFS);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_LEFT);
    CHECK(s.theme == OGUZ_THEME_HIGH_CONTRAST);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_RIGHT);
    CHECK(s.theme == OGUZ_THEME_NIGHT);


    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_DOWN); /* brightness */
    for (unsigned i = 0; i < 20; ++i) oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_LEFT);
    CHECK(s.brightness == 10 && oguz_shell_take_action(&s) == OGUZ_ACTION_BACKLIGHT);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_DOWN); /* volume */
    s.volume = 98;
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_RIGHT);
    CHECK(s.volume == 100 && oguz_shell_take_action(&s) == OGUZ_ACTION_VOLUME);

    /* Wi-Fi modal: scan queued, no network traffic until explicit Enter+Enter. */
    s.cursor = OGUZ_SETTING_WIFI;
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_ENTER);
    CHECK(s.view == OGUZ_VIEW_WIFI_LIST && oguz_shell_take_action(&s) == OGUZ_ACTION_WIFI_SCAN);
    s.list_count = 3;
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_DOWN);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_ENTER);
    CHECK(s.view == OGUZ_VIEW_WIFI_PASS && oguz_shell_take_action(&s) == OGUZ_ACTION_NONE);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_BACK);
    CHECK(s.view == OGUZ_VIEW_WIFI_LIST);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_BACK);
    CHECK(s.page == OGUZ_SHELL_SETTINGS && s.view == OGUZ_VIEW_ROOT);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_BACK);
    CHECK(s.page == OGUZ_SHELL_HOME);

    /* News: no fetch at boot; fetch only on row 0 Enter. */
    s.home_selection = 2;
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_ENTER);
    CHECK(s.page == OGUZ_SHELL_NEWS && oguz_shell_take_action(&s) == OGUZ_ACTION_NONE);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_ENTER);
    CHECK(oguz_shell_take_action(&s) == OGUZ_ACTION_NEWS_FETCH);
    s.list_count = 4;
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_DOWN);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_ENTER);
    CHECK(s.view == OGUZ_VIEW_NEWS_ITEM && s.cursor == 1);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_BACK);
    CHECK(s.view == OGUZ_VIEW_ROOT && s.cursor == 1);
    oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_BACK);
    CHECK(s.page == OGUZ_SHELL_HOME);
}

static void test_arrow_editor_calc(void){
    oguz_keymap_state_t km;oguz_key_output_t out;oguz_keymap_init(&km);
    const struct{uint8_t r,c;char ch;oguz_shell_key_t nav;} keys[]={
        {2,11,';',OGUZ_SHELL_KEY_UP},{3,10,',',OGUZ_SHELL_KEY_LEFT},
        {3,11,'.',OGUZ_SHELL_KEY_DOWN},{3,12,'/',OGUZ_SHELL_KEY_RIGHT}};
    for(unsigned i=0;i<4;i++){
        tap(&km,keys[i].r,keys[i].c,false,&out);CHECK(out.action==OGUZ_KEY_ACTION_NAV && out.nav==keys[i].nav);
        tap(&km,keys[i].r,keys[i].c,true,&out);CHECK(out.action==OGUZ_KEY_ACTION_TEXT && out.text[0]==keys[i].ch);
        hold(&km,3,0,true);tap(&km,keys[i].r,keys[i].c,true,&out);CHECK(out.action==OGUZ_KEY_ACTION_NAV && out.nav==keys[i].nav);hold(&km,3,0,false);
    }
    char storage[128];oguz_textbuf_t b;oguz_textbuf_init(&b,storage,sizeof(storage));
    /* Plain WASD are letters in note/password mode, never navigation. */
    const uint8_t rows[]={1,2,2,2},cols[]={2,2,3,4};
    for(unsigned i=0;i<4;i++){tap(&km,rows[i],cols[i],true,&out);CHECK(out.action==OGUZ_KEY_ACTION_TEXT);CHECK(oguz_textbuf_insert(&b,out.text));}
    CHECK(!strcmp(b.data,"wasd"));tap(&km,2,13,true,&out);CHECK(out.action==OGUZ_KEY_ACTION_SUBMIT);CHECK(oguz_textbuf_insert(&b,"\n"));CHECK(oguz_textbuf_insert(&b,"not "));CHECK(oguz_textbuf_insert(&b,"ç"));CHECK(oguz_textbuf_insert(&b,"ı"));CHECK(oguz_textbuf_insert(&b,"ğ"));CHECK(strstr(b.data,"\nnot çığ")!=NULL);
    double result;CHECK(oguz_calc_eval("2+3*4",&result) && result==14);CHECK(oguz_calc_eval("(2+3)/4",&result) && result==1.25);
    oguz_shell_state_t sh;oguz_shell_init(&sh,OGUZ_THEME_NIGHT);oguz_shell_enter_page(&sh,OGUZ_SHELL_TOOLS);sh.cursor=OGUZ_TOOL_CALC;oguz_shell_handle_key(&sh,OGUZ_SHELL_KEY_ENTER);CHECK(sh.view==OGUZ_VIEW_CALC);
    oguz_shell_handle_key(&sh,OGUZ_SHELL_KEY_BACK);sh.cursor=OGUZ_TOOL_NOTES;oguz_shell_handle_key(&sh,OGUZ_SHELL_KEY_ENTER);CHECK(sh.view==OGUZ_VIEW_NOTE_LIST);oguz_shell_handle_key(&sh,OGUZ_SHELL_KEY_ENTER);CHECK(sh.view==OGUZ_VIEW_NOTE_EDIT && !sh.sd_mounted);
}

static void test_arcade(void) {
    for (unsigned kind = 0; kind < 3; ++kind) {
        oguz_arcade_t a, b;
        oguz_arcade_init(&a, (oguz_game_kind_t)kind, 42, 9);
        b = a;
        oguz_arcade_step(&a);
        CHECK(memcmp(&a, &b, sizeof(a)) == 0);
        CHECK(!oguz_arcade_pixel(&a, -1, 0));
        CHECK(!oguz_arcade_pixel(&a, 20, 14));
        for (unsigned tick = 0; tick < 10000; ++tick) {
            oguz_shell_key_t key = (oguz_shell_key_t)(1u + tick % 5u);
            if (!a.running || tick % 17u == 0) key = OGUZ_SHELL_KEY_ENTER;
            oguz_arcade_key(&a,key); oguz_arcade_key(&b,key);
            oguz_arcade_step(&a); oguz_arcade_step(&b);
            CHECK(memcmp(&a,&b,sizeof(a)) == 0);
            CHECK(a.high_score >= a.score);
            CHECK(oguz_arcade_tick_ms(&a) >= 60);
            for (int y = 0; y < 14; ++y) for (int x = 0; x < 20; ++x)
                (void)oguz_arcade_pixel(&a,x,y);
        }
    }
    oguz_arcade_t g;
    oguz_arcade_init(&g,OGUZ_GAME_RACE,1,0);
    g.running = true; g.cells[10][g.x] = 1;
    oguz_arcade_step(&g); CHECK(g.over && !g.running);
    oguz_arcade_key(&g,OGUZ_SHELL_KEY_ENTER); CHECK(g.running && !g.over);
    oguz_arcade_init(&g,OGUZ_GAME_TETRIS,1,0);
    /* Fill bottom row except four cells and lock a horizontal I piece. */
    memset(g.cells[13],1,10); memset(g.cells[13]+3,0,4);
    g.piece = 0; g.rotation = 0; g.x = 3; g.y = 12; g.running = true;
    oguz_arcade_step(&g); CHECK(g.score == 101 && !g.over);
    oguz_arcade_init(&g,OGUZ_GAME_PLATFORM,1,0);
    g.running = true; g.y = 12;
    oguz_arcade_key(&g,OGUZ_SHELL_KEY_UP);
    oguz_arcade_step(&g); CHECK(g.y < 12);
}

static void test_media_open_and_file_browser(void) {
    oguz_shell_state_t shell;oguz_shell_init(&shell,OGUZ_THEME_NIGHT);
    oguz_shell_enter_page(&shell,OGUZ_SHELL_MEDIA);shell.list_count=6;shell.cursor=3;
    CHECK(oguz_shell_handle_key(&shell,OGUZ_SHELL_KEY_ENTER));
    CHECK(shell.view==OGUZ_VIEW_PLAYER);CHECK(shell.cursor==3);
    CHECK(oguz_shell_take_action(&shell)==OGUZ_ACTION_MEDIA_OPEN);
    CHECK(oguz_shell_handle_key(&shell,OGUZ_SHELL_KEY_ENTER));
    CHECK(oguz_shell_take_action(&shell)==OGUZ_ACTION_MEDIA_PLAY);
    oguz_shell_handle_key(&shell,OGUZ_SHELL_KEY_BACK);
    oguz_shell_enter_page(&shell,OGUZ_SHELL_TOOLS);shell.cursor=OGUZ_TOOL_FILES;
    CHECK(oguz_shell_handle_key(&shell,OGUZ_SHELL_KEY_ENTER));
    CHECK(shell.view==OGUZ_VIEW_FILES);CHECK(shell.cursor==0);
    CHECK(oguz_shell_take_action(&shell)==OGUZ_ACTION_FILES_LIST);
    shell.list_count=5;oguz_shell_handle_key(&shell,OGUZ_SHELL_KEY_DOWN);
    CHECK(shell.cursor==1);
    oguz_shell_handle_key(&shell,OGUZ_SHELL_KEY_ENTER);
    CHECK(oguz_shell_take_action(&shell)==OGUZ_ACTION_FILES_OPEN);
    oguz_shell_handle_key(&shell,OGUZ_SHELL_KEY_BACK);
    CHECK(shell.view==OGUZ_VIEW_ROOT && shell.page==OGUZ_SHELL_TOOLS);
}

int main(void) {
    test_media_open_and_file_browser();
    double result = 0;
    CHECK(oguz_calc_eval("2+3*4", &result) && result == 14);
    CHECK(oguz_calc_eval("-(2+3)/2", &result) && result == -2.5);
    CHECK(oguz_calc_eval(".5 + 1.25", &result) && result == 1.75);
    CHECK(!oguz_calc_eval("1/0", &result));
    CHECK(!oguz_calc_eval("1+", &result));
    CHECK(!oguz_calc_eval("(2*3", &result));
    CHECK(!oguz_calc_eval("nan", &result));
    CHECK(!oguz_calc_eval("1e999", &result));
    CHECK(!oguz_calc_eval("", &result));
    CHECK(!oguz_calc_eval("2foo", &result));
    CHECK(!oguz_calc_eval("------------------------------1", &result));
    char hls_url[OGUZ_HLS_URL]; oguz_hls_playlist_t playlist;
    CHECK(oguz_hls_resolve("https://example.org/a/main.m3u8","../b.aac",hls_url,sizeof(hls_url)));
    CHECK(!strcmp(hls_url,"https://example.org/b.aac"));
    CHECK(!oguz_hls_resolve("https://example.org/a","https://user:pass@example.org/b",hls_url,sizeof(hls_url)));
    CHECK(!oguz_hls_resolve("https://example.org/a","http://example.org/b",hls_url,sizeof(hls_url)));
    CHECK(oguz_hls_parse("#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:42\n#EXTINF:6,\na.ts\n", "https://example.org/a.m3u8", &playlist));
    CHECK(playlist.sequence==42 && playlist.count==1);
    CHECK(!oguz_hls_parse("#EXTM3U\n#EXT-X-KEY:METHOD=AES-128\na.ts\n", "https://example.org/a", &playlist));
    test_arrow_editor_calc();
    test_arcade();
    CHECK(OGUZ_BACKLIGHT_PWM_BITS==8 && OGUZ_BACKLIGHT_PWM_HZ==1000);
    CHECK(OGUZ_BACKLIGHT_PWM_HZ*(1u<<OGUZ_BACKLIGHT_PWM_BITS)<=40000000u);
    CHECK(OGUZ_LCD_OFFSET_X==40 && OGUZ_LCD_OFFSET_Y==53);
    test_path();
    test_battery();
    test_wav();
    test_m3u();
    test_textbuf();
    test_rss();
    test_rss_turkish();
    test_keymap();
    test_snake();
    test_shell();
    printf("PASS: %u assertions across 12 host-testable modules\n", g_checks);
    return 0;
}
