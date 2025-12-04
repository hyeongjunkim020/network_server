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

/* Remove closed zombie streams from connection
 * Phase 6.3: Streams must be CLOSED for at least 60 seconds (grace period)
 * to ensure nghttp3 has fully released references
 * Returns: number of streams removed
 */
int quic_connection_cleanup_streams(quic_connection_t *conn) {
    if (!conn) {
        return 0;
    }

    int cleaned = 0;
    time_t now = time(NULL);
    quic_stream_t **pp = &conn->streams;

    while (*pp) {
        quic_stream_t *stream = *pp;
        /* Only remove streams that have been CLOSED for > 60 seconds (grace period) */
        if (stream->state == QUIC_STREAM_STATE_CLOSED &&
            stream->closed_at > 0 &&
            (now - stream->closed_at) > 60) {
            *pp = stream->next;  /* Unlink from list */

            /* Free receive/send buffers */
            free(stream->recv_buf);
            free(stream->send_buf);

            /* Free file streaming buffers if allocated */
            for (int i = 0; i < QUIC_FILE_BUFFER_COUNT; i++) {
                if (stream->buffers[i].data) {
                    free(stream->buffers[i].data);
                    stream->buffers[i].data = NULL;
                }
            }

            free(stream);
            cleaned++;
        } else {
            pp = &stream->next;
        }
    }

    return cleaned;
}

#endif /* ENABLE_QUIC */
