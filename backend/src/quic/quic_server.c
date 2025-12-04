/*
 * QUIC Server Implementation
 * Main server logic using ngtcp2 and nghttp3
 */

#ifdef ENABLE_QUIC

#include "quic_server.h"
#include "http3_handler.h"
#include "../server.h"
#include "../config.h"
#include "../auth.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_QUIC
#include "../logger.h"

/* External configuration (from server.c) */
extern server_config_t g_config;

/* Global QUIC server instance */
static quic_server_t *g_quic_server = NULL;

/* Request handler callback */
static void handle_quic_request(quic_connection_t *conn,
                                 quic_stream_t *stream,
                                 const char *method,
                                 const char *path,
                                 const uint8_t *body,
                                 size_t body_len) {
    log_debug("QUIC Request: %s %s (body: %zu bytes)", method, path, body_len);

    /* Route to HTTP/3 handler */
    http3_handle_request(conn, stream, method, path, body, body_len);
}

quic_server_t* quic_server_init_from_config(void) {
    /* Check if QUIC is enabled in config */
    if (!g_config.quic_enabled) {
        log_info("[QUIC] QUIC is disabled in configuration");
        return NULL;
    }

    /* Initialize QUIC subsystem */
    if (quic_init() < 0) {
        log_error("[QUIC] Failed to initialize QUIC subsystem");
        return NULL;
    }

    /* Prepare server configuration */
    quic_server_config_t config = {
        .port = g_config.quic_port,
        .cert_path = g_config.quic_cert_path,
        .key_path = g_config.quic_key_path,
        .idle_timeout_ms = QUIC_IDLE_TIMEOUT,
        .max_streams = QUIC_MAX_STREAMS,
        .enable_0rtt = g_config.quic_enable_0rtt,
        .cc_algo = g_config.quic_cc_algo,
        .enable_migration = g_config.quic_enable_migration
    };

    /* Create server */
    quic_server_t *server = quic_server_create(&config);
    if (!server) {
        log_error("[QUIC] Failed to create QUIC server");
        quic_cleanup();
        return NULL;
    }

    /* Set request handler */
    quic_server_set_request_handler(server, handle_quic_request);

    g_quic_server = server;
    return server;
}

int quic_server_run(quic_server_t *server) {
    if (!server) {
        return -1;
    }

    /* Start server */
    if (quic_server_start(server) < 0) {
        log_error("[QUIC] Failed to start QUIC server");
        return -1;
    }

    log_info("[QUIC] Server running on UDP port %d", server->config.port);
    log_info("[QUIC] 0-RTT: %s", server->config.enable_0rtt ? "enabled" : "disabled");
    log_info("[QUIC] Congestion Control: %s",
           server->config.cc_algo == QUIC_CC_BBR ? "BBR" : "CUBIC");
    log_info("[QUIC] Connection Migration: %s",
           server->config.enable_migration ? "enabled" : "disabled");

    /* Main event loop */
    while (server->running) {
        int events = quic_server_process_events(server, 100);
        if (events < 0) {
            /* Error occurred */
            if (server->running) {
                log_error("[QUIC] Error processing events");
            }
            break;
        }
    }

    return 0;
}

void* quic_server_thread(void *arg) {
    (void)arg;

    log_info("[QUIC] Starting QUIC server thread...");

    /* Initialize server from config */
    quic_server_t *server = quic_server_init_from_config();
    if (!server) {
        log_error("[QUIC] Failed to initialize QUIC server from config");
        return NULL;
    }

    /* Run server event loop */
    quic_server_run(server);

    /* Cleanup */
    quic_server_destroy(server);
    quic_cleanup();
    g_quic_server = NULL;

    log_info("[QUIC] QUIC server thread terminated");
    return NULL;
}

/* Platform-compatible thread entry point */
PLATFORM_THREAD_RETURN PLATFORM_THREAD_CALL quic_server_thread_entry(void *arg) {
    quic_server_t *server = (quic_server_t *)arg;

    if (!server) {
        log_error("[QUIC] Invalid server argument for thread entry");
        return PLATFORM_THREAD_RETURN_VALUE;
    }

    log_info("[QUIC] QUIC server thread started");

    /* Run server event loop */
    quic_server_run(server);

    log_info("[QUIC] QUIC server thread terminated");
    return PLATFORM_THREAD_RETURN_VALUE;
}

void quic_server_get_stats(quic_server_t *server, quic_server_stats_t *stats) {
    if (!server || !stats) {
        return;
    }

    memset(stats, 0, sizeof(quic_server_stats_t));
    stats->total_connections = server->total_connections;
    stats->active_connections = server->connection_count;
    stats->total_requests = server->total_requests;
    stats->bytes_sent = server->bytes_sent;
    stats->bytes_received = server->bytes_received;
}

/* Get global QUIC server instance */
quic_server_t* quic_get_server(void) {
    return g_quic_server;
}

/* Stop global QUIC server */
void quic_stop_server(void) {
    if (g_quic_server) {
        quic_server_stop(g_quic_server);
    }
}

#endif /* ENABLE_QUIC */
