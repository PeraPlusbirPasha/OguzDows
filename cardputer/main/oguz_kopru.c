#include "oguz_kopru.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_https_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/sha256.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "oguz_cardputer_adv.h"
#include "oguz_kopru_cert.h"
#include "oguz_path.h"
#include "oguz_storage.h"
#include "oguz_bt_notify.h"

static const char *TAG = "oguz_kopru";

#define KOPRU_GROUP "239.255.79.71"
#define KOPRU_DISCOVERY_PORT 49771
#define KOPRU_ANNOUNCE_MS 3000
#define KOPRU_STALE_MS 12000
/* No PSRAM: one 64 MiB file is the whole receive budget. */
#define KOPRU_MAX_FILE (64u * 1024u * 1024u)
#define KOPRU_DIR OGUZ_SD_MOUNT_POINT "/oguz/kopru"
#define KOPRU_HTTP_BODY 1024

typedef enum {
    RX_IDLE = 0,
    RX_PENDING,
    RX_APPROVED,
    RX_RECEIVING,
    RX_DONE,
    RX_FAILED,
    RX_REJECTED,
} rx_state_t;

static SemaphoreHandle_t s_lock;
static oguz_kopru_status_t s_status;
static bool s_started;
static char s_id[33];
static char s_pin[65];
/* Exactly what other OğuzKöprü devices show in their list. Built once from the
 * flashed firmware version, so it can never drift from the running build. */
static char s_os[OGUZ_KOPRU_NAME_BYTES];
static uint16_t s_port;
static int s_sock = -1;
static TaskHandle_t s_listen_task;
static bool s_stop;
static httpd_handle_t s_server;
static uint32_t s_seen_ms[OGUZ_KOPRU_MAX_PEERS];
static uint32_t s_rand_state;

typedef struct {
    rx_state_t state;
    char id[33];
    char name[OGUZ_KOPRU_FILE_BYTES];
    uint32_t bytes;
    char sha256[65];
    char token[65];
    char from[OGUZ_KOPRU_NAME_BYTES];
} rx_request_t;

static rx_request_t s_rx;

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static uint32_t next_random(void) {
    if (!s_rand_state) s_rand_state = esp_random();
    s_rand_state ^= s_rand_state << 13;
    s_rand_state ^= s_rand_state >> 17;
    s_rand_state ^= s_rand_state << 5;
    return s_rand_state;
}

static void random_hex(char *out, size_t hex_chars) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < hex_chars; ++i) out[i] = digits[next_random() & 0x0fu];
    out[hex_chars] = 0;
}

static bool hex_exact(const char *value, size_t length) {
    if (!value || strlen(value) != length) return false;
    for (size_t i = 0; i < length; ++i) {
        const char c = value[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

static void status_text(const char *text) {
    if (!s_lock || !text) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    snprintf(s_status.status, sizeof(s_status.status), "%s", text);
    xSemaphoreGive(s_lock);
}

static void sha256_hex(const uint8_t *data, size_t length, char *out) {
    uint8_t digest[32];
    mbedtls_sha256(data, length, digest, 0);
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < sizeof(digest); ++i) {
        out[i * 2] = digits[digest[i] >> 4];
        out[i * 2 + 1] = digits[digest[i] & 0x0fu];
    }
    out[64] = 0;
}

/* The beacon pins one certificate for this firmware build. */
static void compute_pin(void) {
    mbedtls_x509_crt crt;
    mbedtls_x509_crt_init(&crt);
    if (mbedtls_x509_crt_parse(&crt, (const unsigned char *)OGUZ_KOPRU_CERT_PEM,
                               sizeof(OGUZ_KOPRU_CERT_PEM)) == 0 && crt.raw.len) {
        sha256_hex(crt.raw.p, crt.raw.len, s_pin);
    } else {
        s_pin[0] = 0;
    }
    mbedtls_x509_crt_free(&crt);
}

static bool kind_parse(const char *text, oguz_kopru_kind_t *out) {
    if (!text || !out) return false;
    if (!strcmp(text, "pc")) *out = OGUZ_KOPRU_KIND_PC;
    else if (!strcmp(text, "pi")) *out = OGUZ_KOPRU_KIND_PI;
    else if (!strcmp(text, "android")) *out = OGUZ_KOPRU_KIND_ANDROID;
    else if (!strcmp(text, "cardputer")) *out = OGUZ_KOPRU_KIND_CARDPUTER;
    else return false;
    return true;
}

/* ------------------------------------------------------------------------- */
/* Discovery                                                                  */
/* ------------------------------------------------------------------------- */

static size_t build_beacon(char *out, size_t cap, const char *event) {
    return (size_t)snprintf(out, cap,
                            "{\"service\":\"oguzkopru\",\"protocol\":2,\"kind\":\"%s\","
                            "\"device\":{\"id\":\"%s\",\"name\":\"OğuzDows Cep\","
                            "\"os\":\"%s\",\"kind\":\"cardputer\"},"
                            "\"port\":%u,\"pin\":\"%s\"}",
                            event, s_id, s_os, (unsigned)s_port, s_pin);
}

static int find_peer(const char *id) {
    for (uint8_t i = 0; i < s_status.peer_count; ++i) {
        if (!strcmp(s_status.peers[i].id, id)) return (int)i;
    }
    return -1;
}

static void announce(const char *event, const struct sockaddr_in *destination) {
    if (s_sock < 0 || !s_pin[0]) return;
    char raw[600];
    const size_t length = build_beacon(raw, sizeof(raw), event);
    if (length == 0 || length >= sizeof(raw)) return;
    if (destination) {
        (void)sendto(s_sock, raw, length, 0, (const struct sockaddr *)destination, sizeof(*destination));
        return;
    }
    struct sockaddr_in target = {0};
    target.sin_family = AF_INET;
    target.sin_port = htons(KOPRU_DISCOVERY_PORT);
    target.sin_addr.s_addr = inet_addr(KOPRU_GROUP);
    (void)sendto(s_sock, raw, length, 0, (const struct sockaddr *)&target, sizeof(target));
    target.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    (void)sendto(s_sock, raw, length, 0, (const struct sockaddr *)&target, sizeof(target));
}

static const char *json_text(const cJSON *item, size_t limit) {
    if (!cJSON_IsString(item) || !item->valuestring) return NULL;
    const size_t length = strlen(item->valuestring);
    if (!length || length > limit) return NULL;
    return item->valuestring;
}

static void ingest_beacon(const char *raw, size_t length, const char *source) {
    if (length > 1200) return;
    cJSON *root = cJSON_ParseWithLength(raw, length);
    if (!root) return;
    const char *service = json_text(cJSON_GetObjectItemCaseSensitive(root, "service"), 16);
    const cJSON *protocol = cJSON_GetObjectItemCaseSensitive(root, "protocol");
    const char *event = json_text(cJSON_GetObjectItemCaseSensitive(root, "kind"), 8);
    const cJSON *device = cJSON_GetObjectItemCaseSensitive(root, "device");
    const cJSON *port = cJSON_GetObjectItemCaseSensitive(root, "port");
    const char *pin = json_text(cJSON_GetObjectItemCaseSensitive(root, "pin"), 64);
    if (!service || strcmp(service, "oguzkopru") || !event || !pin || !device || !cJSON_IsNumber(port)
        || !cJSON_IsNumber(protocol) || protocol->valueint != 2 || !hex_exact(pin, 64)
        || !hex_exact(json_text(cJSON_GetObjectItemCaseSensitive(device, "id"), 32), 32)) {
        cJSON_Delete(root);
        return;
    }
    const char *id = json_text(cJSON_GetObjectItemCaseSensitive(device, "id"), 32);
    const char *name = json_text(cJSON_GetObjectItemCaseSensitive(device, "name"), OGUZ_KOPRU_NAME_BYTES - 1);
    const char *os = json_text(cJSON_GetObjectItemCaseSensitive(device, "os"), OGUZ_KOPRU_NAME_BYTES - 1);
    oguz_kopru_kind_t kind = OGUZ_KOPRU_KIND_PC;
    if (!id || !name || !os || !kind_parse(json_text(cJSON_GetObjectItemCaseSensitive(device, "kind"), 12), &kind)
        || port->valueint < 1024 || port->valueint > 65535) {
        cJSON_Delete(root);
        return;
    }
    if (!strcmp(id, s_id)) { /* our own datagram, looped back */
        cJSON_Delete(root);
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int index = find_peer(id);
    if (!strcmp(event, "bye")) {
        if (index >= 0) {
            for (uint8_t i = (uint8_t)index; i + 1u < s_status.peer_count; ++i) {
                s_status.peers[i] = s_status.peers[i + 1u];
                s_seen_ms[i] = s_seen_ms[i + 1u];
            }
            if (s_status.peer_count) --s_status.peer_count;
            memset(&s_status.peers[s_status.peer_count], 0, sizeof(s_status.peers[0]));
        }
        xSemaphoreGive(s_lock);
        cJSON_Delete(root);
        return;
    }
    int slot = index;
    if (slot < 0) {
        if (s_status.peer_count >= OGUZ_KOPRU_MAX_PEERS) {
            xSemaphoreGive(s_lock);
            cJSON_Delete(root);
            return;
        }
        slot = (int)s_status.peer_count++;
    }
    oguz_kopru_peer_t *peer = &s_status.peers[slot];
    memset(peer, 0, sizeof(*peer));
    snprintf(peer->id, sizeof(peer->id), "%s", id);
    snprintf(peer->name, sizeof(peer->name), "%s", name);
    snprintf(peer->os, sizeof(peer->os), "%s", os);
    snprintf(peer->host, sizeof(peer->host), "%s", source);
    snprintf(peer->pin, sizeof(peer->pin), "%s", pin);
    peer->port = (uint16_t)port->valueint;
    peer->kind = kind;
    s_seen_ms[slot] = now_ms();
    xSemaphoreGive(s_lock);
    cJSON_Delete(root);
}

static void listen_task(void *arg) {
    (void)arg;
    struct sockaddr_in bind_address = {0};
    bind_address.sin_family = AF_INET;
    bind_address.sin_port = htons(KOPRU_DISCOVERY_PORT);
    bind_address.sin_addr.s_addr = htonl(INADDR_ANY);
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        s_status.discovery_error = true;
        s_listen_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    const int one = 1;
    (void)setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    (void)setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));
    (void)setsockopt(sock, IPPROTO_IP, IP_MULTICAST_TTL, &one, sizeof(one));
    (void)setsockopt(sock, IPPROTO_IP, IP_MULTICAST_LOOP, &one, sizeof(one));
    struct ip_mreq membership = {0};
    membership.imr_multiaddr.s_addr = inet_addr(KOPRU_GROUP);
    membership.imr_interface.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (struct sockaddr *)&bind_address, sizeof(bind_address)) != 0
        || setsockopt(sock, IPPROTO_IP, IP_ADD_MEMBERSHIP, &membership, sizeof(membership)) != 0) {
        close(sock);
        s_status.discovery_error = true;
        s_listen_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    struct timeval timeout = {.tv_sec = 0, .tv_usec = 400000};
    (void)setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    s_sock = sock;
    uint32_t next_announce = 0;
    while (!s_stop) {
        const uint32_t now = now_ms();
        if (now >= next_announce) {
            announce("hello", NULL);
            next_announce = now + KOPRU_ANNOUNCE_MS;
        }
        char raw[1201];
        struct sockaddr_in from = {0};
        socklen_t from_length = sizeof(from);
        const int received = recvfrom(sock, raw, sizeof(raw) - 1u, 0, (struct sockaddr *)&from, &from_length);
        if (received > 0) {
            raw[received] = 0;
            char source[16];
            snprintf(source, sizeof(source), "%s", inet_ntoa(from.sin_addr));
            ingest_beacon(raw, (size_t)received, source);
            continue;
        }
        /* Expire peers that stopped announcing. */
        xSemaphoreTake(s_lock, portMAX_DELAY);
        for (uint8_t i = 0; i < s_status.peer_count;) {
            if (now - s_seen_ms[i] > KOPRU_STALE_MS) {
                for (uint8_t j = i; j + 1u < s_status.peer_count; ++j) {
                    s_status.peers[j] = s_status.peers[j + 1u];
                    s_seen_ms[j] = s_seen_ms[j + 1u];
                }
                --s_status.peer_count;
                memset(&s_status.peers[s_status.peer_count], 0, sizeof(s_status.peers[0]));
            } else {
                ++i;
            }
        }
        xSemaphoreGive(s_lock);
    }
    announce("bye", NULL);
    close(sock);
    s_sock = -1;
    s_listen_task = NULL;
    vTaskDelete(NULL);
}

/* ------------------------------------------------------------------------- */
/* Receiving endpoint (TLS, pinned by the beacon)                             */
/* ------------------------------------------------------------------------- */

static bool safe_file_name(const char *name) {
    if (!name || !*name) return false;
    const size_t length = strlen(name);
    if (length > OGUZ_KOPRU_FILE_BYTES - 1u || !strcmp(name, ".") || !strcmp(name, "..")) return false;
    for (size_t i = 0; i < length; ++i) {
        const unsigned char c = (unsigned char)name[i];
        if (c < 0x20 || c == 0x7f || c == '/' || c == '\\') return false;
    }
    return true;
}

static esp_err_t reply(httpd_req_t *req, const char *body, size_t length, const char *status) {
    (void)httpd_resp_set_status(req, status);
    (void)httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, body, (ssize_t)length);
}

static bool bearer_matches(httpd_req_t *req) {
    char header[80];
    if (httpd_req_get_hdr_value_str(req, "Authorization", header, sizeof(header)) != ESP_OK) return false;
    if (strncmp(header, "Bearer ", 7) != 0) return false;
    bool ok = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_rx.state == RX_APPROVED || s_rx.state == RX_RECEIVING) {
        ok = !strcmp(header + 7, s_rx.token);
    }
    xSemaphoreGive(s_lock);
    return ok;
}

/* Extracts the 32-hex transfer id from /v2/transfers/<id>[/cancel]. */
static bool path_id(const char *uri, char *out, size_t cap, bool *cancel) {
    const char *prefix = "/v2/transfers/";
    if (!uri || strncmp(uri, prefix, strlen(prefix)) != 0) return false;
    const char *rest = uri + strlen(prefix);
    if (strlen(rest) < 32) return false;
    memcpy(out, rest, 32);
    out[32] = 0;
    if (!hex_exact(out, 32)) return false;
    (void)cap;
    *cancel = !strcmp(rest + 32, "/cancel");
    return true;
}

static esp_err_t offer_handler(httpd_req_t *req) {
    if (req->content_len == 0 || req->content_len > 2048) {
        return reply(req, "{\"error\":1}", 11, "413 Payload Too Large");
    }
    char body[2049];
    size_t used = 0;
    while (used < req->content_len) {
        const int got = httpd_req_recv(req, body + used, (size_t)req->content_len - used);
        if (got <= 0) return reply(req, "{\"error\":2}", 11, "400 Bad Request");
        used += (size_t)got;
    }
    cJSON *root = cJSON_ParseWithLength(body, used);
    if (!root) return reply(req, "{\"error\":3}", 11, "400 Bad Request");
    const cJSON *sender = cJSON_GetObjectItemCaseSensitive(root, "sender");
    const cJSON *file = cJSON_GetObjectItemCaseSensitive(root, "file");
    const char *sender_name = sender ? json_text(cJSON_GetObjectItemCaseSensitive(sender, "name"), OGUZ_KOPRU_NAME_BYTES - 1) : NULL;
    const char *file_name = file ? json_text(cJSON_GetObjectItemCaseSensitive(file, "name"), OGUZ_KOPRU_FILE_BYTES - 1) : NULL;
    const char *sha = file ? json_text(cJSON_GetObjectItemCaseSensitive(file, "sha256"), 64) : NULL;
    const cJSON *bytes = file ? cJSON_GetObjectItemCaseSensitive(file, "bytes") : NULL;
    oguz_kopru_kind_t kind = OGUZ_KOPRU_KIND_PC;
    if (!sender_name || !file_name || !sha || !cJSON_IsNumber(bytes)
        || !kind_parse(sender ? json_text(cJSON_GetObjectItemCaseSensitive(sender, "kind"), 12) : NULL, &kind)
        || !hex_exact(sha, 64) || !safe_file_name(file_name)
        || bytes->valuedouble < 0 || bytes->valuedouble > (double)KOPRU_MAX_FILE) {
        cJSON_Delete(root);
        return reply(req, "{\"error\":4}", 11, "400 Bad Request");
    }
    char token[65], id[33], answer[192];
    random_hex(token, 64);
    random_hex(id, 32);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memset(&s_rx, 0, sizeof(s_rx));
    s_rx.state = RX_PENDING;
    snprintf(s_rx.id, sizeof(s_rx.id), "%s", id);
    snprintf(s_rx.name, sizeof(s_rx.name), "%s", file_name);
    snprintf(s_rx.sha256, sizeof(s_rx.sha256), "%s", sha);
    snprintf(s_rx.token, sizeof(s_rx.token), "%s", token);
    snprintf(s_rx.from, sizeof(s_rx.from), "%s", sender_name);
    s_rx.bytes = (uint32_t)bytes->valuedouble;
    s_status.request_pending = true;
    snprintf(s_status.request_from, sizeof(s_status.request_from), "%s", sender_name);
    snprintf(s_status.request_file, sizeof(s_status.request_file), "%s", file_name);
    s_status.request_bytes = s_rx.bytes;
    s_status.progress = 0;
    snprintf(s_status.status, sizeof(s_status.status), "İSTEK BEKLİYOR");
    xSemaphoreGive(s_lock);
    cJSON_Delete(root);
    const int length = snprintf(answer, sizeof(answer), "{\"id\":\"%s\",\"token\":\"%s\",\"status\":\"pending\"}", id, token);
    return reply(req, answer, length > 0 ? (size_t)length : 0, "201 Created");
}

static esp_err_t status_handler(httpd_req_t *req) {
    char id[33];
    bool cancel = false;
    if (!path_id(req->uri, id, sizeof(id), &cancel)) return reply(req, "{\"error\":5}", 11, "404 Not Found");
    if (!bearer_matches(req)) return reply(req, "{\"error\":6}", 11, "403 Forbidden");
    if (req->method == HTTP_POST) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_rx.state = RX_REJECTED;
        s_status.request_pending = false;
        snprintf(s_status.status, sizeof(s_status.status), "İSTEK İPTAL");
        xSemaphoreGive(s_lock);
        return reply(req, "{\"status\":\"cancelled\"}", 21, "200 OK");
    }
    const char *state = "pending";
    xSemaphoreTake(s_lock, portMAX_DELAY);
    switch (s_rx.state) {
        case RX_APPROVED: state = "approved"; break;
        case RX_RECEIVING: state = "receiving"; break;
        case RX_DONE: state = "completed"; break;
        case RX_REJECTED: state = "rejected"; break;
        case RX_FAILED: state = "failed"; break;
        default: state = "pending"; break;
    }
    xSemaphoreGive(s_lock);
    char body[160];
    const int length = snprintf(body, sizeof(body), "{\"id\":\"%s\",\"status\":\"%s\",\"bytes\":%lu}",
                                id, state, (unsigned long)s_rx.bytes);
    return reply(req, body, length > 0 ? (size_t)length : 0, "200 OK");
}

static esp_err_t upload_handler(httpd_req_t *req) {
    char id[33];
    bool cancel = false;
    if (!path_id(req->uri, id, sizeof(id), &cancel) || cancel) return reply(req, "{\"error\":7}", 11, "404 Not Found");
    if (req->method != HTTP_PUT) return reply(req, "{\"error\":8}", 11, "404 Not Found");
    if (!bearer_matches(req)) return reply(req, "{\"error\":9}", 11, "403 Forbidden");
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool accepted = s_rx.state == RX_APPROVED && !strcmp(s_rx.id, id)
                          && req->content_len == s_rx.bytes && s_rx.bytes <= KOPRU_MAX_FILE;
    char name[OGUZ_KOPRU_FILE_BYTES];
    char expected[65];
    snprintf(name, sizeof(name), "%s", s_rx.name);
    snprintf(expected, sizeof(expected), "%s", s_rx.sha256);
    if (accepted) s_rx.state = RX_RECEIVING;
    xSemaphoreGive(s_lock);
    if (!accepted) { status_text("ALIM REDDEDILDI/BOYUT"); return reply(req, "{\"error\":10}", 12, "403 Forbidden"); }

    (void)mkdir(OGUZ_SD_MOUNT_POINT "/oguz", 0777);
    (void)mkdir(KOPRU_DIR, 0777);
    char final_path[OGUZ_STORAGE_PATH_BYTES + 64];
    char temp_path[sizeof(final_path) + 8];
    snprintf(final_path, sizeof(final_path), "%s/%s", KOPRU_DIR, name);
    snprintf(temp_path, sizeof(temp_path), "%s.part", final_path);
    FILE *file = fopen(temp_path, "wb");
    if (!file) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_rx.state = RX_FAILED;
        s_status.request_pending = false;
        snprintf(s_status.status, sizeof(s_status.status), "SD YAZILAMADI");
        xSemaphoreGive(s_lock);
        return reply(req, "{\"error\":11}", 12, "507 Insufficient Storage");
    }
    static uint8_t buffer[1024];
    size_t remaining = req->content_len;
    size_t received = 0;
    bool failed = false;
    while (remaining > 0) {
        const int got = httpd_req_recv(req, (char *)buffer, remaining > sizeof(buffer) ? sizeof(buffer) : remaining);
        if (got <= 0) {
            failed = true;
            break;
        }
        if (fwrite(buffer, 1, (size_t)got, file) != (size_t)got) {
            failed = true;
            break;
        }
        received += (size_t)got;
        remaining -= (size_t)got;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.progress = req->content_len ? (uint8_t)((received * 100u) / req->content_len) : 0;
        snprintf(s_status.status, sizeof(s_status.status), "ALINIYOR %%%u", (unsigned)s_status.progress);
        xSemaphoreGive(s_lock);
    }
    fclose(file);
    char actual[65];
    if (!failed) {
        FILE *verify = fopen(temp_path, "rb");
        if (!verify) {
            failed = true;
        } else {
            mbedtls_sha256_context context;
            mbedtls_sha256_init(&context);
            mbedtls_sha256_starts(&context, 0);
            size_t read_bytes = 0;
            while (read_bytes < received) {
                const size_t chunk = fread(buffer, 1, sizeof(buffer), verify);
                if (!chunk) {
                    failed = true;
                    break;
                }
                mbedtls_sha256_update(&context, buffer, chunk);
                read_bytes += chunk;
            }
            uint8_t digest[32];
            mbedtls_sha256_finish(&context, digest);
            mbedtls_sha256_free(&context);
            fclose(verify);
            static const char digits[] = "0123456789abcdef";
            for (size_t i = 0; i < sizeof(digest); ++i) {
                actual[i * 2] = digits[digest[i] >> 4];
                actual[i * 2 + 1] = digits[digest[i] & 0x0fu];
            }
            actual[64] = 0;
            if (strcmp(actual, expected)) failed = true;
        }
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_status.request_pending = false;
    if (failed) {
        s_rx.state = RX_FAILED;
        snprintf(s_status.status, sizeof(s_status.status), "DOGRULAMA BASARISIZ");
    } else if (rename(temp_path, final_path) != 0) {
        s_rx.state = RX_FAILED;
        snprintf(s_status.status, sizeof(s_status.status), "KAYIT YENIDEN ADLANDIRILAMADI");
        failed = true;
    } else {
        s_rx.state = RX_DONE;
        s_status.progress = 100;
        snprintf(s_status.status, sizeof(s_status.status), "DOSYA KAYDEDILDI");
    }
    xSemaphoreGive(s_lock);
    if (failed) {
        (void)unlink(temp_path);
        return reply(req, "{\"error\":12}", 12, "400 Bad Request");
    }
    char body[160];
    const int length = snprintf(body, sizeof(body), "{\"id\":\"%s\",\"status\":\"completed\",\"bytes\":%lu,\"sha256\":\"%s\"}",
                                id, (unsigned long)received, actual);
    return reply(req, body, length > 0 ? (size_t)length : 0, "201 Created");
}


static esp_err_t notify_handler(httpd_req_t *req){
 if(!bearer_matches(req))return reply(req,"{\"error\":6}",11,"403 Forbidden");
 if(req->content_len==0||req->content_len>2048)return reply(req,"{\"error\":1}",11,"413 Payload Too Large");
 char body[2049];size_t used=0;while(used<(size_t)req->content_len){int got=httpd_req_recv(req,body+used,(size_t)req->content_len-used);if(got<=0)return reply(req,"{\"error\":2}",11,"400 Bad Request");used+=(size_t)got;}
 cJSON *root=cJSON_ParseWithLength(body,used);if(!root)return reply(req,"{\"error\":3}",11,"400 Bad Request");
 const char *app=json_text(cJSON_GetObjectItemCaseSensitive(root,"app"),23);
 const char *title=json_text(cJSON_GetObjectItemCaseSensitive(root,"title"),39);
 const char *txt=json_text(cJSON_GetObjectItemCaseSensitive(root,"body"),127);
 bool ok=oguz_notif_push(app?app:"",title?title:"",txt?txt:"",0);cJSON_Delete(root);
 return reply(req,ok?"{\"status\":\"ok\"}":"{\"error\":20}",ok?15:12,ok?"200 OK":"400 Bad Request");}
static esp_err_t call_handler(httpd_req_t *req){
 if(!bearer_matches(req))return reply(req,"{\"error\":6}",11,"403 Forbidden");
 if(req->content_len==0||req->content_len>2048)return reply(req,"{\"error\":1}",11,"413 Payload Too Large");
 char body[2049];size_t used=0;while(used<(size_t)req->content_len){int got=httpd_req_recv(req,body+used,(size_t)req->content_len-used);if(got<=0)return reply(req,"{\"error\":2}",11,"400 Bad Request");used+=(size_t)got;}
 cJSON *root=cJSON_ParseWithLength(body,used);if(!root)return reply(req,"{\"error\":3}",11,"400 Bad Request");
 const char *ev=json_text(cJSON_GetObjectItemCaseSensitive(root,"event"),15);
 const char *caller=json_text(cJSON_GetObjectItemCaseSensitive(root,"caller"),39);
 const char *num=json_text(cJSON_GetObjectItemCaseSensitive(root,"number"),23);
 if(ev&&(!strcmp(ev,"incoming")||!strcmp(ev,"ringing")))oguz_call_set_incoming(caller?caller:"Bilinmeyen",num?num:"");
 else if(ev&&!strcmp(ev,"accept"))oguz_call_accept();
 else if(ev&&(!strcmp(ev,"reject")||!strcmp(ev,"ended")))oguz_call_reject();
 cJSON_Delete(root);return reply(req,"{\"status\":\"ok\"}",15,"200 OK");}
static esp_err_t register_uri(const char *uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t *)) {
    httpd_uri_t entry = {.uri = uri, .method = method, .handler = handler, .user_ctx = NULL};
    return httpd_register_uri_handler(s_server, &entry);
}

static esp_err_t start_server(void) {
    httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();
    config.servercert = (const uint8_t *)OGUZ_KOPRU_CERT_PEM;
    config.servercert_len = sizeof(OGUZ_KOPRU_CERT_PEM);
    config.prvtkey_pem = (const uint8_t *)OGUZ_KOPRU_KEY_PEM;
    config.prvtkey_len = sizeof(OGUZ_KOPRU_KEY_PEM);
    config.httpd.max_uri_handlers = 10;
    config.httpd.max_open_sockets = 3;
    config.httpd.stack_size = 8192;
    config.httpd.lru_purge_enable = true;
    config.httpd.uri_match_fn = httpd_uri_match_wildcard;
    for (unsigned attempt = 0; attempt < 5; ++attempt) {
        const uint16_t port = (uint16_t)(49152u + (next_random() % 16000u));
        config.httpd.server_port = port;
        config.port_secure = port;
        if (httpd_ssl_start(&s_server, &config) == ESP_OK) {
            s_port = port;
            s_status.running = true;
            return ESP_OK;
        }
        s_server = NULL;
    }
    return ESP_FAIL;
}

/* ------------------------------------------------------------------------- */
/* Sending endpoint: pinned mbedTLS client                                    */
/* ------------------------------------------------------------------------- */

typedef struct {
    int fd;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_x509_crt peer;
    bool pin_ok;
    const char *pin;
} tls_link_t;

static tls_link_t s_link;

static int bio_send(void *ctx, const unsigned char *data, size_t length) {
    const int fd = *(int *)ctx;
    const int sent = (int)send(fd, data, length, 0);
    if (sent >= 0) return sent;
    return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? MBEDTLS_ERR_SSL_WANT_WRITE
                                                                      : MBEDTLS_ERR_NET_SEND_FAILED;
}

static int bio_recv(void *ctx, unsigned char *data, size_t length) {
    const int fd = *(int *)ctx;
    const int got = (int)recv(fd, data, length, 0);
    if (got > 0) return got;
    if (got == 0) return MBEDTLS_ERR_NET_CONN_RESET;
    return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? MBEDTLS_ERR_SSL_WANT_READ
                                                                      : MBEDTLS_ERR_NET_RECV_FAILED;
}

static int verify_pin(void *ctx, mbedtls_x509_crt *crt, int depth, uint32_t *flags) {
    (void)flags;
    tls_link_t *link = ctx;
    if (depth == 0 && crt && crt->raw.len) {
        char hex[65];
        sha256_hex(crt->raw.p, crt->raw.len, hex);
        link->pin_ok = link->pin && !strcmp(hex, link->pin);
    }
    return 0;
}

static bool tls_open(const oguz_kopru_peer_t *peer) {
    memset(&s_link, 0, sizeof(s_link));
    s_link.fd = -1;
    s_link.pin = peer->pin;
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(peer->port);
    address.sin_addr.s_addr = inet_addr(peer->host);
    s_link.fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s_link.fd < 0) return false;
    struct timeval timeout = {.tv_sec = 0, .tv_usec = 400000};
    (void)setsockopt(s_link.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    (void)setsockopt(s_link.fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    if (connect(s_link.fd, (struct sockaddr *)&address, sizeof(address)) != 0) {
        close(s_link.fd);
        s_link.fd = -1;
        return false;
    }
    mbedtls_ssl_init(&s_link.ssl);
    mbedtls_ssl_config_init(&s_link.conf);
    mbedtls_entropy_init(&s_link.entropy);
    mbedtls_ctr_drbg_init(&s_link.drbg);
    mbedtls_x509_crt_init(&s_link.peer);
    const char *personal = "oguzkopru-cep";
    if (mbedtls_ctr_drbg_seed(&s_link.drbg, mbedtls_entropy_func, &s_link.entropy,
                              (const unsigned char *)personal, strlen(personal)) != 0
        || mbedtls_ssl_config_defaults(&s_link.conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                       MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
        return false;
    }
    mbedtls_ssl_conf_rng(&s_link.conf, mbedtls_ctr_drbg_random, &s_link.drbg);
    mbedtls_ssl_conf_authmode(&s_link.conf, MBEDTLS_SSL_VERIFY_OPTIONAL);
    mbedtls_ssl_conf_verify(&s_link.conf, verify_pin, &s_link);
    if (mbedtls_ssl_setup(&s_link.ssl, &s_link.conf) != 0
        || mbedtls_ssl_set_hostname(&s_link.ssl, peer->host) != 0) {
        return false;
    }
    mbedtls_ssl_set_bio(&s_link.ssl, &s_link.fd, bio_send, bio_recv, NULL);
    const uint32_t deadline = now_ms() + 20000u;
    int result;
    while ((result = mbedtls_ssl_handshake(&s_link.ssl)) != 0) {
        if (result != MBEDTLS_ERR_SSL_WANT_READ && result != MBEDTLS_ERR_SSL_WANT_WRITE) return false;
        if ((int32_t)(now_ms() - deadline) > 0) return false;
    }
    /* The beacon pin, not a public CA, decides who we talk to. */
    return s_link.pin_ok;
}

static void tls_close(void) {
    if (s_link.fd >= 0) {
        (void)mbedtls_ssl_close_notify(&s_link.ssl);
        close(s_link.fd);
        s_link.fd = -1;
    }
    mbedtls_x509_crt_free(&s_link.peer);
    mbedtls_ctr_drbg_free(&s_link.drbg);
    mbedtls_entropy_free(&s_link.entropy);
    mbedtls_ssl_config_free(&s_link.conf);
    mbedtls_ssl_free(&s_link.ssl);
}

static bool tls_write_all(const char *data, size_t length) {
    size_t offset = 0;
    const uint32_t deadline = now_ms() + 30000u;
    while (offset < length) {
        const int sent = mbedtls_ssl_write(&s_link.ssl, (const unsigned char *)data + offset, length - offset);
        if (sent > 0) {
            offset += (size_t)sent;
            continue;
        }
        if (sent != MBEDTLS_ERR_SSL_WANT_READ && sent != MBEDTLS_ERR_SSL_WANT_WRITE) return false;
        if ((int32_t)(now_ms() - deadline) > 0) return false;
    }
    return true;
}

/* Reads one whole (Connection: close) response into body; returns the status. */
static int tls_response(char *body, size_t capacity) {
    size_t used = 0;
    const uint32_t deadline = now_ms() + 30000u;
    while (used + 1u < capacity) {
        const int got = mbedtls_ssl_read(&s_link.ssl, (unsigned char *)body + used, capacity - used - 1u);
        if (got > 0) {
            used += (size_t)got;
            continue;
        }
        if (got == 0 || got == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) break;
        if (got != MBEDTLS_ERR_SSL_WANT_READ && got != MBEDTLS_ERR_SSL_WANT_WRITE) break;
        if ((int32_t)(now_ms() - deadline) > 0) break;
    }
    body[used] = 0;
    int code = 0;
    if (used > 12 && !strncmp(body, "HTTP/1.", 7)) code = atoi(body + 9);
    char *split = strstr(body, "\r\n\r\n");
    if (split) memmove(body, split + 4, strlen(split + 4) + 1u);
    else body[0] = 0;
    return code;
}

typedef struct {
    char id[33];
    char token[65];
} offer_t;

static bool parse_offer(const char *body, offer_t *out) {
    cJSON *root = cJSON_Parse(body);
    if (!root) return false;
    const char *id = json_text(cJSON_GetObjectItemCaseSensitive(root, "id"), 32);
    const char *token = json_text(cJSON_GetObjectItemCaseSensitive(root, "token"), 64);
    bool ok = false;
    if (id && token && hex_exact(id, 32) && hex_exact(token, 64)) {
        snprintf(out->id, sizeof(out->id), "%s", id);
        snprintf(out->token, sizeof(out->token), "%s", token);
        ok = true;
    }
    cJSON_Delete(root);
    return ok;
}

static bool file_sha256(const char *path, char *out) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    mbedtls_sha256_context context;
    mbedtls_sha256_init(&context);
    mbedtls_sha256_starts(&context, 0);
    uint8_t buffer[512];
    size_t chunk;
    bool ok = true;
    while ((chunk = fread(buffer, 1, sizeof(buffer), file)) > 0) mbedtls_sha256_update(&context, buffer, chunk);
    if (ferror(file)) ok = false;
    uint8_t digest[32];
    mbedtls_sha256_finish(&context, digest);
    mbedtls_sha256_free(&context);
    fclose(file);
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < sizeof(digest); ++i) {
        out[i * 2] = digits[digest[i] >> 4];
        out[i * 2 + 1] = digits[digest[i] & 0x0fu];
    }
    out[64] = 0;
    return ok;
}

typedef struct {
    oguz_kopru_peer_t peer;
    char path[OGUZ_STORAGE_PATH_BYTES];
} send_job_t;

static void send_task(void *arg) {
    send_job_t job = *(send_job_t *)arg;
    free(arg);
    char name[OGUZ_KOPRU_FILE_BYTES];
    oguz_path_basename(job.path, name, sizeof(name));
    char sha[65];
    struct stat info;
    if (!file_sha256(job.path, sha) || stat(job.path, &info) != 0 || info.st_size <= 0
        || (unsigned long)info.st_size > KOPRU_MAX_FILE) {
        status_text("DOSYA OKUNAMADI");
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.sending = false;
        xSemaphoreGive(s_lock);
        vTaskDelete(NULL);
        return;
    }
    status_text("BAGLANIYOR");
    bool done = false;
    if (tls_open(&job.peer)) {
        static char request[512];
        static char body[512];
        const int body_length = snprintf(body, sizeof(body),
                                         "{\"sender\":{\"id\":\"%s\",\"name\":\"OğuzDows Cep\","
                                         "\"os\":\"%s\",\"kind\":\"cardputer\"},"
                                         "\"file\":{\"name\":\"%s\",\"bytes\":%lu,\"sha256\":\"%s\"}}",
                                         s_id, s_os, name, (unsigned long)info.st_size, sha);
        const int request_length = snprintf(request, sizeof(request),
                                            "POST /v2/transfers HTTP/1.1\r\nHost: %s:%u\r\n"
                                            "Content-Length: %d\r\nConnection: close\r\n\r\n",
                                            job.peer.host, (unsigned)job.peer.port, body_length);
        static char response[KOPRU_HTTP_BODY];
        offer_t offer;
        if (request_length > 0 && tls_write_all(request, (size_t)request_length)
            && tls_write_all(body, (size_t)body_length) && tls_response(response, sizeof(response)) == 201
            && parse_offer(response, &offer)) {
            status_text("ALICI ONAYI BEKLENIYOR");
            const uint32_t deadline = now_ms() + 120000u;
            bool approved = false;
            while ((int32_t)(now_ms() - deadline) < 0) {
                static char poll[256];
                const int poll_length = snprintf(poll, sizeof(poll),
                                                 "GET /v2/transfers/%s HTTP/1.1\r\nHost: %s:%u\r\n"
                                                 "Authorization: Bearer %s\r\nConnection: close\r\n\r\n",
                                                 offer.id, job.peer.host, (unsigned)job.peer.port, offer.token);
                tls_close(); if (poll_length <= 0 || !tls_open(&job.peer) || !tls_write_all(poll, (size_t)poll_length)
                    || tls_response(response, sizeof(response)) != 200) {
                    break;
                }
                if (strstr(response, "\"approved\"")) {
                    approved = true;
                    break;
                }
                if (strstr(response, "\"rejected\"") || strstr(response, "\"cancelled\"")) break;
                vTaskDelay(pdMS_TO_TICKS(700));
            }
            if (approved) {
                FILE *file = fopen(job.path, "rb");
                static char header[256];
                const int header_length = snprintf(header, sizeof(header),
                                                   "PUT /v2/transfers/%s HTTP/1.1\r\nHost: %s:%u\r\n"
                                                   "Authorization: Bearer %s\r\nContent-Length: %lu\r\n"
                                                   "Connection: close\r\n\r\n",
                                                   offer.id, job.peer.host, (unsigned)job.peer.port, offer.token,
                                                   (unsigned long)info.st_size);
                tls_close(); if (file && header_length > 0 && tls_open(&job.peer) && tls_write_all(header, (size_t)header_length)) {
                    status_text("GONDERILIYOR");
                    static uint8_t buffer[1024];
                    size_t sent_bytes = 0;
                    size_t chunk;
                    bool ok = true;
                    while ((chunk = fread(buffer, 1, sizeof(buffer), file)) > 0) {
                        if (!tls_write_all((const char *)buffer, chunk)) {
                            ok = false;
                            break;
                        }
                        sent_bytes += chunk;
                        xSemaphoreTake(s_lock, portMAX_DELAY);
                        s_status.progress = (uint8_t)((sent_bytes * 100u) / (size_t)info.st_size);
                        xSemaphoreGive(s_lock);
                    }
                    if (file) fclose(file);
                    done = ok && tls_response(response, sizeof(response)) == 201
                           && strstr(response, "\"completed\"") != NULL;
                    if (done) status_text("GONDERILDI");
                    else status_text("ALICI DOGRULAMADI");
                } else if (file) {
                    fclose(file);
                    status_text("DOSYA ACILAMADI");
                }
            } else {
                status_text("ALICI KABUL ETMEDI");
            }
        } else {
            status_text("ALICIYA ULASILAMADI");
        }
        tls_close();
    } else {
        status_text("SERTIFIKA ESLESMEDI");
    }
    if (!done) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.progress = 0;
        xSemaphoreGive(s_lock);
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_status.sending = false;
    xSemaphoreGive(s_lock);
    vTaskDelete(NULL);
}

/* ------------------------------------------------------------------------- */
/* Public API                                                                 */
/* ------------------------------------------------------------------------- */

esp_err_t oguz_kopru_start(void) {
    if (s_started) return ESP_OK;
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return ESP_ERR_NO_MEM;
    memset(&s_status, 0, sizeof(s_status));
    memset(&s_rx, 0, sizeof(s_rx));
    memset(s_seen_ms, 0, sizeof(s_seen_ms));
    s_stop = false;
    s_rand_state = esp_random();
    s_port = 0;
    s_pin[0] = 0;
    snprintf(s_os, sizeof(s_os), "OğuzDows Cep %s · Cardputer ADV", esp_app_get_description()->version);
    compute_pin();
    if (!s_pin[0]) {
        ESP_LOGE(TAG, "session certificate could not be parsed");
        return ESP_FAIL;
    }
    uint8_t mac[6] = {0};
    (void)esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char random_tail[21];
    random_hex(random_tail, 20);
    snprintf(s_id, sizeof(s_id), "%02x%02x%02x%02x%02x%02x%s", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
             random_tail);
    if (start_server() != ESP_OK) {
        ESP_LOGE(TAG, "TLS endpoint could not start");
        return ESP_FAIL;
    }
    if (register_uri("/v2/transfers", HTTP_POST, offer_handler) != ESP_OK
        || register_uri("/v2/transfers/*", HTTP_GET, status_handler) != ESP_OK
        || register_uri("/v2/transfers/*", HTTP_POST, status_handler) != ESP_OK
        || register_uri("/v2/transfers/*", HTTP_PUT, upload_handler) != ESP_OK
        || register_uri("/v2/notify", HTTP_POST, notify_handler) != ESP_OK
        || register_uri("/v2/call", HTTP_POST, call_handler) != ESP_OK) {
        ESP_LOGE(TAG, "endpoint registration failed");
        httpd_ssl_stop(s_server);
        s_server = NULL;
        return ESP_FAIL;
    }
    if (xTaskCreate(listen_task, "oguz_kopru", 5120, NULL, 4, &s_listen_task) != pdPASS) {
        httpd_ssl_stop(s_server);
        s_server = NULL;
        return ESP_ERR_NO_MEM;
    }
    s_started = true;
    snprintf(s_status.status, sizeof(s_status.status), "KOPRU ACIK");
    ESP_LOGI(TAG, "OğuzKöprü open on UDP 49771 and TCP %u", (unsigned)s_port);
    return ESP_OK;
}

void oguz_kopru_stop(void) {
    if (!s_started) return;
    s_stop = true;
    if (s_server) {
        httpd_ssl_stop(s_server);
        s_server = NULL;
    }
    for (unsigned waited = 0; s_listen_task && waited < 40; ++waited) vTaskDelay(pdMS_TO_TICKS(50));
    s_started = false;
    s_status.running = false;
    s_status.peer_count = 0;
    s_status.request_pending = false;
    snprintf(s_status.status, sizeof(s_status.status), "KOPRU KAPALI");
}

void oguz_kopru_get_status(oguz_kopru_status_t *out) {
    if (!out) return;
    if (!s_lock) {
        memset(out, 0, sizeof(*out));
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_status;
    xSemaphoreGive(s_lock);
}

esp_err_t oguz_kopru_accept(void) {
    if (!s_started || !s_lock) return ESP_ERR_INVALID_STATE;
    esp_err_t result = ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_rx.state == RX_PENDING) {
        s_rx.state = RX_APPROVED;
        s_status.request_pending = false;
        snprintf(s_status.status, sizeof(s_status.status), "KABUL EDILDI");
        result = ESP_OK;
    }
    xSemaphoreGive(s_lock);
    return result;
}

void oguz_kopru_reject(void) {
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_rx.state == RX_PENDING || s_rx.state == RX_APPROVED) {
        s_rx.state = RX_REJECTED;
        s_status.request_pending = false;
        snprintf(s_status.status, sizeof(s_status.status), "REDDEDILDI");
    }
    xSemaphoreGive(s_lock);
}

esp_err_t oguz_kopru_send(uint8_t peer_index, const char *path) {
    if (!s_started || !path || strncmp(path, OGUZ_SD_MOUNT_POINT "/", strlen(OGUZ_SD_MOUNT_POINT) + 1) != 0
        || strstr(path, "..")) {
        return ESP_ERR_INVALID_ARG;
    }
    send_job_t *job = calloc(1, sizeof(*job));
    if (!job) return ESP_ERR_NO_MEM;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool ready = peer_index < s_status.peer_count && !s_status.sending;
    if (ready) {
        job->peer = s_status.peers[peer_index];
        s_status.sending = true;
        s_status.progress = 0;
        snprintf(s_status.status, sizeof(s_status.status), "DOSYA HAZIRLANIYOR");
    }
    xSemaphoreGive(s_lock);
    if (!ready) {
        free(job);
        return ESP_ERR_INVALID_STATE;
    }
    snprintf(job->path, sizeof(job->path), "%s", path);
    if (xTaskCreate(send_task, "oguz_kopru_send", 12288, job, 4, NULL) != pdPASS) {
        free(job);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.sending = false;
        xSemaphoreGive(s_lock);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
