/*
 * QUIC Platform Implementation
 * Cross-platform QUIC/HTTP3 support using ngtcp2 and nghttp3
 */

#ifdef ENABLE_QUIC

#include "platform_quic.h"
#include "platform_thread.h"
#include "../auth.h"  /* For g_config.cors_origin */
#include "../quic/quic_crypto.h"  /* Phase 4: Session ticket TTL functions */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <assert.h>
#include <openssl/rand.h>

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_QUIC
#include "../logger.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/time.h>
#include <sys/stat.h>  /* chmod() for file permissions */
#endif

/* ============================================
 * Utility Functions
 * ============================================ */

/* ============================================
 * Retry Secret Persistence (Phase 1)
 * ============================================ */
#define QUIC_USE_FILE_SECRET 1  /* Set to 0 for memory-only mode (rollback) */

/* ============================================
 * Session Ticket TTL Management (Phase 4)
 * ============================================ */
#define QUIC_USE_SESSION_TTL 1  /* Set to 0 to disable session ticket TTL checks */

#if QUIC_USE_FILE_SECRET
/* Retry secret file path and structure */
#define RETRY_SECRET_PATH "../data/.retry_secret"
#define RETRY_SECRET_VERSION 1
#define RETRY_SECRET_TTL (7 * 24 * 3600)  /* 7 days */

typedef struct {
    uint8_t version;
    uint8_t secret[32];
    int64_t created_at;
} retry_secret_file_t;

static retry_secret_file_t g_retry_secret_data;
static bool g_retry_secret_initialized = false;
#else
/* Legacy: memory-only retry secret */
static uint8_t g_retry_secret[32];
static bool g_retry_secret_initialized = false;
#endif

#if QUIC_USE_STREAM_INDEX
/**
 * Stream ID → array index conversion (Phase 3)
 * QUIC Stream ID rule: increments by 4 (bidi client: 0,4,8,12,...)
 * Thus stream_id >> 2 gives 0,1,2,3... indices
 */
static inline int quic_stream_index(int64_t stream_id) {
    if (stream_id < 0) return -1;
    int idx = (int)(stream_id >> 2);  /* /4: QUIC stream ID rule */
    if (idx >= QUIC_MAX_STREAMS_PER_CONN) return -1;
    return idx;
}
#endif

ngtcp2_tstamp quic_timestamp(void) {
#ifdef _WIN32
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return (ngtcp2_tstamp)(count.QuadPart * NGTCP2_SECONDS / freq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (ngtcp2_tstamp)(ts.tv_sec * NGTCP2_SECONDS + ts.tv_nsec);
#endif
}

int quic_random_bytes(uint8_t *buf, size_t len) {
    if (RAND_bytes(buf, (int)len) != 1) {
        return -1;
    }
    return 0;
}

int quic_generate_cid(ngtcp2_cid *cid, size_t len) {
    if (len > NGTCP2_MAX_CIDLEN) {
        len = NGTCP2_MAX_CIDLEN;
    }
    cid->datalen = len;
    return quic_random_bytes(cid->data, len);
}

const char* quic_strerror(int error_code) {
    return ngtcp2_strerror(error_code);
}

static int quic_connection_check(quic_connection_t *conn, const char *where) {
    if (!conn || conn->magic != QUIC_CONN_MAGIC) {
        log_error("[QUIC] INVALID connection in %s: conn=%p magic=0x%x",
                where, (void *)conn, conn ? conn->magic : 0);
        return -1;
    }
    return 0;
}

/* Forward declarations for file streaming helpers */
static void quic_file_stream_cleanup(quic_stream_t *stream);
static size_t read_next_chunk_into_buffer(quic_stream_t *stream, chunk_buffer_t *buf);
static int quic_provide_buffer(quic_stream_t *stream, int buf_idx,
                               nghttp3_vec *vec, uint32_t *pflags);

/* ============================================
 * GREASE Stream Detection (RFC 9114)
 * Chrome sends GREASE uni-streams that must be silently discarded
 * ============================================ */

/* Decode QUIC variable-length integer (RFC 9000 Section 16) */
static int decode_varint(const uint8_t *data, size_t datalen,
                         uint64_t *value, size_t *consumed) {
    if (datalen == 0) return -1;

    uint8_t prefix = data[0] >> 6;
    size_t len = (size_t)(1 << prefix);  /* 1, 2, 4, or 8 bytes */

    if (datalen < len) return -1;

    *value = data[0] & 0x3f;
    for (size_t i = 1; i < len; i++) {
        *value = (*value << 8) | data[i];
    }
    *consumed = len;
    return 0;
}

/* Check if stream type is GREASE (RFC 9114 Section 7.2.8)
 * GREASE values follow the formula: 0x1f * N + 0x21 for non-negative N */
static bool is_grease_stream_type(uint64_t stream_type) {
    if (stream_type < 0x21) return false;
    return ((stream_type - 0x21) % 0x1f) == 0;
}

/* Send Retry packet and token */
static int quic_send_retry(quic_server_t *server, const ngtcp2_pkt_hd *hd,
                           const struct sockaddr *remote_addr,
                           socklen_t remote_addrlen) {
    if (!g_retry_secret_initialized) {
        log_error("[QUIC] Retry secret not initialized");
        return -1;
    }

    ngtcp2_cid retry_scid;
    if (quic_generate_cid(&retry_scid, QUIC_CID_LEN) != 0) {
        log_error("[QUIC] Failed to generate retry SCID");
        return -1;
    }

    uint8_t token[NGTCP2_CRYPTO_MAX_RETRY_TOKENLEN];
#if QUIC_USE_FILE_SECRET
    ngtcp2_ssize tokenlen = ngtcp2_crypto_generate_retry_token(
        token, g_retry_secret_data.secret, sizeof(g_retry_secret_data.secret), hd->version,
        (const ngtcp2_sockaddr *)remote_addr, remote_addrlen,
        &retry_scid, &hd->dcid, quic_timestamp());
#else
    ngtcp2_ssize tokenlen = ngtcp2_crypto_generate_retry_token(
        token, g_retry_secret, sizeof(g_retry_secret), hd->version,
        (const ngtcp2_sockaddr *)remote_addr, remote_addrlen,
        &retry_scid, &hd->dcid, quic_timestamp());
#endif
    if (tokenlen < 0) {
        log_error("[QUIC] Failed to generate retry token");
        return -1;
    }

    uint8_t buf[QUIC_MAX_PKTLEN];
    ngtcp2_ssize pktlen = ngtcp2_crypto_write_retry(
        buf, sizeof(buf), hd->version, &hd->scid, &retry_scid,
        &hd->dcid, token, (size_t)tokenlen);
    if (pktlen < 0) {
        log_error("[QUIC] Failed to write retry packet");
        return -1;
    }

    ssize_t sent = sendto(server->socket, (const char *)buf, (int)pktlen, 0,
                          remote_addr, remote_addrlen);
    if (sent < 0) {
        log_error("[QUIC] Failed to send retry packet: errno=%d", errno);
        return -1;
    }

    log_info("[QUIC] Sent Retry packet (tokenlen=%zd) to client", (size_t)tokenlen);
    return 0;
}

/* ngtcp2 callback helper to retrieve connection from OpenSSL app data */
static ngtcp2_conn* quic_get_conn(ngtcp2_crypto_conn_ref *conn_ref) {
    if (!conn_ref || !conn_ref->user_data) {
        log_error("[QUIC] get_conn: invalid conn_ref");
        return NULL;
    }
    quic_connection_t *qconn = (quic_connection_t *)conn_ref->user_data;
    if (quic_connection_check(qconn, "get_conn") != 0 || !qconn->conn) {
        log_error("[QUIC] get_conn: missing connection object (%p)", qconn);
        return NULL;
    }
    return qconn->conn;
}

/* ============================================
 * Retry Secret File I/O (Phase 1)
 * ============================================ */
#if QUIC_USE_FILE_SECRET

/**
 * Load retry secret from file
 * Returns 0 on success, -1 if file doesn't exist or is invalid
 */
static int load_retry_secret(void) {
    FILE *fp = fopen(RETRY_SECRET_PATH, "rb");
    if (!fp) {
        return -1;  /* File doesn't exist, need to generate */
    }

    retry_secret_file_t data;
    size_t nread = fread(&data, sizeof(data), 1, fp);
    fclose(fp);

    if (nread != 1) {
        log_warn("[QUIC] Retry secret file corrupted, regenerating");
        return -1;
    }

    /* Version check */
    if (data.version != RETRY_SECRET_VERSION) {
        log_warn("[QUIC] Retry secret version mismatch (%d vs %d), regenerating",
                 data.version, RETRY_SECRET_VERSION);
        return -1;
    }

    /* TTL check */
    time_t now = time(NULL);
    time_t age = now - (time_t)data.created_at;
    if (age > RETRY_SECRET_TTL || age < 0) {
        log_info("[QUIC] Retry secret expired (age=%ld seconds), regenerating", (long)age);
        return -1;
    }

    memcpy(&g_retry_secret_data, &data, sizeof(data));
    log_info("[QUIC] Loaded retry secret from file (age: %ld seconds)", (long)age);
    return 0;
}

/**
 * Save retry secret to file with secure permissions
 * Returns 0 on success, -1 on error
 */
static int save_retry_secret(void) {
    FILE *fp = fopen(RETRY_SECRET_PATH, "wb");
    if (!fp) {
        log_error("[QUIC] Failed to create retry secret file: %s", strerror(errno));
        return -1;
    }

    size_t written = fwrite(&g_retry_secret_data, sizeof(g_retry_secret_data), 1, fp);
    fclose(fp);

    if (written != 1) {
        log_error("[QUIC] Failed to write retry secret file");
        return -1;
    }

    /* Set secure file permissions (owner read/write only) */
#ifndef _WIN32
    if (chmod(RETRY_SECRET_PATH, 0600) != 0) {
        log_warn("[QUIC] Failed to set file permissions: %s", strerror(errno));
    }
#endif

    log_info("[QUIC] Saved retry secret to file");
    return 0;
}

/**
 * Generate new retry secret and save to file
 * Returns 0 on success, -1 on generation failure (file save failure is non-fatal)
 */
static int generate_and_save_retry_secret(void) {
    g_retry_secret_data.version = RETRY_SECRET_VERSION;
    g_retry_secret_data.created_at = (int64_t)time(NULL);

    if (quic_random_bytes(g_retry_secret_data.secret, sizeof(g_retry_secret_data.secret)) != 0) {
        log_error("[QUIC] Failed to generate retry secret");
        return -1;
    }

    /* Attempt to persist (non-fatal if fails) */
    if (save_retry_secret() != 0) {
        log_warn("[QUIC] Could not persist retry secret, using memory only");
    }

    return 0;
}

#endif /* QUIC_USE_FILE_SECRET */

int quic_init(void) {
    /* Initialize OpenSSL */
    SSL_library_init();
    SSL_load_error_strings();
    OpenSSL_add_all_algorithms();
    if (ngtcp2_crypto_ossl_init() != 0) {
        log_error("[QUIC] Failed to initialize ngtcp2 OpenSSL crypto");
        return -1;
    }
    if (!g_retry_secret_initialized) {
#if QUIC_USE_FILE_SECRET
        /* Phase 1: File-based persistent retry secret */
        if (load_retry_secret() != 0) {
            /* File doesn't exist or is invalid, generate new */
            if (generate_and_save_retry_secret() != 0) {
                log_error("[QUIC] Failed to initialize retry token secret");
                return -1;
            }
        }
#else
        /* Legacy: Memory-only retry secret */
        if (quic_random_bytes(g_retry_secret, sizeof(g_retry_secret)) != 0) {
            log_error("[QUIC] Failed to initialize retry token secret");
            return -1;
        }
#endif
        g_retry_secret_initialized = true;
    }
    return 0;
}

void quic_cleanup(void) {
    EVP_cleanup();
    ERR_free_strings();
}

/* ============================================
 * TLS Context Setup
 * ============================================ */

/* ALPN callback for HTTP/3 protocol negotiation */
static int quic_alpn_select_callback(SSL *ssl, const unsigned char **out,
                                      unsigned char *outlen, const unsigned char *in,
                                      unsigned int inlen, void *arg) {
    (void)ssl;
    (void)arg;

    /* Parse client ALPN list and look for "h3" */
    const unsigned char *p = in;
    const unsigned char *end = in + inlen;

    while (p < end) {
        unsigned char len = *p++;
        if (p + len > end) {
            break;
        }
        /* Check for "h3" (HTTP/3) */
        if (len == 2 && p[0] == 'h' && p[1] == '3') {
            *out = p;
            *outlen = len;
            log_info("[QUIC] ALPN: Selected h3 protocol");
            return SSL_TLSEXT_ERR_OK;
        }
        p += len;
    }

    /* No h3 found - fail the handshake */
    log_error("[QUIC] ALPN: Client did not offer h3 protocol");
    return SSL_TLSEXT_ERR_ALERT_FATAL;
}

/* SSL Info Callback for TLS state/alert tracking */
static void quic_ssl_info_cb(const SSL *ssl, int where, int ret) {
    const char *str = "";
    int w = where & ~SSL_ST_MASK;

    if (w & SSL_ST_CONNECT) str = "SSL_connect";
    else if (w & SSL_ST_ACCEPT) str = "SSL_accept";

    if (where & SSL_CB_LOOP) {
        /* Handshake OK - skip verbose state logging */
    } else if (where & SSL_CB_ALERT) {
        const char *dir = (where & SSL_CB_READ) ? "read" : "write";
        log_error("[TLS] ALERT %s: %s: %s",
                dir,
                SSL_alert_type_string_long(ret),
                SSL_alert_desc_string_long(ret));
    } else if (where & SSL_CB_EXIT) {
        if (ret == 0) {
            log_error("[TLS] %s: failed (ret=0)", str);
            /* Print OpenSSL error queue */
            unsigned long err;
            while ((err = ERR_get_error()) != 0) {
                char err_buf[256];
                ERR_error_string_n(err, err_buf, sizeof(err_buf));
                log_error("[TLS] OpenSSL error: %s", err_buf);
            }
        } else if (ret < 0) {
            int ssl_err = SSL_get_error(ssl, ret);
            /* WANT_READ/WANT_WRITE are normal in async TLS - only log real errors */
            if (ssl_err != SSL_ERROR_WANT_READ && ssl_err != SSL_ERROR_WANT_WRITE) {
                log_error("[TLS] %s: error (ret=%d, ssl_err=%d)", str, ret, ssl_err);
            }
        }
    }
}

static SSL_CTX* create_ssl_context(const char *cert_path, const char *key_path) {
    SSL_CTX *ctx;

    ctx = SSL_CTX_new(TLS_server_method());
    if (!ctx) {
        log_error("[QUIC] Failed to create SSL context");
        return NULL;
    }

    /* Set TLS 1.3 only */
    SSL_CTX_set_min_proto_version(ctx, TLS1_3_VERSION);
    SSL_CTX_set_max_proto_version(ctx, TLS1_3_VERSION);

    /* Load certificate */
    if (SSL_CTX_use_certificate_chain_file(ctx, cert_path) != 1) {
        log_error("[QUIC] Failed to load certificate: %s", cert_path);
        SSL_CTX_free(ctx);
        return NULL;
    }

    /* Load private key */
    if (SSL_CTX_use_PrivateKey_file(ctx, key_path, SSL_FILETYPE_PEM) != 1) {
        log_error("[QUIC] Failed to load private key: %s", key_path);
        SSL_CTX_free(ctx);
        return NULL;
    }

    /* Verify private key */
    if (SSL_CTX_check_private_key(ctx) != 1) {
        log_error("[QUIC] Private key does not match certificate");
        SSL_CTX_free(ctx);
        return NULL;
    }

    /* Set ALPN for HTTP/3 - use internal callback */
    SSL_CTX_set_alpn_select_cb(ctx, quic_alpn_select_callback, NULL);

    /* Enable early data (0-RTT) */
    SSL_CTX_set_max_early_data(ctx, 0xffffffff);

    /* Set info callback for TLS state/alert debugging */
    SSL_CTX_set_info_callback(ctx, quic_ssl_info_cb);

    return ctx;
}

/* ============================================
 * ngtcp2 Callbacks
 * ============================================ */

/* Forward declarations */
int quic_http3_init(quic_connection_t *conn);  /* Defined in quic_connection.c */

static quic_connection_t* quic_connection_create(quic_server_t *server,
                                                  const struct sockaddr *remote_addr,
                                                  socklen_t remote_addrlen,
                                                  const ngtcp2_cid *dcid,
                                                  const ngtcp2_cid *scid,
                                                  const ngtcp2_pkt_hd *hd,
                                                  const ngtcp2_cid *odcid);

/* Callback: Generate random data */
static void rand_cb(uint8_t *dest, size_t destlen,
                    const ngtcp2_rand_ctx *rand_ctx) {
    (void)rand_ctx;
    quic_random_bytes(dest, destlen);
}

/* Callback: Get new connection ID */
static int get_new_connection_id_cb(ngtcp2_conn *conn, ngtcp2_cid *cid,
                                    uint8_t *token, size_t cidlen,
                                    void *user_data) {
    (void)conn;
    (void)user_data;

    if (quic_generate_cid(cid, cidlen) != 0) {
        return NGTCP2_ERR_CALLBACK_FAILURE;
    }

    /* Generate stateless reset token */
    if (quic_random_bytes(token, NGTCP2_STATELESS_RESET_TOKENLEN) != 0) {
        return NGTCP2_ERR_CALLBACK_FAILURE;
    }

    return 0;
}

/* Callback: Remove connection ID */
static int remove_connection_id_cb(ngtcp2_conn *conn, const ngtcp2_cid *cid,
                                   void *user_data) {
    (void)conn;
    (void)cid;
    (void)user_data;
    return 0;
}

/* Callback: Stream opened (client-initiated) */
static int stream_open_cb(ngtcp2_conn *conn, int64_t stream_id,
                          void *user_data) {
    quic_connection_t *qconn = (quic_connection_t *)user_data;
    (void)conn;

    /* 스트림 타입 분석 (RFC 9000 Section 2.1)
       - Bit 0: 0=client-initiated, 1=server-initiated
       - Bit 1: 0=bidirectional, 1=unidirectional */
    bool is_bidi = !ngtcp2_is_bidi_stream(stream_id) ? false : true;
    bool is_client = (stream_id & 0x01) == 0;

    log_info("[QUIC] Stream opened: %lld (%s-%s)",
           (long long)stream_id,
           is_client ? "client" : "server",
           is_bidi ? "bidi" : "uni");

    /* 서버에서는 클라이언트 bidi 스트림만 추적 (요청 스트림) */
    if (!is_bidi) {
        /* Uni 스트림은 nghttp3가 내부적으로 관리 (control/QPACK) */
        return 0;
    }

    /* Bidi 스트림용 quic_stream_t 생성 */
    quic_stream_t *stream = quic_stream_create(qconn);
    if (!stream) {
        return NGTCP2_ERR_CALLBACK_FAILURE;
    }
    stream->stream_id = stream_id;
    stream->state = QUIC_STREAM_STATE_OPEN;

#if QUIC_USE_STREAM_INDEX
    /* Phase 3: Add to index array for O(1) lookup */
    int idx = quic_stream_index(stream_id);
    if (idx >= 0) {
        qconn->stream_index[idx] = stream;
    }
#endif

    return 0;
}

/* Callback: Stream closed */
static int stream_close_cb(ngtcp2_conn *conn, uint32_t flags,
                           int64_t stream_id, uint64_t app_error_code,
                           void *user_data, void *stream_user_data) {
    (void)conn;
    (void)flags;
    (void)stream_user_data;

    quic_connection_t *qconn = (quic_connection_t *)user_data;

    /* ★ 핵심: nghttp3에도 스트림 종료 알림
     * ngtcp2와 nghttp3 간 스트림 상태 동기화
     */
    if (qconn->http3_conn) {
        nghttp3_conn_close_stream(qconn->http3_conn, stream_id, app_error_code);
    }

    quic_stream_t *stream = quic_connection_find_stream(qconn, stream_id);
    if (stream) {
        /* 스트림 자원 즉시 해제 */
        quic_file_stream_cleanup(stream);

        log_info("[QUIC] Stream closed: %lld app_error=0x%llx provided=%lld/%lld sent=%lld acked=%lld state=%d",
               (long long)stream_id, (unsigned long long)app_error_code,
               (long long)stream->file_provided, (long long)stream->file_length,
               (long long)stream->file_sent, (long long)stream->acked_offset,
               stream->state);
        if (stream->is_file_stream && stream->file_length > 0 &&
            stream->file_provided < stream->file_length) {
            log_warn("[QUIC] Stream %lld closed before EOF (provided=%lld, sent=%lld, acked=%lld, length=%lld)",
                    (long long)stream_id,
                    (long long)stream->file_provided,
                    (long long)stream->file_sent,
                    (long long)stream->acked_offset,
                    (long long)stream->file_length);
        }
        stream->state = QUIC_STREAM_STATE_CLOSED;
        stream->closed_at = time(NULL);  /* Phase 6.3: record closure time for grace period */
        log_info("[QUIC] Stream closed: %lld", (long long)stream_id);
    }

    return 0;
}

/* Callback: Receive RESET_STREAM from client
 * 클라이언트가 스트림 수신을 중단하고 RESET_STREAM 전송
 * nghttp3에게 read 방향 종료 알림
 */
static int recv_reset_stream_cb(ngtcp2_conn *conn, int64_t stream_id,
                                 uint64_t final_size, uint64_t app_error_code,
                                 void *user_data, void *stream_user_data) {
    (void)conn;
    (void)stream_user_data;

    quic_connection_t *qconn = (quic_connection_t *)user_data;
    quic_stream_t *stream = quic_connection_find_stream(qconn, stream_id);

    if (qconn->http3_conn) {
        nghttp3_conn_shutdown_stream_read(qconn->http3_conn, stream_id);
    }
    if (stream && stream->is_file_stream) {
        quic_file_stream_cleanup(stream);  /* 즉시 자원 해제 */
        stream->state = QUIC_STREAM_STATE_CLOSED;
        stream->closed_at = time(NULL);  /* Phase 6.3: record closure time for grace period */
    }

    /* DEBUG: RESET_STREAM은 시킹 시 빈번하게 발생 (정상 동작) */
    log_debug("[QUIC] RESET_STREAM received: stream %lld app_error=0x%llx final_size=%llu provided=%lld/%lld sent=%lld acked=%lld (cleanup applied)",
           (long long)stream_id, (unsigned long long)app_error_code,
           (unsigned long long)final_size,
           stream ? (long long)stream->file_provided : -1,
           stream ? (long long)stream->file_length : -1,
           stream ? (long long)stream->file_sent : -1,
           stream ? (long long)stream->acked_offset : -1);
    return 0;
}

/* Callback: Receive STOP_SENDING from client
 * 클라이언트가 더 이상 데이터를 원하지 않아 STOP_SENDING 전송
 * nghttp3에게 write 방향 종료 알림
 */
static int recv_stop_sending_cb(ngtcp2_conn *conn, int64_t stream_id,
                                 uint64_t app_error_code,
                                 void *user_data, void *stream_user_data) {
    (void)conn;
    (void)stream_user_data;

    quic_connection_t *qconn = (quic_connection_t *)user_data;
    quic_stream_t *stream = quic_connection_find_stream(qconn, stream_id);

    if (qconn->http3_conn) {
        nghttp3_conn_shutdown_stream_write(qconn->http3_conn, stream_id);
    }
    if (stream && stream->is_file_stream) {
        quic_file_stream_cleanup(stream);  /* 즉시 자원 해제 */
        stream->state = QUIC_STREAM_STATE_CLOSED;
        stream->closed_at = time(NULL);  /* Phase 6.3: record closure time for grace period */
    }

    /* DEBUG: STOP_SENDING은 시킹 시 빈번하게 발생 (정상 동작) */
    log_debug("[QUIC] STOP_SENDING received: stream %lld app_error=0x%llx provided=%lld/%lld sent=%lld acked=%lld (cleanup applied)",
           (long long)stream_id, (unsigned long long)app_error_code,
           stream ? (long long)stream->file_provided : -1,
           stream ? (long long)stream->file_length : -1,
           stream ? (long long)stream->file_sent : -1,
           stream ? (long long)stream->acked_offset : -1);
    return 0;
}

/* Callback: Receive stream data */
static int recv_stream_data_cb(ngtcp2_conn *conn, uint32_t flags,
                               int64_t stream_id, uint64_t offset,
                               const uint8_t *data, size_t datalen,
                               void *user_data, void *stream_user_data) {
    (void)conn;
    (void)stream_user_data;

    quic_connection_t *qconn = (quic_connection_t *)user_data;

    /* ============================================
     * GREASE Stream Filtering (RFC 9114 Section 6.2)
     * "If the stream type is a GREASE value, the recipient
     *  MUST silently discard the stream."
     * ============================================ */

    /* Check for uni-streams (client-initiated uni = odd, server-initiated = even) */
    if (!ngtcp2_is_bidi_stream(stream_id)) {
        quic_stream_t *stream = quic_connection_find_stream(qconn, stream_id);

        /* Check if this stream is already marked as GREASE */
        if (stream && stream->is_grease_stream) {
            /* Silently discard subsequent GREASE data, but update flow control */
            ngtcp2_conn_extend_max_stream_offset(qconn->conn, stream_id, datalen);
            ngtcp2_conn_extend_max_offset(qconn->conn, datalen);
            return 0;
        }

        /* First data on uni-stream (offset=0): check stream type */
        if (offset == 0 && datalen > 0) {
            uint64_t stream_type;
            size_t consumed;

            if (decode_varint(data, datalen, &stream_type, &consumed) == 0) {
                if (is_grease_stream_type(stream_type)) {
                    log_info("[QUIC] GREASE uni-stream detected: type=0x%llx on stream %lld, ignoring per RFC 9114",
                           (unsigned long long)stream_type, (long long)stream_id);

                    /* Mark stream as GREASE for future data */
                    if (stream) {
                        stream->is_grease_stream = true;
                    }

                    /* Update flow control and discard data */
                    ngtcp2_conn_extend_max_stream_offset(qconn->conn, stream_id, datalen);
                    ngtcp2_conn_extend_max_offset(qconn->conn, datalen);
                    return 0;  /* Do NOT pass to nghttp3 */
                }
            }

            /* Debug: log non-GREASE uni-stream types */
            log_debug("[QUIC DEBUG] Uni-stream %lld type=0x%llx (offset=%llu, len=%zu, fin=%d)",
                   (long long)stream_id, (unsigned long long)stream_type,
                   (unsigned long long)offset, datalen,
                   (flags & NGTCP2_STREAM_DATA_FLAG_FIN) ? 1 : 0);
        }
    }

    /* Pass valid HTTP/3 stream data to nghttp3 */
    if (qconn->http3_conn) {
        ngtcp2_tstamp now = quic_timestamp();

        nghttp3_ssize nconsumed = nghttp3_conn_read_stream2(
            qconn->http3_conn, stream_id, data, datalen,
            (flags & NGTCP2_STREAM_DATA_FLAG_FIN) != 0,
            now);

        if (nconsumed < 0) {
            int err = (int)nconsumed;

            log_error("[QUIC] HTTP/3 read error on stream %lld: %s (err=%d)",
                    (long long)stream_id, nghttp3_strerror(err), err);

            /* read_stream2가 음수를 반환하면 conn은 더 이상 사용 불가
               (공식 문서: "음수 = connection error, 이후 API 호출은 UB") */
            uint64_t app_err = nghttp3_err_infer_quic_app_error_code(err);
            quic_connection_close(qconn, app_err);
            return NGTCP2_ERR_CALLBACK_FAILURE;
        }

        if (nconsumed > 0) {
            /* Flow control 크레딧 확장 */
            ngtcp2_conn_extend_max_stream_offset(qconn->conn, stream_id,
                                                  (uint64_t)nconsumed);
            ngtcp2_conn_extend_max_offset(qconn->conn, (uint64_t)nconsumed);
        }
    }

    /* bidi 스트림만 FIN 상태 추적 (uni는 nghttp3가 내부 관리) */
    if ((flags & NGTCP2_STREAM_DATA_FLAG_FIN) &&
        ngtcp2_is_bidi_stream(stream_id)) {
        quic_stream_t *stream = quic_connection_find_stream(qconn, stream_id);
        if (stream) {
            stream->state = QUIC_STREAM_STATE_HALF_CLOSED_REMOTE;
        }
    }

    return 0;
}

/* Callback: Acked stream data offset */
static int acked_stream_data_offset_cb(ngtcp2_conn *conn, int64_t stream_id,
                                       uint64_t offset, uint64_t datalen,
                                       void *user_data, void *stream_user_data) {
    (void)conn;
    (void)stream_user_data;

    quic_connection_t *qconn = (quic_connection_t *)user_data;
    quic_stream_t *stream = quic_connection_find_stream(qconn, stream_id);
    if (!stream || !stream->is_file_stream) {
        return 0;
    }

    /* Update activity timestamp for idle stream detection */
    quic_update_stream_activity(stream);

    int64_t ack_end = (int64_t)offset + (int64_t)datalen;
    if (ack_end > stream->acked_offset) {
        stream->acked_offset = ack_end;
    }

    /* ACK된 버퍼 비우기 */
    for (int i = 0; i < QUIC_FILE_BUFFER_COUNT; i++) {
        chunk_buffer_t *buf = &stream->buffers[i];
        if (buf->state == CHUNK_BUF_SENDING) {
            int64_t buf_end = buf->base_offset + (int64_t)buf->data_len;
            if (stream->acked_offset >= buf_end) {
                buf->state = CHUNK_BUF_EMPTY;
                buf->offset = 0;
                buf->data_len = 0;
                buf->bytes_transmitted = 0;
                buf->base_offset = 0;
            }
        }
    }

    /* 비어있는 버퍼에 프리페치 */
    for (int i = 0; i < QUIC_FILE_BUFFER_COUNT; i++) {
        chunk_buffer_t *buf = &stream->buffers[i];
        if (buf->state == CHUNK_BUF_EMPTY && stream->file_read < stream->file_length) {
            size_t prefetched = read_next_chunk_into_buffer(stream, buf);
            if (prefetched > 0) {
                log_debug("[ACK] stream=%lld BUF[%d]:PREFETCH len=%zu (acked=%lld)",
                        (long long)stream_id, i, prefetched,
                        (long long)stream->acked_offset);
            }
        }
    }

    /* 데이터가 준비되었으면 스트림 재개 */
    if (qconn->http3_conn) {
        if (stream->state != QUIC_STREAM_STATE_CLOSED &&
            (stream->file_provided < stream->file_length)) {
            nghttp3_conn_resume_stream(qconn->http3_conn, stream_id);
        }
    }

    return 0;
}

/* Callback: Extend max stream data - resume file streaming when flow control allows */
static int extend_max_stream_data_cb(ngtcp2_conn *conn, int64_t stream_id,
                                     uint64_t max_data, void *user_data,
                                     void *stream_user_data) {
    (void)conn;
    (void)max_data;
    (void)stream_user_data;

    quic_connection_t *qconn = (quic_connection_t *)user_data;
    quic_stream_t *stream = quic_connection_find_stream(qconn, stream_id);

    /* Resume file streaming if stream was blocked on flow control */
    if (stream && stream->is_file_stream && stream->file_handle) {
        if (qconn->http3_conn) {
            nghttp3_conn_resume_stream(qconn->http3_conn, stream_id);
        }
    }

    return 0;
}

/* Callback: Handshake completed */
static int handshake_completed_cb(ngtcp2_conn *conn, void *user_data) {
    quic_connection_t *qconn = (quic_connection_t *)user_data;

    qconn->state = QUIC_CONN_STATE_ESTABLISHED;
    qconn->handshake_completed = quic_timestamp();

    log_info("[QUIC] ★★★ Handshake completed! (conn=%p, ngtcp2_conn=%p) ★★★",
           (void*)qconn, (void*)conn);

    /* Initialize HTTP/3 connection after handshake */
    if (quic_http3_init(qconn) < 0) {
        log_error("[QUIC] Failed to initialize HTTP/3 after handshake");
        return NGTCP2_ERR_CALLBACK_FAILURE;
    }

    log_info("[QUIC] HTTP/3 initialized, SETTINGS frame queued for transmission");

    return 0;
}

/* Debug wrapper for recv_client_initial */
static int recv_client_initial_wrapper(ngtcp2_conn *conn,
                                        const ngtcp2_cid *dcid,
                                        void *user_data) {
    int rv = ngtcp2_crypto_recv_client_initial_cb(conn, dcid, user_data);
    if (rv != 0) {
        log_error("[QUIC-CB] recv_client_initial FAILED: %d", rv);
    }
    return rv;
}

/* Debug wrapper for recv_crypto_data */
static int recv_crypto_data_wrapper(ngtcp2_conn *conn,
                                     ngtcp2_encryption_level encryption_level,
                                     uint64_t offset,
                                     const uint8_t *data,
                                     size_t datalen,
                                     void *user_data) {
    int rv = ngtcp2_crypto_recv_crypto_data_cb(conn, encryption_level, offset,
                                                data, datalen, user_data);
    /* Only log on actual failure */
    if (rv != 0) {
        const char *level_str = "unknown";
        switch (encryption_level) {
            case NGTCP2_ENCRYPTION_LEVEL_INITIAL: level_str = "Initial"; break;
            case NGTCP2_ENCRYPTION_LEVEL_HANDSHAKE: level_str = "Handshake"; break;
            case NGTCP2_ENCRYPTION_LEVEL_1RTT: level_str = "1-RTT"; break;
            case NGTCP2_ENCRYPTION_LEVEL_0RTT: level_str = "0-RTT"; break;
        }
        log_error("[QUIC-CB] recv_crypto_data FAILED: level=%s, rv=%d",
                level_str, rv);

        quic_connection_t *qconn = (quic_connection_t *)user_data;
        if (qconn && qconn->ssl) {
            unsigned long err;
            while ((err = ERR_get_error()) != 0) {
                char err_buf[256];
                ERR_error_string_n(err, err_buf, sizeof(err_buf));
                log_error("[QUIC-CB] OpenSSL error: %s", err_buf);
            }
        }
    }
    return rv;
}

/* Initialize ngtcp2 callbacks */
static void init_ngtcp2_callbacks(ngtcp2_callbacks *callbacks) {
    memset(callbacks, 0, sizeof(*callbacks));

    callbacks->rand = rand_cb;
    callbacks->get_new_connection_id = get_new_connection_id_cb;
    callbacks->remove_connection_id = remove_connection_id_cb;
    callbacks->stream_open = stream_open_cb;
    callbacks->stream_close = stream_close_cb;
    callbacks->recv_stream_data = recv_stream_data_cb;
    callbacks->acked_stream_data_offset = acked_stream_data_offset_cb;
    callbacks->extend_max_stream_data = extend_max_stream_data_cb;
    callbacks->handshake_completed = handshake_completed_cb;

    /* Stream reset/stop callbacks for ngtcp2 ↔ nghttp3 sync */
    callbacks->stream_reset = recv_reset_stream_cb;
    callbacks->stream_stop_sending = recv_stop_sending_cb;

    /* Crypto callbacks from ngtcp2_crypto_ossl (with debug wrappers) */
    callbacks->recv_client_initial = recv_client_initial_wrapper;
    callbacks->recv_crypto_data = recv_crypto_data_wrapper;
    callbacks->encrypt = ngtcp2_crypto_encrypt_cb;
    callbacks->decrypt = ngtcp2_crypto_decrypt_cb;
    callbacks->hp_mask = ngtcp2_crypto_hp_mask_cb;
    callbacks->recv_retry = ngtcp2_crypto_recv_retry_cb;
    callbacks->update_key = ngtcp2_crypto_update_key_cb;
    callbacks->delete_crypto_aead_ctx = ngtcp2_crypto_delete_crypto_aead_ctx_cb;
    callbacks->delete_crypto_cipher_ctx = ngtcp2_crypto_delete_crypto_cipher_ctx_cb;
    callbacks->get_path_challenge_data = ngtcp2_crypto_get_path_challenge_data_cb;
    callbacks->version_negotiation = ngtcp2_crypto_version_negotiation_cb;
}

/* ============================================
 * Stream Management
 * ============================================ */

quic_stream_t* quic_stream_create(quic_connection_t *conn) {
    quic_stream_t *stream = calloc(1, sizeof(quic_stream_t));
    if (!stream) {
        return NULL;
    }

    stream->conn = conn;
    stream->state = QUIC_STREAM_STATE_IDLE;

    /* Allocate buffers */
    stream->recv_buf_size = QUIC_STREAM_BUFFER_SIZE;
    stream->recv_buf = malloc(stream->recv_buf_size);
    if (!stream->recv_buf) {
        free(stream);
        return NULL;
    }

    stream->send_buf_size = QUIC_STREAM_BUFFER_SIZE;
    stream->send_buf = malloc(stream->send_buf_size);
    if (!stream->send_buf) {
        free(stream->recv_buf);
        free(stream);
        return NULL;
    }
    stream->response_submitted = false;
    stream->is_grease_stream = false;  /* GREASE detection happens in recv_stream_data_cb */

    /* Initialize idle timeout tracking */
    stream->last_activity = time(NULL);
    stream->marked_for_cleanup = false;
    stream->closed_at = 0;  /* Phase 6.3: not closed yet */

    /* Phase 6.2: Initialize buffer order tracking for deadlock prevention */
    stream->next_buffer_to_fill = 0;
    stream->next_buffer_to_provide = 0;

    /* Add to connection's stream list */
    stream->next = conn->streams;
    conn->streams = stream;

#if QUIC_USE_STREAM_INDEX
    /* Note: stream_id is set by caller after creation, index will be updated there */
#endif
    conn->stream_count++;

    return stream;
}

quic_stream_t* quic_connection_find_stream(quic_connection_t *conn,
                                           int64_t stream_id) {
    if (!conn) return NULL;

#if QUIC_USE_STREAM_INDEX
    /* Phase 3: O(1) lookup via index array */
    int idx = quic_stream_index(stream_id);
    if (idx >= 0 && idx < QUIC_MAX_STREAMS_PER_CONN) {
        quic_stream_t *stream = conn->stream_index[idx];
        if (stream && stream->stream_id == stream_id) {
            return stream;
        }
    }
    /* Fallback: uni-stream or index overflow */
#endif

    /* Original linked list traversal (fallback or when index disabled) */
    quic_stream_t *stream = conn->streams;
    while (stream) {
        if (stream->stream_id == stream_id) {
            return stream;
        }
        stream = stream->next;
    }
    return NULL;
}

ssize_t quic_stream_send(quic_stream_t *stream, const uint8_t *data,
                         size_t len, bool fin) {
    if (!stream) {
        return -1;
    }
    if (len == 0 && !fin) {
        return 0;
    }

    /* Ensure buffer has space */
    size_t available = stream->send_buf_size - stream->send_buf_len;
    if (len > available) {
        /* Resize buffer */
        size_t new_size = stream->send_buf_size * 2;
        while (new_size < stream->send_buf_len + len) {
            new_size *= 2;
        }

        /* Limit maximum buffer size to prevent memory exhaustion */
        #define QUIC_MAX_SEND_BUFFER_SIZE (16 * 1024 * 1024)  /* 16MB max */
        if (new_size > QUIC_MAX_SEND_BUFFER_SIZE) {
            log_error("[QUIC] Send buffer size exceeded maximum (%zu)", new_size);
            return -1;
        }

        uint8_t *new_buf = realloc(stream->send_buf, new_size);
        if (!new_buf) {
            log_error("[QUIC] Failed to allocate send buffer (%zu bytes)", new_size);
            /* Free original buffer to prevent leak, reset stream buffer state */
            free(stream->send_buf);
            stream->send_buf = NULL;
            stream->send_buf_size = 0;
            stream->send_buf_len = 0;
            return -1;
        }
        stream->send_buf = new_buf;
        stream->send_buf_size = new_size;
    }

    /* Copy data to buffer */
    if (data && len > 0) {
        memcpy(stream->send_buf + stream->send_buf_len, data, len);
        stream->send_buf_len += len;
    }

    if (fin) {
        stream->state = QUIC_STREAM_STATE_HALF_CLOSED_LOCAL;
    }

    return (ssize_t)len;
}

void quic_stream_close(quic_stream_t *stream) {
    if (!stream) {
        return;
    }
    stream->state = QUIC_STREAM_STATE_CLOSED;
    stream->closed_at = time(NULL);  /* Phase 6.3: record closure time for grace period */

#if QUIC_USE_STREAM_INDEX
    /* Phase 3: Remove from index array */
    if (stream->conn) {
        int idx = quic_stream_index(stream->stream_id);
        if (idx >= 0 && stream->conn->stream_index[idx] == stream) {
            stream->conn->stream_index[idx] = NULL;
        }
    }
#endif
}

/* ============================================
 * Double Buffering Helper Functions
 * ============================================ */

/* Initialize double buffers for file streaming
 * Returns 0 on success, -1 on error (partial allocation rolled back)
 */
int quic_init_file_stream_buffers(quic_stream_t *stream) {
    if (!stream) {
        return -1;
    }

    for (int i = 0; i < QUIC_FILE_BUFFER_COUNT; i++) {
        stream->buffers[i].data = (uint8_t *)malloc(QUIC_FILE_CHUNK_SIZE);
        if (!stream->buffers[i].data) {
            /* Rollback: free previously allocated buffers */
            for (int j = 0; j < i; j++) {
                free(stream->buffers[j].data);
                stream->buffers[j].data = NULL;
            }
            return -1;
        }
        stream->buffers[i].data_len = 0;
        stream->buffers[i].offset = 0;
        stream->buffers[i].bytes_transmitted = 0;
        stream->buffers[i].base_offset = 0;
        stream->buffers[i].state = CHUNK_BUF_EMPTY;
    }
    stream->active_buf = 0;
    return 0;
}

/* Cleanup double buffers */
void quic_cleanup_file_stream_buffers(quic_stream_t *stream) {
    if (!stream) {
        return;
    }

    for (int i = 0; i < QUIC_FILE_BUFFER_COUNT; i++) {
        if (stream->buffers[i].data) {
            free(stream->buffers[i].data);
            stream->buffers[i].data = NULL;
        }
        stream->buffers[i].data_len = 0;
        stream->buffers[i].offset = 0;
        stream->buffers[i].bytes_transmitted = 0;
        stream->buffers[i].base_offset = 0;
        stream->buffers[i].state = CHUNK_BUF_EMPTY;
    }
    stream->active_buf = 0;
}

/* Cleanup file streaming resources */
static void quic_file_stream_cleanup(quic_stream_t *stream) {
    if (!stream) {
        return;
    }
    if (stream->file_handle) {
        fclose(stream->file_handle);
        stream->file_handle = NULL;
    }

    /* Cleanup double buffers */
    quic_cleanup_file_stream_buffers(stream);

    stream->file_offset = 0;
    stream->file_length = 0;
    stream->file_sent = 0;
    stream->file_read = 0;
    stream->file_provided = 0;
    stream->eof_flag_set = false;
    stream->acked_offset = 0;
    stream->is_file_stream = false;
}

/* Update stream activity timestamp */
void quic_update_stream_activity(quic_stream_t *stream) {
    if (stream) {
        stream->last_activity = time(NULL);
    }
}

/* Cleanup idle file streams on a connection
 * Returns number of streams cleaned up
 */
int quic_cleanup_idle_streams(quic_connection_t *conn, int timeout_sec) {
    if (!conn) return 0;

    time_t now = time(NULL);
    int cleaned = 0;
    quic_stream_t *stream = conn->streams;

    while (stream) {
        /* Only check active file streams */
        if (stream->is_file_stream &&
            stream->state == QUIC_STREAM_STATE_OPEN &&
            stream->last_activity > 0 &&
            (now - stream->last_activity) > timeout_sec) {

            log_info("[QUIC] Idle stream detected: %lld (inactive %lds, provided=%lld/%lld)",
                   (long long)stream->stream_id,
                   (long)(now - stream->last_activity),
                   (long long)stream->file_provided,
                   (long long)stream->file_length);

            /* Shutdown stream write direction */
            if (conn->http3_conn) {
                nghttp3_conn_shutdown_stream_write(conn->http3_conn, stream->stream_id);
            }
            if (conn->conn) {
                ngtcp2_conn_shutdown_stream_write(conn->conn, 0, stream->stream_id,
                                                  NGHTTP3_H3_REQUEST_CANCELLED);
            }

            /* Cleanup file resources */
            quic_file_stream_cleanup(stream);
            stream->state = QUIC_STREAM_STATE_CLOSED;
            stream->closed_at = time(NULL);  /* Phase 6.3: record closure time for grace period */
            stream->marked_for_cleanup = true;
            cleaned++;

            /* DEBUG: Idle 스트림 정리는 빈번함 */
            log_debug("[QUIC] Idle stream %lld cleaned up successfully",
                   (long long)stream->stream_id);
        }
        stream = stream->next;
    }

    return cleaned;
}

static void quic_stream_destroy(quic_stream_t *stream) {
    if (!stream) {
        return;
    }
    /* Cleanup file streaming resources first */
    quic_file_stream_cleanup(stream);
    /* Free buffers */
    free(stream->recv_buf);
    free(stream->send_buf);
    free(stream);
}

/* ============================================
 * Connection Management
 * ============================================ */

/* ngtcp2 debug logging callback */
static void quic_ngtcp2_log_printf(void *user_data, const char *fmt, ...) {
    (void)user_data;
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    log_debug("[NGTCP2] %s", msg);
}

static quic_connection_t* quic_connection_create(quic_server_t *server,
                                                  const struct sockaddr *remote_addr,
                                                  socklen_t remote_addrlen,
                                                  const ngtcp2_cid *dcid,
                                                  const ngtcp2_cid *scid,
                                                  const ngtcp2_pkt_hd *hd,
                                                  const ngtcp2_cid *odcid) {
    quic_connection_t *conn = calloc(1, sizeof(quic_connection_t));
    if (!conn) {
        return NULL;
    }

    conn->magic = QUIC_CONN_MAGIC;
    conn->server = server;
    conn->state = QUIC_CONN_STATE_IDLE;
    /* Phase 3: stream_index and stream_count are zero-initialized by calloc */
    conn->socket = server->socket;

    /* Copy addresses */
    memcpy(&conn->remote_addr, remote_addr, remote_addrlen);
    conn->remote_addrlen = remote_addrlen;
    memcpy(&conn->local_addr, &server->local_addr, server->local_addrlen);
    conn->local_addrlen = server->local_addrlen;

    /* Copy connection IDs */
    ngtcp2_cid_init(&conn->dcid, dcid->data, dcid->datalen);
    ngtcp2_cid_init(&conn->scid, scid->data, scid->datalen);
    const ngtcp2_cid *orig = odcid ? odcid : dcid;
    ngtcp2_cid_init(&conn->ocid, orig->data, orig->datalen);

    /* Create SSL connection */
    conn->ssl_ctx = server->ssl_ctx;
    conn->ssl = SSL_new(server->ssl_ctx);
    if (!conn->ssl) {
        log_error("[QUIC] Failed to create SSL object");
        free(conn);
        return NULL;
    }

    SSL_set_accept_state(conn->ssl);
    conn->crypto_conn_ref.get_conn = quic_get_conn;
    conn->crypto_conn_ref.user_data = conn;
    SSL_set_app_data(conn->ssl, &conn->crypto_conn_ref);

    /* Create QUIC/OpenSSL crypto context */
    if (ngtcp2_crypto_ossl_ctx_new(&conn->crypto_ctx, conn->ssl) != 0) {
        log_error("[QUIC] Failed to create ngtcp2 OpenSSL crypto context");
        SSL_free(conn->ssl);
        free(conn);
        return NULL;
    }

    /* Configure SSL for QUIC using ngtcp2 crypto helper */
    if (ngtcp2_crypto_ossl_configure_server_session(conn->ssl) != 0) {
        log_error("[QUIC] Failed to configure server SSL session");
        ngtcp2_crypto_ossl_ctx_del(conn->crypto_ctx);
        SSL_free(conn->ssl);
        free(conn);
        return NULL;
    }

    /* Initialize ngtcp2 callbacks */
    ngtcp2_callbacks callbacks;
    init_ngtcp2_callbacks(&callbacks);

    /* Initialize ngtcp2 settings */
    ngtcp2_settings settings;
    ngtcp2_settings_default(&settings);
    settings.initial_ts = quic_timestamp();
    settings.log_printf = NULL;  /* Disable ngtcp2 verbose logging (handshake OK) */
    settings.max_tx_udp_payload_size = QUIC_MAX_PKTLEN;
    if (hd) {
        settings.token = hd->token;
        settings.tokenlen = hd->tokenlen;
        settings.token_type =
            hd->tokenlen > 0 ? NGTCP2_TOKEN_TYPE_RETRY : NGTCP2_TOKEN_TYPE_UNKNOWN;
    }

    /* Initialize transport parameters */
    ngtcp2_transport_params params;
    ngtcp2_transport_params_default(&params);
    params.initial_max_streams_bidi = 100;
    params.initial_max_streams_uni = 100;
    params.initial_max_data = 256 * 1024 * 1024;  /* 256MB connection window */
    params.initial_max_stream_data_bidi_local = 32 * 1024 * 1024;   /* 32MB per-stream send */
    params.initial_max_stream_data_bidi_remote = 32 * 1024 * 1024;  /* 32MB per-stream recv */
    params.initial_max_stream_data_uni = 8 * 1024 * 1024;           /* uni streams smaller */
    params.max_idle_timeout = 30 * NGTCP2_SECONDS;  /* 30초 유휴 타임아웃 */

    /* Generate stateless reset token */
    if (quic_random_bytes(params.stateless_reset_token,
                          sizeof(params.stateless_reset_token)) != 0) {
        log_error("[QUIC] Failed to generate stateless reset token");
        SSL_free(conn->ssl);
        free(conn);
        return NULL;
    }
    params.stateless_reset_token_present = 1;

    /* Set original DCID (required for server) */
    params.original_dcid = conn->ocid;
    params.original_dcid_present = 1;
    if (hd && hd->tokenlen > 0) {
        /* Connection after Retry - use server's SCID (from Retry packet) */
        params.retry_scid = conn->scid;
        params.retry_scid_present = 1;
    }

    /* Set up ngtcp2 path */
    ngtcp2_path path;
    path.local.addr = (struct sockaddr *)&conn->local_addr;
    path.local.addrlen = conn->local_addrlen;
    path.remote.addr = (struct sockaddr *)&conn->remote_addr;
    path.remote.addrlen = conn->remote_addrlen;

    /* Create ngtcp2 server connection */
    int rv = ngtcp2_conn_server_new(
        &conn->conn,
        dcid,
        scid,
        &path,
        hd ? hd->version : NGTCP2_PROTO_VER_V1,
        &callbacks,
        &settings,
        &params,
        NULL,  /* mem allocator */
        conn   /* user_data */
    );

    if (rv != 0) {
        log_error("[QUIC] ngtcp2_conn_server_new failed: %s",
                ngtcp2_strerror(rv));
        ngtcp2_crypto_ossl_ctx_del(conn->crypto_ctx);
        SSL_free(conn->ssl);
        free(conn);
        return NULL;
    }
    log_info("[QUIC] ngtcp2 connection object ready (%p)", (void *)conn->conn);

    /* For OpenSSL backend, native handle must be ngtcp2_crypto_ossl_ctx */
    ngtcp2_conn_set_tls_native_handle(conn->conn, conn->crypto_ctx);
    void *native = ngtcp2_conn_get_tls_native_handle(conn->conn);
    log_info("[QUIC] TLS native handle set (ssl=%p, native=%p, crypto_ctx=%p)",
           (void *)conn->ssl, native, (void *)conn->crypto_ctx);

    conn->last_activity = quic_timestamp();
    conn->migration_enabled = server->config.enable_migration;
    conn->state = QUIC_CONN_STATE_HANDSHAKE;

    log_info("[QUIC] Connection created, starting handshake...");

    return conn;
}

void quic_connection_close(quic_connection_t *conn, uint64_t error_code) {
    if (!conn) {
        return;
    }

    if (conn->state == QUIC_CONN_STATE_CLOSED ||
        conn->state == QUIC_CONN_STATE_CLOSING) {
        return;
    }

    conn->state = QUIC_CONN_STATE_CLOSING;

    /* Send CONNECTION_CLOSE frame */
    if (conn->conn) {
        uint8_t buf[QUIC_MAX_PKTLEN];
        ngtcp2_ccerr ccerr;

        /* Set application error code */
        ngtcp2_ccerr_set_application_error(&ccerr, error_code, NULL, 0);

        /* Write connection close packet */
        ngtcp2_ssize nwrite = ngtcp2_conn_write_connection_close(
            conn->conn, NULL, NULL, buf, sizeof(buf), &ccerr, quic_timestamp());

        if (nwrite > 0) {
            /* Send the close packet */
            sendto(conn->socket, (const char *)buf, (int)nwrite, 0,
                   (struct sockaddr *)&conn->remote_addr, conn->remote_addrlen);
        }
    }
}

static void quic_connection_destroy(quic_connection_t *conn) {
    if (!conn) {
        return;
    }

    /* Destroy all streams */
    quic_stream_t *stream = conn->streams;
    while (stream) {
        quic_stream_t *next = stream->next;
#if QUIC_USE_STREAM_INDEX
        /* Phase 3: Clear index entry */
        int idx = quic_stream_index(stream->stream_id);
        if (idx >= 0) {
            conn->stream_index[idx] = NULL;
        }
#endif
        quic_stream_destroy(stream);
        stream = next;
    }

    /* Cleanup HTTP/3 */
    if (conn->http3_conn) {
        nghttp3_conn_del(conn->http3_conn);
    }

    /* Cleanup QUIC connection */
    if (conn->conn) {
        ngtcp2_conn_del(conn->conn);
    }

    /* Cleanup SSL */
    if (conn->crypto_ctx) {
        ngtcp2_crypto_ossl_ctx_del(conn->crypto_ctx);
        conn->crypto_ctx = NULL;
    }
    if (conn->ssl) {
        SSL_set_app_data(conn->ssl, NULL);
        SSL_free(conn->ssl);
    }

    /* Free session ticket */
    free(conn->session_ticket);

    conn->magic = 0;
    free(conn);
}

quic_conn_state_t quic_connection_get_state(quic_connection_t *conn) {
    return conn ? conn->state : QUIC_CONN_STATE_CLOSED;
}

const char* quic_connection_get_remote_addr(quic_connection_t *conn,
                                            char *buf, size_t buf_len) {
    if (!conn || !buf || buf_len == 0) {
        return NULL;
    }

    struct sockaddr_in *addr4;
    struct sockaddr_in6 *addr6;

    switch (conn->remote_addr.ss_family) {
        case AF_INET:
            addr4 = (struct sockaddr_in *)&conn->remote_addr;
            inet_ntop(AF_INET, &addr4->sin_addr, buf, (socklen_t)buf_len);
            break;
        case AF_INET6:
            addr6 = (struct sockaddr_in6 *)&conn->remote_addr;
            inet_ntop(AF_INET6, &addr6->sin6_addr, buf, (socklen_t)buf_len);
            break;
        default:
            return NULL;
    }

    return buf;
}

quic_connection_t* quic_server_find_connection(quic_server_t *server,
                                                const ngtcp2_cid *dcid) {
    if (!server || !dcid) {
        return NULL;
    }

#if QUIC_USE_CONN_HASH
    /* O(1) hash table lookup (Phase 2) */
    quic_connection_t *found = quic_conn_hash_find(&server->conn_hash, dcid);
    if (found && quic_connection_check(found, "find_connection") != 0) {
        return NULL;  /* Invalid connection */
    }
    return found;
#else
    /* O(n) linked list fallback */
    platform_mutex_lock(&server->connections_mutex);
    quic_connection_t *conn = server->connections;
    quic_connection_t *found = NULL;
    while (conn) {
        if (quic_connection_check(conn, "find_connection") == 0 &&
            ngtcp2_cid_eq(&conn->scid, dcid)) {
            found = conn;
            break;
        }
        conn = conn->next;
    }
    platform_mutex_unlock(&server->connections_mutex);

    return found;
#endif
}

/* Find connection for short header packets by matching DCID bytes */
static quic_connection_t* quic_server_find_connection_short(quic_server_t *server,
                                                            const uint8_t *buf,
                                                            size_t buflen) {
    if (!server || !buf || buflen < 2) {
        return NULL;
    }

#if QUIC_USE_CONN_HASH
    /* O(1) hash table lookup (Phase 2) */
    /* Extract DCID from short header packet */
    size_t dcidlen = QUIC_CID_LEN;  /* Server's fixed CID length */
    if (buflen < 1 + dcidlen) {
        return NULL;
    }

    ngtcp2_cid dcid;
    ngtcp2_cid_init(&dcid, buf + 1, dcidlen);

    quic_connection_t *found = quic_conn_hash_find(&server->conn_hash, &dcid);
    if (found && quic_connection_check(found, "find_connection_short") != 0) {
        return NULL;  /* Invalid connection */
    }
    return found;
#else
    /* O(n) linked list fallback */
    platform_mutex_lock(&server->connections_mutex);
    quic_connection_t *conn = server->connections;
    quic_connection_t *found = NULL;
    while (conn) {
        size_t dcidlen = conn->scid.datalen;
        if (dcidlen > 0 && buflen >= 1 + dcidlen &&
            memcmp(buf + 1, conn->scid.data, dcidlen) == 0) {
            if (quic_connection_check(conn, "find_connection_short") == 0) {
                found = conn;
                break;
            }
        }
        conn = conn->next;
    }
    platform_mutex_unlock(&server->connections_mutex);

    return found;
#endif
}

/* ============================================
 * HTTP/3 Response Functions
 * ============================================ */


/* Helper: Read next chunk into an EMPTY buffer, making it PENDING
 * Returns bytes read, 0 on EOF/error */
static size_t read_next_chunk_into_buffer(quic_stream_t *stream, chunk_buffer_t *buf) {
    if (!stream || !buf || !stream->file_handle) {
        return 0;
    }
    if (buf->state != CHUNK_BUF_EMPTY) {
        return 0;  /* Buffer must be empty */
    }

    /* Calculate how much to read */
    int64_t remaining_file = stream->file_length - stream->file_read;
    size_t to_read = QUIC_FILE_CHUNK_SIZE;
    if ((int64_t)to_read > remaining_file) {
        to_read = (size_t)remaining_file;
    }

    if (to_read == 0) {
        return 0;
    }

    /* Read from file */
    int64_t base = stream->file_read;  /* logical stream offset for this buffer */
    size_t bytes_read = fread(buf->data, 1, to_read, stream->file_handle);
    if (bytes_read == 0) {
        return 0;
    }

    buf->data_len = bytes_read;
    buf->offset = 0;
    buf->bytes_transmitted = 0;  /* 핵심: 새 청크 로드 시 전송량 초기화 */
    buf->base_offset = base;     /* 이 버퍼의 스트림 시작 오프셋 */
    buf->state = CHUNK_BUF_PENDING;
    stream->file_read += bytes_read;

    return bytes_read;
}

/* Helper: Provide a buffer (PENDING or SENDING with remaining data) to nghttp3 */
static int quic_provide_buffer(quic_stream_t *stream, int buf_idx,
                               nghttp3_vec *vec, uint32_t *pflags) {
    if (!stream || buf_idx < 0 || buf_idx >= QUIC_FILE_BUFFER_COUNT) {
        return 0;
    }

    chunk_buffer_t *buf = &stream->buffers[buf_idx];

    if (buf->state == CHUNK_BUF_PENDING) {
        buf->state = CHUNK_BUF_SENDING;
        stream->active_buf = buf_idx;
    }

    if (buf->state != CHUNK_BUF_SENDING || buf->offset >= buf->data_len) {
        return 0;
    }

    /* Ensure in-order: only provide the buffer that matches current file_provided */
    if (buf->base_offset != stream->file_provided) {
        return 0;
    }

    size_t to_provide = buf->data_len - buf->offset;
    vec[0].base = buf->data + buf->offset;
    vec[0].len = to_provide;

    stream->file_provided += (int64_t)to_provide;
    buf->offset = buf->data_len;

    log_debug("[FILE_READ] stream=%lld BUF[%d]:PROVIDE len=%zu file_provided=%lld/%lld",
            (long long)stream->stream_id, buf_idx, to_provide,
            (long long)stream->file_provided, (long long)stream->file_length);

    if (pflags && !stream->eof_flag_set &&
        stream->file_provided >= stream->file_length) {
        *pflags |= NGHTTP3_DATA_FLAG_EOF;
        stream->eof_flag_set = true;
    }

    return 1;
}

/* File stream data reader - Double Buffering Implementation
 *
 * 핵심 불변식: SENDING 상태 버퍼는 절대 덮어쓰지 않음
 * nghttp3는 버퍼 포인터만 참조하므로 데이터가 전송되는 동안 버퍼 보호 필수
 *
 * 상태 전이:
 *   EMPTY → [fread] → PENDING → [return vec] → SENDING → [write loop] → EMPTY
 */
static nghttp3_ssize quic_file_stream_read_data(quic_stream_t *stream,
                                                 nghttp3_vec *vec,
                                                 size_t veccnt,
                                                 uint32_t *pflags) {
    (void)veccnt;

    /* 1. 남은 전송량 확인 (실제 제공 기준) */
    if (stream->file_provided >= stream->file_length) {
        if (pflags && !stream->eof_flag_set) {
            *pflags |= NGHTTP3_DATA_FLAG_EOF;
            stream->eof_flag_set = true;
        }
        return 0;
    }

    /* 2. 현재 제공 가능한 버퍼 선택 (in-order: base_offset == file_provided) */
    for (int i = 0; i < QUIC_FILE_BUFFER_COUNT; i++) {
        if (quic_provide_buffer(stream, i, vec, pflags)) {
            stream->active_buf = i;
            /* Prefetch into any empty buffers to keep pipeline full */
            for (int j = 0; j < QUIC_FILE_BUFFER_COUNT; j++) {
                chunk_buffer_t *pref = &stream->buffers[j];
                if (pref->state == CHUNK_BUF_EMPTY && stream->file_read < stream->file_length) {
                    size_t prefetched = read_next_chunk_into_buffer(stream, pref);
                    if (prefetched > 0) {
                        log_debug("[FILE_READ] stream=%lld BUF[%d]:PREFETCH len=%zu",
                                (long long)stream->stream_id, j, prefetched);
                    }
                }
            }
            return 1;
        }
    }

    /* 3. EMPTY 버퍼에 새 청크를 읽어 즉시 제공 (아직 읽을 데이터가 남은 경우) */
    for (int i = 0; i < QUIC_FILE_BUFFER_COUNT; i++) {
        chunk_buffer_t *buf = &stream->buffers[i];
        if (buf->state == CHUNK_BUF_EMPTY && stream->file_read < stream->file_length) {
            size_t bytes_read = read_next_chunk_into_buffer(stream, buf);
            if (bytes_read > 0) {
                buf->state = CHUNK_BUF_SENDING;
                stream->active_buf = i;
                if (quic_provide_buffer(stream, i, vec, pflags)) {
                    /* Prefetch 나머지 빈 버퍼 */
                    for (int j = 0; j < QUIC_FILE_BUFFER_COUNT; j++) {
                        chunk_buffer_t *pref = &stream->buffers[j];
                        if (pref->state == CHUNK_BUF_EMPTY && stream->file_read < stream->file_length) {
                            size_t prefetched = read_next_chunk_into_buffer(stream, pref);
                            if (prefetched > 0) {
                                log_debug("[FILE_READ] stream=%lld BUF[%d]:PREFETCH len=%zu",
                                        (long long)stream->stream_id, j, prefetched);
                            }
                        }
                    }
                    return 1;
                }
            }
        }
    }

    /* 5. 더 제공할 데이터 없음(전송/ACK 대기) */
    log_debug("[FILE_READ] stream=%lld BLOCKED (provided %lld/%lld)",
            (long long)stream->stream_id,
            (long long)stream->file_provided, (long long)stream->file_length);
    return NGHTTP3_ERR_WOULDBLOCK;
}

/* Data reader for HTTP/3 responses - pulls from stream send buffer or file */
static nghttp3_ssize quic_read_data_callback(nghttp3_conn *h3conn, int64_t stream_id,
                                             nghttp3_vec *vec, size_t veccnt,
                                             uint32_t *pflags, void *conn_user_data,
                                             void *stream_user_data) {
    (void)h3conn;
    (void)stream_id;
    (void)conn_user_data;
    if (!stream_user_data || veccnt == 0) {
        return NGHTTP3_ERR_CALLBACK_FAILURE;
    }

    quic_stream_t *stream = (quic_stream_t *)stream_user_data;

    /* File streaming mode - read from file handle */
    if (stream->is_file_stream && stream->file_handle) {
        return quic_file_stream_read_data(stream, vec, veccnt, pflags);
    }

    /* Buffer mode - read from send buffer (for JSON responses etc.) */
    size_t available = (stream->send_buf_len > stream->send_offset)
                       ? (stream->send_buf_len - stream->send_offset)
                       : 0;

    if (available == 0) {
        /* No data right now - signal EOF if stream already closed locally */
        if (pflags && (stream->state == QUIC_STREAM_STATE_HALF_CLOSED_LOCAL ||
                       stream->state == QUIC_STREAM_STATE_CLOSED)) {
            *pflags |= NGHTTP3_DATA_FLAG_EOF;
            return 0;
        }
        return NGHTTP3_ERR_WOULDBLOCK;
    }

    /* Provide one contiguous chunk */
    vec[0].base = stream->send_buf + stream->send_offset;
    vec[0].len = available;

    if (pflags &&
        stream->send_offset + available >= stream->send_buf_len &&
        (stream->state == QUIC_STREAM_STATE_HALF_CLOSED_LOCAL ||
         stream->state == QUIC_STREAM_STATE_CLOSED)) {
        *pflags |= NGHTTP3_DATA_FLAG_EOF;
    }

    return (nghttp3_ssize)1;
}

static const nghttp3_data_reader g_quic_data_reader = {
    .read_data = quic_read_data_callback,
};

int quic_http3_send_headers(quic_stream_t *stream, int status,
                            const char *headers[][2]) {
    if (!stream || !stream->conn->http3_conn) {
        return -1;
    }

    /* Avoid duplicate submission */
    if (stream->response_submitted) {
        return 0;
    }

    /* Count headers */
    size_t num_headers = 0;
    if (headers) {
        while (headers[num_headers][0] != NULL) {
            num_headers++;
        }
    }

    /* Build nghttp3 headers */
    nghttp3_nv *nva = calloc(num_headers + 1, sizeof(nghttp3_nv));
    if (!nva) {
        return -1;
    }

    /* :status pseudo-header - use stream's persistent buffer to avoid use-after-free
     * nghttp3 stores pointer, doesn't copy - must outlive nghttp3 usage */
    snprintf(stream->status_str, sizeof(stream->status_str), "%d", status);
    nva[0].name = (uint8_t *)":status";
    nva[0].namelen = 7;
    nva[0].value = (uint8_t *)stream->status_str;
    nva[0].valuelen = strlen(stream->status_str);

    /* Copy additional headers */
    for (size_t i = 0; i < num_headers; i++) {
        nva[i + 1].name = (uint8_t *)headers[i][0];
        nva[i + 1].namelen = strlen(headers[i][0]);
        nva[i + 1].value = (uint8_t *)headers[i][1];
        nva[i + 1].valuelen = strlen(headers[i][1]);
    }

    int rv = nghttp3_conn_submit_response(stream->conn->http3_conn,
                                          stream->stream_id,
                                          nva, num_headers + 1,
                                          &g_quic_data_reader);
    free(nva);

    if (rv < 0) {
        return -1;
    }

    stream->response_submitted = true;
    /* Ensure nghttp3 knows this stream has data/FIN to send */
    nghttp3_conn_resume_stream(stream->conn->http3_conn, stream->stream_id);

    return 0;
}

ssize_t quic_http3_send_body(quic_stream_t *stream, const uint8_t *body,
                             size_t body_len, bool fin) {
    if (!stream || !stream->conn || !stream->conn->http3_conn) {
        return -1;
    }

    /* Reuse buffer if previous data fully consumed */
    if (stream->send_offset >= stream->send_buf_len) {
        stream->send_buf_len = 0;
        stream->send_offset = 0;
    }

    ssize_t written = quic_stream_send(stream, body, body_len, fin);
    if (written < 0) {
        return written;
    }

    /* Inform nghttp3 that data is available */
    nghttp3_conn_resume_stream(stream->conn->http3_conn, stream->stream_id);
    return written;
}

int quic_http3_send_response(quic_stream_t *stream, int status,
                             const char *content_type,
                             const uint8_t *body, size_t body_len) {
    char content_length_str[32];
    snprintf(content_length_str, sizeof(content_length_str), "%zu", body_len);

    /* CORS origin from config - Phase 9.1: 폴백 제거 */
    const char *origin = g_config.cors_origin;

    const char *headers[][2] = {
        {"content-type", content_type},
        {"content-length", content_length_str},
        {"access-control-allow-origin", origin},
        {"access-control-allow-credentials", "true"},
        {"access-control-expose-headers", "Content-Length, Content-Range, Accept-Ranges"},
        {"vary", "Origin"},
        {NULL, NULL}
    };

    if (quic_http3_send_headers(stream, status, headers) < 0) {
        return -1;
    }

    if (quic_http3_send_body(stream, body, body_len, true) < 0) {
        return -1;
    }

    return 0;
}

int quic_http3_send_error(quic_stream_t *stream, int status,
                          const char *message) {
    char body[256];
    int body_len = snprintf(body, sizeof(body),
                            "{\"error\":\"%s\",\"status\":%d}",
                            message, status);

    return quic_http3_send_response(stream, status, "application/json",
                                    (uint8_t *)body, body_len);
}

/* ============================================
 * Server Lifecycle
 * ============================================ */

quic_server_t* quic_server_create(const quic_server_config_t *config) {
    quic_server_t *server = calloc(1, sizeof(quic_server_t));
    if (!server) {
        return NULL;
    }

    /* Copy configuration */
    memcpy(&server->config, config, sizeof(quic_server_config_t));

    /* Create SSL context */
    server->ssl_ctx = create_ssl_context(config->cert_path, config->key_path);
    if (!server->ssl_ctx) {
        free(server);
        return NULL;
    }

    /* Create UDP socket */
    server->socket = socket(AF_INET6, SOCK_DGRAM, 0);
    if (server->socket == INVALID_SOCKET_VALUE) {
        SSL_CTX_free(server->ssl_ctx);
        free(server);
        return NULL;
    }

    /* Allow IPv4 connections on IPv6 socket */
    int off = 0;
    setsockopt(server->socket, IPPROTO_IPV6, IPV6_V6ONLY,
               (const char *)&off, sizeof(off));

    /* Set socket options */
    int on = 1;
    setsockopt(server->socket, SOL_SOCKET, SO_REUSEADDR,
               (const char *)&on, sizeof(on));

    /* Set receive buffer size */
    int rcvbuf = 2 * 1024 * 1024;  /* 2MB */
    setsockopt(server->socket, SOL_SOCKET, SO_RCVBUF,
               (const char *)&rcvbuf, sizeof(rcvbuf));

    /* Bind socket */
    struct sockaddr_in6 addr = {0};
    addr.sin6_family = AF_INET6;
    addr.sin6_port = htons((uint16_t)config->port);
    addr.sin6_addr = in6addr_any;

    if (bind(server->socket, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        log_error("[QUIC] Failed to bind UDP socket to port %d",
                config->port);
        platform_socket_close(server->socket);
        SSL_CTX_free(server->ssl_ctx);
        free(server);
        return NULL;
    }

    /* Store local address */
    server->local_addrlen = sizeof(server->local_addr);
    getsockname(server->socket, (struct sockaddr *)&server->local_addr,
                &server->local_addrlen);

    /* Initialize connections mutex for thread-safe access */
    if (platform_mutex_init(&server->connections_mutex) != 0) {
        log_error("[QUIC] Failed to initialize connections mutex");
        platform_socket_close(server->socket);
        SSL_CTX_free(server->ssl_ctx);
        free(server);
        return NULL;
    }

#if QUIC_USE_CONN_HASH
    /* Initialize O(1) connection lookup hash table (Phase 2) */
    if (quic_conn_hash_init(&server->conn_hash) != 0) {
        log_error("[QUIC] Failed to initialize connection hash table");
        platform_mutex_destroy(&server->connections_mutex);
        platform_socket_close(server->socket);
        SSL_CTX_free(server->ssl_ctx);
        free(server);
        return NULL;
    }
#endif

    log_info("[QUIC] Server created on port %d", config->port);
    return server;
}

int quic_server_start(quic_server_t *server) {
    if (!server) {
        return -1;
    }

    server->running = true;
    log_info("[QUIC] Server started");
    return 0;
}

void quic_server_stop(quic_server_t *server) {
    if (!server) {
        return;
    }

    server->running = false;

    /* Close all connections (with mutex protection) */
    platform_mutex_lock(&server->connections_mutex);
    quic_connection_t *conn = server->connections;
    while (conn) {
        quic_connection_t *next = conn->next;
        quic_connection_close(conn, 0);
        conn = next;
    }
    platform_mutex_unlock(&server->connections_mutex);

    log_info("[QUIC] Server stopped");
}

void quic_server_destroy(quic_server_t *server) {
    if (!server) {
        return;
    }

    /* Stop server if running */
    if (server->running) {
        quic_server_stop(server);
    }

    /* Destroy all connections (with mutex protection) */
    platform_mutex_lock(&server->connections_mutex);
    quic_connection_t *conn = server->connections;
    while (conn) {
        quic_connection_t *next = conn->next;
        quic_connection_destroy(conn);
        conn = next;
    }
    server->connections = NULL;
    server->connection_count = 0;
    platform_mutex_unlock(&server->connections_mutex);

#if QUIC_USE_CONN_HASH
    /* Destroy connection hash table (Phase 2) */
    quic_conn_hash_destroy(&server->conn_hash);
#endif

    /* Close socket */
    if (server->socket != INVALID_SOCKET_VALUE) {
        platform_socket_close(server->socket);
    }

    /* Free SSL context */
    if (server->ssl_ctx) {
        SSL_CTX_free(server->ssl_ctx);
    }

    /* Destroy connections mutex */
    platform_mutex_destroy(&server->connections_mutex);

    free(server);
    log_info("[QUIC] Server destroyed");
}

void quic_server_set_request_handler(quic_server_t *server,
                                      quic_request_handler_t handler) {
    if (server) {
        server->request_handler = handler;
    }
}

int quic_server_process_events(quic_server_t *server, int timeout_ms) {
    if (!server || !server->running) {
        return -1;
    }

    uint8_t buf[65536];
    struct sockaddr_storage remote_addr;
    socklen_t remote_addrlen = sizeof(remote_addr);

    /* Set up timeout for select */
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(server->socket, &readfds);

    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;

    int nfds = select((int)server->socket + 1, &readfds, NULL, NULL, &tv);
    if (nfds < 0) {
        perror("[QUIC] select error");
        return -1;
    }

    if (nfds > 0) {
        /* select returned log disabled (too verbose) */
    }

    if (nfds == 0) {
        /* Timeout - process connection timeouts and cleanup */
        ngtcp2_tstamp now = quic_timestamp();

        /* Timeout duration for idle connections (30 seconds) */
        #define QUIC_IDLE_TIMEOUT_NS (30ULL * NGTCP2_SECONDS)

        platform_mutex_lock(&server->connections_mutex);
        quic_connection_t *conn = server->connections;
        while (conn) {
            quic_connection_t *next = conn->next;

            /* Check for expired/idle connections and clean them up */
            bool should_remove = false;

            if (conn->state == QUIC_CONN_STATE_CLOSED ||
                conn->state == QUIC_CONN_STATE_CLOSING) {
                /* Already closed, remove from list */
                should_remove = true;
                log_info("[QUIC] Cleaning up closed connection");
            } else if (now - conn->last_activity > QUIC_IDLE_TIMEOUT_NS) {
                /* Connection idle timeout */
                log_info("[QUIC] Connection idle timeout, closing");
                quic_connection_close(conn, 0);
                should_remove = true;
            } else if (conn->conn) {
                /* Handle ngtcp2 expiry */
                ngtcp2_tstamp expiry = ngtcp2_conn_get_expiry(conn->conn);
                if (expiry != UINT64_MAX && expiry <= now) {
                    int rv = ngtcp2_conn_handle_expiry(conn->conn, now);
                    if (rv != 0) {
                        log_error("[QUIC] Handle expiry failed: %s",
                                ngtcp2_strerror(rv));
                        quic_connection_close(conn, 0);
                        should_remove = true;
                    }
                }

                /* Cleanup idle file streams (30 second timeout) */
                int cleaned = quic_cleanup_idle_streams(conn, 30);
                if (cleaned > 0) {
                    /* DEBUG: 스트림 정리 빈번함 */
                    log_debug("[QUIC] Cleaned up %d idle file stream(s) on connection", cleaned);
                }

                /* Phase 6.3: Remove zombie streams (CLOSED for > 60 seconds) */
                int cleaned_zombies = quic_connection_cleanup_streams(conn);
                if (cleaned_zombies > 0) {
                    /* DEBUG: zombie 스트림 정리 빈번함 */
                    log_debug("[QUIC] Removed %d zombie stream(s) from connection", cleaned_zombies);
                }

#if QUIC_USE_SESSION_TTL
                /* Phase 4: Clear expired session tickets (TTL = 24 hours) */
                if (conn->session_ticket != NULL && !quic_crypto_is_ticket_valid(conn)) {
                    log_debug("[QUIC] Session ticket expired for connection, clearing");
                    quic_crypto_clear_expired_ticket(conn);
                }
#endif
            }

            if (should_remove) {
#if QUIC_USE_CONN_HASH
                /* Remove from O(1) lookup hash table (Phase 2) */
                quic_conn_hash_remove(&server->conn_hash, &conn->scid);
#endif

                /* Remove connection from list */
                if (conn->prev) {
                    conn->prev->next = conn->next;
                } else {
                    server->connections = conn->next;
                }
                if (conn->next) {
                    conn->next->prev = conn->prev;
                }
                server->connection_count--;
                quic_connection_destroy(conn);
            }

            conn = next;
        }
        platform_mutex_unlock(&server->connections_mutex);
        return 0;
    }

    /* Receive packet */
    remote_addrlen = sizeof(remote_addr);
    ssize_t nread = recvfrom(server->socket, (char *)buf, sizeof(buf), 0,
                             (struct sockaddr *)&remote_addr, &remote_addrlen);
    if (nread < 0) {
        return -1;
    }

    server->bytes_received += (uint64_t)nread;
    /* Packet receive log disabled (too verbose) */

    bool is_initial = false;
    bool hd_parsed = false;
    ngtcp2_pkt_hd hd;
    memset(&hd, 0, sizeof(hd));
    quic_connection_t *conn = NULL;

    bool is_long_header = (buf[0] & 0x80) != 0;

    if (is_long_header) {
        int rv = ngtcp2_pkt_decode_hd_long(&hd, buf, (size_t)nread);
        if (rv < 0) {
            log_error("[QUIC] Failed to decode long header: %s",
                    ngtcp2_strerror(rv));
            return 0;
        }
        hd_parsed = true;
        is_initial = (hd.type == NGTCP2_PKT_INITIAL);
        conn = quic_server_find_connection(server, &hd.dcid);
    } else {
        conn = quic_server_find_connection_short(server, buf, (size_t)nread);
    }

    ngtcp2_cid odcid = {0};
    bool has_odcid = false;

    /* Create new connection only on Initial packets */
    if (conn && quic_connection_check(conn, "process_events lookup") != 0) {
        return 0;
    }

    if (!conn) {
        if (!hd_parsed || !is_initial) {
            return 0;  /* Ignore non-initial packet for unknown connection */
        }

        /* Stateless Retry: 토큰 없으면 Retry 패킷 전송 후 리턴 */
        if (hd.tokenlen == 0) {
            log_info("[QUIC] No token in Initial, sending Retry packet");
            quic_send_retry(server, &hd,
                            (const struct sockaddr *)&remote_addr,
                            remote_addrlen);
            return 0;  /* connection 생성 안 함 */
        }

        /* 토큰 있음 → 검증 */
#if QUIC_USE_FILE_SECRET
        int vret = ngtcp2_crypto_verify_retry_token(
            &odcid, hd.token, hd.tokenlen,
            g_retry_secret_data.secret, sizeof(g_retry_secret_data.secret), hd.version,
            (const ngtcp2_sockaddr *)&remote_addr, remote_addrlen,
            &hd.dcid, 10 * NGTCP2_SECONDS, quic_timestamp());
#else
        int vret = ngtcp2_crypto_verify_retry_token(
            &odcid, hd.token, hd.tokenlen,
            g_retry_secret, sizeof(g_retry_secret), hd.version,
            (const ngtcp2_sockaddr *)&remote_addr, remote_addrlen,
            &hd.dcid, 10 * NGTCP2_SECONDS, quic_timestamp());
#endif
        if (vret != 0) {
            log_error("[QUIC] Retry token validation failed");
            return 0;
        }
        log_info("[QUIC] Retry token validated (len=%zu)", (size_t)hd.tokenlen);
        has_odcid = true;

        /* 토큰 검증 성공 → connection 생성 */
        ngtcp2_cid scid;
        /* After Retry, use hd.dcid (which is retry_scid) as server SCID */
        ngtcp2_cid_init(&scid, hd.dcid.data, hd.dcid.datalen);

        conn = quic_connection_create(server,
                                      (struct sockaddr *)&remote_addr,
                                      remote_addrlen,
                                      &hd.scid, &scid, &hd,  /* hd.scid = 클라이언트 SCID */
                                      has_odcid ? &odcid : &hd.dcid);
        if (!conn) {
            return -1;
        }

        /* Add to connection list (with mutex protection) */
        platform_mutex_lock(&server->connections_mutex);
        conn->next = server->connections;
        if (server->connections) {
            server->connections->prev = conn;
        }
        server->connections = conn;
        server->connection_count++;
        server->total_connections++;

#if QUIC_USE_CONN_HASH
        /* Add to O(1) lookup hash table (Phase 2) */
        quic_conn_hash_insert(&server->conn_hash, &conn->scid, conn);
#endif

        platform_mutex_unlock(&server->connections_mutex);

        log_info("[QUIC] New connection from %s",
               quic_connection_get_remote_addr(conn, (char[64]){0}, 64));
    }

    /* Update activity timestamp */
    conn->last_activity = quic_timestamp();

    /* Set up ngtcp2 packet info */
    ngtcp2_pkt_info pi;
    memset(&pi, 0, sizeof(pi));

    /* Set up path info */
    ngtcp2_path path;
    path.local.addr = (struct sockaddr *)&conn->local_addr;
    path.local.addrlen = conn->local_addrlen;
    path.remote.addr = (struct sockaddr *)&remote_addr;
    path.remote.addrlen = remote_addrlen;

    /* App data / TLS handle debug logs disabled (handshake OK) */

    /* Feed packet to ngtcp2 */
    int rv = ngtcp2_conn_read_pkt(conn->conn, &path, &pi, buf, (size_t)nread,
                                  quic_timestamp());
    if (rv != 0) {
        log_error("[QUIC] ngtcp2_conn_read_pkt error: %d (%s)",
                rv, ngtcp2_strerror(rv));

        if (rv == NGTCP2_ERR_DRAINING || rv == NGTCP2_ERR_CLOSING) {
            /* CONNECTION_CLOSE 에러 코드 캡처 및 로깅 */
            const ngtcp2_ccerr *ccerr = ngtcp2_conn_get_ccerr(conn->conn);
            if (ccerr) {
                const char *error_type = "UNKNOWN";
                switch (ccerr->type) {
                    case NGTCP2_CCERR_TYPE_TRANSPORT:
                        error_type = "TRANSPORT";
                        break;
                    case NGTCP2_CCERR_TYPE_APPLICATION:
                        error_type = "APPLICATION";
                        break;
                    case NGTCP2_CCERR_TYPE_VERSION_NEGOTIATION:
                        error_type = "VERSION_NEGOTIATION";
                        break;
                    case NGTCP2_CCERR_TYPE_IDLE_CLOSE:
                        error_type = "IDLE_CLOSE";
                        break;
                }

                log_error("[QUIC] CONNECTION_CLOSE received: Type=%s, Error=0x%llx (%llu)",
                        error_type,
                        (unsigned long long)ccerr->error_code,
                        (unsigned long long)ccerr->error_code);

                if (ccerr->type == NGTCP2_CCERR_TYPE_TRANSPORT) {
                    log_error("[QUIC] Transport error: %s",
                            ngtcp2_strerror((int)ccerr->error_code));
                }

                if (ccerr->reasonlen > 0 && ccerr->reason) {
                    log_error("[QUIC] Reason: %.*s",
                            (int)ccerr->reasonlen, (const char *)ccerr->reason);
                }

                if (ccerr->frame_type != 0) {
                    log_error("[QUIC] Frame type: 0x%llx",
                            (unsigned long long)ccerr->frame_type);
                }
            }

            /* 연결 단위 종료 - 이 연결만 정리하고 서버는 계속 실행 */
            log_error("[QUIC] Connection entering %s state, cleaning up",
                    rv == NGTCP2_ERR_DRAINING ? "draining" : "closing");
            quic_connection_close(conn, 0);
            platform_mutex_lock(&server->connections_mutex);
            if (conn->prev) {
                conn->prev->next = conn->next;
            } else {
                server->connections = conn->next;
            }
            if (conn->next) {
                conn->next->prev = conn->prev;
            }
            server->connection_count--;
            platform_mutex_unlock(&server->connections_mutex);
            quic_connection_destroy(conn);
            return 0;  /* 서버 루프 계속 */
        } else if (rv == NGTCP2_ERR_RETRY) {
            /* 이 지점에 도달하면 안 됨 (위에서 토큰 검증 후 connection 생성) */
            log_error("[QUIC] Unexpected ERR_RETRY after token validation");
            quic_connection_close(conn, 0);
            platform_mutex_lock(&server->connections_mutex);
            if (conn->prev) {
                conn->prev->next = conn->next;
            } else {
                server->connections = conn->next;
            }
            if (conn->next) {
                conn->next->prev = conn->prev;
            }
            server->connection_count--;
            platform_mutex_unlock(&server->connections_mutex);
            quic_connection_destroy(conn);
            return 0;
        }
        /* 기타 에러는 경고만 출력하고 계속 진행 */
        log_error("[QUIC] Warning: unhandled error %d, continuing", rv);
        return 0;
    }

    /* Log handshake state for debugging */
    int hs_completed = ngtcp2_conn_get_handshake_completed(conn->conn);
    /* After read_pkt log disabled (too verbose) */

    /* Write and send any pending packets */
    uint8_t out_buf[QUIC_MAX_PKTLEN];
    ngtcp2_path_storage ps;
    ngtcp2_path_storage_zero(&ps);

    /* Maximum iterations to prevent infinite loop */
    #define QUIC_MAX_WRITE_ITERATIONS 1000
    #define QUIC_WRITE_MORE_WARNING_THRESHOLD 100
    int write_iterations = 0;

    while (write_iterations < QUIC_MAX_WRITE_ITERATIONS) {
        write_iterations++;

        int64_t stream_id = -1;
        int fin = 0;
        nghttp3_vec h3vec[4];
        nghttp3_ssize veccnt = 0;
        uint32_t write_flags = NGTCP2_WRITE_STREAM_FLAG_NONE;

        if (conn->http3_conn) {
            veccnt = nghttp3_conn_writev_stream(conn->http3_conn,
                                                &stream_id, &fin,
                                                h3vec, sizeof(h3vec)/sizeof(h3vec[0]));
            if (veccnt < 0) {
                log_error("[QUIC] nghttp3_conn_writev_stream error: %s",
                        nghttp3_strerror((int)veccnt));
                break;
            }
        }

        ngtcp2_ssize nwrite;
        ngtcp2_ssize stream_bytes = 0;
        if (stream_id >= 0 || fin) {
            ngtcp2_vec datav[4];
            size_t datacnt = (size_t)veccnt;
            for (size_t i = 0; i < datacnt; i++) {
                datav[i].base = h3vec[i].base;
                datav[i].len = h3vec[i].len;
            }
            if (fin) {
                write_flags |= NGTCP2_WRITE_STREAM_FLAG_FIN;
            }
            nwrite = ngtcp2_conn_writev_stream(
                conn->conn, &ps.path, NULL, out_buf, sizeof(out_buf),
                &stream_bytes, write_flags, stream_id,
                datacnt > 0 ? datav : NULL, datacnt, quic_timestamp());
        } else {
            nwrite = ngtcp2_conn_write_pkt(
                conn->conn, &ps.path, NULL, out_buf, sizeof(out_buf),
                quic_timestamp());
        }

        if (nwrite < 0) {
            if (nwrite == NGTCP2_ERR_WRITE_MORE) {
                /* 보통은 다음 패킷 생성 가능, 하지만 너무 많으면 탈출 */
                if (write_iterations >= 100) {
                    break;  /* congestion/flow control 대기 */
                }
                continue;
            }
            /* ★ ERR_STREAM_SHUT_WR / ERR_STREAM_NOT_FOUND 처리
             * ngtcp2에서 스트림이 닫혔지만 nghttp3는 모르는 상태
             * nghttp3에게 알려주고 다음 스트림/ACK 처리 계속
             */
            if (nwrite == NGTCP2_ERR_STREAM_SHUT_WR ||
                nwrite == NGTCP2_ERR_STREAM_NOT_FOUND) {

                /* nghttp3에게 스트림 종료 알림 */
                if (stream_id >= 0 && conn->http3_conn) {
                    nghttp3_conn_shutdown_stream_write(conn->http3_conn, stream_id);
                }

                /* 내부 상태도 업데이트 */
                quic_stream_t *s = quic_connection_find_stream(conn, stream_id);
                if (s) {
                    s->state = QUIC_STREAM_STATE_HALF_CLOSED_LOCAL;
                }

                /* 이 스트림만 건너뛰고 다른 스트림/ACK 처리 계속 */
                continue;
            }

            /* Flow control blocked - 클라이언트 ACK 대기 필요, 즉시 탈출 */
            if (nwrite == NGTCP2_ERR_STREAM_DATA_BLOCKED) {
                break;
            }

            /* 진짜 fatal 에러만 break */
            log_error("[QUIC] ngtcp2_conn_write error: %s",
                    ngtcp2_strerror((int)nwrite));
            break;
        }

        if (nwrite == 0) {
            break;  /* No more data to send */
        }

        /* Send the packet */
        ssize_t sent = sendto(conn->socket, (const char *)out_buf, (int)nwrite, 0,
                              path.remote.addr, path.remote.addrlen);
        if (sent < 0) {
            log_error("[QUIC] sendto error: %d", errno);
            break;
        }
        /* Packet send log disabled (too verbose) */
        server->bytes_sent += (uint64_t)sent;

        if (stream_id >= 0 && conn->http3_conn) {
            if (stream_bytes > 0) {
                nghttp3_conn_add_write_offset(conn->http3_conn, stream_id,
                                              (size_t)stream_bytes);
                quic_stream_t *s = quic_connection_find_stream(conn, stream_id);
                if (s) {
                    if (s->is_file_stream) {
                        /* File streaming mode - 버퍼 상태 관리
                         *
                         * stream_bytes를 현재 SENDING 상태인 버퍼에 할당.
                         * 버퍼가 완전히 전송되면 EMPTY로 전환하고 prefetch.
                         */
                        s->file_sent += (size_t)stream_bytes;

                        /* DEBUG: stream_bytes 값 확인 */
                        log_debug("[WRITE_LOOP] stream=%lld stream_bytes=%zd",
                                (long long)stream_id, (ssize_t)stream_bytes);

                        /* 남은 stream_bytes를 버퍼에 할당 */
                        /* 핵심: active_buf를 먼저 처리해야 함 (read_data가 active_buf 기준으로 반환) */
                        size_t remaining = (size_t)stream_bytes;
                        int buf_order[QUIC_FILE_BUFFER_COUNT];
                        for (int i = 0; i < QUIC_FILE_BUFFER_COUNT; i++) {
                            buf_order[i] = (s->active_buf + i) % QUIC_FILE_BUFFER_COUNT;
                        }
                        for (int i = 0; i < QUIC_FILE_BUFFER_COUNT && remaining > 0; i++) {
                            int buf_idx = buf_order[i];
                            chunk_buffer_t *buf = &s->buffers[buf_idx];
                            if (buf->state == CHUNK_BUF_SENDING) {
                                size_t can_consume = buf->data_len - buf->bytes_transmitted;
                                size_t consumed = (remaining < can_consume) ? remaining : can_consume;
                                buf->bytes_transmitted += consumed;
                                remaining -= consumed;

                                log_debug("[WRITE_LOOP] BUF[%d] consumed=%zu transmitted=%zu/%zu",
                                        buf_idx, consumed, buf->bytes_transmitted, buf->data_len);

                                if (buf->bytes_transmitted >= buf->data_len) {
                                    log_debug("[WRITE_LOOP] BUF[%d] COMPLETE (awaiting ACK)", buf_idx);
                                }
                            }
                        }
                    } else {
                        /* Buffer mode - update send offset */
                        s->send_offset += (size_t)stream_bytes;
                        if (s->send_offset >= s->send_buf_len) {
                            /* All buffered data consumed; allow reuse */
                            s->send_offset = 0;
                            s->send_buf_len = 0;
                        }
                    }
                }
            } else if (fin) {
                nghttp3_conn_add_write_offset(conn->http3_conn, stream_id, 0);
            }
        }
    }

    /* Log if we hit the iteration limit */
    if (write_iterations >= QUIC_MAX_WRITE_ITERATIONS) {
        log_error("[QUIC] Error: Write loop hit max iterations (%d)",
                QUIC_MAX_WRITE_ITERATIONS);
    }

    return 1;
}

#endif /* ENABLE_QUIC */
