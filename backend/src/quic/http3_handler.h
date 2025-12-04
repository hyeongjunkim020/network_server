/*
 * HTTP/3 Request Handler
 * Handles HTTP/3 requests and routes to existing API handlers
 */

#ifndef HTTP3_HANDLER_H
#define HTTP3_HANDLER_H

#ifdef ENABLE_QUIC

#include "../platform/platform_quic.h"

/* =============================================
 * HTTP/3 Error Codes (RFC 9114 Section 8.1)
 * =============================================
 * 시킹 시 H3_REQUEST_CANCELLED는 정상적인 동작이므로
 * DEBUG 레벨로 로깅해야 함 (로그 노이즈 방지)
 */
#define H3_NO_ERROR             0x100  /* 정상 종료 */
#define H3_GENERAL_PROTOCOL_ERROR 0x101  /* 프로토콜 에러 */
#define H3_INTERNAL_ERROR       0x102  /* 내부 에러 */
#define H3_STREAM_CREATION_ERROR 0x103  /* 스트림 생성 실패 */
#define H3_CLOSED_CRITICAL_STREAM 0x104  /* 중요 스트림 닫힘 */
#define H3_FRAME_UNEXPECTED     0x105  /* 예기치 않은 프레임 */
#define H3_FRAME_ERROR          0x106  /* 프레임 에러 */
#define H3_EXCESSIVE_LOAD       0x107  /* 과부하 */
#define H3_ID_ERROR             0x108  /* ID 에러 */
#define H3_SETTINGS_ERROR       0x109  /* 설정 에러 */
#define H3_MISSING_SETTINGS     0x10a  /* 설정 누락 */
#define H3_REQUEST_REJECTED     0x10b  /* 요청 거부 */
#define H3_REQUEST_CANCELLED    0x10c  /* 클라이언트 요청 취소 (시킹 시 정상) */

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

/* Unified file serving - automatically detects Range header
 * Returns 206 Partial Content if Range present, 200 OK otherwise */
int http3_serve_file(quic_stream_t *stream, const char *path);

/* Legacy functions - use http3_serve_file() instead for new code */
int http3_send_file(quic_stream_t *stream, const char *path,
                    int64_t offset, int64_t length);
int http3_send_file_range(quic_stream_t *stream, const char *path,
                          const char *range_header);

#endif /* ENABLE_QUIC */

#endif /* HTTP3_HANDLER_H */
