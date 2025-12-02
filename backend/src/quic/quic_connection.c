/*
 * QUIC Connection Management
 * Handles HTTP/3 initialization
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

/* ★★★ ACK 콜백: 안전한 버퍼 관리를 위한 nghttp3 공식 패턴 ★★★
 * nghttp3가 데이터 전송 완료 후 ACK 수신 시 호출
 * - 버퍼 해제 타이밍 결정에 사용
 * - 파일 스트리밍에서 청크 버퍼 재사용 시점 파악
 */
static int h3_acked_stream_data(nghttp3_conn *conn, int64_t stream_id,
                                 uint64_t datalen, void *conn_user_data,
                                 void *stream_user_data) {
    (void)conn;
    (void)stream_id;
    (void)conn_user_data;

    quic_stream_t *stream = (quic_stream_t *)stream_user_data;
    if (stream) {
        stream->acked_offset += datalen;
        /* Debug: 대용량 스트리밍 시 ACK 진행 상황 확인 */
        if (stream->is_file_stream && stream->file_length > 0) {
            double progress = (double)stream->acked_offset / stream->file_length * 100.0;
            if ((int)progress % 25 == 0 && progress > 0) {
                printf("[QUIC] Stream %lld ACK progress: %.1f%% (%lld/%lld bytes)\n",
                       (long long)stream_id, progress,
                       (long long)stream->acked_offset,
                       (long long)stream->file_length);
            }
        }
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
    callbacks.acked_stream_data = h3_acked_stream_data;  /* ★ ACK 콜백 등록 */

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

    /* ★★★ 핵심: 클라이언트 bidi 스트림 제한 설정 ★★★
     * ngtcp2 transport parameters에서 max_streams_bidi 값을 가져와 nghttp3에 전달
     * 이 값이 없으면 Chrome의 PRIORITY_UPDATE 프레임에서 H3_ID_ERROR 발생
     */
    const ngtcp2_transport_params *params = ngtcp2_conn_get_local_transport_params(conn->conn);
    if (params) {
        nghttp3_conn_set_max_client_streams_bidi(conn->http3_conn,
                                                  params->initial_max_streams_bidi);
        printf("[QUIC] Set max_client_streams_bidi: %llu\n",
               (unsigned long long)params->initial_max_streams_bidi);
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
