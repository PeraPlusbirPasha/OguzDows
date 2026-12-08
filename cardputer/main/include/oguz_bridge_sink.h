#pragma once
#include "oguz_bridge.h"
#include <stdio.h>
#ifdef ESP_PLATFORM
#include "mbedtls/sha256.h"
typedef mbedtls_sha256_context oguz_bridge_hash_t;
#else
#include <openssl/evp.h>
typedef EVP_MD_CTX *oguz_bridge_hash_t;
#endif
/* Caller must serialize with SD unmount/audio/recorder and the transfer model.
 * Each transfer owns an exclusively created inbox/<random-id>/ directory.
 * No user pathname is ever used as a directory. No automatic SD formatting. */
typedef struct {
    FILE *file;
    oguz_bridge_hash_t hash;
    bool hash_ready;
    char directory[240], partial[256], final[352];
} oguz_bridge_sink_t;
/* root is a preexisting trusted inbox. free_bytes must be freshly measured by
 * the SD owner. Creates nothing until the user has approved the model offer. */
bool oguz_bridge_sink_begin(oguz_bridge_sink_t *sink, oguz_bridge_t *bridge,
                             const char *root, uint64_t free_bytes, uint64_t now);
bool oguz_bridge_sink_write(oguz_bridge_sink_t *sink, oguz_bridge_t *bridge,
                             const void *data, size_t length, uint64_t now);
bool oguz_bridge_sink_commit(oguz_bridge_sink_t *sink, oguz_bridge_t *bridge, uint64_t now);
/* Also called on disconnect, SD failure, timeout, cancel and hash failure. */
void oguz_bridge_sink_abort(oguz_bridge_sink_t *sink, oguz_bridge_t *bridge);
