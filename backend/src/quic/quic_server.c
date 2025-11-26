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
    printf("[QUIC] Request: %s %s (body: %zu bytes)\n", method, path, body_len);

    /* Route to HTTP/3 handler */
    http3_handle_request(conn, stream, method, path, body, body_len);
}

quic_server_t* quic_server_init_from_config(void) {
    /* Check if QUIC is enabled in config */
    if (!g_config.quic_enabled) {
        printf("[QUIC] QUIC is disabled in configuration\n");
        return NULL;
    }

    /* Initialize QUIC subsystem */
    if (quic_init() < 0) {
        fprintf(stderr, "[QUIC] Failed to initialize QUIC subsystem\n");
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
        fprintf(stderr, "[QUIC] Failed to create QUIC server\n");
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
        fprintf(stderr, "[QUIC] Failed to start QUIC server\n");
        return -1;
    }

    printf("[QUIC] Server running on UDP port %d\n", server->config.port);
    printf("[QUIC] 0-RTT: %s\n", server->config.enable_0rtt ? "enabled" : "disabled");
    printf("[QUIC] Congestion Control: %s\n",
           server->config.cc_algo == QUIC_CC_BBR ? "BBR" : "CUBIC");
    printf("[QUIC] Connection Migration: %s\n",
           server->config.enable_migration ? "enabled" : "disabled");

    /* Main event loop */
    while (server->running) {
        int events = quic_server_process_events(server, 100);
        if (events < 0) {
            /* Error occurred */
            if (server->running) {
                fprintf(stderr, "[QUIC] Error processing events\n");
            }
            break;
        }
    }

    return 0;
}

void* quic_server_thread(void *arg) {
    (void)arg;

    printf("[QUIC] Starting QUIC server thread...\n");

    /* Initialize server from config */
    quic_server_t *server = quic_server_init_from_config();
    if (!server) {
        fprintf(stderr, "[QUIC] Failed to initialize QUIC server from config\n");
        return NULL;
    }

    /* Run server event loop */
    quic_server_run(server);

    /* Cleanup */
    quic_server_destroy(server);
    quic_cleanup();
    g_quic_server = NULL;

    printf("[QUIC] QUIC server thread terminated\n");
    return NULL;
}

/* Platform-compatible thread entry point */
PLATFORM_THREAD_RETURN PLATFORM_THREAD_CALL quic_server_thread_entry(void *arg) {
    quic_server_t *server = (quic_server_t *)arg;

    if (!server) {
        fprintf(stderr, "[QUIC] Invalid server argument for thread entry\n");
        return PLATFORM_THREAD_RETURN_VALUE;
    }

    printf("[QUIC] QUIC server thread started\n");

    /* Run server event loop */
    quic_server_run(server);

    printf("[QUIC] QUIC server thread terminated\n");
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
