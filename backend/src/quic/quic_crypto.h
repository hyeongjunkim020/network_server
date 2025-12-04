/*
 * QUIC Crypto - TLS 1.3 integration
 * Uses OpenSSL for cryptographic operations
 */

#ifndef QUIC_CRYPTO_H
#define QUIC_CRYPTO_H

#ifdef ENABLE_QUIC

#include "../platform/platform_quic.h"

/* Initialize TLS for a QUIC connection */
int quic_crypto_init(quic_connection_t *conn);

/* Cleanup TLS resources */
void quic_crypto_cleanup(quic_connection_t *conn);

/* Process received TLS handshake data */
int quic_crypto_recv_crypto_data(quic_connection_t *conn,
                                  ngtcp2_encryption_level level,
                                  const uint8_t *data,
                                  size_t datalen);

/* Get TLS handshake data to send */
int quic_crypto_write_handshake_data(quic_connection_t *conn);

/* Check if handshake is complete */
int quic_crypto_handshake_completed(quic_connection_t *conn);

/* Get current encryption level */
ngtcp2_encryption_level quic_crypto_get_level(quic_connection_t *conn);

/* Session ticket management for 0-RTT */
int quic_crypto_store_session_ticket(quic_connection_t *conn,
                                     const uint8_t *ticket,
                                     size_t ticket_len);

int quic_crypto_load_session_ticket(quic_connection_t *conn,
                                    uint8_t *ticket,
                                    size_t *ticket_len);

/* Session ticket TTL validation (Phase 4) */
bool quic_crypto_is_ticket_valid(quic_connection_t *conn);
void quic_crypto_clear_expired_ticket(quic_connection_t *conn);

/* Key update */
int quic_crypto_update_key(quic_connection_t *conn);

/* Setup SSL context for QUIC */
int quic_crypto_setup_ssl_ctx(SSL_CTX *ctx, const char *cert_path, const char *key_path);

/* Setup session caching for 0-RTT */
int quic_crypto_setup_session_cache(SSL_CTX *ctx);

#endif /* ENABLE_QUIC */

#endif /* QUIC_CRYPTO_H */
