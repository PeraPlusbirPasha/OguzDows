#define _POSIX_C_SOURCE 200809L /* fmemopen: rc80 png testi */
/* rc50 host sözleşme testleri: radyo tekilliği, captive DNS, dosya yolu
 * güvenliği, hibrit AI (yerel + ai.json bulut), BLE yük ayrıştırıcısı,
 * M.LAUNCH katalog ve kabuk yönlendirmesi. -Wall -Wextra -Werror ile. */
#include "oguz_ai.h"
#include "oguz_charts.h"   /* rc80 */
#include "oguz_m3u.h"      /* rc80 */
#include "oguz_png.h"      /* rc80 */
#include "oguz_bt_notify.h"
#include "oguz_fileserver.h"
#include "oguz_games_v3.h"
#include "oguz_radio_catalog.h"
#include "oguz_session.h"
#include "oguz_tts.h"
#include "oguz_shell.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_radio_catalog(void) {
    assert(OGUZ_RADIO_PRESET_COUNT == 32); /* rc87: AAC-only 32 */
    size_t total_by_cat = 0;
    for (int c = 0; c < OGUZ_RADIO_CAT_COUNT; ++c) {
        total_by_cat += oguz_radio_count_by_category((oguz_radio_cat_t)c == OGUZ_RADIO_CAT_ALL
                                                         ? OGUZ_RADIO_CAT_TR_POP
                                                         : (oguz_radio_cat_t)c);
        if (c != OGUZ_RADIO_CAT_ALL) {
            assert(oguz_radio_count_by_category((oguz_radio_cat_t)c) >= 2u); /* rc87: AAC-only (Rock=2) */
        }
    }
    assert(total_by_cat == 41u); /* rc87: TR_POP(9) + tum kategoriler (32) */
    for (size_t i = 0; i < OGUZ_RADIO_PRESET_COUNT; ++i) {
        const oguz_radio_preset_t *p = oguz_radio_preset(i);
        assert(p && p->stream.name[0] && p->stream.url[0]);
        /* rc85: HTTP serbest (TLS'siz akis RAM'de ~26K kazanir; oguz_m3u_valid_stream_url de izin veriyor) */
        assert(strncmp(p->stream.url, "https://", 8) == 0 || strncmp(p->stream.url, "http://", 7) == 0);
        /* rc87: yerlesik katalog AAC-only (MP3 cozucu SD/ozel listelerde durur) */
        assert(p->codec == OGUZ_RADIO_CODEC_AAC);
        for (size_t j = i + 1; j < OGUZ_RADIO_PRESET_COUNT; ++j) {
            const oguz_radio_preset_t *q = oguz_radio_preset(j);
            assert(strcmp(p->stream.url, q->stream.url) != 0);
            assert(strcmp(p->stream.name, q->stream.name) != 0);
        }
    }
    assert(oguz_radio_preset(OGUZ_RADIO_PRESET_COUNT) == NULL);
}

static void test_radio_custom_dedup(void) {
    const char *path = "/tmp/oguz_rc50_rad yo.json";
    FILE *f = fopen(path, "wb");
    assert(f);
    const oguz_radio_preset_t *first = oguz_radio_preset(0);
    fprintf(f, "{\"name\":\"Kopya Istasyon\",\"url\":\"%s\",\"genre\":\"Pop\"}\n", first->stream.url);
    fprintf(f, "{\"name\":\"%s\",\"url\":\"https://ornek.example/yeni.mp3\",\"genre\":\"Pop\"}\n", first->stream.name);
    fputs("{\"name\":\"Yeni Ozel\",\"url\":\"https://ornek.example/yeni.mp3\",\"genre\":\"Rock\",\"category\":\"rock\"}\n", f);
    fclose(f);
    const size_t added = oguz_radio_load_custom_json(path);
    assert(added == 1);
    const oguz_radio_preset_t *e = oguz_radio_entry(OGUZ_RADIO_PRESET_COUNT);
    assert(e && strcmp(e->stream.name, "Yeni Ozel") == 0);
    assert(e->category == OGUZ_RADIO_CAT_ROCK);
    assert(oguz_radio_total_count() == OGUZ_RADIO_PRESET_COUNT + 1u);
    assert(oguz_radio_load_custom_json("/tmp/oguz_rc50_yok.json") == 0);
    assert(oguz_radio_total_count() == OGUZ_RADIO_PRESET_COUNT);
}

static void test_fileserver_paths_and_dns(void) {
    char abs_path[128];
    assert(oguz_filesrv_safe_path("oguz/not.txt", abs_path, sizeof(abs_path)));
    assert(strcmp(abs_path, "/sdcard/oguz/not.txt") == 0);
    assert(oguz_filesrv_safe_path("", abs_path, sizeof(abs_path)));
    assert(strcmp(abs_path, "/sdcard") == 0);
    assert(!oguz_filesrv_safe_path("../gizli.txt", abs_path, sizeof(abs_path)));
    assert(!oguz_filesrv_safe_path("a/../../b", abs_path, sizeof(abs_path)));
    assert(!oguz_filesrv_safe_path("a\\b.txt", abs_path, sizeof(abs_path)));
    assert(!oguz_filesrv_safe_path("kotu\nad", abs_path, sizeof(abs_path)));

    /* DNS: example.com A sorgusu -> QR=1, ANCOUNT=1, 192.168.4.1 */
    unsigned char query[64] = {0x12, 0x34, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0,
                               7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0,
                               0, 1, 0, 1};
    unsigned char resp[128];
    const size_t rlen = oguz_filesrv_dns_handle_packet(query, sizeof(query), resp, sizeof(resp));
    assert(rlen == 12u + 17u + 16u);
    assert(resp[0] == 0x12 && resp[1] == 0x34);
    assert((resp[2] & 0x80u) != 0);
    assert(resp[7] == 1); /* ANCOUNT alt bayt */
    assert(resp[rlen - 4] == 192 && resp[rlen - 3] == 168 &&
           resp[rlen - 2] == 4 && resp[rlen - 1] == 1);
    assert(oguz_filesrv_dns_handle_packet(query, 8, resp, sizeof(resp)) == 0);
    assert(oguz_filesrv_dns_handle_packet(NULL, sizeof(query), resp, sizeof(resp)) == 0);
    /* rc52: AAAA sorgusu NODATA alir (sahte A cevabi bazi istemcileri bozar) */
    unsigned char query6[64];
    memcpy(query6, query, sizeof(query));
    query6[25] = 0; query6[26] = 28; /* QTYPE=AAAA (12 hdr + 13 qname sonrasi) */
    const size_t rlen6 = oguz_filesrv_dns_handle_packet(query6, sizeof(query), resp, sizeof(resp));
    assert(rlen6 == 12u + 17u);
    assert(resp[7] == 0); /* ANCOUNT=0 */

    assert(oguz_filesrv_is_captive_probe("/generate_204"));
    assert(oguz_filesrv_is_captive_probe("/hotspot-detect.html"));
    assert(oguz_filesrv_is_captive_probe("/ncsi.txt?x=1"));
    assert(!oguz_filesrv_is_captive_probe("/api/download"));
    assert(!oguz_filesrv_is_captive_probe("/generate_204x"));
}

static void test_ai_offline_and_cloud(void) {
    oguz_ai_result_t res;
    assert(oguz_ai_query(NULL, "25*4", &res));
    assert(res.source == OGUZ_AI_SRC_MATH);
    assert(oguz_ai_query(NULL, "10 km", &res));
    assert(res.source == OGUZ_AI_SRC_UNIT);
    assert(oguz_ai_query(NULL, "oguzdows cep nedir", &res));
    assert(res.found);

    /* Bilinmeyen soru: yerel bulamaz, needs_web=true (çevrimiçi önerisi) */
    oguz_ai_result_t unknown;
    const bool found = oguz_ai_query(NULL, "zxqv blorp neden cok mavi", &unknown);
    (void)found;
    assert(unknown.needs_web);

    /* ai.json yoksa yapılandırma yok -> çevrimdışı (fallback) */
    oguz_ai_cloud_cfg_t cfg;
    assert(!oguz_ai_load_cloud_config("/tmp/oguz_rc50_ai_yok.json", &cfg));

    const char *path = "/tmp/oguz_rc50_ai.json";
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("{\"endpoint\":\"https://api.example.test/v1/chat/completions\","
          "\"model\":\"test-model-1\",\"api_key\":\"sk-test-123\"}\n", f);
    fclose(f);
    assert(oguz_ai_load_cloud_config(path, &cfg));
    assert(strcmp(cfg.model, "test-model-1") == 0);
    assert(strcmp(cfg.api_key, "sk-test-123") == 0);

    char body[OGUZ_AI_CLOUD_REQ_BYTES];
    size_t body_len = 0;
    assert(oguz_ai_build_chat_request(&cfg, "Merhaba \"dunya\" nasil?", body, sizeof(body), &body_len));
    assert(body_len > 0 && body_len < sizeof(body));
    assert(strstr(body, "\"max_tokens\":256") != NULL);
    assert(strstr(body, "test-model-1") != NULL);
    assert(strstr(body, "\\\"dunya\\\"") != NULL); /* JSON escape */

    const char *chat = "{\"choices\":[{\"message\":{\"role\":\"assistant\","
                       "\"content\":\"Merhaba! Size nasil yardimci olabilirim?\"}}]}";
    oguz_ai_result_t cres;
    assert(oguz_ai_parse_chat_json(chat, strlen(chat), &cres));
    assert(cres.source == OGUZ_AI_SRC_WEB);
    assert(strstr(cres.answer, "y rn") != NULL || strstr(cres.answer, "yardimci") != NULL);
    const char *errjson = "{\"error\":{\"message\":\"gecersiz anahtar\"}}";
    assert(!oguz_ai_parse_chat_json(errjson, strlen(errjson), &cres));
}

static void test_bt_gatt_payload(void) {
    oguz_bt_notify_init(NULL, NULL);
    assert(strstr(oguz_bt_companion_requirement(), "mobile/launcher") != NULL);
    assert(oguz_bt_parse_gatt_payload("NOTIF|Mesajlar|Deniz|Toplantiyi hatirlat"));
    assert(oguz_notif_count() == 1);
    assert(oguz_bt_parse_gatt_payload("CALL|Ayse|05551234567"));
    assert(oguz_call_info()->state == OGUZ_CALL_RINGING);
    assert(oguz_bt_parse_gatt_payload("HANGUP"));
    assert(oguz_call_info()->state == OGUZ_CALL_ENDED);
    assert(!oguz_bt_parse_gatt_payload("BILINMEYEN|a|b"));
    assert(!oguz_bt_parse_gatt_payload(""));
}

static void test_shell_games_and_session(void) {
    oguz_shell_state_t state;
    oguz_shell_init(&state, OGUZ_THEME_NIGHT);
    /* rc52: HOME sadelestirildi - 6 karo; BELLEK/MAGAZA/SD UYGULAMALARI kaldirildi. */
    assert(OGUZ_SHELL_HOME_ITEM_COUNT == 6);
    assert(strcmp(oguz_shell_home_item(0), "MEDYA") == 0);
    assert(strcmp(oguz_shell_home_item(5), "AYARLAR") == 0);
    assert(strcmp(oguz_shell_home_item(6), "") == 0);
    oguz_shell_enter_page(&state, OGUZ_SHELL_GAMES);
    assert(state.view == OGUZ_VIEW_GAMES_V3);
    assert(OGUZ_SHELL_TOOLS_COUNT == 10);
    for (uint8_t i = 0; i < OGUZ_SHELL_TOOLS_COUNT; ++i) {
        assert(strstr(oguz_shell_tool_label(i), "Oyunlar 3.0") == NULL);
    }
    assert(oguz_shell_handle_key(&state, OGUZ_SHELL_KEY_BACK));
    assert(state.page == OGUZ_SHELL_HOME);
    assert(state.view == OGUZ_VIEW_ROOT);

    oguz_pacman_t pac;
    oguz_pacman_init(&pac, 7u);
    oguz_pacman_input(&pac, OGUZ_SHELL_KEY_RIGHT);
    oguz_solitaire_t sol;
    oguz_solitaire_init(&sol, 11u);
    assert(sol.tab_len[0] + sol.tab_len[1] > 0 || sol.stock_len > 0);

    assert(oguz_session_budget(OGUZ_SESSION_RADIO) == 16384u);
    assert(oguz_session_min_block(OGUZ_SESSION_RADIO) == 8192u);
    assert(oguz_session_reserve() == 4096u);
    assert(oguz_session_required(OGUZ_SESSION_RADIO) == 16384u + 4096u);
}


static void test_ai_cloud_rc51(void) {
    const char *path = "/tmp/oguz_rc51_ai.json";
    remove(path);
    assert(!oguz_ai_cloud_file_exists(path));
    assert(oguz_ai_write_cloud_template(path));
    assert(oguz_ai_cloud_file_exists(path));
    char host[24];
    assert(!oguz_ai_cloud_configured(path, host, sizeof(host))); /* boş şablon hazır sayılmaz */
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("{\"endpoint\":\"https://api.ornek.com.tr/v1/chat/completions\",\"model\":\"mini\",\"api_key\":\"k\"}\n", f);
    fclose(f);
    assert(oguz_ai_cloud_configured(path, host, sizeof(host)));
    assert(strcmp(host, "api.ornek.com.tr") == 0);
    remove(path);
}

static int count_mines(const oguz_mines_t *g) {
    int n = 0;
    for (int y = 0; y < OGUZ_MINE_H; ++y)
        for (int x = 0; x < OGUZ_MINE_W; ++x)
            if (g->mines[y][x]) ++n;
    return n;
}

static void test_games_rc51(void) {
    /* Pac-Man: hayaletler ve oyuncu duvar içine girmez */
    {
        oguz_pacman_t pac;
        oguz_pacman_init(&pac, 7u);
        oguz_pacman_input(&pac, OGUZ_SHELL_KEY_LEFT);
        for (int i = 0; i < 150; ++i) {
            oguz_pacman_step(&pac);
            assert(pac.map[pac.py][pac.px] != 1);
            assert(pac.map[pac.gy[0]][pac.gx[0]] != 1);
            assert(pac.map[pac.gy[1]][pac.gx[1]] != 1);
            if (i == 40) oguz_pacman_input(&pac, OGUZ_SHELL_KEY_UP);
            if (pac.over || pac.won) break;
        }
    }
    /* Doom: duvar arkası vuruş yok; düşman yaklaşır ve temas hasar verir */
    {
        oguz_doom_t doom;
        oguz_doom_init(&doom);
        doom.px = 1.5f; doom.py = 2.5f; doom.angle = 0.0f;
        doom.ex[0] = 5.5f; doom.ey[0] = 2.5f;
        const uint8_t ammo0 = doom.ammo;
        oguz_doom_input(&doom, OGUZ_SHELL_KEY_ENTER);
        assert(doom.ammo == ammo0 - 1);
        assert(doom.ealive[0]);

        oguz_doom_init(&doom);
        doom.px = 1.5f; doom.py = 1.5f; doom.angle = 0.0f;
        doom.ex[0] = 8.5f; doom.ey[0] = 1.5f;
        for (int i = 0; i < 90; ++i) oguz_doom_step(&doom);
        assert(doom.ex[0] < 8.5f);

        oguz_doom_init(&doom);
        doom.px = 1.5f; doom.py = 1.5f; doom.angle = 0.0f;
        doom.ex[0] = 2.3f; doom.ey[0] = 1.5f;
        for (int i = 0; i < 12; ++i) oguz_doom_step(&doom);
        assert(doom.hp < 100);
    }
    /* Solitaire: kural dışı taşıma reddedilir, kurala uygun kabul edilir */
    {
        oguz_solitaire_t sol;
        oguz_solitaire_init(&sol, 11u);
        assert(sol.stock_len == 24 && sol.tab_len[0] == 1 && sol.tab_len[6] == 7);
        memset(sol.tableau, 0, sizeof(sol.tableau));
        memset(sol.tab_len, 0, sizeof(sol.tab_len));
        memset(sol.tab_hidden, 0, sizeof(sol.tab_hidden));
        memset(sol.found, 0, sizeof(sol.found));
        sol.tableau[0][0] = 2;  sol.tab_len[0] = 1;  /* S2 siyah */
        sol.tableau[1][0] = 1;  sol.tab_len[1] = 1;  /* As siyah: üzerine S2 konamaz */
        sol.cursor_col = 0; sol.selected_col = -1;
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_ENTER);
        sol.cursor_col = 1;
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_ENTER);
        assert(sol.tab_len[0] == 1 && sol.tab_len[1] == 1);
        sol.tableau[1][0] = 16; /* H3 kırmızı rank3 */
        sol.cursor_col = 0;
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_ENTER);
        sol.cursor_col = 1;
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_ENTER);
        assert(sol.tab_len[0] == 0 && sol.tab_len[1] == 2 && sol.tableau[1][1] == 2);
        /* Deste tepesinden fondasyon */
        sol.stock_len = 1; sol.stock[0] = 1; sol.stock_pos = 0;
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_DOWN);
        assert(sol.found[0] == 1 && sol.stock_len == 0);
        /* rc52: tek kart yerine gecerli yuzuy dizi tum olarak tasinir */
        memset(sol.tableau, 0, sizeof(sol.tableau));
        memset(sol.tab_len, 0, sizeof(sol.tab_len));
        memset(sol.tab_hidden, 0, sizeof(sol.tab_hidden));
        memset(sol.found, 0, sizeof(sol.found));
        sol.tableau[0][0] = 38; sol.tableau[0][1] = 11; sol.tableau[0][2] = 23;
        sol.tab_len[0] = 3; /* Q-diamonds(kirmizi) J-spades(siyah) 10-hearts(kirmizi) */
        sol.tableau[1][0] = 13; sol.tab_len[1] = 1; /* K-spades(siyah) */
        sol.cursor_col = 0; sol.selected_col = -1;
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_ENTER);
        sol.cursor_col = 1;
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_ENTER);
        assert(sol.tab_len[0] == 0 && sol.tab_len[1] == 4);
        assert(sol.tableau[1][1] == 38 && sol.tableau[1][3] == 23);
        /* gizli kart diziye giremez: dizi gizli kartin ustunden baslar */
        memset(sol.tableau, 0, sizeof(sol.tableau));
        memset(sol.tab_len, 0, sizeof(sol.tab_len));
        memset(sol.tab_hidden, 0, sizeof(sol.tab_hidden));
        sol.tableau[2][0] = 40; sol.tableau[2][1] = 21; sol.tableau[2][2] = 7;
        sol.tab_len[2] = 3; sol.tab_hidden[2] = 1; /* 8-kupa(kirmizi) 7-mac(kirmizi degil: siyah) gizli 1 */
        sol.tableau[3][0] = 9; sol.tab_len[3] = 1; /* 9-mac(siyah) */
        sol.cursor_col = 2; sol.selected_col = -1;
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_ENTER);
        sol.cursor_col = 3;
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_ENTER);
        assert(sol.tab_len[2] == 1 && sol.tab_len[3] == 3); /* 2 kart tasindi, gizli kaldi */
    }
    /* Okey: çek-at turu ve gerçek kazanç denetimi */
    {
        oguz_okey_t ok;
        oguz_okey_init(&ok, 42u);
        int nonzero = 0;
        for (int i = 0; i < OGUZ_OKEY_RACK; ++i) if (ok.rack[i]) ++nonzero;
        assert(nonzero == 14 && ok.bag_len == 47 && ok.rack[OGUZ_OKEY_RACK - 1] == 0 && ok.bot_count[0] == 14 && ok.bot_count[2] == 14);
        oguz_okey_input(&ok, OGUZ_SHELL_KEY_ENTER); /* çek */
        assert(ok.drawn_this_turn && ok.bag_len == 46);
        oguz_okey_input(&ok, OGUZ_SHELL_KEY_ENTER); /* at */
        assert(!ok.drawn_this_turn && ok.discard_top != 0);
        const uint8_t win15[14] = {1, 2, 3, 17, 18, 19, 7, 20, 33, 47, 48, 49, 37, 38};
        oguz_okey_init(&ok, 5u);
        for (int i = 0; i < 14; ++i) ok.rack[i] = win15[i];
        ok.rack[14] = 0;
        ok.bag_len = 1; ok.bag[0] = 39;
        ok.cursor = 0; ok.drawn_this_turn = false; ok.won = false;
        oguz_okey_input(&ok, OGUZ_SHELL_KEY_ENTER);
        assert(ok.won);
        /* Çiftler + kapanamayan taş kazanç sayılmaz (52 hiçbir meldede yok) */
        oguz_okey_init(&ok, 5u);
        {
            const uint8_t pairs14[14] = {1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7};
            for (int i = 0; i < 14; ++i) ok.rack[i] = pairs14[i];
        }
        ok.rack[14] = 0; ok.bag_len = 1; ok.bag[0] = 52; ok.won = false;
        ok.okey_tile = 26; /* elde yok; yaban taş olarak kullanılamaz */
        oguz_okey_input(&ok, OGUZ_SHELL_KEY_ENTER);
        assert(!ok.won);
    }
    /* Mayın: mayınlar ilk açılışta ve güvenli hücreyle yerleşir; bayrak çalışır */
    {
        oguz_mines_t mn;
        oguz_mines_init(&mn, 99u);
        assert(count_mines(&mn) == 0 && !mn.started);
        oguz_mines_input(&mn, OGUZ_SHELL_KEY_ENTER, false);
        assert(mn.started && count_mines(&mn) == OGUZ_MINE_COUNT && !mn.over);
        for (int y = mn.cy - 1; y <= mn.cy + 1; ++y)
            for (int x = mn.cx - 1; x <= mn.cx + 1; ++x)
                assert(!mn.mines[y][x]);
        int fx = -1, fy = -1;
        for (int y = 0; y < OGUZ_MINE_H && fx < 0; ++y)
            for (int x = 0; x < OGUZ_MINE_W; ++x)
                if (mn.state[y][x] == 0) { fx = x; fy = y; break; }
        assert(fx >= 0);
        mn.cx = fx; mn.cy = fy;
        oguz_mines_input(&mn, OGUZ_SHELL_KEY_END, true);
        assert(mn.state[fy][fx] == 2);
    }
    /* Pinball: kaba dt'de bile top sınırlar içinde kalır, ister istemez toplar azalır */
    {
        oguz_pinball_t pb;
        oguz_pinball_init(&pb);
        oguz_pinball_input(&pb, OGUZ_SHELL_KEY_ENTER);
        assert(pb.charging && !pb.launched); /* rc78: basili tut sarj */
        oguz_pinball_release(&pb);
        assert(pb.launched);
        for (int i = 0; i < 400 && !pb.over; ++i) {
            oguz_pinball_step(&pb, 0.05f);
            assert(pb.bx >= 0.0f && pb.bx <= 240.0f && pb.by == pb.by && pb.by <= 180.0f);
        }
        assert(pb.balls_left < 3);
    }
    
    /* rc78: UNO — dagitim, oynanabilirlik, bot turu, kazanc */
    {
        oguz_uno_t uno;
        oguz_uno_init(&uno, 77u);
        assert(uno.state == OGUZ_UNO_ST_MENU);
        oguz_uno_input(&uno, OGUZ_SHELL_KEY_ENTER); /* 1 KISILIK baslat */
        assert(uno.state == OGUZ_UNO_ST_PLAY && uno.humans == 1u);
        int total = 0;
        for (int pl = 0; pl < 4; ++pl) {
            assert(uno.hand_len[pl] == 7u);
            total += uno.hand_len[pl];
        }
        assert(total == 28);
        bool any_playable = false;
        for (uint8_t i = 0; i < uno.hand_len[0]; ++i)
            if (oguz_uno_playable(&uno, uno.hands[0][i])) any_playable = true;
        assert(any_playable); /* ilk oyuncu en az bir kart oynayabilmeli */
        oguz_uno_auto_play(&uno); /* insan (P0) hamlesini yapsin */
        int guard = 0;
        while (uno.state == OGUZ_UNO_ST_PLAY && !oguz_uno_is_human(&uno, uno.current) && guard < 40) {
            assert(oguz_uno_bot_turn(&uno));
            ++guard;
        }
        assert(guard >= 1); /* botlar sirayla oynamis olmali */
        assert(uno.state == OGUZ_UNO_ST_PLAY);
        uno.hand_len[1] = 1;
        uno.state = OGUZ_UNO_ST_PLAY;
        uno.current = 1;
        uno.cur_color = 0;
        uno.discard_top = 0; /* kirmizi 0 */
        uno.pending_draw = 0;
        uno.hands[1][0] = 5; /* kirmizi 5 */
        assert(oguz_uno_playable(&uno, uno.hands[1][0]));
        assert(oguz_uno_bot_turn(&uno));
        assert(uno.over && uno.winner == 1u && uno.hand_len[1] == 0u);
    }
    /* rc78: Blok Dunya — uretim, hareket, kir, kayit round-trip */
    {
        oguz_blok_t bk;
        oguz_blok_init(&bk, 1234u);
        assert(bk.mode == OGUZ_BLOK_MODE_MENU);
        oguz_blok_new_world(&bk, 1234u);
        assert(bk.mode == OGUZ_BLOK_MODE_PLAY);
        assert(oguz_blok_block_at(&bk, 12, 0, 12) == OGUZ_BLOK_STONE);
        const float py0 = bk.py;
        for (int i = 0; i < 30; ++i) oguz_blok_step(&bk, 0.05f, 0u);
        assert(bk.hp == 20 && bk.py > 0.0f && bk.py < (float)OGUZ_BLOK_H);
        assert(bk.py <= py0 + 0.01f);
        const uint16_t inv_dirt0 = bk.inv[OGUZ_BLOK_DIRT];
        bk.pitch = -1.1f;
        oguz_blok_break_block(&bk);
        assert(bk.blocks_broken >= 1u);
        assert(bk.inv[OGUZ_BLOK_DIRT] >= inv_dirt0 + 1u || bk.inv[OGUZ_BLOK_STONE] >= 1u || bk.inv[OGUZ_BLOK_GRASS] >= 1u);
        static uint8_t img[OGUZ_BLOK_SAVE_BYTES];
        const size_t n = oguz_blok_save_image(&bk, img, sizeof(img));
        assert(n == 16u + OGUZ_BLOK_WORLD_BYTES + 69u);
        oguz_blok_t bk2;
        oguz_blok_init(&bk2, 7u);
        assert(oguz_blok_load_image(&bk2, img, n));
        assert(bk2.mode == OGUZ_BLOK_MODE_PLAY && bk2.hp == bk.hp);
        assert(memcmp(bk2.world, bk.world, OGUZ_BLOK_WORLD_BYTES) == 0);
        img[40] ^= 0xFFu;
        oguz_blok_t bk3;
        oguz_blok_init(&bk3, 7u);
        assert(!oguz_blok_load_image(&bk3, img, n));
        bk.inv[OGUZ_BLOK_WOOD] = 2;
        bk.mode = OGUZ_BLOK_MODE_INV;
        bk.inv_sel = 0;
        oguz_blok_input(&bk, OGUZ_SHELL_KEY_ENTER);
        assert(bk.inv[OGUZ_BLOK_WOOD] == 1u && bk.inv[OGUZ_BLOK_PLANKS] >= 4u);
    }

    /* rc79: pixel-art agaclar, akici gunduz, odun envanteri */
    {
        oguz_blok_t bt;
        oguz_blok_init(&bt, 777u);
        oguz_blok_new_world(&bt, 777u);
        int wood = 0, leaves = 0;
        for (int i = 0; i < OGUZ_BLOK_WORLD_BYTES; ++i) {
            if (bt.world[i] == OGUZ_BLOK_WOOD) ++wood;
            else if (bt.world[i] == OGUZ_BLOK_LEAVES) ++leaves;
        }
        assert(wood >= 30 && leaves >= 60);
        bt.time = 1200u; assert(oguz_blok_dayness(&bt) == 255);
        bt.time = 100u; assert(oguz_blok_dayness(&bt) < 40);
        bt.time = 550u; assert(oguz_blok_dayness(&bt) > 80 && oguz_blok_dayness(&bt) < 200);
        bt.time = 1850u; assert(oguz_blok_dayness(&bt) > 80 && oguz_blok_dayness(&bt) < 200);
        assert(!oguz_blok_is_night(&bt));
        bt.time = 100u; assert(oguz_blok_is_night(&bt));
        /* govde odunu: alti da odun olan hucreyi tepeden (pitch -1.45) kir */
        int tx = -1, ty2 = -1, tz = -1;
        for (int z = 0; z < OGUZ_BLOK_D && tx < 0; ++z)
            for (int x = 0; x < OGUZ_BLOK_W && tx < 0; ++x)
                for (int y = 2; y < OGUZ_BLOK_H; ++y)
                    if (oguz_blok_block_at(&bt, x, y, z) == OGUZ_BLOK_WOOD &&
                        oguz_blok_block_at(&bt, x, y - 1, z) == OGUZ_BLOK_WOOD) { tx = x; ty2 = y; tz = z; break; }
        assert(tx >= 0);
        const uint16_t w0 = bt.inv[OGUZ_BLOK_WOOD];
        bt.px = (float)tx + 0.5f; bt.pz = (float)tz + 0.5f; bt.py = (float)ty2 - 0.12f;
        bt.pitch = -1.45f; bt.yaw = 0.0f; bt.mode = OGUZ_BLOK_MODE_PLAY; bt.dead = false;
        oguz_blok_break_block(&bt);
        assert(bt.inv[OGUZ_BLOK_WOOD] == w0 + 1u);
    }

    /* Angry Birds: kuş uçuşu taşma yapmadan biter */
    {
        oguz_angry_t ab;
        oguz_angry_init(&ab);
        ab.angle_deg = 45.0f; ab.power = 100.0f;
        oguz_angry_input(&ab, OGUZ_SHELL_KEY_ENTER);
        int guard = 0;
        while (ab.flying && guard++ < 400) {
            oguz_angry_step(&ab, 0.05f);
            assert(ab.bx[0] <= 240.0f || !ab.flying);
        }
        assert(!ab.flying);
    }
}

/* rc52: Doom canavar/silah/loot, Angry domuz/yetenek/bolum, Mines patlama, Race */
static void test_games_rc52(void) {
    /* ---- Doom: silah dongusu, tip hasari, loot, kazanma ---- */
    {
        oguz_doom_t d;
        oguz_doom_init(&d);
        assert(d.enemies_alive == OGUZ_DOOM_ENEMIES);
        assert(d.etype[0] == OGUZ_EVIL_VIRUS && d.etype[4] == OGUZ_EVIL_BRUTE);
        /* silah degistirme: PgDn 4 kez geri tabancaya doner */
        for (int i = 0; i < 4; ++i) oguz_doom_input(&d, OGUZ_SHELL_KEY_PAGE_DOWN);
        assert(d.weapon == OGUZ_WEP_PISTOL);
        assert(strcmp(oguz_doom_weapon_name(OGUZ_WEP_FLAME), "ALEV") == 0);
        /* bos sarjor: sesli uyarı, ates yok */
        d.ammo = 0;
        oguz_doom_input(&d, OGUZ_SHELL_KEY_ENTER);
        assert(d.sfx == OGUZ_SFX_EMPTY);

        /* dusmanin onune gecip tek tip hasari */
        oguz_doom_init(&d);
        d.px = 1.5f; d.py = 1.5f; d.angle = 0.0f;
        d.ex[0] = 4.5f; d.ey[0] = 1.5f; d.ehp[0] = 3;
        d.ammo = 40;
        oguz_doom_input(&d, OGUZ_SHELL_KEY_ENTER);
        assert(d.ehp[0] == 2);
        assert(d.ealive[0] && d.ammo == 39);
        d.fire_cd = 0;
        oguz_doom_input(&d, OGUZ_SHELL_KEY_ENTER);
        d.fire_cd = 0;
        oguz_doom_input(&d, OGUZ_SHELL_KEY_ENTER);
        assert(!d.ealive[0]);
        assert(d.enemies_alive == OGUZ_DOOM_ENEMIES - 1);
        /* ilk olus cephane dusurur, oyuncu ustune alinca toplar */
        assert(d.loot_kind[0] == 1);
        const uint8_t a0 = d.ammo;
        d.px = d.loot_x[0]; d.py = d.loot_y[0];
        oguz_doom_step(&d);
        assert(d.ammo == a0 + 8);
        assert(d.loot_kind[0] == 0);
        assert(d.sfx == OGUZ_SFX_PICKUP);
    }
    {
        /* alev silahi: konideki dusman yanar, arkadaki duvar vurmaz */
        oguz_doom_t d;
        oguz_doom_init(&d);
        d.px = 1.5f; d.py = 1.5f; d.angle = 0.0f;
        d.ex[1] = 2.9f; d.ey[1] = 1.5f; d.ehp[1] = 5;
        d.weapon = OGUZ_WEP_FLAME; d.ammo = 40;
        oguz_doom_input(&d, OGUZ_SHELL_KEY_ENTER);
        assert(d.ehp[1] == 3); /* 2 hasar */
        assert(d.sfx == OGUZ_SFX_FLAME);
    }
    {
        /* tum dusmanlar yok olunca won */
        oguz_doom_t d;
        oguz_doom_init(&d);
        d.px = 1.5f; d.py = 1.5f; d.angle = 0.0f;
        d.weapon = OGUZ_WEP_MG; d.ammo = 99;
        for (int e = 0; e < OGUZ_DOOM_ENEMIES; ++e) {
            d.ehp[e] = 1;
            d.ex[e] = 3.0f; d.ey[e] = 1.5f;
            oguz_doom_input(&d, OGUZ_SHELL_KEY_ENTER);
            assert(!d.ealive[e]);
            d.fire_cd = 0;
        }
        assert(d.enemies_alive == 0);
        assert(d.won);
    }
    /* ---- Angry: bolumler, yetenekler, gec/kal akisi ---- */
    {
        oguz_angry_t ab;
        oguz_angry_init(&ab);
        assert(ab.level == 0 && ab.targets_total == 2 && ab.birds_total == 3);
        oguz_angry_load_level(&ab, 9);
        assert(ab.level == 9 && ab.targets_total == 6 && ab.birds_total == 5);
        /* SARI: hiz hucumu (vx 1.7x) */
        oguz_angry_load_level(&ab, 2);
        assert(ab.bird_type == OGUZ_BIRD_YELLOW);
        oguz_angry_input(&ab, OGUZ_SHELL_KEY_ENTER);
        const float vx0 = ab.vx[0];
        oguz_angry_input(&ab, OGUZ_SHELL_KEY_ENTER);
        assert(ab.vx[0] > vx0 * 1.5f);
        assert(ab.sfx == OGUZ_SFX_DASH);
        /* MAVI: uce bolun */
        oguz_angry_load_level(&ab, 4);
        assert(ab.bird_type == OGUZ_BIRD_BLUE);
        oguz_angry_input(&ab, OGUZ_SHELL_KEY_ENTER);
        oguz_angry_input(&ab, OGUZ_SHELL_KEY_ENTER);
        assert(ab.nfly == OGUZ_AB_MAX_FLY);
        assert(ab.sfx == OGUZ_SFX_SPLIT);
        /* SIYAH: bomba domuzu oldurur, ucus biter */
        oguz_angry_load_level(&ab, 3);
        assert(ab.bird_type == OGUZ_BIRD_BLACK);
        ab.tx[0] = 40.0f; ab.ty[0] = 104.0f; ab.thp[0] = 2;
        oguz_angry_input(&ab, OGUZ_SHELL_KEY_ENTER);
        oguz_angry_input(&ab, OGUZ_SHELL_KEY_ENTER);
        assert(!ab.talive[0]);
        assert(ab.flying == false);
        /* tum domuzlar gidince won; sonraki bolum yuklenir */
        oguz_angry_load_level(&ab, 0);
        oguz_angry_input(&ab, OGUZ_SHELL_KEY_ENTER);
        for (int i = 0; i < OGUZ_AB_MAX_TARGETS; ++i) ab.talive[i] = false;
        ab.targets_alive = 0;
        oguz_angry_step(&ab, 0.033f);
        assert(ab.won);
        oguz_angry_load_level(&ab, ab.level + 1);
        assert(ab.level == 1 && ab.targets_total == 3);
        /* kuslar bitip domuz kalirsa over */
        oguz_angry_load_level(&ab, 0);
        ab.bird_idx = ab.birds_total;
        ab.flying = true; ab.nfly = 1;
        ab.bx[0] = 28.0f; ab.by[0] = 104.0f; ab.vx[0] = 10.0f; ab.vy[0] = 0.0f;
        ab.bx[0] = 300.0f;
        oguz_angry_step(&ab, 0.033f);
        assert(ab.over);
        assert(strcmp(oguz_angry_bird_name(OGUZ_BIRD_BLACK), "SİYAH") == 0);
    }
    /* ---- Mines: patlama merkezi + sesi ---- */
    {
        oguz_mines_t m;
        oguz_mines_init(&m, 12345u);
        oguz_mines_input(&m, OGUZ_SHELL_KEY_ENTER, false);
        assert(m.started);
        int mx = -1, my = -1;
        for (int y = 0; y < OGUZ_MINE_H && mx < 0; ++y)
            for (int x = 0; x < OGUZ_MINE_W; ++x)
                if (m.mines[y][x]) { mx = x; my = y; break; }
        assert(mx >= 0);
        m.cx = mx; m.cy = my;
        oguz_mines_input(&m, OGUZ_SHELL_KEY_ENTER, false);
        assert(m.over);
        assert(m.boom_x == mx && m.boom_y == my);
        assert(m.sfx == OGUZ_SFX_EXPLOSION);
    }
    /* ---- Race: gaz, gecme, carpma, game over ---- */
    {
        oguz_race_t r;
        oguz_race_init(&r, 777u);
        oguz_race_input(&r, OGUZ_SHELL_KEY_UP);
        for (int i = 0; i < 40; ++i) oguz_race_step(&r, 0.05f);
        assert(r.speed > 0.8f);
        assert(r.dist > 0.0f);
        /* gecme: hemen onumuzdeki arabayi solladik */
        r.car_on[0] = true; r.car_z[0] = -5.0f; r.car_v[0] = 0.05f;
        r.speed = 1.0f; r.crash_cd = 0; r.player_x = 0.8f;
        const uint16_t ot0 = r.overtakes;
        oguz_race_step(&r, 0.05f);
        assert(r.overtakes > ot0);
        /* carpma: seridimizdeki araba bizi vurur */
        r.car_on[1] = true; r.car_x[1] = r.player_x;
        r.car_z[1] = 3.0f; r.car_v[1] = 0.9f;
        r.crash_cd = 0;
        const uint8_t lv0 = r.lives;
        oguz_race_step(&r, 0.016f);
        assert(r.lives == lv0 - 1);
        assert(r.sfx == OGUZ_SFX_CRASH);
        /* son can da gidince over */
        r.lives = 1;
        r.car_on[2] = true; r.car_x[2] = r.player_x;
        r.car_z[2] = 3.0f; r.car_v[2] = 0.9f;
        r.crash_cd = 0;
        oguz_race_step(&r, 0.016f);
        assert(r.over);
    }
    /* ---- diger oyunlarda sfx izleri ---- */
    {
        oguz_pacman_t pac;
        oguz_pacman_init(&pac, 1u);
        oguz_pacman_step(&pac);
        assert(pac.sfx == OGUZ_SFX_WAKA);
        oguz_solitaire_t sol;
        oguz_solitaire_init(&sol, 42u);
        oguz_solitaire_input(&sol, OGUZ_SHELL_KEY_UP);
        assert(sol.sfx == OGUZ_SFX_CLICK);
        oguz_pinball_t pin;
        oguz_pinball_init(&pin);
        oguz_pinball_input(&pin, OGUZ_SHELL_KEY_ENTER);
        assert(pin.charging);
        oguz_pinball_release(&pin);
        assert(pin.sfx == OGUZ_SFX_LAUNCH);
    }
}

static size_t tts_sink_count;
static long tts_sink_energy;
static void tts_count_sink(const int16_t *samples, size_t count, void *ctx) {
    (void)ctx;
    tts_sink_count += count;
    for (size_t i = 0u; i < count; ++i) {
        const int v = samples[i];
        tts_sink_energy += v < 0 ? -(long)v : (long)v;
    }
}

static void test_translate_weather_tts_rc55(void) {
    char enc[128];
    oguz_ai_url_encode(enc, sizeof(enc), "Güneşli bir gün");
    assert(strstr(enc, "%C3%9C") == NULL); /* ü = C3 BC olmali, asagi dogrula */
    assert(strstr(enc, "%C3%BC") != NULL);
    assert(strstr(enc, "%20") != NULL);

    char out[256];
    const char *gtx = "[[[\"Hello world\",\"Merhaba d\\u00fcnya\",null,null,3]],null,\"tr\"]";
    assert(oguz_ai_parse_gtx(gtx, strlen(gtx), out, sizeof(out)));
    assert(strcmp(out, "Hello world") == 0);
    const char *gtx2 = "[[[\"G\\u00fcne\\u015f\",\"Sun\",null,null,3]],null,\"en\"]";
    assert(oguz_ai_parse_gtx(gtx2, strlen(gtx2), out, sizeof(out)));
    assert(strcmp(out, "Güneş") == 0);
    assert(!oguz_ai_parse_gtx("[[[null]]]", 9, out, sizeof(out)));

    const char *mm = "{\"responseData\":{\"translatedText\":\"HELLO \\\"WORLD\\\"\",\"match\":1},\"responseStatus\":200}";
    assert(oguz_ai_parse_mymemory(mm, strlen(mm), out, sizeof(out)));
    assert(strcmp(out, "HELLO \"WORLD\"") == 0);
    assert(!oguz_ai_parse_mymemory("{\"x\":1}", 7, out, sizeof(out)));

    const char *wt = "Parçalı bulutlu,+18°C,%65,12 km/sa</s>\nLang=tr";
    assert(oguz_ai_parse_wttr(wt, strlen(wt), out, sizeof(out)));
    assert(strcmp(out, "Parçalı bulutlu · +18°C · Nem %65 · Ruzgar 12 km/sa") == 0);

    /* rc56: gtx cok segment — tum parcalar birlesmeli (eski kod ilkini alirdi) */
    {
        const char *gtx3 = "[[[\"Hello \",\"Merhaba \",null,null,3],[\"world\",\"dünya\",null,null,3]],null,\"tr\"]";
        assert(oguz_ai_parse_gtx(gtx3, strlen(gtx3), out, sizeof(out)));
        assert(strcmp(out, "Hello world") == 0);
    }
    /* rc56: cevrimdisi cekirdek sozluk her iki yonde de calisir */
    assert(oguz_ai_translate_offline("Merhaba dünya", "tr", "en", out, sizeof(out)));
    assert(strcmp(out, "hello world") == 0);
    assert(oguz_ai_translate_offline("hello world", "en", "tr", out, sizeof(out)));
    assert(strcmp(out, "merhaba dünya") == 0);
    assert(oguz_ai_translate_offline("sicak hava ve soguk su", "tr", "en", out, sizeof(out)));
    assert(strstr(out, "hot") && strstr(out, "cold water"));
    assert(!oguz_ai_translate_offline("bilinmeyenxyz", "tr", "en", out, sizeof(out)));

    /* rc57: hava kosul siniflandirici (TR + EN) */
    assert(oguz_ai_weather_kind("Güneşli ve açık") == OGUZ_WX_SUN);
    assert(oguz_ai_weather_kind("Parçalı bulutlu") == OGUZ_WX_PARTLY);
    assert(oguz_ai_weather_kind("Kapalı") == OGUZ_WX_CLOUD);
    assert(oguz_ai_weather_kind("Yağmur yağıyor") == OGUZ_WX_RAIN);
    assert(oguz_ai_weather_kind("Kar yağışı") == OGUZ_WX_SNOW);
    assert(oguz_ai_weather_kind("Fırtına uyarısı") == OGUZ_WX_STORM);
    assert(oguz_ai_weather_kind("Sisli") == OGUZ_WX_FOG);
    assert(oguz_ai_weather_kind("Patchy rain nearby") == OGUZ_WX_RAIN);
    assert(oguz_ai_weather_kind("Sunny") == OGUZ_WX_SUN);
    assert(oguz_ai_weather_kind("") == OGUZ_WX_UNKNOWN);
    /* rc57: Open-Meteo JSON ayristirma */
    {
        const char *om = "{\"current\":{\"temperature_2m\":7.4,\"relative_humidity_2m\":84,\"weather_code\":61,\"wind_speed_10m\":18.7}}";
        assert(oguz_ai_parse_openmeteo(om, strlen(om), out, sizeof(out)));
        assert(strcmp(out, "Yağmurlu · 7°C · Nem %84 · Ruzgar 19km/sa") == 0);
        const char *om2 = "{\"temperature_2m\":-3.2,\"weather_code\":71}";
        assert(oguz_ai_parse_openmeteo(om2, strlen(om2), out, sizeof(out)));
        assert(strstr(out, "-3°C") && strstr(out, "Karlı"));
        assert(!oguz_ai_parse_openmeteo("{}", 2, out, sizeof(out)));
    }
    /* rc57: geocoding ilk sonuc koordinatlari */
    {
        const char *geo = "{\"results\":[{\"latitude\":41.0082,\"longitude\":28.9784,\"name\":\"Istanbul\"}]}";
        float la = 0.0f, lo = 0.0f;
        assert(oguz_ai_parse_geocode(geo, strlen(geo), &la, &lo));
        assert(la > 41.0f && la < 41.02f && lo > 28.97f && lo < 28.99f);
        assert(!oguz_ai_parse_geocode("{}", 2, &la, &lo));
    }

    /* rc63: MET Norway compact ayristirma (birimler dizeyken sayilar
     * ilk instant detaylarindan alinir; ruzgar m/s -> km/sa). */
    {
        const char *met = "{\"properties\":{\"meta\":{\"units\":{\"air_temperature\":\"celsius\",\"wind_speed\":\"m/s\"}}},\"timeseries\":[{\"time\":\"2026-12-27T15:00:00Z\",\"data\":{\"instant\":{\"details\":{\"air_pressure_at_sea_level\":1011.6,\"air_temperature\":6.5,\"relative_humidity\":92.1,\"wind_from_direction\":90.4,\"wind_speed\":3.3}},\"next_12_hours\":{\"summary\":{\"symbol_code\":\"lightrain\"}}}}]}";
        assert(oguz_ai_parse_metno(met, strlen(met), out, sizeof(out)));
        assert(strstr(out, "Yağmurlu") != NULL);
        assert(strstr(out, "7°C") != NULL);
        assert(strstr(out, "Nem %92") != NULL);
        assert(strstr(out, "Ruzgar 12 km/sa D") != NULL);
        assert(strstr(out, "1012 hPa") != NULL);
        assert(!oguz_ai_parse_metno("{}", 2, out, sizeof(out)));
    }
    /* rc63: 7Timer civillight (gunluk min/max + Beaufort ruzgar kategorisi). */
    {
        const char *sv = "{\"product\":\"civillight\",\"dataseries\":[{\"date\":20261227,\"weather\":\"cloudy\",\"temp2m\":{\"max\":6,\"min\":4},\"wind10m_max\":3},{\"date\":20261228,\"weather\":\"lightrain\",\"temp2m\":{\"max\":4,\"min\":2},\"wind10m_max\":2}]}";
        assert(oguz_ai_parse_7timer(sv, strlen(sv), out, sizeof(out)));
        assert(strcmp(out, "Bulutlu · 4..6°C · Ruzgar: Orta") == 0);
        assert(!oguz_ai_parse_7timer("{}", 2, out, sizeof(out)));
    }
    /* rc63: TDK gts anlam listesi (anlam_id/anlam_html karistirilmaz). */
    {
        const char *tdk = "[{\"madde\":\"kitap\",\"anlamlarListe\":[{\"anlam_id\":\"1\",\"anlam\":\"Ciltli veya ciltsiz yazi butunu\",\"anlam_html\":\"**x**\"},{\"anlam_id\":\"2\",\"anlam\":\"Her konuda yazilmis eser\"},{\"anlam_id\":\"3\",\"anlam\":\"Kutsal kitap\"}]}]";
        assert(oguz_ai_parse_tdk(tdk, strlen(tdk), out, sizeof(out)));
        assert(strstr(out, "1) Ciltli veya ciltsiz yazi butunu") != NULL);
        assert(strstr(out, "2) Her konuda yazilmis eser") != NULL);
        assert(strstr(out, "3) Kutsal kitap") != NULL);
        assert(!oguz_ai_parse_tdk("{\"error\":1}", 11, out, sizeof(out)));
    }
    /* TTS fonemleri */
    uint8_t ph[64];
    size_t n = oguz_tts_to_phonemes("Venüs", ph, sizeof(ph));
    assert(n == 5u);
    assert(ph[0] == OGUZ_TTS_PH_V && ph[1] == OGUZ_TTS_PH_E && ph[2] == OGUZ_TTS_PH_N);
    assert(ph[3] == OGUZ_TTS_PH_UU && ph[4] == OGUZ_TTS_PH_S);
    n = oguz_tts_to_phonemes("Dünya", ph, sizeof(ph));
    assert(n == 5u && ph[0] == OGUZ_TTS_PH_D && ph[1] == OGUZ_TTS_PH_UU && ph[4] == OGUZ_TTS_PH_A);
    n = oguz_tts_to_phonemes("8", ph, sizeof(ph)); /* sekiz */
    assert(n == 5u && ph[0] == OGUZ_TTS_PH_S && ph[4] == OGUZ_TTS_PH_Z);
    n = oguz_tts_to_phonemes("dağ", ph, sizeof(ph));
    assert(n == 3u && ph[2] == OGUZ_TTS_PH_GH);
    n = oguz_tts_to_phonemes("Saat 12.", ph, sizeof(ph));
    assert(n > 6u && ph[n - 1u] == OGUZ_TTS_PH_SENT);

    /* Render: ornek uretilmeli, enerji sifir olmamali */
    tts_sink_count = 0u; tts_sink_energy = 0;
    oguz_tts_render("Venüs sıcak bir gezegendir.", tts_count_sink, NULL);
    assert(tts_sink_count > 4000u && tts_sink_count < 60000u);
    assert(tts_sink_energy > 1000000L);
    /* rc56: ortalama |genlik| FS'in ~%3..%30 araliginda olmali — eski
     * kirpilmamis hali %50+ RMS ("bozuk" gurultu) uretiyordu. */
    {
        const long avg = tts_sink_energy / (long)tts_sink_count;
        assert(avg > 900L && avg < 10000L);
    }
    tts_sink_count = 0u; tts_sink_energy = 0;
    oguz_tts_render("", tts_count_sink, NULL);
    assert(tts_sink_count == 0u);
}

/* rc80: SD tile PNG decoder + radio-browser chart parser + playlist/ICY
 * yardimcilari + havuza istasyon ekleme (add_custom). */
static const unsigned char kTinyPng2x2[] = {
    0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a,0x00,0x00,0x00,0x0d,0x49,0x48,0x44,
    0x52,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x02,0x08,0x06,0x00,0x00,0x00,0x72,
    0xb6,0x0d,0x24,0x00,0x00,0x00,0x13,0x49,0x44,0x41,0x54,0x78,0x9c,0x63,0xf8,
    0xcf,0xc0,0xf0,0x1f,0x0c,0x81,0x34,0x08,0x34,0x00,0x00,0x49,0x49,0x09,0x78,
    0x28,0xa0,0xdb,0x77,0x00,0x00,0x00,0x00,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,
    0x82
};

static void test_rc80_png_charts_m3u(void) {
    /* PNG: 2x2 RGBA8 — satirlar (kirmizi,yesil)/(mavi,beyaz-opakdegil) */
    FILE *f = fmemopen((void *)kTinyPng2x2, sizeof(kTinyPng2x2), "rb");
    assert(f != NULL);
    oguz_png_dec_t *d = oguz_png_open(f);
    assert(d != NULL);
    assert(oguz_png_width(d) == 2u && oguz_png_height(d) == 2u);
    uint8_t row[8];
    assert(oguz_png_next_row(d, row) == 1);
    assert(row[0] == 255u && row[1] == 0u && row[2] == 0u && row[3] == 255u);
    assert(row[4] == 0u && row[5] == 255u && row[6] == 0u && row[7] == 255u);
    assert(oguz_png_next_row(d, row) == 1);
    assert(row[0] == 0u && row[1] == 0u && row[2] == 255u && row[3] == 255u);
    assert(row[4] == 255u && row[5] == 255u && row[6] == 255u && row[7] == 128u);
    assert(oguz_png_next_row(d, row) == 0);
    oguz_png_close(d);
    fclose(f);

    /* charts: MP3 + AAC+ + tekil-isim elemesi + hls UNKNOWN kabulü */
    static const char kJson[] =
        "[{\"codec\":\"MP3\",\"name\":\"Rock FM\",\"url_resolved\":\"https://s1.example.com/rock.mp3\",\"hls\":0},"
        "{\"name\":\"Jazz AAC\",\"url_resolved\":\"https://s2.example.com/jazz.aac\",\"codec\":\"AAC+\",\"hls\":0},"
        "{\"name\":\"Rock FM\",\"url_resolved\":\"https://dup.example.com/x.mp3\",\"codec\":\"MP3\",\"hls\":0},"
        "{\"name\":\"HLS Gizli\",\"url_resolved\":\"https://s3.example.com/h.m3u8\",\"codec\":\"UNKNOWN\",\"hls\":1},"
        "{\"name\":\"Ogg Kotuu\",\"url_resolved\":\"https://s4.example.com/o.ogg\",\"codec\":\"OGG\",\"hls\":0}]";
    oguz_chart_entry_t out[4];
    const size_t n = oguz_charts_parse(kJson, strlen(kJson), out, 4);
    assert(n == 3u);
    assert(!strcmp(out[0].name, "Rock FM") && out[0].codec == 1u);
    assert(!strcmp(out[1].name, "Jazz AAC") && out[1].codec == 2u);
    assert(!strcmp(out[2].name, "HLS Gizli") && out[2].codec == 0u);

    /* m3u: ilk URL, HLS govde tespiti */
    char url[96];
    const char *pl = "#EXTM3U\n#EXTINF:-1,Radyo X\nhttp://stream.example.com/x.mp3\nhttp://y.example.com/z.mp3\n";
    assert(oguz_m3u_first_url(pl, strlen(pl), url, sizeof(url)) == 1);
    assert(!strcmp(url, "http://stream.example.com/x.mp3"));
    const char *hls = "#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:8\n#EXT-X-MEDIA-SEQUENCE:100\n#EXTINF:8.0,\nseg100.ts\n";
    assert(oguz_m3u_first_url(hls, strlen(hls), url, sizeof(url)) == -1);
    const char *pls = "[playlist]\nNumberOfEntries=1\nFile1=http://deg.example.com/a.mp3\n";
    assert(oguz_m3u_first_url(pls, strlen(pls), url, sizeof(url)) == 1);
    assert(!strcmp(url, "http://deg.example.com/a.mp3"));

    /* ICY StreamTitle ayiklama */
    char title[64];
    const char *icy = "StreamTitle='Radyo X - Gece Sarkisi';StreamUrl='';";
    assert(oguz_icy_title(icy, strlen(icy), title, sizeof(title)));
    assert(!strcmp(title, "Radyo X - Gece Sarkisi"));
    assert(!oguz_icy_title("StreamUrl='x';", 13u, title, sizeof(title)));

    /* havuza ekleme: tekillik + URL dogrulama */
    assert(oguz_radio_add_custom("RC80 Test Radyo", "https://example.com/rc80.mp3"));
    assert(!oguz_radio_add_custom("RC80 Test Radyo", "https://example.com/diger.mp3"));
    assert(!oguz_radio_add_custom("Kotu Sem", "ftp://example.com/x.mp3"));
}


int main(void) {
    test_radio_catalog();
    test_radio_custom_dedup();
    test_fileserver_paths_and_dns();
    test_ai_offline_and_cloud();
    test_bt_gatt_payload();
    test_shell_games_and_session();
    test_ai_cloud_rc51();
    test_games_rc51();
    test_games_rc52();
    test_translate_weather_tts_rc55();
    test_rc80_png_charts_m3u(); /* rc80 */
    printf("PASS: rc50 host contracts (radio50/dns/ai/cloud/bt/shell/session)\n");
    return 0;
}
