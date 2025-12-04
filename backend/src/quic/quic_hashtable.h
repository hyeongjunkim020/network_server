/*
 * QUIC Connection Hash Table
 * O(1) connection lookup by Connection ID
 * Phase 2: Connection lookup optimization
 */

#ifndef QUIC_HASHTABLE_H
#define QUIC_HASHTABLE_H

#ifdef ENABLE_QUIC

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include <ngtcp2/ngtcp2.h>
#include "../platform/platform_thread.h"

/* Hash table configuration */
#define QUIC_CONN_HASH_BUCKETS 256

/* Rollback flag: set to 0 to revert to O(n) linked list lookup */
#define QUIC_USE_CONN_HASH 1

/* Forward declaration */
struct quic_connection_s;

/* Hash entry for chaining collision resolution */
typedef struct quic_conn_entry_s {
    ngtcp2_cid cid;                     /* Connection ID (key) */
    struct quic_connection_s *conn;      /* Connection pointer (value) */
    struct quic_conn_entry_s *next;      /* Next entry in chain */
} quic_conn_entry_t;

/* Hash table structure */
typedef struct quic_conn_hash_s {
    quic_conn_entry_t *buckets[QUIC_CONN_HASH_BUCKETS];  /* Bucket array */
    platform_mutex_t mutex;                               /* Thread safety */
    size_t count;                                         /* Number of entries */
} quic_conn_hash_t;

/* ============================================
 * Hash Table API
 * ============================================ */

/**
 * Initialize hash table
 * @param hash Hash table to initialize
 * @return 0 on success, -1 on error
 */
int quic_conn_hash_init(quic_conn_hash_t *hash);

/**
 * Destroy hash table and free all entries
 * @param hash Hash table to destroy
 */
void quic_conn_hash_destroy(quic_conn_hash_t *hash);

/**
 * Insert connection into hash table
 * @param hash Hash table
 * @param cid Connection ID (key)
 * @param conn Connection pointer (value)
 * @return 0 on success, -1 on error (duplicate or allocation failure)
 */
int quic_conn_hash_insert(quic_conn_hash_t *hash,
                          const ngtcp2_cid *cid,
                          struct quic_connection_s *conn);

/**
 * Find connection by Connection ID
 * @param hash Hash table
 * @param cid Connection ID to search for
 * @return Connection pointer or NULL if not found
 */
struct quic_connection_s* quic_conn_hash_find(quic_conn_hash_t *hash,
                                               const ngtcp2_cid *cid);

/**
 * Remove connection from hash table
 * @param hash Hash table
 * @param cid Connection ID to remove
 * @return 0 on success, -1 if not found
 */
int quic_conn_hash_remove(quic_conn_hash_t *hash, const ngtcp2_cid *cid);

/**
 * Get number of entries in hash table
 * @param hash Hash table
 * @return Number of entries
 */
size_t quic_conn_hash_count(quic_conn_hash_t *hash);

#endif /* ENABLE_QUIC */

#endif /* QUIC_HASHTABLE_H */
