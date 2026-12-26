/* rc50 host tests: yerel Türkçe LM, başlatıcı manifest ayrıştırma, portal politikası. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "oguz_ai_lm.h"
#include "../main/oguz_ai_tr_model.h"
#include "oguz_launcher.h"
#include "oguz_portal.h"

static void test_lm(void) {
    oguz_ai_lm_info_t info;
    oguz_ai_lm_info(&info);
    assert(info.sentences == OGUZ_AI_LM_CORPUS_SENTENCES);
    assert(info.vocab == OGUZ_AI_LM_VOCAB_COUNT);
    assert(info.edges == OGUZ_AI_LM_EDGE_COUNT);
    assert(info.vocab > 100 && info.edges > 100);

    char a[96], b[96];
    memset(a, 0x5A, sizeof(a));
    memset(b, 0x5A, sizeof(b));
    assert(oguz_ai_lm_generate("merhaba", a, sizeof(a), 12345u));
    assert(strlen(a) > 2 && strlen(a) < sizeof(a));
    assert(oguz_ai_lm_generate("merhaba", b, sizeof(b), 12345u));
    assert(strcmp(a, b) == 0);
    assert(a[0] == '.' || a[0] == '?' || a[0] == '!' || (a[0] >= 'A' && a[0] <= 'Z') || (unsigned char)a[0] >= 0xC0);

    /* Türkçe büyük/küçük harf duyarsızlığı (İ→i, I→ı). */
    char c[96], d[96];
    const char *up = "İSTANBUL";
    const char *lo = "istanbul";
    const bool ru = oguz_ai_lm_generate(up, c, sizeof(c), 777u);
    const bool rl = oguz_ai_lm_generate(lo, d, sizeof(d), 777u);
    /* Türkçe küçük harf: "İSTANBUL" ve "istanbul" aynı sonucu vermeli. */
    assert(ru == rl);
    if (ru) { assert(strlen(c) > 0 && strcmp(c, d) == 0); }

    /* Bilinmeyen prompt: çökmeden üretir veya temiz false döner. */
    char e[64];
    memset(e, 0x33, sizeof(e));
    const bool re = oguz_ai_lm_generate("zxqvw qqqq", e, sizeof(e), 1u);
    if (re) { assert(strlen(e) > 0 && strlen(e) < sizeof(e)); }
    assert(!oguz_ai_lm_generate("merhaba", a, 1, 1u));
    assert(!oguz_ai_lm_generate(NULL, a, sizeof(a), 1u));
}

static void test_launcher(void) {
    const char *json =
        "{\"apps\":["
        "{\"name\":\"Oyun Bir\",\"file\":\"oyun1.bin\",\"desc\":\"ilk\"},"
        "{\"ad\":\"İkinci\",\"dosya\":\"/sdcard/apps/iki.bin\"},"
        "{\"isim\":\"Kaçış\",\"file\":\"../../etc/passwd\"},"
        "{\"name\":\"Dosyasız\"},"
        "{\"name\":\"Uzak\",\"url\":\"http://example.com/x.bin\"}"
        "]}";
    oguz_launcher_entry_t out[OGUZ_LAUNCHER_MAX_ENTRIES];
    memset(out, 0, sizeof(out));
    const size_t n = oguz_launcher_parse_manifest(json, strlen(json), out, OGUZ_LAUNCHER_MAX_ENTRIES);
    assert(n >= 2);
    assert(strcmp(out[0].name, "Oyun Bir") == 0);
    assert(strcmp(out[0].desc, "ilk") == 0);
    assert(strcmp(out[0].path, "/sdcard/apps/oyun1.bin") == 0);
    assert(strcmp(out[1].name, "İkinci") == 0);
    assert(strcmp(out[1].path, "/sdcard/apps/iki.bin") == 0);
    for (size_t i = 0; i < n; ++i) assert(strstr(out[i].path, "..") == NULL);

    assert(oguz_launcher_parse_manifest("{bozuk", 6, out, 4) == 0);
    assert(oguz_launcher_parse_manifest("", 0, out, 4) == 0);

    char path[96];
    assert(oguz_launcher_resolve_path("a.bin", path, sizeof(path)) && strcmp(path, "/sdcard/apps/a.bin") == 0);
    assert(oguz_launcher_resolve_path("/sdcard/apps/b.bin", path, sizeof(path)) && strcmp(path, "/sdcard/apps/b.bin") == 0);
    assert(!oguz_launcher_resolve_path("../../x.bin", path, sizeof(path)));
    assert(!oguz_launcher_resolve_path("", path, sizeof(path)));
    assert(!oguz_launcher_resolve_path(NULL, path, sizeof(path)));

    assert(!oguz_launcher_image_size_ok(0));
    assert(!oguz_launcher_image_size_ok(1024));
    assert(oguz_launcher_image_size_ok(OGUZ_LAUNCHER_MIN_IMAGE_BYTES));
    assert(oguz_launcher_image_size_ok(1500000));
    assert(!oguz_launcher_image_size_ok(4u * 1024u * 1024u));
}

static void test_portal(void) {
    assert(oguz_portal_route_request("/") == OGUZ_PORTAL_ROUTE_PORTAL);
    assert(oguz_portal_route_request("") == OGUZ_PORTAL_ROUTE_PORTAL);
    assert(oguz_portal_route_request(NULL) == OGUZ_PORTAL_ROUTE_PORTAL);
    assert(oguz_portal_route_request("/generate_204") == OGUZ_PORTAL_ROUTE_REDIRECT);
    assert(oguz_portal_route_request("/hotspot-detect.html") == OGUZ_PORTAL_ROUTE_REDIRECT);
    assert(oguz_portal_route_request("/connecttest.txt") == OGUZ_PORTAL_ROUTE_REDIRECT);
    assert(oguz_portal_route_request("/files") == OGUZ_PORTAL_ROUTE_FILESRV);
    assert(oguz_portal_route_request("/files/") == OGUZ_PORTAL_ROUTE_FILESRV);
    assert(oguz_portal_route_request("/filesx") == OGUZ_PORTAL_ROUTE_REDIRECT);

    /* Örnek A sorgusu: "example.com" */
    const uint8_t query[] = {
        0x12, 0x34, 0x01, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        7, 'e','x','a','m','p','l','e', 3, 'c','o','m', 0,
        0x00, 0x01, 0x00, 0x01
    };
    const uint8_t ip[4] = {192, 168, 4, 1};
    uint8_t resp[128];
    size_t out_len = 0;
    assert(oguz_portal_dns_build_response(query, sizeof(query), ip, resp, sizeof(resp), &out_len));
    assert(out_len == sizeof(query) + 16u);
    assert(resp[0] == 0x12 && resp[1] == 0x34);
    assert(resp[2] == 0x85 && resp[3] == 0x80);
    assert(resp[5] == 1 && resp[6] == 0 && resp[7] == 1 && resp[11] == 0);
    assert(memcmp(resp + 12, query + 12, sizeof(query) - 12u) == 0);
    const uint8_t *a = resp + sizeof(query);
    assert(a[0] == 0xC0 && a[1] == 0x0C && a[3] == 0x01 && a[5] == 0x01);
    assert(a[10] == 0x00 && a[11] == 0x04 && memcmp(a + 12, ip, 4) == 0);
    /* Küçük tampon ve yanıt paketi reddedilir. */
    assert(!oguz_portal_dns_build_response(query, sizeof(query), ip, resp, sizeof(query) + 8u, &out_len));
    uint8_t qr[sizeof(query)]; memcpy(qr, query, sizeof(qr)); qr[2] |= 0x80;
    assert(!oguz_portal_dns_build_response(qr, sizeof(qr), ip, resp, sizeof(resp), &out_len));
    /* AAAA (28) reddedilir. */
    uint8_t q6[sizeof(query)]; memcpy(q6, query, sizeof(q6)); q6[sizeof(q6) - 3] = 28;
    assert(!oguz_portal_dns_build_response(q6, sizeof(q6), ip, resp, sizeof(resp), &out_len));
    /* Kesik paket reddedilir. */
    assert(!oguz_portal_dns_build_response(query, 20, ip, resp, sizeof(resp), &out_len));
    assert(!oguz_portal_dns_build_response(NULL, 0, ip, resp, sizeof(resp), &out_len));
    assert(!oguz_portal_is_running());
    assert(strcmp(OGUZ_PORTAL_SSID, "OguzDows-Cep") == 0);
}

int main(void) {
    test_lm();
    test_launcher();
    test_portal();
    puts("PASS: rc50 ai_lm/launcher/portal host testleri");
    return 0;
}
