/* rc50 host sözleşme testleri: radyo tekilliği, captive DNS, dosya yolu
 * güvenliği, hibrit AI (yerel + ai.json bulut), BLE yük ayrıştırıcısı,
 * M.LAUNCH katalog ve kabuk yönlendirmesi. -Wall -Wextra -Werror ile. */
#include "oguz_ai.h"
#include "oguz_bt_notify.h"
#include "oguz_fileserver.h"
#include "oguz_games_v3.h"
#include "oguz_mlaunch.h"
#include "oguz_radio_catalog.h"
#include "oguz_session.h"
#include "oguz_shell.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_radio_catalog(void) {
    assert(OGUZ_RADIO_PRESET_COUNT == 80);
    size_t total_by_cat = 0;
    for (int c = 0; c < OGUZ_RADIO_CAT_COUNT; ++c) {
        total_by_cat += oguz_radio_count_by_category((oguz_radio_cat_t)c == OGUZ_RADIO_CAT_ALL
                                                         ? OGUZ_RADIO_CAT_TR_POP
                                                         : (oguz_radio_cat_t)c);
        if (c != OGUZ_RADIO_CAT_ALL) {
            assert(oguz_radio_count_by_category((oguz_radio_cat_t)c) > 0);
        }
    }
    assert(total_by_cat > 80); /* ALL (80) + kategoriler (80) */
    for (size_t i = 0; i < OGUZ_RADIO_PRESET_COUNT; ++i) {
        const oguz_radio_preset_t *p = oguz_radio_preset(i);
        assert(p && p->stream.name[0] && p->stream.url[0]);
        assert(strncmp(p->stream.url, "https://", 8) == 0);
        assert(strstr(p->stream.url, ".m3u8") == NULL);
        assert(p->codec == OGUZ_RADIO_CODEC_MP3 || p->codec == OGUZ_RADIO_CODEC_AAC);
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

static void test_mlaunch_catalog(void) {
    oguz_mlaunch_entry_t entries[OGUZ_MLAUNCH_MAX];
    const size_t n = oguz_mlaunch_builtin(entries, OGUZ_MLAUNCH_MAX);
    assert(n >= 3);
    bool saw_doom = false;
    for (size_t i = 0; i < n; ++i) {
        if (strstr(entries[i].name, "Doom")) saw_doom = true;
        assert(!oguz_mlaunch_is_bin_url(entries[i].url)); /* yerleşik: uydurma URL yok */
    }
    assert(saw_doom);

    const char *path = "/tmp/oguz_rc50_magaza.json";
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("{\"name\":\"Ozel Oyun\",\"url\":\"https://ornek.example/oyun.bin\",\"note\":\"test\"}\n", f);
    fputs("{\"name\":\"Ozel Oyun\",\"url\":\"https://ornek.example/oyun.bin\",\"note\":\"kopya\"}\n", f);
    fputs("{\"name\":\"Sayfa\",\"url\":\"http://ornek.example/sayfa.html\",\"note\":\"https degil\"}\n", f);
    fclose(f);
    const size_t loaded = oguz_mlaunch_load_json(path, entries, OGUZ_MLAUNCH_MAX);
    assert(loaded == 1);
    assert(oguz_mlaunch_is_bin_url(entries[0].url));
    char dest[160];
    assert(oguz_mlaunch_dest_path(entries[0].url, dest, sizeof(dest)));
    assert(strcmp(dest, "/sdcard/apps/oyun.bin") == 0);
    assert(!oguz_mlaunch_is_bin_url("https://ornek.example/sayfa.html"));
    assert(!oguz_mlaunch_dest_path("https://e.example/../kotuy.bin", dest, sizeof(dest)));
}

static void test_shell_games_and_session(void) {
    oguz_shell_state_t state;
    oguz_shell_init(&state, OGUZ_THEME_NIGHT);
    assert(OGUZ_SHELL_HOME_ITEM_COUNT == 9);
    assert(strcmp(oguz_shell_home_item(6), "BELLEK") == 0);
    assert(strcmp(oguz_shell_home_item(7), "M.LAUNCH") == 0);
    assert(strcmp(oguz_shell_home_item(8), "SD APPS") == 0);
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

int main(void) {
    test_radio_catalog();
    test_radio_custom_dedup();
    test_fileserver_paths_and_dns();
    test_ai_offline_and_cloud();
    test_bt_gatt_payload();
    test_mlaunch_catalog();
    test_shell_games_and_session();
    printf("PASS: rc50 host contracts (radio80/dns/ai/cloud/bt/mlaunch/shell/session)\n");
    return 0;
}
