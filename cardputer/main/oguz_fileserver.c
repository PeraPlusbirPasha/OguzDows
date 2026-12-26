#include "oguz_fileserver.h"
#ifdef ESP_PLATFORM
#include "oguz_power.h"
#include "oguz_storage.h"
#endif

#include <stdio.h>
#include <string.h>

#if defined(ESP_PLATFORM)
#include "esp_http_server.h"
#include "esp_log.h"
#include "oguz_net.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <dirent.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <netinet/in.h>
static const char *TAG = "oguz_filesrv";
static httpd_handle_t s_server = NULL;
static TaskHandle_t s_dns_task = NULL;
static volatile bool s_dns_stop = false;
static bool s_ap_active = false;
static unsigned char s_dns_req[512];
static unsigned char s_dns_resp[512];
#endif

static bool s_running = false;
static oguz_filesrv_cfg_t s_cfg;

bool oguz_filesrv_safe_path(const char *rel_path, char *out_abs, size_t cap) {
    if (!out_abs || cap < 16) return false;
    out_abs[0] = '\0';
    if (!rel_path || !rel_path[0]) {
        snprintf(out_abs, cap, "%s", OGUZ_FILESRV_ROOT_DIR);
        return true;
    }
    /* Path traversal ve kontrol karakteri engeli */
    if (strstr(rel_path, "..") != NULL || strchr(rel_path, '\\') != NULL) return false;
    for (const char *p = rel_path; *p; ++p) {
        if ((unsigned char)*p < 0x20u) return false;
    }
    while (*rel_path == '/') ++rel_path;
    int n = snprintf(out_abs, cap, "%s/%s", OGUZ_FILESRV_ROOT_DIR, rel_path);
    return n > 0 && (size_t)n < cap;
}

bool oguz_filesrv_check_token(const char *expected, const char *provided) {
    if (!expected || !expected[0]) return true;
    if (!provided || !provided[0]) return false;
    /* Sabit zamanlı karşılaştırma (zamanlama saldırısını önler) */
    const size_t elen = strlen(expected);
    const size_t plen = strlen(provided);
    if (elen != plen) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < elen; ++i) diff |= (unsigned char)(expected[i] ^ provided[i]);
    return diff == 0;
}

static const char kIndexHtml[] =
    "<!doctype html><html lang='tr'><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>OğuzDows 3.0 · Cardputer Dosya Sunucusu</title>"
    "<style>"
    "body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:#0b1220;color:#e5eefc}"
    "header{padding:14px 16px;background:#12203a;border-bottom:1px solid #27406b;display:flex;justify-content:space-between;align-items:center}"
    "main{max-width:780px;margin:0 auto;padding:16px}"
    ".card{background:#121e33;border:1px solid #263b5e;border-radius:10px;padding:12px;margin-bottom:12px}"
    "button,input{background:#1b2d4d;color:#e5eefc;border:1px solid #35548a;border-radius:6px;padding:7px 10px}"
    "button{cursor:pointer;background:#1f6feb;border-color:#388bfd}"
    "#rb button{margin:3px 3px 0 0}"
    "table{width:100%;border-collapse:collapse}td,th{padding:8px;border-bottom:1px solid #203252;text-align:left}"
    "</style></head><body><header><strong>OğuzDows 3.0 · Acil Dosya Sunucusu</strong><span id='bat'>🔋 …</span><span>OğuzKöprü Fallback</span></header>"
    "<main><div class='card'><input id='tok' placeholder='Erişim Token (isteğe bağlı)'> "
    "<input id='dir' placeholder='Klasör yolu' value=''> <button onclick='load()'>Yenile</button></div>"
    "<div class='card'><input type='file' id='f'> <button onclick='up()'>Yükle</button> "
    "<input id='nd' placeholder='Yeni klasör'> <button onclick='mk()'>Oluştur</button></div>"
    "<div class='card'><strong>CFG — cihaz ayarları</strong> <span id='cfgs'></span><br><input id='ntok' placeholder='Yeni token (bos = kaldir)'> <button onclick='cfg()'>Kaydet</button> <span id='err' style='color:#ff9a93'></span></div><div class='card'><strong>Radyo — telefonda dinle</strong> <span id='rs'></span><br>"
    "<audio id='ap' controls style='width:100%;margin-top:6px'></audio><div id='rb'></div></div>"
    "<div class='card'><table id='t'><thead><tr><th>Ad</th><th>Boyut</th><th>İşlem</th></tr></thead><tbody></tbody></table></div></main>"
    "<script>"
    "function q(p){const t=encodeURIComponent(document.getElementById('tok').value);return 'path='+encodeURIComponent(p)+(t?'&token='+t:'');}"
    "async function st(){try{const r=await fetch('/api/status');const j=await r.json();document.getElementById('bat').textContent='🔋 %'+j.battery+' ('+j.mv+'mV)';document.getElementById('cfgs').textContent='SSID: '+j.ssid+(j.ap?' · AP acik':' · AP kapali')+(j.sd?' · SD takili':' · SD yok');}catch(e){}} async function cfg(){const t=document.getElementById('ntok').value;const r=await fetch('/api/cfg?token='+encodeURIComponent(t),{method:'POST'});document.getElementById('err').textContent=r.ok?'Token guncellendi.':'Hata: '+r.status;} setInterval(st,10000);st(); async function load(){const d=document.getElementById('dir').value;const r=await fetch('/api/list?'+q(d));"
    "if(!r.ok){document.getElementById('err').textContent='Liste alinamadi (HTTP '+r.status+'). SD takili mi?';return;}"
    "const j=await r.json();const tb=document.querySelector('#t tbody');tb.innerHTML='';"
    "document.getElementById('err').textContent='';"
    "(j.entries||[]).forEach(e=>{const p=(d?d+'/':'')+e.name;const tr=document.createElement('tr');"
    "tr.innerHTML=`<td>${e.dir?'📁':'📄'} ${e.name}</td><td>${e.size||'-'}</td>`+"
    "`<td>${e.dir?`<button onclick=\"document.getElementById('dir').value='${p}';load()\">Aç</button>`:`<a style='color:#79c0ff' href='/api/download?${q(p)}'>İndir</a>`} `+"
    "`<button onclick=\"del('${p}')\">Sil</button></td>`;tb.appendChild(tr);});}"
    "async function up(){const f=document.getElementById('f').files[0];if(!f)return;const d=document.getElementById('dir').value;"
    "await fetch('/api/upload?'+q((d?d+'/':'')+f.name),{method:'POST',body:f});load();}"
    "async function del(p){if(!confirm('Silinsin mi?'))return;await fetch('/api/delete?'+q(p),{method:'DELETE'});load();}"
    "const RS=[['Joy FM','https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_FM.mp3'],"
    "['Joy Türk','https://playerservices.streamtheworld.com/api/livestream-redirect/JOY_TURK.mp3'],"
    "['Süper FM','https://playerservices.streamtheworld.com/api/livestream-redirect/SUPER_FM.mp3'],"
    "['Efkar','https://playerservices.streamtheworld.com/api/livestream-redirect/EFKAR.mp3'],"
    "['NPR','https://npr-ice.streamguys1.com/live.mp3']];"
    "const RB=document.getElementById('rb');RS.forEach(s=>{const b=document.createElement('button');b.textContent=s[0];"
    "b.onclick=()=>{const a=document.getElementById('ap');a.src=s[1];a.play();document.getElementById('rs').textContent=s[0];};RB.appendChild(b);});"
    "async function mk(){const d=document.getElementById('dir').value,n=document.getElementById('nd').value;if(!n)return;"
    "await fetch('/api/mkdir?'+q((d?d+'/':'')+n),{method:'POST'});load();}load();"
    "</script></body></html>";

const char *oguz_filesrv_index_html(void) {
    return kIndexHtml;
}


/* --- rc50 captive portal: saf DNS paket kurucu + probe yolu tanima --- */
size_t oguz_filesrv_dns_handle_packet(const unsigned char *req, size_t req_len,
                                      unsigned char *resp, size_t resp_cap) {
    if (!req || !resp || req_len < 16u || resp_cap < 16u) return 0;
    const unsigned qdcount = ((unsigned)req[4] << 8) | req[5];
    if (qdcount != 1u) return 0;
    /* Soru bolumunu (qname + qtype + qclass) sinir icinde tara. */
    size_t pos = 12u;
    for (;;) {
        if (pos >= req_len) return 0;
        const unsigned char label = req[pos++];
        if (label == 0u) break;
        if ((label & 0xC0u) != 0u || pos + label > req_len) return 0;
        pos += label;
    }
    if (pos + 4u > req_len) return 0;
    const unsigned qtype = ((unsigned)req[pos] << 8) | req[pos + 1u];
    const size_t question_len = pos + 4u - 12u;
    /* rc52: AAAA sorgusuna A cevabi vermek bazi istemcilerde DNS'i bozuk
     * saydiriyor; NODATA (NOERROR + 0 yanit) don. */
    const bool aaaa = (qtype == 28u);
    const size_t answer_len = aaaa ? 0u : 16u; /* ad isaretci + tip/sinif/ttl/rdlen + 4 ipv4 */
    if (12u + question_len + answer_len > resp_cap) return 0;
    memcpy(resp, req, 12u);
    resp[2] = (unsigned char)(resp[2] | 0x80u); /* QR=1 */
    resp[3] = (unsigned char)((resp[3] & 0xF0u) | 0x00u); /* RCODE=0, RA cevrimi */
    resp[4] = 0; resp[5] = 1; /* QDCOUNT */
    resp[6] = 0; resp[7] = aaaa ? 0 : 1; /* ANCOUNT */
    resp[8] = 0; resp[9] = 0; /* NSCOUNT */
    resp[10] = 0; resp[11] = 0; /* ARCOUNT */
    memcpy(resp + 12, req + 12, question_len);
    if (aaaa) return 12u + question_len;
    unsigned char *a = resp + 12u + question_len;
    a[0] = 0xC0u; a[1] = 0x0Cu; /* isim isaretcisi -> soru */
    a[2] = 0; a[3] = 1;         /* TYPE A */
    a[4] = 0; a[5] = 1;         /* CLASS IN */
    a[6] = 0; a[7] = 0; a[8] = 0; a[9] = 60; /* TTL 60 */
    a[10] = 0; a[11] = 4;       /* RDLENGTH */
    a[12] = 192; a[13] = 168; a[14] = 4; a[15] = 1;
    return 12u + question_len + answer_len;
}

bool oguz_filesrv_is_captive_probe(const char *uri) {
    if (!uri) return false;
    static const char *const kProbes[] = {
        "/generate_204", "/gen_204", "/hotspot-detect.html",
        "/ncsi.txt", "/connecttest.txt", "/canonical.html",
        "/success.txt", "/hotspot.php", "/library/test/success.html",
    };
    for (size_t i = 0; i < sizeof(kProbes) / sizeof(kProbes[0]); ++i) {
        const size_t plen = strlen(kProbes[i]);
        if (strncmp(uri, kProbes[i], plen) == 0 &&
            (uri[plen] == '\0' || uri[plen] == '?' || uri[plen] == '#')) {
            return true;
        }
    }
    return false;
}

#if defined(ESP_PLATFORM)
static bool check_req_auth(httpd_req_t *req) {
    if (!s_cfg.token[0]) return true;
    char hdr[32] = {0};
    if (httpd_req_get_hdr_value_str(req, "X-Oguz-Token", hdr, sizeof(hdr)) == ESP_OK) {
        return oguz_filesrv_check_token(s_cfg.token, hdr);
    }
    char q[128] = {0}, tok[32] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK &&
        httpd_query_key_value(q, "token", tok, sizeof(tok)) == ESP_OK) {
        return oguz_filesrv_check_token(s_cfg.token, tok);
    }
    return false;
}

static esp_err_t handle_index(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, kIndexHtml, HTTPD_RESP_USE_STRLEN);
}

/* rc54: durum (pil/sd/heap) + cfg (portal uzerinden token degisimi) */
static esp_err_t handle_status(httpd_req_t *req) {
    unsigned bat_pct = 0, bat_mv = 0;
#ifdef ESP_PLATFORM
    { oguz_power_status_t ps; memset(&ps, 0, sizeof(ps));
      if (oguz_power_read(&ps) == ESP_OK) { bat_pct = ps.percent; bat_mv = ps.millivolts; } }
#endif
    char buf[320];
    snprintf(buf, sizeof(buf),
             "{\"battery\":%u,\"mv\":%u,\"sd\":%s,\"ap\":%s,\"heap\":%lu,\"ssid\":\"%s\"}",
             bat_pct, bat_mv,
#ifdef ESP_PLATFORM
             oguz_storage_is_mounted() ? "true" : "false",
#else
             "false",
#endif
             s_ap_active ? "true" : "false",
             (unsigned long)esp_get_free_heap_size(), s_cfg.ssid);
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, buf);
}

static esp_err_t handle_cfg(httpd_req_t *req) {
    if (httpd_req_get_method(req) == HTTP_POST) {
        if (!check_req_auth(req)) return httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Yetkisiz");
        char q[192] = {0}, tok[64] = {0};
        esp_err_t perr = ESP_OK;
        if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK)
            perr = httpd_query_key_value(q, "token", tok, sizeof(tok));
        if (perr == ESP_OK) {
            if (strlen(tok) > sizeof(s_cfg.token) - 1u) tok[sizeof(s_cfg.token) - 1u] = '\0';
            snprintf(s_cfg.token, sizeof(s_cfg.token), "%s", tok);
            ESP_LOGI(TAG, "Portal cfg: token guncellendi (uzunluk %u)", (unsigned)strlen(tok));
        }
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        return httpd_resp_sendstr(req, "{\"ok\":true}");
    }
    char buf[256];
    snprintf(buf, sizeof(buf),
             "{\"ssid\":\"%s\",\"ap_mode\":%s,\"token_set\":%s,\"port\":%u}",
             s_cfg.ssid, s_cfg.ap_mode ? "true" : "false",
             s_cfg.token[0] ? "true" : "false", (unsigned)s_cfg.port);
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, buf);
}

static esp_err_t handle_list(httpd_req_t *req) {
    if (!check_req_auth(req)) return httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Yetkisiz");
    char q[160] = {0}, rel[96] = {0}, abs[128] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        (void)httpd_query_key_value(q, "path", rel, sizeof(rel));
    }
    if (!oguz_filesrv_safe_path(rel, abs, sizeof(abs))) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Gecersiz yol");
    }
    DIR *d = opendir(abs);
    if (!d) return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Klasor yok");
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_sendstr_chunk(req, "{\"entries\":[");
    struct dirent *ent;
    bool first = true;
    while ((ent = readdir(d)) != NULL) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        char full[512];
        int fn = snprintf(full, sizeof(full), "%s/%s", abs, ent->d_name);
        if (fn <= 0 || (size_t)fn >= sizeof(full)) continue;
        struct stat st;
        long sz = 0;
        bool is_dir = (ent->d_type == DT_DIR);
        if (stat(full, &st) == 0) {
            sz = (long)st.st_size;
            is_dir = S_ISDIR(st.st_mode);
        }
        char row[384];
        int rn = snprintf(row, sizeof(row), "%s{\"name\":\"%s\",\"dir\":%s,\"size\":%ld}",
                          first ? "" : ",", ent->d_name, is_dir ? "true" : "false", sz);
        if (rn <= 0 || (size_t)rn >= sizeof(row)) continue;
        httpd_resp_sendstr_chunk(req, row);
        first = false;
    }
    closedir(d);
    httpd_resp_sendstr_chunk(req, "]}");
    return httpd_resp_sendstr_chunk(req, NULL);
}

static esp_err_t handle_download(httpd_req_t *req) {
    if (!check_req_auth(req)) return httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Yetkisiz");
    char q[160] = {0}, rel[96] = {0}, abs[128] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK ||
        httpd_query_key_value(q, "path", rel, sizeof(rel)) != ESP_OK ||
        !oguz_filesrv_safe_path(rel, abs, sizeof(abs))) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Gecersiz yol");
    }
    FILE *f = fopen(abs, "rb");
    if (!f) return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Dosya yok");
    httpd_resp_set_type(req, "application/octet-stream");
    char buf[512];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        if (httpd_resp_send_chunk(req, buf, (ssize_t)n) != ESP_OK) { fclose(f); return ESP_FAIL; }
    }
    fclose(f);
    return httpd_resp_send_chunk(req, NULL, 0);
}

static esp_err_t handle_upload(httpd_req_t *req) {
    if (!check_req_auth(req)) return httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Yetkisiz");
    char q[160] = {0}, rel[96] = {0}, abs[128] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK ||
        httpd_query_key_value(q, "path", rel, sizeof(rel)) != ESP_OK ||
        !oguz_filesrv_safe_path(rel, abs, sizeof(abs))) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Gecersiz yol");
    }
    FILE *f = fopen(abs, "wb");
    if (!f) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Yazilamadi");
    char buf[512];
    int rem = req->content_len;
    while (rem > 0) {
        int r = httpd_req_recv(req, buf, rem < (int)sizeof(buf) ? rem : (int)sizeof(buf));
        if (r <= 0) { fclose(f); return ESP_FAIL; }
        fwrite(buf, 1, (size_t)r, f);
        rem -= r;
    }
    fclose(f);
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t handle_delete(httpd_req_t *req) {
    if (!check_req_auth(req)) return httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Yetkisiz");
    char q[160] = {0}, rel[96] = {0}, abs[128] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK ||
        httpd_query_key_value(q, "path", rel, sizeof(rel)) != ESP_OK ||
        !oguz_filesrv_safe_path(rel, abs, sizeof(abs))) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Gecersiz yol");
    }
    if (unlink(abs) != 0 && rmdir(abs) != 0) {
        return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Silinemedi");
    }
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t handle_mkdir(httpd_req_t *req) {
    if (!check_req_auth(req)) return httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Yetkisiz");
    char q[160] = {0}, rel[96] = {0}, abs[128] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK ||
        httpd_query_key_value(q, "path", rel, sizeof(rel)) != ESP_OK ||
        !oguz_filesrv_safe_path(rel, abs, sizeof(abs))) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Gecersiz yol");
    }
    if (mkdir(abs, 0755) != 0) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Olusturulamadi");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}


/* rc51: iOS CNA /hotspot-detect.html 200 bekler; sayfayi dogrudan portal
 * olarak gosterir (302 bazi iOS surumlerinde gec aciliyordu). */
static esp_err_t handle_apple_probe(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, kIndexHtml, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t handle_not_found(httpd_req_t *req, httpd_err_code_t err) {
    (void)err;
    const char *uri = req ? req->uri : NULL;
    if (uri && strncmp(uri, "/api/", 5) == 0) {
        return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Bulunamadi");
    }
    /* rc52: IP adresine 302 atlama telefonlarda "siteye ulasilamiyor"a
     * yol aciyordu; portali dogrudan ayni yanitta sun (Apple deseni). */
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, kIndexHtml, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t handle_captive(httpd_req_t *req) {
    /* rc52: probe isteklerine de portal sayfasinin kendisini ver. */
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, kIndexHtml, HTTPD_RESP_USE_STRLEN);
}

static void dns_captive_task(void *arg) {
    (void)arg;
    const int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        ESP_LOGE(TAG, "DNS soketi acilamadi (errno=%d)", errno);
        s_dns_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(53);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        ESP_LOGE(TAG, "DNS port 53 bind: %s", esp_err_to_name(ESP_FAIL));
        close(fd);
        s_dns_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    /* Kisa recv zaman asimi: stop bayragi polling ile gorevi kapatir. */
    struct timeval tv = {.tv_sec = 1, .tv_usec = 0};
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ESP_LOGI(TAG, "Captive DNS dinliyor (udp/53 -> " OGUZ_FILESRV_AP_IP ")");
    while (!s_dns_stop) {
        struct sockaddr_in peer = {0};
        socklen_t plen = (socklen_t)sizeof(peer);
        const int n = (int)recvfrom(fd, s_dns_req, sizeof(s_dns_req), 0,
                                   (struct sockaddr *)&peer, &plen);
        if (n <= 0) continue;
        const size_t rlen = oguz_filesrv_dns_handle_packet(s_dns_req, (size_t)n,
                                                           s_dns_resp, sizeof(s_dns_resp));
        if (rlen > 0) {
            (void)sendto(fd, s_dns_resp, rlen, 0, (struct sockaddr *)&peer, plen);
        }
    }
    close(fd);
    ESP_LOGI(TAG, "Captive DNS kapandi");
    s_dns_task = NULL;
    vTaskDelete(NULL);
}

static bool start_dns_captive(void) {
    if (s_dns_task) return true;
    s_dns_stop = false;
    TaskHandle_t created = NULL;
    const BaseType_t ok = xTaskCreate(dns_captive_task, "oguz_dns", 3072, NULL, 4, &created);
    if (ok == pdPASS) s_dns_task = created;
    return ok == pdPASS;
}

static void stop_dns_captive(void) {
    if (!s_dns_task) return;
    s_dns_stop = true;
    volatile TaskHandle_t *slot = &s_dns_task;
    for (;;) {
        if (*slot == NULL) break;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

bool oguz_filesrv_start(const oguz_filesrv_cfg_t *cfg) {
    if (s_server) return true;
    memset(&s_cfg, 0, sizeof(s_cfg));
    if (cfg) s_cfg = *cfg;
    if (!s_cfg.port) s_cfg.port = OGUZ_FILESRV_DEFAULT_PORT;
    if (!s_cfg.ssid[0]) snprintf(s_cfg.ssid, sizeof(s_cfg.ssid), "%s", OGUZ_FILESRV_DEFAULT_SSID);
    /* rc50: AP modu istenirse once SoftAP + captive DNS; basarisizsa STA
     * uzerinde HTTP yine acilir ama ekran hata metnini gorur. */
    if (s_cfg.ap_mode) {
        const esp_err_t aerr = oguz_net_ap_start(s_cfg.ssid, s_cfg.ap_password);
        if (aerr == ESP_OK) {
            s_ap_active = true;
            if (!start_dns_captive()) {
                ESP_LOGW(TAG, "Captive DNS gorevi baslatilamadi");
            }
        } else {
            ESP_LOGE(TAG, "SoftAP baslatilamadi: %s", esp_err_to_name(aerr));
            snprintf(s_cfg.last_error, sizeof(s_cfg.last_error), "AP: %s", esp_err_to_name(aerr));
            s_ap_active = false;
        }
    }
    httpd_config_t hcfg = HTTPD_DEFAULT_CONFIG();
    hcfg.server_port = s_cfg.port;
    hcfg.ctrl_port = 32769;
    hcfg.max_uri_handlers = 16;
    hcfg.max_open_sockets = 3;
    hcfg.stack_size = 3584;
    hcfg.lru_purge_enable = true;
    esp_err_t err = httpd_start(&s_server, &hcfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start basarisiz: %s", esp_err_to_name(err));
        snprintf(s_cfg.last_error, sizeof(s_cfg.last_error), "HTTP: %s", esp_err_to_name(err));
        stop_dns_captive();
        if (s_ap_active) { oguz_net_ap_stop(); s_ap_active = false; }
        return false;
    }
    static const httpd_uri_t uris[] = {
        { .uri = "/", .method = HTTP_GET, .handler = handle_index },
        { .uri = "/api/list", .method = HTTP_GET, .handler = handle_list },
        { .uri = "/api/status", .method = HTTP_GET, .handler = handle_status },
        { .uri = "/api/cfg", .method = HTTP_GET, .handler = handle_cfg },
        { .uri = "/api/cfg", .method = HTTP_POST, .handler = handle_cfg },
        { .uri = "/api/download", .method = HTTP_GET, .handler = handle_download },
        { .uri = "/api/upload", .method = HTTP_POST, .handler = handle_upload },
        { .uri = "/api/delete", .method = HTTP_DELETE, .handler = handle_delete },
        { .uri = "/api/mkdir", .method = HTTP_POST, .handler = handle_mkdir },
        { .uri = "/generate_204", .method = HTTP_GET, .handler = handle_captive },
        { .uri = "/gen_204", .method = HTTP_GET, .handler = handle_captive },
        { .uri = "/hotspot-detect.html", .method = HTTP_GET, .handler = handle_apple_probe },
        { .uri = "/library/test/success.html", .method = HTTP_GET, .handler = handle_apple_probe },
        { .uri = "/success.txt", .method = HTTP_GET, .handler = handle_captive },
        { .uri = "/ncsi.txt", .method = HTTP_GET, .handler = handle_captive },
        { .uri = "/connecttest.txt", .method = HTTP_GET, .handler = handle_captive },
        { .uri = "/canonical.html", .method = HTTP_GET, .handler = handle_captive },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); ++i) {
        httpd_register_uri_handler(s_server, &uris[i]);
    }
    /* rc51: bilinmeyen her yol portala yonlendirilir (telefon tarayicisi
     * her host'a gittiginde ayni sayfayi acar). */
    httpd_register_err_handler(s_server, HTTPD_404_NOT_FOUND, handle_not_found);
    s_running = true;
    ESP_LOGI(TAG, "Acil dosya sunucusu port %u uzerinde baslatildi", (unsigned)s_cfg.port);
    return true;
}

void oguz_filesrv_stop(void) {
    if (s_server) { httpd_stop(s_server); s_server = NULL; }
    stop_dns_captive();
    if (s_ap_active) { oguz_net_ap_stop(); s_ap_active = false; }
    s_running = false;
}
#else
bool oguz_filesrv_start(const oguz_filesrv_cfg_t *cfg) {
    memset(&s_cfg, 0, sizeof(s_cfg));
    if (cfg) s_cfg = *cfg;
    if (!s_cfg.port) s_cfg.port = OGUZ_FILESRV_DEFAULT_PORT;
    s_running = true;
    return true;
}
void oguz_filesrv_stop(void) { s_running = false; }
#endif

bool oguz_filesrv_is_running(void) {
    return s_running;
}

bool oguz_filesrv_ap_active(void) {
#if defined(ESP_PLATFORM)
    return s_ap_active;
#else
    return s_cfg.ap_mode && s_running;
#endif
}
