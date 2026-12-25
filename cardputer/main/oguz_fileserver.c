#include "oguz_fileserver.h"

#include <stdio.h>
#include <string.h>

#if defined(ESP_PLATFORM)
#include "esp_http_server.h"
#include "esp_log.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
static const char *TAG = "oguz_filesrv";
static httpd_handle_t s_server = NULL;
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
    "table{width:100%;border-collapse:collapse}td,th{padding:8px;border-bottom:1px solid #203252;text-align:left}"
    "</style></head><body><header><strong>OğuzDows 3.0 · Acil Dosya Sunucusu</strong><span>OğuzKöprü Fallback</span></header>"
    "<main><div class='card'><input id='tok' placeholder='Erişim Token (isteğe bağlı)'> "
    "<input id='dir' placeholder='Klasör yolu' value=''> <button onclick='load()'>Yenile</button></div>"
    "<div class='card'><input type='file' id='f'> <button onclick='up()'>Yükle</button> "
    "<input id='nd' placeholder='Yeni klasör'> <button onclick='mk()'>Oluştur</button></div>"
    "<div class='card'><table id='t'><thead><tr><th>Ad</th><th>Boyut</th><th>İşlem</th></tr></thead><tbody></tbody></table></div></main>"
    "<script>"
    "function q(p){const t=encodeURIComponent(document.getElementById('tok').value);return 'path='+encodeURIComponent(p)+(t?'&token='+t:'');}"
    "async function load(){const d=document.getElementById('dir').value;const r=await fetch('/api/list?'+q(d));"
    "const j=await r.json();const tb=document.querySelector('#t tbody');tb.innerHTML='';"
    "(j.entries||[]).forEach(e=>{const p=(d?d+'/':'')+e.name;const tr=document.createElement('tr');"
    "tr.innerHTML=`<td>${e.dir?'📁':'📄'} ${e.name}</td><td>${e.size||'-'}</td>`+"
    "`<td>${e.dir?`<button onclick=\"document.getElementById('dir').value='${p}';load()\">Aç</button>`:`<a style='color:#79c0ff' href='/api/download?${q(p)}'>İndir</a>`} `+"
    "`<button onclick=\"del('${p}')\">Sil</button></td>`;tb.appendChild(tr);});}"
    "async function up(){const f=document.getElementById('f').files[0];if(!f)return;const d=document.getElementById('dir').value;"
    "await fetch('/api/upload?'+q((d?d+'/':'')+f.name),{method:'POST',body:f});load();}"
    "async function del(p){if(!confirm('Silinsin mi?'))return;await fetch('/api/delete?'+q(p),{method:'DELETE'});load();}"
    "async function mk(){const d=document.getElementById('dir').value,n=document.getElementById('nd').value;if(!n)return;"
    "await fetch('/api/mkdir?'+q((d?d+'/':'')+n),{method:'POST'});load();}load();"
    "</script></body></html>";

const char *oguz_filesrv_index_html(void) {
    return kIndexHtml;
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
    return httpd_resp_send(req, kIndexHtml, HTTPD_RESP_USE_STRLEN);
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

bool oguz_filesrv_start(const oguz_filesrv_cfg_t *cfg) {
    if (s_server) return true;
    memset(&s_cfg, 0, sizeof(s_cfg));
    if (cfg) s_cfg = *cfg;
    if (!s_cfg.port) s_cfg.port = OGUZ_FILESRV_DEFAULT_PORT;
    httpd_config_t hcfg = HTTPD_DEFAULT_CONFIG();
    hcfg.server_port = s_cfg.port;
    hcfg.ctrl_port = 32769;
    hcfg.max_uri_handlers = 8;
    hcfg.max_open_sockets = 3;
    hcfg.stack_size = 3584;
    hcfg.lru_purge_enable = true;
    esp_err_t err = httpd_start(&s_server, &hcfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start basarisiz: %s", esp_err_to_name(err));
        return false;
    }
    static const httpd_uri_t uris[] = {
        { .uri = "/", .method = HTTP_GET, .handler = handle_index },
        { .uri = "/api/list", .method = HTTP_GET, .handler = handle_list },
        { .uri = "/api/download", .method = HTTP_GET, .handler = handle_download },
        { .uri = "/api/upload", .method = HTTP_POST, .handler = handle_upload },
        { .uri = "/api/delete", .method = HTTP_DELETE, .handler = handle_delete },
        { .uri = "/api/mkdir", .method = HTTP_POST, .handler = handle_mkdir },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); ++i) {
        httpd_register_uri_handler(s_server, &uris[i]);
    }
    s_running = true;
    ESP_LOGI(TAG, "Acil dosya sunucusu port %u uzerinde baslatildi", (unsigned)s_cfg.port);
    return true;
}

void oguz_filesrv_stop(void) {
    if (s_server) { httpd_stop(s_server); s_server = NULL; }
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
