/*
 * QUIC Stream Management
 * Handles bidirectional and unidirectional streams
 */

#ifdef ENABLE_QUIC

#include "../platform/platform_quic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Stream priority levels */
#define STREAM_PRIORITY_HIGH    0
#define STREAM_PRIORITY_NORMAL  16
#define STREAM_PRIORITY_LOW     32

/* Check if stream ID is client-initiated bidirectional */
static inline int is_client_bidi_stream(int64_t stream_id) {
    return (stream_id & 0x03) == 0x00;
}

/* Check if stream ID is server-initiated bidirectional */
static inline int is_server_bidi_stream(int64_t stream_id) {
    return (stream_id & 0x03) == 0x01;
}

/* Check if stream ID is client-initiated unidirectional */
static inline int is_client_uni_stream(int64_t stream_id) {
    return (stream_id & 0x03) == 0x02;
}

/* Check if stream ID is server-initiated unidirectional */
static inline int is_server_uni_stream(int64_t stream_id) {
    return (stream_id & 0x03) == 0x03;
}

/* Allocate stream receive buffer */
int quic_stream_alloc_recv_buffer(quic_stream_t *stream, size_t size) {
    if (!stream) {
        return -1;
    }

    if (stream->recv_buf && stream->recv_buf_size >= size) {
        return 0;  /* Already have sufficient buffer */
    }

    uint8_t *new_buf = realloc(stream->recv_buf, size);
    if (!new_buf) {
        return -1;
    }

    stream->recv_buf = new_buf;
    stream->recv_buf_size = size;
    return 0;
}

/* Allocate stream send buffer */
int quic_stream_alloc_send_buffer(quic_stream_t *stream, size_t size) {
    if (!stream) {
        return -1;
    }

    if (stream->send_buf && stream->send_buf_size >= size) {
        return 0;
    }

    uint8_t *new_buf = realloc(stream->send_buf, size);
    if (!new_buf) {
        return -1;
    }

    stream->send_buf = new_buf;
    stream->send_buf_size = size;
    return 0;
}

/* Append data to receive buffer */
int quic_stream_recv_data(quic_stream_t *stream, const uint8_t *data,
                          size_t len, int fin) {
    if (!stream || !data) {
        return -1;
    }

    /* Ensure buffer has space */
    size_t needed = stream->recv_buf_len + len;
    if (needed > stream->recv_buf_size) {
        size_t new_size = stream->recv_buf_size * 2;
        while (new_size < needed) {
            new_size *= 2;
        }
        if (quic_stream_alloc_recv_buffer(stream, new_size) < 0) {
            return -1;
        }
    }

    /* Copy data */
    memcpy(stream->recv_buf + stream->recv_buf_len, data, len);
    stream->recv_buf_len += len;

    if (fin) {
        stream->state = QUIC_STREAM_STATE_HALF_CLOSED_REMOTE;
    }

    return 0;
}

/* Get pending send data */
ssize_t quic_stream_get_send_data(quic_stream_t *stream, uint8_t *buf,
                                  size_t buf_len, int *fin) {
    if (!stream || !buf) {
        return -1;
    }

    size_t available = stream->send_buf_len - stream->send_offset;
    if (available == 0) {
        *fin = (stream->state == QUIC_STREAM_STATE_HALF_CLOSED_LOCAL);
        return 0;
    }

    size_t to_send = (available < buf_len) ? available : buf_len;
    memcpy(buf, stream->send_buf + stream->send_offset, to_send);

    *fin = (stream->send_offset + to_send >= stream->send_buf_len &&
            stream->state == QUIC_STREAM_STATE_HALF_CLOSED_LOCAL);

    return (ssize_t)to_send;
}

/* Acknowledge sent data */
void quic_stream_ack_data(quic_stream_t *stream, size_t len) {
    if (!stream) {
        return;
    }

    stream->send_offset += len;

    /* If all data acknowledged, compact buffer */
    if (stream->send_offset >= stream->send_buf_len) {
        stream->send_offset = 0;
        stream->send_buf_len = 0;
    }
}

/* Reset stream with error code */
int quic_stream_reset(quic_stream_t *stream, uint64_t error_code) {
    if (!stream || !stream->conn || !stream->conn->conn) {
        return -1;
    }

    int rv = ngtcp2_conn_shutdown_stream(stream->conn->conn, 0,
                                         stream->stream_id, error_code);
    if (rv < 0) {
        return -1;
    }

    stream->state = QUIC_STREAM_STATE_CLOSED;
    return 0;
}

/* Get stream statistics */
void quic_stream_get_stats(quic_stream_t *stream, size_t *bytes_recv,
                           size_t *bytes_sent) {
    if (!stream) {
        if (bytes_recv) *bytes_recv = 0;
        if (bytes_sent) *bytes_sent = 0;
        return;
    }

    if (bytes_recv) {
        *bytes_recv = stream->recv_buf_len;
    }
    if (bytes_sent) {
        *bytes_sent = stream->send_buf_len;
    }
}

/* Set stream priority */
int quic_stream_set_priority(quic_stream_t *stream, int urgency, int incremental) {
    if (!stream || !stream->conn || !stream->conn->http3_conn) {
        return -1;
    }

    nghttp3_pri pri;
    pri.urgency = (uint8_t)urgency;
    pri.inc = (uint8_t)incremental;

    int rv = nghttp3_conn_set_server_stream_priority(stream->conn->http3_conn,
                                                     stream->stream_id, &pri);
    return rv < 0 ? -1 : 0;
}

/* Check if stream is writable */
int quic_stream_is_writable(quic_stream_t *stream) {
    if (!stream) {
        return 0;
    }

    return stream->state == QUIC_STREAM_STATE_OPEN ||
           stream->state == QUIC_STREAM_STATE_HALF_CLOSED_REMOTE;
}

/* Check if stream is readable */
int quic_stream_is_readable(quic_stream_t *stream) {
    if (!stream) {
        return 0;
    }

    return stream->state == QUIC_STREAM_STATE_OPEN ||
           stream->state == QUIC_STREAM_STATE_HALF_CLOSED_LOCAL;
}

/* Find or create stream */
quic_stream_t* quic_stream_find_or_create(quic_connection_t *conn,
                                          int64_t stream_id) {
    /* Try to find existing stream */
    quic_stream_t *stream = quic_connection_find_stream(conn, stream_id);
    if (stream) {
        return stream;
    }

    /* Create new stream */
    stream = quic_stream_create(conn);
    if (!stream) {
        return NULL;
    }

    stream->stream_id = stream_id;
    stream->state = QUIC_STREAM_STATE_OPEN;

    return stream;
}

/* Iterate over all streams on a connection */
void quic_connection_foreach_stream(quic_connection_t *conn,
                                    void (*callback)(quic_stream_t *stream,
                                                     void *user_data),
                                    void *user_data) {
    if (!conn || !callback) {
        return;
    }

    quic_stream_t *stream = conn->streams;
    while (stream) {
        quic_stream_t *next = stream->next;
        callback(stream, user_data);
        stream = next;
    }
}

/* Count open streams */
size_t quic_connection_count_streams(quic_connection_t *conn) {
    if (!conn) {
        return 0;
    }

    size_t count = 0;
    quic_stream_t *stream = conn->streams;
    while (stream) {
        if (stream->state != QUIC_STREAM_STATE_CLOSED) {
            count++;
        }
        stream = stream->next;
    }

    return count;
}

/* Remove closed streams from connection */
void quic_connection_cleanup_streams(quic_connection_t *conn) {
    if (!conn) {
        return;
    }

    quic_stream_t **pp = &conn->streams;
    while (*pp) {
        quic_stream_t *stream = *pp;
        if (stream->state == QUIC_STREAM_STATE_CLOSED) {
            *pp = stream->next;
            free(stream->recv_buf);
            free(stream->send_buf);
            free(stream);
        } else {
            pp = &stream->next;
        }
    }
}

#endif /* ENABLE_QUIC */
