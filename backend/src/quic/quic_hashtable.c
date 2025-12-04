/*
 * QUIC Connection Hash Table Implementation
 * FNV-1a hash with chaining collision resolution
 * Phase 2: Connection lookup optimization
 */

#ifdef ENABLE_QUIC

#include "quic_hashtable.h"
#include "../platform/platform_quic.h"

/* Logger category default setting */
#define LOG_CAT_DEFAULT LOG_CAT_QUIC
#include "../logger.h"

#include <stdlib.h>
#include <string.h>

/* ============================================
 * FNV-1a Hash Function
 * ============================================ */

/**
 * Compute FNV-1a hash of Connection ID
 * @param cid Connection ID
 * @return Bucket index (0 to QUIC_CONN_HASH_BUCKETS-1)
 */
static uint32_t hash_cid(const ngtcp2_cid *cid) {
    if (!cid || cid->datalen == 0) {
        return 0;
    }

    /* FNV-1a parameters (32-bit) */
    uint32_t hash = 2166136261u;  /* FNV offset basis */
    const uint32_t prime = 16777619u;  /* FNV prime */

    for (size_t i = 0; i < cid->datalen; i++) {
        hash ^= cid->data[i];
        hash *= prime;
    }

    return hash % QUIC_CONN_HASH_BUCKETS;
}

/* ============================================
 * Hash Table API Implementation
 * ============================================ */

int quic_conn_hash_init(quic_conn_hash_t *hash) {
    if (!hash) {
        return -1;
    }

    /* Initialize all buckets to NULL */
    memset(hash->buckets, 0, sizeof(hash->buckets));
    hash->count = 0;

    /* Initialize mutex */
    if (platform_mutex_init(&hash->mutex) != 0) {
        log_error("[QUIC] Failed to initialize hash table mutex");
        return -1;
    }

    log_debug("[QUIC] Connection hash table initialized (%d buckets)",
              QUIC_CONN_HASH_BUCKETS);
    return 0;
}

void quic_conn_hash_destroy(quic_conn_hash_t *hash) {
    if (!hash) {
        return;
    }

    platform_mutex_lock(&hash->mutex);

    /* Free all entries in all buckets */
    for (int i = 0; i < QUIC_CONN_HASH_BUCKETS; i++) {
        quic_conn_entry_t *entry = hash->buckets[i];
        while (entry) {
            quic_conn_entry_t *next = entry->next;
            free(entry);
            entry = next;
        }
        hash->buckets[i] = NULL;
    }

    hash->count = 0;

    platform_mutex_unlock(&hash->mutex);
    platform_mutex_destroy(&hash->mutex);

    log_debug("[QUIC] Connection hash table destroyed");
}

int quic_conn_hash_insert(quic_conn_hash_t *hash,
                          const ngtcp2_cid *cid,
                          struct quic_connection_s *conn) {
    if (!hash || !cid || !conn) {
        return -1;
    }

    uint32_t bucket = hash_cid(cid);

    platform_mutex_lock(&hash->mutex);

    /* Check for duplicate */
    quic_conn_entry_t *entry = hash->buckets[bucket];
    while (entry) {
        if (ngtcp2_cid_eq(&entry->cid, cid)) {
            platform_mutex_unlock(&hash->mutex);
            log_warn("[QUIC] Duplicate CID in hash table (bucket %u)", bucket);
            return -1;
        }
        entry = entry->next;
    }

    /* Allocate new entry */
    quic_conn_entry_t *new_entry = malloc(sizeof(quic_conn_entry_t));
    if (!new_entry) {
        platform_mutex_unlock(&hash->mutex);
        log_error("[QUIC] Failed to allocate hash table entry");
        return -1;
    }

    /* Initialize entry */
    ngtcp2_cid_init(&new_entry->cid, cid->data, cid->datalen);
    new_entry->conn = conn;

    /* Insert at head of bucket chain */
    new_entry->next = hash->buckets[bucket];
    hash->buckets[bucket] = new_entry;
    hash->count++;

    platform_mutex_unlock(&hash->mutex);

    log_debug("[QUIC] Inserted connection into hash table (bucket %u, count %zu)",
              bucket, hash->count);
    return 0;
}

struct quic_connection_s* quic_conn_hash_find(quic_conn_hash_t *hash,
                                               const ngtcp2_cid *cid) {
    if (!hash || !cid) {
        return NULL;
    }

    uint32_t bucket = hash_cid(cid);

    platform_mutex_lock(&hash->mutex);

    quic_conn_entry_t *entry = hash->buckets[bucket];
    while (entry) {
        if (ngtcp2_cid_eq(&entry->cid, cid)) {
            struct quic_connection_s *conn = entry->conn;
            platform_mutex_unlock(&hash->mutex);
            return conn;
        }
        entry = entry->next;
    }

    platform_mutex_unlock(&hash->mutex);
    return NULL;
}

int quic_conn_hash_remove(quic_conn_hash_t *hash, const ngtcp2_cid *cid) {
    if (!hash || !cid) {
        return -1;
    }

    uint32_t bucket = hash_cid(cid);

    platform_mutex_lock(&hash->mutex);

    quic_conn_entry_t *entry = hash->buckets[bucket];
    quic_conn_entry_t *prev = NULL;

    while (entry) {
        if (ngtcp2_cid_eq(&entry->cid, cid)) {
            /* Remove from chain */
            if (prev) {
                prev->next = entry->next;
            } else {
                hash->buckets[bucket] = entry->next;
            }

            free(entry);
            hash->count--;

            platform_mutex_unlock(&hash->mutex);
            log_debug("[QUIC] Removed connection from hash table (bucket %u, count %zu)",
                      bucket, hash->count);
            return 0;
        }
        prev = entry;
        entry = entry->next;
    }

    platform_mutex_unlock(&hash->mutex);
    log_warn("[QUIC] CID not found in hash table for removal (bucket %u)", bucket);
    return -1;
}

size_t quic_conn_hash_count(quic_conn_hash_t *hash) {
    if (!hash) {
        return 0;
    }

    platform_mutex_lock(&hash->mutex);
    size_t count = hash->count;
    platform_mutex_unlock(&hash->mutex);

    return count;
}

#endif /* ENABLE_QUIC */
