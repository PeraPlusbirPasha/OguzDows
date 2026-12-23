/* OğuzDows 3.0 "Devrim" · host tests for the new Cardputer modules.
 * AI text sanitising/chunked decoding, 7 pixel-art games, BLE/Köprü
 * notification layer, Wi-Fi file server, radio catalogue and the 9-entry
 * shell Tools menu. Pure C, no ESP-IDF or LVGL needed. */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oguz_ai.h"
#include "oguz_bt_notify.h"
#include "oguz_fileserver.h"
#include "oguz_games_v3.h"
#include "oguz_radio_catalog.h"
#include "oguz_shell.h"

static unsigned g_checks;
static unsigned g_failures;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void test_ai_sanitize(void) {
    char out[96];
    /* Turkish letters survive byte-for-byte. */
    CHECK(oguz_ai_sanitize_utf8("İçerik: çğıöşü ÇĞİÖŞÜ", out, sizeof(out)) > 0);
    CHECK(!strcmp(out, "İçerik: çğıöşü ÇĞİÖŞÜ"));
    /* Control bytes and runs of spaces are cleaned up. */
    CHECK(oguz_ai_sanitize_utf8("Merhaba\x01  \x02 dunya  ", out, sizeof(out)) > 0);
    CHECK(!strcmp(out, "Merhaba dunya"));
    /* Invalid UTF-8 bytes are dropped, not printed. */
    CHECK(oguz_ai_sanitize_utf8("A\xff\xfe" "B", out, sizeof(out)) > 0);
    CHECK(!strcmp(out, "AB"));
    /* Bounded output is always NUL-terminated. */
    char small[6];
    CHECK(oguz_ai_sanitize_utf8("çok uzun bir metin", small, sizeof(small)) <= sizeof(small) - 1u);
    CHECK(small[sizeof(small) - 1u] == '\0' || strlen(small) < sizeof(small));
    /* NULL / empty input is safe. */
    CHECK(oguz_ai_sanitize_utf8(NULL, out, sizeof(out)) == 0 && out[0] == '\0');
    CHECK(oguz_ai_sanitize_utf8("x", NULL, 0) == 0);
}

static void test_ai_strip_chunked(void) {
    char out[128];
    const char *chunked = "5\r\nhello\r\n6\r\n world\r\n0\r\n\r\n";
    CHECK(oguz_ai_strip_chunked(chunked, strlen(chunked), out, sizeof(out)) > 0);
    CHECK(!strcmp(out, "hello world"));
    /* Fixed-size JSON bodies pass through untouched. */
    const char *json = "{\"summary\":\"Türkçe metin\"}";
    CHECK(oguz_ai_strip_chunked(json, strlen(json), out, sizeof(out)) > 0);
    CHECK(!strcmp(out, json));
    /* Non-chunked bodies are copied verbatim. */
    const char *raw = "duz metin";
    CHECK(oguz_ai_strip_chunked(raw, strlen(raw), out, sizeof(out)) > 0);
    CHECK(!strcmp(out, raw));
    /* Empty input yields an empty NUL-terminated string. */
    CHECK(oguz_ai_strip_chunked("", 0, out, sizeof(out)) == 0 && out[0] == '\0');
}

static void test_games_v3(void) {
    oguz_games_v3_t g;
    memset(&g, 0, sizeof(g));
    CHECK(OGUZ_V3_GAME_COUNT == 7);
    for (unsigned id = 0; id < (unsigned)OGUZ_V3_GAME_COUNT; ++id) {
        const oguz_v3_game_meta_t *m = oguz_v3_game_meta((oguz_v3_game_id_t)id);
        CHECK(m && m->title && m->title[0] && m->controls && m->controls[0]);
    }
    oguz_pacman_init(&g.pacman, 42u);
    CHECK(g.pacman.pellets_left > 0 && g.pacman.lives > 0);
    oguz_pacman_input(&g.pacman, OGUZ_SHELL_KEY_LEFT);
    uint16_t pellets_before = g.pacman.pellets_left;
    uint8_t lives_before = g.pacman.lives;
    for (int i = 0; i < 40; ++i) { oguz_pacman_step(&g.pacman); }
    /* The game must progress: pellets eaten, a life lost, or ghosts caught us. */
    CHECK(g.pacman.pellets_left < pellets_before || g.pacman.lives < lives_before || g.pacman.over);
    CHECK(g.pacman.score < 60000u);

    oguz_doom_init(&g.doom);
    CHECK(g.doom.hp > 0 && g.doom.ammo > 0);
    for (int i = 0; i < 8; ++i) {
        float d = oguz_doom_cast_ray(&g.doom, ((float)i - 4.0f) * 0.1f, NULL);
        CHECK(d > 0.0f && d < 1000.0f);
    }
    oguz_doom_input(&g.doom, OGUZ_SHELL_KEY_RIGHT);
    oguz_doom_input(&g.doom, OGUZ_SHELL_KEY_UP);

    oguz_solitaire_init(&g.solitaire, 7u);
    unsigned cards = 0;
    for (unsigned c = 0; c < 7u; ++c) { cards += g.solitaire.tab_len[c]; }
    CHECK(cards >= 7u && cards <= 28u);
    oguz_solitaire_input(&g.solitaire, OGUZ_SHELL_KEY_RIGHT);
    oguz_solitaire_input(&g.solitaire, OGUZ_SHELL_KEY_ENTER);

    oguz_okey_init(&g.okey, 9u);
    unsigned tiles = 0;
    for (unsigned i = 0; i < OGUZ_OKEY_RACK; ++i) { if (g.okey.rack[i]) ++tiles; }
    CHECK(tiles > 0);
    oguz_okey_input(&g.okey, OGUZ_SHELL_KEY_RIGHT);
    oguz_okey_sort_rack(&g.okey);

    oguz_mines_init(&g.mines, 11u);
    CHECK(g.mines.flags == 0 && g.mines.revealed == 0);
    oguz_mines_set_flag(&g.mines, true);
    CHECK(g.mines.flags == 1 && g.mines.state[g.mines.cy][g.mines.cx] == 2);
    oguz_mines_set_flag(&g.mines, false);
    CHECK(g.mines.flags == 0 && g.mines.state[g.mines.cy][g.mines.cx] == 0);
    oguz_mines_input(&g.mines, OGUZ_SHELL_KEY_ENTER, false);
    CHECK(g.mines.revealed > 0);
    oguz_mines_input(&g.mines, OGUZ_SHELL_KEY_RIGHT, false);
    CHECK(g.mines.cx >= 0 && g.mines.cx < OGUZ_MINE_W);

    oguz_pinball_init(&g.pinball);
    CHECK(!g.pinball.launched && g.pinball.balls_left > 0);
    oguz_pinball_input(&g.pinball, OGUZ_SHELL_KEY_ENTER);
    CHECK(g.pinball.launched);
    for (int i = 0; i < 60; ++i) { oguz_pinball_step(&g.pinball, 0.016f); }
    CHECK(isfinite(g.pinball.bx) && isfinite(g.pinball.by));

    oguz_angry_init(&g.angry);
    CHECK(g.angry.angle_deg >= 15.0f && g.angry.angle_deg <= 75.0f);
    for (int i = 0; i < 8; ++i) { oguz_angry_input(&g.angry, OGUZ_SHELL_KEY_UP); }
    CHECK(g.angry.angle_deg >= 15.0f && g.angry.angle_deg <= 75.0f);
    oguz_angry_input(&g.angry, OGUZ_SHELL_KEY_ENTER);
    CHECK(g.angry.flying);
    for (int i = 0; i < 60; ++i) { oguz_angry_step(&g.angry, 0.016f); }
    CHECK(isfinite(g.angry.bx) && isfinite(g.angry.by));
}

static unsigned g_tones;
static oguz_notif_tone_t g_last_tone;
static void tone_spy(oguz_notif_tone_t tone, void *ctx) {
    (void)ctx;
    ++g_tones;
    g_last_tone = tone;
}

static void test_bt_notify(void) {
    oguz_bt_notify_init(tone_spy, NULL);
    oguz_notif_clear();
    CHECK(oguz_notif_count() == 0 && oguz_notif_unread_count() == 0);
    CHECK(oguz_notif_push("WhatsApp", "Ayşe", "Merhaba, müsait misin?", 1000u));
    CHECK(oguz_notif_count() == 1 && oguz_notif_unread_count() == 1);
    const oguz_notif_t *n = oguz_notif_get(0);
    CHECK(n && !strcmp(n->app, "WhatsApp") && strstr(n->title, "Ayşe") && n->unread);
    CHECK(g_tones >= 1 && g_last_tone == OGUZ_TONE_NOTIF);
    for (unsigned i = 0; i < OGUZ_NOTIF_MAX + 5u; ++i) {
        (void)oguz_notif_push("Posta", "Konu", "Gövde", 2000u + i);
    }
    CHECK(oguz_notif_count() <= OGUZ_NOTIF_MAX);
    oguz_notif_mark_all_read();
    CHECK(oguz_notif_unread_count() == 0);
    oguz_notif_clear();
    CHECK(oguz_notif_count() == 0);

    oguz_call_set_incoming("Ayşe Yılmaz", "05551234567");
    const oguz_call_info_t *call = oguz_call_info();
    CHECK(call && call->state == OGUZ_CALL_RINGING && strstr(call->caller, "Ayşe"));
    CHECK(g_tones >= 4 && g_last_tone == OGUZ_TONE_CALL_RING);
    oguz_call_accept();
    CHECK(oguz_call_info()->state == OGUZ_CALL_ACTIVE);
    oguz_call_toggle_mute();
    CHECK(oguz_call_info()->muted);
    oguz_call_reject();
    CHECK(oguz_call_info()->state == OGUZ_CALL_ENDED);

    for (unsigned t = 0; t < 4u; ++t) {
        uint16_t f = 0, d = 0; uint8_t r = 0;
        oguz_notif_tone_params((oguz_notif_tone_t)t, &f, &d, &r);
        CHECK(f >= 400u && d >= 30u && r >= 1u);
    }
    uint16_t nf = 0, cf = 0, d2 = 0; uint8_t r2 = 0;
    oguz_notif_tone_params(OGUZ_TONE_NOTIF, &nf, &d2, &r2);
    oguz_notif_tone_params(OGUZ_TONE_CALL_RING, &cf, &d2, &r2);
    CHECK(nf != cf); /* notification and ring tones are distinguishable */
    CHECK(oguz_audio_route_label(OGUZ_AUDIO_ROUTE_PHONE) != NULL);
    CHECK(oguz_audio_route_label(OGUZ_AUDIO_ROUTE_BT_HEADSET) != NULL);
    CHECK(oguz_audio_route_label(OGUZ_AUDIO_ROUTE_CARDPUTER_BRIDGE) != NULL);
}

static void test_fileserver(void) {
    char path[96];
    CHECK(oguz_filesrv_safe_path("", path, sizeof(path)) && !strcmp(path, OGUZ_FILESRV_ROOT_DIR));
    CHECK(oguz_filesrv_safe_path("notlar/deneme.txt", path, sizeof(path)));
    CHECK(!strcmp(path, "/sdcard/notlar/deneme.txt"));
    CHECK(oguz_filesrv_safe_path("/onek.txt", path, sizeof(path)) && !strcmp(path, "/sdcard/onek.txt"));
    CHECK(!oguz_filesrv_safe_path("../etc/passwd", path, sizeof(path)));
    CHECK(!oguz_filesrv_safe_path("a/../../b", path, sizeof(path)));
    CHECK(!oguz_filesrv_safe_path("a\\b.txt", path, sizeof(path)));
    CHECK(!oguz_filesrv_safe_path("a\nb", path, sizeof(path)));
    /* NULL path is treated like the empty path: the SD root itself. */
    CHECK(oguz_filesrv_safe_path(NULL, path, sizeof(path)) && !strcmp(path, OGUZ_FILESRV_ROOT_DIR));
    CHECK(!oguz_filesrv_safe_path("a", path, 8));

    CHECK(oguz_filesrv_check_token("", NULL));          /* token yoksa açık */
    CHECK(oguz_filesrv_check_token(NULL, "x"));
    CHECK(!oguz_filesrv_check_token("gizli", NULL));
    CHECK(!oguz_filesrv_check_token("gizli", ""));
    CHECK(oguz_filesrv_check_token("gizli", "gizli"));
    CHECK(!oguz_filesrv_check_token("gizli", "gizl"));
    CHECK(!oguz_filesrv_check_token("gizli", "gizlX"));

    const char *html = oguz_filesrv_index_html();
    CHECK(html && strstr(html, "OğuzDows 3.0") && strstr(html, "viewport") && strstr(html, "/api/list"));
    CHECK(!oguz_filesrv_is_running());
    oguz_filesrv_stop(); /* stopping when stopped is a no-op */
    CHECK(!oguz_filesrv_is_running());
    CHECK(OGUZ_FILESRV_DEFAULT_PORT == 8080u);
    CHECK(!strcmp(OGUZ_FILESRV_DEFAULT_SSID, "OguzDows-FileServer"));
}

static void test_radio_catalog(void) {
    CHECK(oguz_radio_total_count() == OGUZ_RADIO_PRESET_COUNT);
    CHECK(OGUZ_RADIO_PRESET_COUNT >= 36u);
    CHECK(oguz_radio_preset(0) && oguz_radio_preset(OGUZ_RADIO_PRESET_COUNT - 1u));
    CHECK(oguz_radio_preset(OGUZ_RADIO_PRESET_COUNT) == NULL);
    CHECK(oguz_radio_entry(0) == oguz_radio_preset(0));
    CHECK(oguz_radio_entry(OGUZ_RADIO_PRESET_COUNT) == NULL);
    size_t sum = 0;
    for (unsigned i = 0; i < OGUZ_RADIO_PRESET_COUNT; ++i) {
        const oguz_radio_preset_t *p = oguz_radio_preset(i);
        CHECK(p && p->stream.name[0] && p->stream.url[0]);
        CHECK(p && (p->codec == OGUZ_RADIO_CODEC_MP3 || p->codec == OGUZ_RADIO_CODEC_AAC));
        CHECK(p && p->category > OGUZ_RADIO_CAT_ALL && p->category < OGUZ_RADIO_CAT_COUNT);
        CHECK(p && p->genre && p->genre[0]);
    }
    for (unsigned c = 1; c < (unsigned)OGUZ_RADIO_CAT_COUNT; ++c) {
        size_t n = oguz_radio_count_by_category((oguz_radio_cat_t)c);
        CHECK(n > 0); /* her kategori dolu */
        CHECK(oguz_radio_preset_by_category((oguz_radio_cat_t)c, n - 1u) != NULL);
        CHECK(oguz_radio_preset_by_category((oguz_radio_cat_t)c, n) == NULL);
        CHECK(oguz_radio_category_name((oguz_radio_cat_t)c) != NULL);
        sum += n;
    }
    CHECK(sum == OGUZ_RADIO_PRESET_COUNT);
    /* Missing JSON file must not disturb the built-in catalogue. */
    CHECK(oguz_radio_load_custom_json("/nonexistent/radyo.json") == 0);
    CHECK(oguz_radio_total_count() == OGUZ_RADIO_PRESET_COUNT);
}

static void test_shell_tools(void) {
    CHECK(OGUZ_SHELL_TOOLS_COUNT == 9);
    CHECK(OGUZ_TOOL_FILESRV == 8);
    CHECK(oguz_shell_tool_label(OGUZ_TOOL_FILESRV) != NULL && oguz_shell_tool_label(OGUZ_TOOL_FILESRV)[0]);
    CHECK(oguz_shell_tool_label(OGUZ_SHELL_TOOLS_COUNT) && !oguz_shell_tool_label(OGUZ_SHELL_TOOLS_COUNT)[0]);

    oguz_shell_state_t s;
    oguz_shell_init(&s, OGUZ_THEME_NIGHT);
    oguz_shell_enter_page(&s, OGUZ_SHELL_TOOLS);
    (void)oguz_shell_take_action(&s);
    CHECK(s.page == OGUZ_SHELL_TOOLS && s.view == OGUZ_VIEW_ROOT);
    CHECK(s.list_count == OGUZ_SHELL_TOOLS_COUNT);
    for (unsigned i = 0; i < OGUZ_TOOL_FILESRV; ++i) {
        (void)oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_DOWN);
    }
    CHECK(s.cursor == OGUZ_TOOL_FILESRV);
    (void)oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_ENTER);
    CHECK(s.view == OGUZ_VIEW_FILESRV);
    CHECK(!strcmp(oguz_shell_page_title(&s), "Dosya Sunucusu"));
    (void)oguz_shell_take_action(&s); /* ENTER'ın bıraktığı önceki eylemler */
    (void)oguz_shell_take_action(&s);
    (void)oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_ENTER);
    CHECK(s.pending_action == OGUZ_ACTION_FILESRV_TOGGLE);
    CHECK(oguz_shell_take_action(&s) == OGUZ_ACTION_FILESRV_TOGGLE);
    (void)oguz_shell_handle_key(&s, OGUZ_SHELL_KEY_BACK);
    CHECK(s.view != OGUZ_VIEW_FILESRV); /* geri: Araçlar listesine döner */
}

int main(void) {
    test_ai_sanitize();
    test_ai_strip_chunked();
    test_games_v3();
    test_bt_notify();
    test_fileserver();
    test_radio_catalog();
    test_shell_tools();
    if (g_failures) { printf("FAILED: %u of %u assertions\n", g_failures, g_checks); return 1; }
    printf("PASS: %u assertions across 6 new v3 host-testable modules\n", g_checks);
    return 0;
}
