#pragma once
/* Bounded OğuzKöprü/2 model. No sockets, tasks or LVGL calls. Caller serializes
 * access and supplies monotonically increasing milliseconds. Not an identity
 * authentication mechanism: UDP labels remain untrusted. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define OGUZ_BRIDGE_PEERS 8
#define OGUZ_BRIDGE_MAX_BEACON 1200
#define OGUZ_BRIDGE_MAX_FILE (16u * 1024u * 1024u)
#define OGUZ_BRIDGE_STALE_MS 12000u
#define OGUZ_BRIDGE_REQUEST_MS 120000u
#define OGUZ_BRIDGE_TRANSFER_MS 1800000u

typedef struct {
    char id[33], name[161], os[193], kind[10];
} oguz_bridge_identity_t;
typedef struct {
    oguz_bridge_identity_t device;
    uint8_t ip[4];
    uint16_t port;
    char pin[65];
    uint64_t seen;
    bool used;
} oguz_bridge_peer_t;
typedef enum {
    OGUZ_BRIDGE_IDLE=0, OGUZ_BRIDGE_PENDING, OGUZ_BRIDGE_APPROVED,
    OGUZ_BRIDGE_RECEIVING, OGUZ_BRIDGE_COMPLETED, OGUZ_BRIDGE_REJECTED,
    OGUZ_BRIDGE_CANCELLED, OGUZ_BRIDGE_EXPIRED, OGUZ_BRIDGE_FAILED
} oguz_bridge_state_t;
typedef struct {
    oguz_bridge_identity_t sender;
    char name[96], sha256[65], id[33];
    uint32_t bytes, progress;
    uint64_t deadline;
    oguz_bridge_state_t state;
} oguz_bridge_transfer_t;
typedef struct {
    char own_id[33];
    oguz_bridge_peer_t peers[OGUZ_BRIDGE_PEERS];
    oguz_bridge_transfer_t transfer;
} oguz_bridge_t;

bool oguz_bridge_hex(const char *s, size_t length);
bool oguz_bridge_identity_valid(const oguz_bridge_identity_t *identity);
bool oguz_bridge_filename_valid(const char *name);
void oguz_bridge_init(oguz_bridge_t *bridge, const char *own_id);
void oguz_bridge_expire(oguz_bridge_t *bridge, uint64_t now);
/* No retargeting of live IDs; full table refuses newcomers, never evicts selection. */
bool oguz_bridge_ingest(oguz_bridge_t *bridge, const void *json, size_t length,
                        const uint8_t source_ip[4], uint64_t now);
/* Exact old protocol2 fields; no incompatible additions to advertisements. */
int oguz_bridge_advertisement(char *out, size_t cap,
                              const oguz_bridge_identity_t *identity,
                              uint16_t port, const char *pin, bool bye);
bool oguz_bridge_offer(oguz_bridge_t *bridge,
                       const oguz_bridge_identity_t *sender, const char *name,
                       uint64_t bytes, const char *sha256, const char *random_id,
                       uint64_t now);
/* Application MUST gate the offer/approval on mounted SD and reserve enough
 * free space. This model never authorizes TLS or checks bearer tokens. */
bool oguz_bridge_approve(oguz_bridge_t *bridge, bool allow, uint64_t now);
bool oguz_bridge_progress(oguz_bridge_t *bridge, size_t length, uint64_t now);
bool oguz_bridge_finish(oguz_bridge_t *bridge, const char *actual_sha256, uint64_t now);
void oguz_bridge_cancel(oguz_bridge_t *bridge);
bool oguz_bridge_active(const oguz_bridge_t *bridge);
