#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/*
 * OğuzKöprü/2 peer for the Cardputer ADV.
 *
 * Discovery is the same self-advertised multicast datagram that PC, Pi and
 * Android use. Every transfer needs the receiver's explicit consent; bytes are
 * only accepted over TLS pinned to the certificate announced in the datagram.
 * The firmware ships one self-signed session certificate, so the pin identifies
 * the OğuzDows Cep firmware build, not a single physical device.
 */

#define OGUZ_KOPRU_MAX_PEERS 6
/* 64 bytes fit every OğuzDows "os" label in UTF-8 (Pi and Android labels are
 * 43-47 bytes); 40 silently dropped those announcements from the peer list. */
#define OGUZ_KOPRU_NAME_BYTES 64
#define OGUZ_KOPRU_FILE_BYTES 96

typedef enum {
    OGUZ_KOPRU_KIND_PC = 0,
    OGUZ_KOPRU_KIND_PI,
    OGUZ_KOPRU_KIND_ANDROID,
    OGUZ_KOPRU_KIND_CARDPUTER,
} oguz_kopru_kind_t;

typedef struct {
    char id[33];   /* 32 lowercase hex */
    char name[OGUZ_KOPRU_NAME_BYTES];
    char os[OGUZ_KOPRU_NAME_BYTES];
    char host[16];
    char pin[65];
    uint16_t port;
    oguz_kopru_kind_t kind;
} oguz_kopru_peer_t;

typedef struct {
    bool running;
    bool discovery_error;
    uint8_t peer_count;
    oguz_kopru_peer_t peers[OGUZ_KOPRU_MAX_PEERS];
    /* Incoming request waiting for the user's Accept / Reject. */
    bool request_pending;
    char request_from[OGUZ_KOPRU_NAME_BYTES];
    char request_file[OGUZ_KOPRU_FILE_BYTES];
    uint32_t request_bytes;
    /* Outgoing transfer that the user started from the SD list. */
    bool sending;
    char status[64];
    uint8_t progress; /* 0..100 */
} oguz_kopru_status_t;

/* Starts discovery and the receiving endpoint. Idempotent; needs Wi-Fi. */
esp_err_t oguz_kopru_start(void);
void oguz_kopru_stop(void);
void oguz_kopru_get_status(oguz_kopru_status_t *out);

/* Consented transfer control. */
esp_err_t oguz_kopru_accept(void);
void oguz_kopru_reject(void);
/* Sends one SD file to peers[index]; returns at once, progress in status. */
esp_err_t oguz_kopru_send(uint8_t peer_index, const char *path);
