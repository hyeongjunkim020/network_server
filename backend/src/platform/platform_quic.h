/*
 * QUIC Platform Abstraction Layer
 * Cross-platform QUIC/HTTP3 support using ngtcp2 and nghttp3
 */

#ifndef PLATFORM_QUIC_H
#define PLATFORM_QUIC_H

#ifdef ENABLE_QUIC

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <time.h>

#include <ngtcp2/ngtcp2.h>
#include <ngtcp2/ngtcp2_crypto.h>
#include <ngtcp2/ngtcp2_crypto_quictls.h>
#include <nghttp3/nghttp3.h>
#include <openssl/ssl.h>
#include <openssl/err.h>

#include "platform_network.h"
#include "platform_thread.h"
#include "../config.h"
#include "../quic/quic_hashtable.h"

/* Magic value for validating quic_connection_t pointers */
#define QUIC_CONN_MAGIC 0x51435543u  /* 'QUCQ' */

/* Connection ID maximum length */
#define QUIC_CID_LEN 18
#define QUIC_MAX_DCID_LEN NGTCP2_MAX_CIDLEN
#define QUIC_MAX_SCID_LEN NGTCP2_MAX_CIDLEN

/* Buffer sizes */
#define QUIC_MAX_PKTLEN 1350
#define QUIC_STREAM_BUFFER_SIZE 65536
#define QUIC_FILE_BUFFER_COUNT 4   /* Moderate buffering to keep pipeline full */

/* Stream index configuration - for O(1) lookup (Phase 3) */
#define QUIC_MAX_STREAMS_PER_CONN 256
#define QUIC_USE_STREAM_INDEX 1  /* Rollback flag: set to 0 to revert to linked list */

/* Forward declarations */
typedef struct quic_server_s quic_server_t;
typedef struct quic_connection_s quic_connection_t;
typedef struct quic_stream_s quic_stream_t;

/* Congestion control algorithm */
typedef enum {
    QUIC_CC_CUBIC = 0,
    QUIC_CC_BBR = 1
} quic_cc_algo_t;

/* Connection state */
typedef enum {
    QUIC_CONN_STATE_IDLE = 0,
    QUIC_CONN_STATE_HANDSHAKE,
    QUIC_CONN_STATE_ESTABLISHED,
    QUIC_CONN_STATE_CLOSING,
    QUIC_CONN_STATE_CLOSED
} quic_conn_state_t;

/* Stream state */
typedef enum {
    QUIC_STREAM_STATE_IDLE = 0,
    QUIC_STREAM_STATE_OPEN,
    QUIC_STREAM_STATE_HALF_CLOSED_LOCAL,
    QUIC_STREAM_STATE_HALF_CLOSED_REMOTE,
    QUIC_STREAM_STATE_CLOSED
} quic_stream_state_t;

/* Chunk buffer state for double buffering
 * - nghttp3 only references buffer pointers, doesn't copy data
 * - SENDING buffer must never be overwritten while nghttp3 holds reference
 */
typedef enum {
    CHUNK_BUF_EMPTY = 0,    /* Empty, can be filled with new data */
    CHUNK_BUF_PENDING,      /* Data ready, waiting to be sent */
    CHUNK_BUF_SENDING       /* nghttp3 holds reference - DO NOT MODIFY */
} chunk_buf_state_t;

/* Chunk buffer for file streaming double buffering */
typedef struct {
    uint8_t *data;              /* Buffer data pointer */
    size_t data_len;            /* Valid data length in buffer */
    size_t offset;              /* Current read position (for partial sends) */
    size_t bytes_transmitted;   /* Bytes actually transmitted by ngtcp2 */
    int64_t base_offset;        /* Stream offset where this buffer starts */
    chunk_buf_state_t state;    /* Buffer state */
} chunk_buffer_t;

/* Server configuration */
typedef struct {
    int port;
    const char *cert_path;
    const char *key_path;
    uint32_t idle_timeout_ms;
    uint32_t max_streams;
    bool enable_0rtt;
    quic_cc_algo_t cc_algo;
    bool enable_migration;
} quic_server_config_t;

/* Stream structure */
struct quic_stream_s {
    int64_t stream_id;
    quic_stream_state_t state;
    quic_connection_t *conn;

    /* Buffer for incoming data */
    uint8_t *recv_buf;
    size_t recv_buf_size;
    size_t recv_buf_len;

    /* Buffer for outgoing data */
    uint8_t *send_buf;
    size_t send_buf_size;
    size_t send_buf_len;
    size_t send_offset;
    bool response_submitted;

    /* File streaming fields (for async chunked transfer) */
    FILE *file_handle;           /* File handle for streaming */
    int64_t file_offset;         /* Starting offset for Range requests */
    int64_t file_length;         /* Total bytes to transfer */
    int64_t file_sent;           /* Bytes already sent */
    int64_t file_read;           /* Bytes already read from file */
    bool is_file_stream;         /* File streaming mode flag */

    /* Double buffering for file streaming
     * - Prevents data corruption when nghttp3 holds buffer reference
     * - One buffer can be SENDING while other is being filled
     */
    chunk_buffer_t buffers[QUIC_FILE_BUFFER_COUNT]; /* Multi buffers for file streaming */
    int active_buf;              /* Index of currently sending buffer (0..count-1) */

    char range_header[256];      /* Range header for 206 responses */

    /* HTTP/3 response header storage (must outlive nghttp3 usage)
     * nghttp3 stores pointers, doesn't copy data - these must persist */
    char status_str[4];              /* HTTP status code string (e.g., "206") */
    char content_length_str[32];     /* Content-Length value */
    char content_range_str[96];      /* Content-Range value */
    char csp_header_buffer[512];     /* CSP header with nonce (Phase 8.5) */

    /* EOF tracking for accurate Content-Length compliance */
    int64_t file_provided;           /* Bytes passed to ngtcp2/nghttp3 for sending */
    bool eof_flag_set;               /* EOF flag already sent to nghttp3 */

    /* ACK tracking for safe buffer management */
    int64_t acked_offset;            /* Bytes acknowledged by peer */

    /* HTTP/3 request data */
    char method[16];
    char path[2048];
    char authority[256];
    char content_type[128];
    char origin[256];  /* Origin header for CORS */

    /* User data */
    void *user_data;

    /* GREASE stream tracking (RFC 9114 - silently discard) */
    bool is_grease_stream;

    /* Idle stream timeout tracking (30 seconds default) */
    time_t last_activity;            /* Last data transfer timestamp */
    bool marked_for_cleanup;         /* Cleanup pending flag */
    time_t closed_at;                /* Timestamp when state changed to CLOSED (Phase 6.3) */

    /* Buffer order tracking for deadlock prevention (Phase 6.2) */
    int next_buffer_to_fill;         /* Next buffer index to fill (0..QUIC_FILE_BUFFER_COUNT-1) */
    int next_buffer_to_provide;      /* Next buffer index to provide to nghttp3 */

    /* Linked list for connection's streams */
    quic_stream_t *next;
};

/* Connection structure */
struct quic_connection_s {
    uint32_t magic;
    ngtcp2_conn *conn;
    nghttp3_conn *http3_conn;

    /* TLS context */
    SSL_CTX *ssl_ctx;
    SSL *ssl;
    /* Note: QuicTLS backend uses SSL* directly as native handle, no crypto_ctx needed */
    ngtcp2_crypto_conn_ref crypto_conn_ref;

    /* Connection state */
    quic_conn_state_t state;

    /* Connection IDs */
    ngtcp2_cid scid;  /* Source Connection ID */
    ngtcp2_cid dcid;  /* Destination Connection ID */
    ngtcp2_cid ocid;  /* Original Destination Connection ID */

    /* Address information */
    struct sockaddr_storage local_addr;
    socklen_t local_addrlen;
    struct sockaddr_storage remote_addr;
    socklen_t remote_addrlen;

    /* UDP socket */
    socket_t socket;

    /* Timing */
    ngtcp2_tstamp last_activity;
    ngtcp2_tstamp handshake_completed;

    /* Streams - dual structure (Phase 3) */
    quic_stream_t *streams;                              /* Linked list for iteration/cleanup */
#if QUIC_USE_STREAM_INDEX
    quic_stream_t *stream_index[QUIC_MAX_STREAMS_PER_CONN]; /* Index array for O(1) lookup */
#endif
    size_t stream_count;                                 /* Active stream count */
    int64_t next_stream_id;

    /* 0-RTT support */
    bool early_data_accepted;
    uint8_t *session_ticket;
    size_t session_ticket_len;
    time_t session_ticket_created_at;  /* Phase 4: TTL management timestamp */

    /* Connection migration */
    bool migration_enabled;
    ngtcp2_path_storage path;

    /* Server reference */
    quic_server_t *server;

    /* User data */
    void *user_data;

    /* Linked list for server's connections */
    quic_connection_t *next;
    quic_connection_t *prev;
};

/* HTTP/3 request callback */
typedef void (*quic_request_handler_t)(
    quic_connection_t *conn,
    quic_stream_t *stream,
    const char *method,
    const char *path,
    const uint8_t *body,
    size_t body_len
);

/* Server structure */
struct quic_server_s {
    /* Configuration */
    quic_server_config_t config;

    /* UDP socket */
    socket_t socket;
    struct sockaddr_storage local_addr;
    socklen_t local_addrlen;

    /* TLS context */
    SSL_CTX *ssl_ctx;

    /* O(1) connection lookup hash table (Phase 2) */
#if QUIC_USE_CONN_HASH
    quic_conn_hash_t conn_hash;
#endif

    /* Active connections - protected by connections_mutex */
    quic_connection_t *connections;           /* Linked list for iteration/cleanup */
    size_t connection_count;
    platform_mutex_t connections_mutex;  /* Mutex for thread-safe connection list access */

    /* Request handler */
    quic_request_handler_t request_handler;

    /* Running state */
    bool running;

    /* Statistics */
    uint64_t total_connections;
    uint64_t total_requests;
    uint64_t bytes_sent;
    uint64_t bytes_received;
};

/* ============================================
 * Server Lifecycle Functions
 * ============================================ */

/**
 * Create a new QUIC server
 * @param config Server configuration
 * @return New server instance or NULL on error
 */
quic_server_t* quic_server_create(const quic_server_config_t *config);

/**
 * Start the QUIC server
 * @param server Server instance
 * @return 0 on success, -1 on error
 */
int quic_server_start(quic_server_t *server);

/**
 * Stop the QUIC server
 * @param server Server instance
 */
void quic_server_stop(quic_server_t *server);

/**
 * Destroy the QUIC server and free resources
 * @param server Server instance
 */
void quic_server_destroy(quic_server_t *server);

/**
 * Process server events (receive packets, handle timeouts)
 * @param server Server instance
 * @param timeout_ms Maximum time to wait for events (0 = non-blocking)
 * @return Number of events processed, or -1 on error
 */
int quic_server_process_events(quic_server_t *server, int timeout_ms);

/**
 * Set the request handler callback
 * @param server Server instance
 * @param handler Request handler function
 */
void quic_server_set_request_handler(quic_server_t *server,
                                      quic_request_handler_t handler);

/* ============================================
 * Connection Functions
 * ============================================ */

/**
 * Get connection by Connection ID
 * @param server Server instance
 * @param dcid Destination Connection ID
 * @return Connection or NULL if not found
 */
quic_connection_t* quic_server_find_connection(quic_server_t *server,
                                                const ngtcp2_cid *dcid);

/**
 * Close a connection gracefully
 * @param conn Connection to close
 * @param error_code Application error code (0 = no error)
 */
void quic_connection_close(quic_connection_t *conn, uint64_t error_code);

/**
 * Get connection state
 * @param conn Connection
 * @return Connection state
 */
quic_conn_state_t quic_connection_get_state(quic_connection_t *conn);

/**
 * Get remote address as string
 * @param conn Connection
 * @param buf Buffer to store address string
 * @param buf_len Buffer length
 * @return Pointer to buf on success, NULL on error
 */
const char* quic_connection_get_remote_addr(quic_connection_t *conn,
                                            char *buf, size_t buf_len);

/* ============================================
 * Stream Functions
 * ============================================ */

/**
 * Create a new stream on connection
 * @param conn Connection
 * @return New stream or NULL on error
 */
quic_stream_t* quic_stream_create(quic_connection_t *conn);

/**
 * Get stream by ID
 * @param conn Connection
 * @param stream_id Stream ID
 * @return Stream or NULL if not found
 */
quic_stream_t* quic_connection_find_stream(quic_connection_t *conn,
                                           int64_t stream_id);

/**
 * Send data on stream
 * @param stream Stream
 * @param data Data to send
 * @param len Data length
 * @param fin Set to true if this is the final data
 * @return Number of bytes queued, or -1 on error
 */
ssize_t quic_stream_send(quic_stream_t *stream, const uint8_t *data,
                         size_t len, bool fin);

/**
 * Close stream
 * @param stream Stream to close
 */
void quic_stream_close(quic_stream_t *stream);

/* ============================================
 * HTTP/3 Response Functions
 * ============================================ */

/**
 * Send HTTP/3 response headers
 * @param stream Stream
 * @param status HTTP status code
 * @param headers Array of header name-value pairs (NULL-terminated)
 * @return 0 on success, -1 on error
 */
int quic_http3_send_headers(quic_stream_t *stream, int status,
                            const char *headers[][2]);

/**
 * Send HTTP/3 response body
 * @param stream Stream
 * @param body Response body
 * @param body_len Body length
 * @param fin Set to true if this is the final chunk
 * @return Number of bytes queued, or -1 on error
 */
ssize_t quic_http3_send_body(quic_stream_t *stream, const uint8_t *body,
                             size_t body_len, bool fin);

/**
 * Send complete HTTP/3 response (headers + body)
 * @param stream Stream
 * @param status HTTP status code
 * @param content_type Content-Type header value
 * @param body Response body
 * @param body_len Body length
 * @return 0 on success, -1 on error
 */
int quic_http3_send_response(quic_stream_t *stream, int status,
                             const char *content_type,
                             const uint8_t *body, size_t body_len);

/**
 * Send HTTP/3 error response
 * @param stream Stream
 * @param status HTTP error status code
 * @param message Error message
 * @return 0 on success, -1 on error
 */
int quic_http3_send_error(quic_stream_t *stream, int status,
                          const char *message);

/* ============================================
 * File Streaming Functions
 * ============================================ */

/**
 * Initialize double buffers for file streaming
 * Allocates two QUIC_FILE_CHUNK_SIZE buffers for async streaming
 * @param stream Stream to initialize buffers for
 * @return 0 on success, -1 on error (partial allocation rolled back)
 */
int quic_init_file_stream_buffers(quic_stream_t *stream);

/**
 * Cleanup double buffers for file streaming
 * Frees both buffers and resets state
 * @param stream Stream to cleanup buffers for
 */
void quic_cleanup_file_stream_buffers(quic_stream_t *stream);

/**
 * Cleanup idle file streams on a connection
 * Closes streams that haven't had activity for timeout_sec seconds
 * @param conn Connection to check
 * @param timeout_sec Idle timeout in seconds (default: 30)
 * @return Number of streams cleaned up
 */
int quic_cleanup_idle_streams(quic_connection_t *conn, int timeout_sec);

/**
 * Update stream activity timestamp
 * Should be called when data is transferred on the stream
 * @param stream Stream to update
 */
void quic_update_stream_activity(quic_stream_t *stream);

/**
 * Remove closed zombie streams from connection
 * Streams must be CLOSED for at least 60 seconds (grace period)
 * @param conn Connection to cleanup
 * @return Number of streams removed
 */
int quic_connection_cleanup_streams(quic_connection_t *conn);

/* ============================================
 * Utility Functions
 * ============================================ */

/**
 * Get current timestamp in nanoseconds
 * @return Timestamp
 */
ngtcp2_tstamp quic_timestamp(void);

/**
 * Generate random bytes
 * @param buf Buffer to fill
 * @param len Number of bytes
 * @return 0 on success, -1 on error
 */
int quic_random_bytes(uint8_t *buf, size_t len);

/**
 * Generate a random Connection ID
 * @param cid Connection ID structure to fill
 * @param len Desired length (max NGTCP2_MAX_CIDLEN)
 * @return 0 on success, -1 on error
 */
int quic_generate_cid(ngtcp2_cid *cid, size_t len);

/**
 * Get error string from ngtcp2 error code
 * @param error_code ngtcp2 error code
 * @return Error string
 */
const char* quic_strerror(int error_code);

/**
 * Initialize QUIC subsystem (call once at startup)
 * @return 0 on success, -1 on error
 */
int quic_init(void);

/**
 * Cleanup QUIC subsystem (call once at shutdown)
 */
void quic_cleanup(void);

#endif /* ENABLE_QUIC */

#endif /* PLATFORM_QUIC_H */
