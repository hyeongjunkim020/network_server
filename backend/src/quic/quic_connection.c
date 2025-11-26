/*
 * QUIC Connection Management
 * Handles connection lifecycle, handshake, and state management
 */

#ifdef ENABLE_QUIC

#include "../platform/platform_quic.h"
#include "quic_crypto.h"
#include "http3_handler.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Forward declaration */
int quic_http3_init(quic_connection_t *conn);

/* ngtcp2 callbacks for connection */

static int on_recv_crypto_data(ngtcp2_conn *conn,
                               ngtcp2_encryption_level encryption_level,
                               uint64_t offset,
                               const uint8_t *data,
                               size_t datalen,
                               void *user_data) {
    (void)conn;
    (void)offset;

    quic_connection_t *qconn = (quic_connection_t *)user_data;

    /* Process TLS data */
    int rv = quic_crypto_recv_crypto_data(qconn, encryption_level, data, datalen);
    if (rv < 0) {
        return NGTCP2_ERR_CRYPTO;
    }

    return 0;
}

static int on_handshake_completed(ngtcp2_conn *conn, void *user_data) {
    quic_connection_t *qconn = (quic_connection_t *)user_data;

    qconn->state = QUIC_CONN_STATE_ESTABLISHED;
    qconn->handshake_completed = quic_timestamp();

    printf("[QUIC] Handshake completed for connection\n");

    /* Initialize HTTP/3 connection */
    if (quic_http3_init(qconn) < 0) {
        fprintf(stderr, "[QUIC] Failed to initialize HTTP/3\n");
        return NGTCP2_ERR_CALLBACK_FAILURE;
    }

    return 0;
}

static int on_recv_stream_data(ngtcp2_conn *conn,
                               uint32_t flags,
                               int64_t stream_id,
                               uint64_t offset,
                               const uint8_t *data,
                               size_t datalen,
                               void *user_data,
                               void *stream_user_data) {
    (void)conn;
    (void)flags;
    (void)offset;
    (void)stream_user_data;

    quic_connection_t *qconn = (quic_connection_t *)user_data;

    /* Forward to HTTP/3 layer */
    if (qconn->http3_conn) {
        int rv = nghttp3_conn_read_stream(qconn->http3_conn, stream_id,
                                          data, datalen,
                                          (flags & NGTCP2_STREAM_DATA_FLAG_FIN) != 0);
        if (rv < 0) {
            fprintf(stderr, "[QUIC] HTTP/3 stream read error: %s\n",
                    nghttp3_strerror(rv));
            return NGTCP2_ERR_CALLBACK_FAILURE;
        }
    }

    return 0;
}

static int on_stream_open(ngtcp2_conn *conn, int64_t stream_id,
                          void *user_data) {
    (void)conn;

    quic_connection_t *qconn = (quic_connection_t *)user_data;

    /* Create stream structure */
    quic_stream_t *stream = quic_stream_create(qconn);
    if (!stream) {
        return NGTCP2_ERR_CALLBACK_FAILURE;
    }

    stream->stream_id = stream_id;
    stream->state = QUIC_STREAM_STATE_OPEN;

    return 0;
}

static int on_stream_close(ngtcp2_conn *conn, uint32_t flags,
                           int64_t stream_id, uint64_t app_error_code,
                           void *user_data, void *stream_user_data) {
    (void)conn;
    (void)flags;
    (void)app_error_code;
    (void)stream_user_data;

    quic_connection_t *qconn = (quic_connection_t *)user_data;

    /* Notify HTTP/3 layer */
    if (qconn->http3_conn) {
        nghttp3_conn_close_stream(qconn->http3_conn, stream_id, 0);
    }

    /* Mark stream as closed */
    quic_stream_t *stream = quic_connection_find_stream(qconn, stream_id);
    if (stream) {
        stream->state = QUIC_STREAM_STATE_CLOSED;
    }

    return 0;
}

static int on_acked_stream_data_offset(ngtcp2_conn *conn, int64_t stream_id,
                                       uint64_t offset, uint64_t datalen,
                                       void *user_data, void *stream_user_data) {
    (void)conn;
    (void)offset;
    (void)stream_user_data;

    quic_connection_t *qconn = (quic_connection_t *)user_data;

    /* Notify HTTP/3 layer that data was acknowledged */
    if (qconn->http3_conn) {
        nghttp3_conn_add_ack_offset(qconn->http3_conn, stream_id, datalen);
    }

    return 0;
}

static int on_get_new_connection_id(ngtcp2_conn *conn, ngtcp2_cid *cid,
                                    uint8_t *token, size_t cidlen,
                                    void *user_data) {
    (void)conn;
    (void)user_data;

    if (quic_generate_cid(cid, cidlen) < 0) {
        return NGTCP2_ERR_CALLBACK_FAILURE;
    }

    if (quic_random_bytes(token, NGTCP2_STATELESS_RESET_TOKENLEN) < 0) {
        return NGTCP2_ERR_CALLBACK_FAILURE;
    }

    return 0;
}

static int on_extend_max_streams_bidi(ngtcp2_conn *conn,
                                      uint64_t max_streams,
                                      void *user_data) {
    (void)conn;
    (void)max_streams;
    (void)user_data;

    /* Could notify application of new stream limit */
    return 0;
}

static int on_path_validation(ngtcp2_conn *conn, uint32_t flags,
                              const ngtcp2_path *path,
                              const ngtcp2_path *old_path,
                              ngtcp2_path_validation_result res,
                              void *user_data) {
    (void)conn;
    (void)flags;
    (void)path;
    (void)old_path;
    (void)user_data;

    if (res == NGTCP2_PATH_VALIDATION_RESULT_SUCCESS) {
        printf("[QUIC] Path validation successful (connection migration)\n");
    } else {
        printf("[QUIC] Path validation failed\n");
    }

    return 0;
}

/* Initialize ngtcp2 callbacks */
static const ngtcp2_callbacks quic_callbacks = {
    .client_initial = NULL,  /* Server-side only */
    .recv_client_initial = ngtcp2_crypto_recv_client_initial_cb,
    .recv_crypto_data = on_recv_crypto_data,
    .handshake_completed = on_handshake_completed,
    .recv_version_negotiation = NULL,
    .encrypt = ngtcp2_crypto_encrypt_cb,
    .decrypt = ngtcp2_crypto_decrypt_cb,
    .hp_mask = ngtcp2_crypto_hp_mask_cb,
    .recv_stream_data = on_recv_stream_data,
    .acked_stream_data_offset = on_acked_stream_data_offset,
    .stream_open = on_stream_open,
    .stream_close = on_stream_close,
    .recv_stateless_reset = NULL,
    .recv_retry = NULL,
    .extend_max_local_streams_bidi = NULL,
    .extend_max_local_streams_uni = NULL,
    .rand = NULL,
    .get_new_connection_id = on_get_new_connection_id,
    .remove_connection_id = NULL,
    .update_key = ngtcp2_crypto_update_key_cb,
    .path_validation = on_path_validation,
    .select_preferred_addr = NULL,
    .stream_reset = NULL,
    .extend_max_remote_streams_bidi = NULL,
    .extend_max_remote_streams_uni = NULL,
    .extend_max_stream_data = NULL,
    .dcid_status = NULL,
    .handshake_confirmed = NULL,
    .recv_new_token = NULL,
    .delete_crypto_aead_ctx = ngtcp2_crypto_delete_crypto_aead_ctx_cb,
    .delete_crypto_cipher_ctx = ngtcp2_crypto_delete_crypto_cipher_ctx_cb,
    .recv_datagram = NULL,
    .ack_datagram = NULL,
    .lost_datagram = NULL,
    .get_path_challenge_data = ngtcp2_crypto_get_path_challenge_data_cb,
    .stream_stop_sending = NULL,
    .version_negotiation = NULL,
    .tls_early_data_rejected = NULL,
};

/* Create QUIC connection with ngtcp2 */
int quic_connection_init(quic_connection_t *conn,
                         const ngtcp2_pkt_hd *hd,
                         const ngtcp2_cid *odcid,
                         uint32_t version) {
    ngtcp2_settings settings;
    ngtcp2_transport_params params;
    ngtcp2_path path;

    /* Initialize settings */
    ngtcp2_settings_default(&settings);
    settings.initial_ts = quic_timestamp();
    settings.log_printf = NULL;  /* Could enable debug logging */

    /* Initialize transport parameters */
    ngtcp2_transport_params_default(&params);
    params.initial_max_stream_data_bidi_local = QUIC_MAX_STREAM_DATA;
    params.initial_max_stream_data_bidi_remote = QUIC_MAX_STREAM_DATA;
    params.initial_max_stream_data_uni = QUIC_MAX_STREAM_DATA;
    params.initial_max_data = QUIC_MAX_DATA;
    params.initial_max_streams_bidi = QUIC_MAX_STREAMS;
    params.initial_max_streams_uni = QUIC_MAX_STREAMS;
    params.max_idle_timeout = QUIC_IDLE_TIMEOUT * NGTCP2_MILLISECONDS;
    params.max_udp_payload_size = QUIC_MAX_UDP_PAYLOAD;
    params.active_connection_id_limit = QUIC_ACTIVE_CONN_ID_LIMIT;

    /* Store original DCID for token validation */
    params.original_dcid = *odcid;
    params.original_dcid_present = 1;

    /* Set up path */
    path.local.addrlen = conn->local_addrlen;
    path.local.addr = (struct sockaddr *)&conn->local_addr;
    path.remote.addrlen = conn->remote_addrlen;
    path.remote.addr = (struct sockaddr *)&conn->remote_addr;

    /* Create ngtcp2 connection */
    int rv = ngtcp2_conn_server_new(&conn->conn,
                                    &hd->dcid,
                                    &conn->scid,
                                    &path,
                                    version,
                                    &quic_callbacks,
                                    &settings,
                                    &params,
                                    NULL,  /* mem */
                                    conn); /* user_data */

    if (rv < 0) {
        fprintf(stderr, "[QUIC] ngtcp2_conn_server_new failed: %s\n",
                ngtcp2_strerror(rv));
        return -1;
    }

    /* Initialize TLS */
    if (quic_crypto_init(conn) < 0) {
        ngtcp2_conn_del(conn->conn);
        conn->conn = NULL;
        return -1;
    }

    conn->state = QUIC_CONN_STATE_HANDSHAKE;

    return 0;
}

/* Process incoming packet */
int quic_connection_recv(quic_connection_t *conn,
                         const uint8_t *data, size_t datalen,
                         const struct sockaddr *remote_addr,
                         socklen_t remote_addrlen) {
    ngtcp2_path path;

    /* Set up path */
    path.local.addrlen = conn->local_addrlen;
    path.local.addr = (struct sockaddr *)&conn->local_addr;
    path.remote.addrlen = remote_addrlen;
    path.remote.addr = (struct sockaddr *)remote_addr;

    ngtcp2_pkt_info pi = {0};

    int rv = ngtcp2_conn_read_pkt(conn->conn, &path, &pi,
                                  data, datalen, quic_timestamp());

    if (rv < 0) {
        if (rv == NGTCP2_ERR_DRAINING) {
            /* Connection is draining */
            return 0;
        }
        fprintf(stderr, "[QUIC] ngtcp2_conn_read_pkt failed: %s\n",
                ngtcp2_strerror(rv));
        return -1;
    }

    return 0;
}

/* Send pending data */
int quic_connection_send(quic_connection_t *conn) {
    uint8_t buf[QUIC_MAX_PKTLEN];
    ngtcp2_path_storage ps;
    ngtcp2_pkt_info pi;
    ngtcp2_ssize nwrite;

    ngtcp2_path_storage_zero(&ps);

    /* Maximum iterations to prevent infinite loop */
    #define QUIC_CONN_MAX_WRITE_ITERATIONS 1000
    #define QUIC_CONN_WRITE_MORE_WARNING 100
    int iterations = 0;

    while (iterations < QUIC_CONN_MAX_WRITE_ITERATIONS) {
        iterations++;

        nghttp3_vec datav = {0};
        ngtcp2_vec ngtcp2_datav = {0};
        int64_t stream_id = -1;
        uint32_t flags = NGTCP2_WRITE_STREAM_FLAG_MORE;

        /* Check if HTTP/3 has data to send */
        if (conn->http3_conn) {
            int rv = nghttp3_conn_writev_stream(conn->http3_conn,
                                                &stream_id, NULL,
                                                &datav, 1);
            if (rv < 0) {
                return -1;
            }
            if (rv == 0) {
                flags &= ~NGTCP2_WRITE_STREAM_FLAG_MORE;
            }
            /* Copy to ngtcp2_vec (same layout) */
            ngtcp2_datav.base = datav.base;
            ngtcp2_datav.len = datav.len;
        }

        nwrite = ngtcp2_conn_writev_stream(conn->conn, &ps.path, &pi,
                                           buf, sizeof(buf),
                                           NULL,
                                           flags,
                                           stream_id,
                                           stream_id >= 0 ? &ngtcp2_datav : NULL,
                                           stream_id >= 0 ? 1 : 0,
                                           quic_timestamp());

        if (nwrite < 0) {
            if (nwrite == NGTCP2_ERR_WRITE_MORE) {
                /* Warn if too many iterations */
                if (iterations >= QUIC_CONN_WRITE_MORE_WARNING) {
                    fprintf(stderr, "[QUIC] Connection send: %d WRITE_MORE iterations\n",
                            iterations);
                    if (iterations >= QUIC_CONN_MAX_WRITE_ITERATIONS - 1) {
                        fprintf(stderr, "[QUIC] Error: Max iterations in connection send\n");
                        break;
                    }
                }
                continue;
            }
            fprintf(stderr, "[QUIC] ngtcp2_conn_writev_stream failed: %s\n",
                    ngtcp2_strerror((int)nwrite));
            return -1;
        }

        if (nwrite == 0) {
            break;
        }

        /* Send packet */
        ssize_t sent = sendto(conn->socket, (const char *)buf, (size_t)nwrite, 0,
                              (struct sockaddr *)&conn->remote_addr,
                              conn->remote_addrlen);
        if (sent < 0) {
            fprintf(stderr, "[QUIC] sendto failed\n");
            return -1;
        }

        /* Update stats */
        conn->server->bytes_sent += (uint64_t)sent;

        /* Mark HTTP/3 data as sent */
        if (stream_id >= 0 && conn->http3_conn) {
            nghttp3_conn_add_write_offset(conn->http3_conn, stream_id,
                                          datav.len);
        }
    }

    /* Log if we hit max iterations */
    if (iterations >= QUIC_CONN_MAX_WRITE_ITERATIONS) {
        fprintf(stderr, "[QUIC] Error: Connection send hit max iterations (%d)\n",
                QUIC_CONN_MAX_WRITE_ITERATIONS);
    }

    return 0;
}

/* Initialize HTTP/3 on this connection */
int quic_http3_init(quic_connection_t *conn) {
    nghttp3_callbacks callbacks = {0};
    nghttp3_settings settings;

    /* Set up HTTP/3 callbacks */
    callbacks.recv_header = http3_on_recv_header;
    callbacks.end_headers = http3_on_end_headers;
    callbacks.recv_data = http3_on_recv_data;
    callbacks.end_stream = http3_on_end_stream;

    /* Initialize settings */
    nghttp3_settings_default(&settings);
    settings.max_field_section_size = HTTP3_MAX_HEADER_LIST_SIZE;
    settings.qpack_max_dtable_capacity = HTTP3_QPACK_MAX_TABLE_CAPACITY;
    settings.qpack_blocked_streams = HTTP3_QPACK_BLOCKED_STREAMS;

    /* Create HTTP/3 connection */
    int rv = nghttp3_conn_server_new(&conn->http3_conn, &callbacks, &settings,
                                     NULL, conn);
    if (rv < 0) {
        fprintf(stderr, "[QUIC] nghttp3_conn_server_new failed: %s\n",
                nghttp3_strerror(rv));
        return -1;
    }

    /* Bind HTTP/3 control streams */
    int64_t ctrl_stream_id, qpack_enc_stream_id, qpack_dec_stream_id;

    /* Open control stream */
    rv = ngtcp2_conn_open_uni_stream(conn->conn, &ctrl_stream_id, NULL);
    if (rv < 0) {
        return -1;
    }
    rv = nghttp3_conn_bind_control_stream(conn->http3_conn, ctrl_stream_id);
    if (rv < 0) {
        return -1;
    }

    /* Open QPACK encoder stream */
    rv = ngtcp2_conn_open_uni_stream(conn->conn, &qpack_enc_stream_id, NULL);
    if (rv < 0) {
        return -1;
    }

    /* Open QPACK decoder stream */
    rv = ngtcp2_conn_open_uni_stream(conn->conn, &qpack_dec_stream_id, NULL);
    if (rv < 0) {
        return -1;
    }

    rv = nghttp3_conn_bind_qpack_streams(conn->http3_conn,
                                         qpack_enc_stream_id,
                                         qpack_dec_stream_id);
    if (rv < 0) {
        return -1;
    }

    printf("[QUIC] HTTP/3 initialized on connection:\n");
    printf("  - Control stream ID: %lld\n", (long long)ctrl_stream_id);
    printf("  - QPACK encoder stream ID: %lld\n", (long long)qpack_enc_stream_id);
    printf("  - QPACK decoder stream ID: %lld\n", (long long)qpack_dec_stream_id);
    printf("[QUIC] HTTP/3 SETTINGS frame queued for transmission\n");
    return 0;
}

#endif /* ENABLE_QUIC */
