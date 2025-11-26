/*
 * QUIC Server - Main server implementation
 * Handles UDP socket, connection management, and event loop
 */

#ifndef QUIC_SERVER_H
#define QUIC_SERVER_H

#ifdef ENABLE_QUIC

#include "../platform/platform_quic.h"
#include "../platform/platform_thread.h"

/* Note: quic_server_config_t is defined in platform_quic.h */

/* Thread entry point for QUIC server (for platform_thread_create) */
PLATFORM_THREAD_RETURN PLATFORM_THREAD_CALL quic_server_thread_entry(void *arg);

/* Legacy thread entry point */
void* quic_server_thread(void *arg);

/* Initialize QUIC server from global configuration */
quic_server_t* quic_server_init_from_config(void);

/* Main event loop */
int quic_server_run(quic_server_t *server);

/* Statistics */
typedef struct {
    uint64_t total_connections;
    uint64_t active_connections;
    uint64_t total_requests;
    uint64_t bytes_sent;
    uint64_t bytes_received;
    uint64_t handshake_failures;
    uint64_t connection_timeouts;
} quic_server_stats_t;

void quic_server_get_stats(quic_server_t *server, quic_server_stats_t *stats);

#endif /* ENABLE_QUIC */

#endif /* QUIC_SERVER_H */
