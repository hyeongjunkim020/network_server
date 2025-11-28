/*
 * HTTP/3 Request Handler
 * Handles HTTP/3 requests and routes to existing API handlers
 */

#ifndef HTTP3_HANDLER_H
#define HTTP3_HANDLER_H

#ifdef ENABLE_QUIC

#include "../platform/platform_quic.h"

/* Handle incoming HTTP/3 request */
void http3_handle_request(quic_connection_t *conn,
                          quic_stream_t *stream,
                          const char *method,
                          const char *path,
                          const uint8_t *body,
                          size_t body_len);

/* nghttp3 callbacks */
int http3_on_recv_header(nghttp3_conn *conn, int64_t stream_id,
                         int32_t token, nghttp3_rcbuf *name,
                         nghttp3_rcbuf *value, uint8_t flags,
                         void *user_data, void *stream_user_data);

int http3_on_end_headers(nghttp3_conn *conn, int64_t stream_id,
                         int fin, void *user_data, void *stream_user_data);

int http3_on_recv_data(nghttp3_conn *conn, int64_t stream_id,
                       const uint8_t *data, size_t datalen,
                       void *user_data, void *stream_user_data);

int http3_on_end_stream(nghttp3_conn *conn, int64_t stream_id,
                        void *user_data, void *stream_user_data);

/* Utility functions */
int http3_send_json(quic_stream_t *stream, int status, const char *json);
int http3_send_file(quic_stream_t *stream, const char *path,
                    int64_t offset, int64_t length);
int http3_send_file_range(quic_stream_t *stream, const char *path,
                          const char *range_header);

#endif /* ENABLE_QUIC */

#endif /* HTTP3_HANDLER_H */
