/*
 * QUIC Crypto Implementation
 * TLS 1.3 integration using ngtcp2_crypto_ossl wrapper
 */

#ifdef ENABLE_QUIC

#include "quic_crypto.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/err.h>

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_QUIC
#include "../logger.h"

/* Helper to map TLS app data back to ngtcp2 connection */
static ngtcp2_conn* quic_crypto_get_conn(ngtcp2_crypto_conn_ref *ref) {
    if (!ref || !ref->user_data) {
        return NULL;
    }
    quic_connection_t *qconn = (quic_connection_t *)ref->user_data;
    return qconn ? qconn->conn : NULL;
}

/* ALPN callback for HTTP/3 */
static int alpn_select_callback(SSL *ssl, const unsigned char **out,
                                unsigned char *outlen, const unsigned char *in,
                                unsigned int inlen, void *arg) {
    (void)ssl;
    (void)arg;

    static const unsigned char h3_alpn[] = "\x02h3";

    /* Look for h3 in the client's list */
    const unsigned char *p = in;
    const unsigned char *end = in + inlen;

    while (p < end) {
        unsigned char len = *p++;
        if (p + len > end) {
            break;
        }
        if (len == 2 && p[0] == 'h' && p[1] == '3') {
            *out = p;
            *outlen = len;
            return SSL_TLSEXT_ERR_OK;
        }
        p += len;
    }

    /* Fallback to h3 */
    *out = h3_alpn + 1;
    *outlen = h3_alpn[0];
    return SSL_TLSEXT_ERR_OK;
}

/* Initialize crypto for a QUIC connection */
int quic_crypto_init(quic_connection_t *conn) {
    if (!conn || !conn->ssl_ctx) {
        log_error("[QUIC] Invalid connection or SSL context");
        return -1;
    }

    /* Create SSL object */
    conn->ssl = SSL_new(conn->ssl_ctx);
    if (!conn->ssl) {
        log_error("[QUIC] SSL_new failed");
        ERR_print_errors_fp(stderr);
        return -1;
    }

    /* Store connection reference for crypto callbacks */
    conn->crypto_conn_ref.get_conn = quic_crypto_get_conn;
    conn->crypto_conn_ref.user_data = conn;
    SSL_set_app_data(conn->ssl, &conn->crypto_conn_ref);

    /* Set SSL to accept mode (server) */
    SSL_set_accept_state(conn->ssl);

    /* Configure SSL session for QUIC using ngtcp2 crypto wrapper */
    if (ngtcp2_crypto_ossl_configure_server_session(conn->ssl) != 0) {
        log_error("[QUIC] Failed to configure server SSL session");
        SSL_free(conn->ssl);
        conn->ssl = NULL;
        return -1;
    }

    /* Enable early data (0-RTT) if configured */
    if (conn->server && conn->server->config.enable_0rtt) {
        SSL_set_max_early_data(conn->ssl, 0xffffffff);
    }

    return 0;
}

void quic_crypto_cleanup(quic_connection_t *conn) {
    /* SSL cleanup is handled in connection destroy */
    (void)conn;
}

int quic_crypto_recv_crypto_data(quic_connection_t *conn,
                                  ngtcp2_encryption_level level,
                                  const uint8_t *data,
                                  size_t datalen) {
    if (!conn || !conn->ssl) {
        return -1;
    }

    int rv = ngtcp2_crypto_read_write_crypto_data(
        conn->conn, level, data, datalen);

    if (rv != 0) {
        if (rv != NGTCP2_ERR_CRYPTO) {
            log_error("[QUIC] crypto read/write failed: %s",
                    ngtcp2_strerror(rv));
        }
        return -1;
    }

    return 0;
}

int quic_crypto_write_handshake_data(quic_connection_t *conn) {
    if (!conn || !conn->ssl) {
        return -1;
    }

    /* ngtcp2 handles handshake data writing through callbacks */
    return 0;
}

int quic_crypto_handshake_completed(quic_connection_t *conn) {
    if (!conn || !conn->ssl) {
        return 0;
    }
    return SSL_is_init_finished(conn->ssl);
}

ngtcp2_encryption_level quic_crypto_get_level(quic_connection_t *conn) {
    if (!conn || !conn->conn) {
        return NGTCP2_ENCRYPTION_LEVEL_INITIAL;
    }

    /* Determine encryption level based on handshake state */
    if (!conn->ssl) {
        return NGTCP2_ENCRYPTION_LEVEL_INITIAL;
    }

    if (SSL_is_init_finished(conn->ssl)) {
        return NGTCP2_ENCRYPTION_LEVEL_1RTT;
    }

    /* During handshake, return handshake level */
    return NGTCP2_ENCRYPTION_LEVEL_HANDSHAKE;
}

int quic_crypto_store_session_ticket(quic_connection_t *conn,
                                     const uint8_t *ticket,
                                     size_t ticket_len) {
    if (!conn || !ticket || ticket_len == 0) {
        return -1;
    }

    /* Free existing ticket */
    free(conn->session_ticket);

    /* Store new ticket */
    conn->session_ticket = malloc(ticket_len);
    if (!conn->session_ticket) {
        return -1;
    }

    memcpy(conn->session_ticket, ticket, ticket_len);
    conn->session_ticket_len = ticket_len;
    conn->session_ticket_created_at = time(NULL);  /* Phase 4: TTL start time */

    return 0;
}

int quic_crypto_load_session_ticket(quic_connection_t *conn,
                                    uint8_t *ticket,
                                    size_t *ticket_len) {
    if (!conn || !ticket || !ticket_len) {
        return -1;
    }

    if (!conn->session_ticket || conn->session_ticket_len == 0) {
        return -1;  /* No ticket available */
    }

    if (*ticket_len < conn->session_ticket_len) {
        return -1;  /* Buffer too small */
    }

    memcpy(ticket, conn->session_ticket, conn->session_ticket_len);
    *ticket_len = conn->session_ticket_len;

    return 0;
}

/**
 * Check if session ticket is still valid based on TTL (Phase 4)
 * Uses QUIC_SESSION_TICKET_LIFETIME from config.h (86400 seconds = 24 hours)
 */
bool quic_crypto_is_ticket_valid(quic_connection_t *conn) {
    if (!conn || !conn->session_ticket) {
        return false;
    }

    time_t now = time(NULL);
    time_t age = now - conn->session_ticket_created_at;

    return age < QUIC_SESSION_TICKET_LIFETIME;
}

/**
 * Clear expired session ticket and free memory (Phase 4)
 */
void quic_crypto_clear_expired_ticket(quic_connection_t *conn) {
    if (!conn) {
        return;
    }

    free(conn->session_ticket);
    conn->session_ticket = NULL;
    conn->session_ticket_len = 0;
    conn->session_ticket_created_at = 0;
    conn->early_data_accepted = false;
}

int quic_crypto_update_key(quic_connection_t *conn) {
    if (!conn || !conn->conn) {
        return -1;
    }

    int rv = ngtcp2_conn_initiate_key_update(conn->conn, quic_timestamp());
    if (rv != 0) {
        log_error("[QUIC] Key update failed: %s", ngtcp2_strerror(rv));
        return -1;
    }

    return 0;
}

/* Session ticket callback for 0-RTT support */
static int new_session_callback(SSL *ssl, SSL_SESSION *session) {
    quic_connection_t *conn = SSL_get_app_data(ssl);
    if (!conn) {
        return 0;
    }

    /* Serialize session */
    unsigned char *ticket = NULL;
    int ticket_len = i2d_SSL_SESSION(session, &ticket);
    if (ticket_len <= 0 || !ticket) {
        return 0;
    }

    /* Store session ticket */
    quic_crypto_store_session_ticket(conn, ticket, (size_t)ticket_len);
    OPENSSL_free(ticket);

    log_debug("[QUIC] Session ticket stored for 0-RTT");
    return 0;
}

/* Setup SSL context for QUIC */
int quic_crypto_setup_ssl_ctx(SSL_CTX *ctx, const char *cert_path, const char *key_path) {
    if (!ctx) {
        return -1;
    }

    /* Set minimum TLS version to 1.3 (required for QUIC) */
    SSL_CTX_set_min_proto_version(ctx, TLS1_3_VERSION);
    SSL_CTX_set_max_proto_version(ctx, TLS1_3_VERSION);

    /* Load certificate */
    if (SSL_CTX_use_certificate_chain_file(ctx, cert_path) != 1) {
        log_error("[QUIC] Failed to load certificate: %s", cert_path);
        ERR_print_errors_fp(stderr);
        return -1;
    }

    /* Load private key */
    if (SSL_CTX_use_PrivateKey_file(ctx, key_path, SSL_FILETYPE_PEM) != 1) {
        log_error("[QUIC] Failed to load private key: %s", key_path);
        ERR_print_errors_fp(stderr);
        return -1;
    }

    /* Verify key matches certificate */
    if (SSL_CTX_check_private_key(ctx) != 1) {
        log_error("[QUIC] Private key does not match certificate");
        return -1;
    }

    /* Set ALPN callback */
    SSL_CTX_set_alpn_select_cb(ctx, alpn_select_callback, NULL);

    /* Setup session caching for 0-RTT */
    SSL_CTX_set_session_cache_mode(ctx, SSL_SESS_CACHE_SERVER |
                                        SSL_SESS_CACHE_NO_INTERNAL);
    SSL_CTX_sess_set_new_cb(ctx, new_session_callback);

    /* Set maximum early data size for 0-RTT */
    SSL_CTX_set_max_early_data(ctx, 0xffffffff);

    return 0;
}

/* Setup session caching for 0-RTT */
int quic_crypto_setup_session_cache(SSL_CTX *ctx) {
    SSL_CTX_set_session_cache_mode(ctx, SSL_SESS_CACHE_SERVER |
                                        SSL_SESS_CACHE_NO_INTERNAL);
    SSL_CTX_sess_set_new_cb(ctx, new_session_callback);
    return 0;
}

#endif /* ENABLE_QUIC */
