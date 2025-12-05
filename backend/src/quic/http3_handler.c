/*
 * HTTP/3 Request Handler Implementation
 * Routes HTTP/3 requests to existing API handlers
 */

#ifdef ENABLE_QUIC

#include "http3_handler.h"
#include "../api.h"
#include "../auth.h"
#include "../database.h"
#include "../config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <cjson/cJSON.h>

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_HTTP3
#include "../logger.h"

/* Maximum request body size */
#define MAX_REQUEST_BODY (10 * 1024 * 1024)  /* 10MB */

/* Maximum concurrent file streams per connection */
#define MAX_CONCURRENT_FILE_STREAMS 3

/* Forward declarations of static functions */
static void http3_handle_api_request(quic_connection_t *conn,
                                     quic_stream_t *stream,
                                     const char *method,
                                     const char *path,
                                     const uint8_t *body,
                                     size_t body_len);
static void http3_handle_login(quic_stream_t *stream,
                               const uint8_t *body, size_t body_len);
static void http3_handle_videos(quic_stream_t *stream);
static void http3_handle_stream_request(quic_connection_t *conn,
                                        quic_stream_t *stream,
                                        const char *path);
static void http3_handle_static_file(quic_connection_t *conn,
                                     quic_stream_t *stream,
                                     const char *path);
static int http3_serve_html_with_nonce(quic_stream_t *stream,
                                       const char *html_path);

/*
 * 문자열 내 모든 플레이스홀더를 실제 값으로 치환 (Phase 8.5)
 * 반환: 새로 할당된 결과 문자열 (호출자가 free 해야 함), 실패 시 NULL
 */
static char* http3_replace_all_placeholder(const char *source, const char *placeholder, const char *replacement) {
    if (!source || !placeholder || !replacement) return NULL;

    size_t src_len = strlen(source);
    size_t ph_len = strlen(placeholder);
    size_t rep_len = strlen(replacement);

    if (ph_len == 0) {
        char *result = (char*)malloc(src_len + 1);
        if (result) strcpy(result, source);
        return result;
    }

    int count = 0;
    const char *pos = source;
    while ((pos = strstr(pos, placeholder)) != NULL) {
        count++;
        pos += ph_len;
    }

    if (count == 0) {
        char *result = (char*)malloc(src_len + 1);
        if (result) strcpy(result, source);
        return result;
    }

    size_t result_size = src_len + (count * (rep_len > ph_len ? rep_len - ph_len : 0)) + 1;
    char *result = (char*)malloc(result_size);
    if (!result) return NULL;

    char *dest = result;
    pos = source;
    const char *next;

    while ((next = strstr(pos, placeholder)) != NULL) {
        size_t chunk_len = next - pos;
        memcpy(dest, pos, chunk_len);
        dest += chunk_len;
        memcpy(dest, replacement, rep_len);
        dest += rep_len;
        pos = next + ph_len;
    }

    strcpy(dest, pos);
    return result;
}

/*
 * CORS origin 매칭 헬퍼 함수
 * 요청의 Origin 헤더가 허용 목록에 있으면 해당 origin 반환
 * 없으면 첫 번째 origin 반환 (폴백)
 */
static const char* get_matched_cors_origin(const char *request_origin) {
    static char matched_origin[256];
    static char first_origin[256];

    /* 첫 번째 origin 추출 (폴백용) */
    strncpy(first_origin, g_config.cors_origin, sizeof(first_origin) - 1);
    first_origin[sizeof(first_origin) - 1] = '\0';
    char *comma = strchr(first_origin, ',');
    if (comma) *comma = '\0';

    /* 요청 origin이 없으면 첫 번째 origin 반환 */
    if (!request_origin || !request_origin[0]) {
        return first_origin;
    }

    /* 요청 origin이 허용 목록에 있는지 확인 */
    char origins_copy[256];
    strncpy(origins_copy, g_config.cors_origin, sizeof(origins_copy) - 1);
    origins_copy[sizeof(origins_copy) - 1] = '\0';

    char *saveptr;
    char *token = strtok_r(origins_copy, ",", &saveptr);
    while (token) {
        /* 앞뒤 공백 제거 */
        while (*token == ' ') token++;
        char *end = token + strlen(token) - 1;
        while (end > token && *end == ' ') *end-- = '\0';

        if (strcmp(token, request_origin) == 0) {
            strncpy(matched_origin, request_origin, sizeof(matched_origin) - 1);
            matched_origin[sizeof(matched_origin) - 1] = '\0';
            return matched_origin;
        }
        token = strtok_r(NULL, ",", &saveptr);
    }

    /* 매칭되지 않으면 첫 번째 origin 반환 */
    return first_origin;
}

/* nghttp3 callback: Receive header
 * 주의: HTTP request 헤더 콜백 - bidi 스트림에서만 호출되어야 함 */
int http3_on_recv_header(nghttp3_conn *h3conn, int64_t stream_id,
                         int32_t token, nghttp3_rcbuf *name,
                         nghttp3_rcbuf *value, uint8_t flags,
                         void *user_data, void *stream_user_data) {
    (void)token;
    (void)flags;
    (void)stream_user_data;

    /* Uni-stream에서 header 콜백이 호출되면 버그 */
    if (!ngtcp2_is_bidi_stream(stream_id)) {
        log_warn("[HTTP/3] recv_header called for uni-stream %lld (unexpected)",
                (long long)stream_id);
        return 0;
    }

    quic_connection_t *conn = (quic_connection_t *)user_data;
    quic_stream_t *stream = quic_connection_find_stream(conn, stream_id);
    if (!stream) {
        stream = quic_stream_create(conn);
        if (!stream) {
            return NGHTTP3_ERR_CALLBACK_FAILURE;
        }
        stream->stream_id = stream_id;
        /* Allow data reader callbacks to access stream state */
        nghttp3_conn_set_stream_user_data(h3conn, stream_id, stream);
    } else {
        nghttp3_conn_set_stream_user_data(h3conn, stream_id, stream);
    }

    nghttp3_vec name_vec = nghttp3_rcbuf_get_buf(name);
    nghttp3_vec value_vec = nghttp3_rcbuf_get_buf(value);

    /* Store pseudo-headers */
    if (name_vec.len > 0 && name_vec.base[0] == ':') {
        if (name_vec.len == 7 && memcmp(name_vec.base, ":method", 7) == 0) {
            size_t len = value_vec.len < sizeof(stream->method) - 1 ?
                         value_vec.len : sizeof(stream->method) - 1;
            memcpy(stream->method, value_vec.base, len);
            stream->method[len] = '\0';
        } else if (name_vec.len == 5 && memcmp(name_vec.base, ":path", 5) == 0) {
            size_t len = value_vec.len < sizeof(stream->path) - 1 ?
                         value_vec.len : sizeof(stream->path) - 1;
            memcpy(stream->path, value_vec.base, len);
            stream->path[len] = '\0';
        } else if (name_vec.len == 10 && memcmp(name_vec.base, ":authority", 10) == 0) {
            size_t len = value_vec.len < sizeof(stream->authority) - 1 ?
                         value_vec.len : sizeof(stream->authority) - 1;
            memcpy(stream->authority, value_vec.base, len);
            stream->authority[len] = '\0';
        }
    } else if (name_vec.len == 12 && memcmp(name_vec.base, "content-type", 12) == 0) {
        size_t len = value_vec.len < sizeof(stream->content_type) - 1 ?
                     value_vec.len : sizeof(stream->content_type) - 1;
        memcpy(stream->content_type, value_vec.base, len);
        stream->content_type[len] = '\0';
    } else if (name_vec.len == 6 && memcmp(name_vec.base, "origin", 6) == 0) {
        /* Store Origin header for CORS */
        size_t len = value_vec.len < sizeof(stream->origin) - 1 ?
                     value_vec.len : sizeof(stream->origin) - 1;
        memcpy(stream->origin, value_vec.base, len);
        stream->origin[len] = '\0';
    } else if (name_vec.len == 5 && memcmp(name_vec.base, "range", 5) == 0) {
        /* Store Range header for later processing */
        size_t len = value_vec.len < sizeof(stream->range_header) - 1 ?
                     value_vec.len : sizeof(stream->range_header) - 1;
        memcpy(stream->range_header, value_vec.base, len);
        stream->range_header[len] = '\0';
    }

    return 0;
}

/* nghttp3 callback: End of headers
 * 주의: fin=true여도 여기서 요청 처리하지 않음.
 *       모든 요청 처리는 on_end_stream()에서 통합 수행 (중복 호출 방지) */
int http3_on_end_headers(nghttp3_conn *h3conn, int64_t stream_id,
                         int fin, void *user_data, void *stream_user_data) {
    (void)h3conn;
    (void)stream_id;
    (void)fin;
    (void)user_data;
    (void)stream_user_data;

    /* 요청 처리는 on_end_stream()에서 수행
     * - body가 없는 요청(GET 등): fin=true이지만 on_end_stream()도 호출됨
     * - body가 있는 요청(POST 등): fin=false, on_end_stream()에서 처리
     * 여기서 처리하면 on_end_stream()에서 중복 호출되어 스트림 오류 발생 */
    return 0;
}

/* nghttp3 callback: Receive data
 * 주의: 이 콜백은 HTTP request body 데이터를 위한 것.
 *       uni-stream (control/QPACK)은 nghttp3 내부에서 처리됨. */
int http3_on_recv_data(nghttp3_conn *h3conn, int64_t stream_id,
                       const uint8_t *data, size_t datalen,
                       void *user_data, void *stream_user_data) {
    (void)stream_user_data;

    /* Uni-stream (control/QPACK)은 이 콜백에서 처리하지 않음
       - nghttp3가 내부적으로 처리함
       - 여기에 도달하면 버그이므로 경고 출력 */
    if (!ngtcp2_is_bidi_stream(stream_id)) {
        log_warn("[HTTP/3] recv_data called for uni-stream %lld (unexpected)",
                (long long)stream_id);
        return 0;  /* nghttp3 내부 처리에 맡김 */
    }

    quic_connection_t *conn = (quic_connection_t *)user_data;
    quic_stream_t *stream = quic_connection_find_stream(conn, stream_id);
    if (!stream) {
        return 0;
    }

    /* Bidi 요청 스트림에 대해서만 user_data 설정 */
    nghttp3_conn_set_stream_user_data(h3conn, stream_id, stream);

    /* Append to receive buffer */
    if (stream->recv_buf_len + datalen > MAX_REQUEST_BODY) {
        log_error("[HTTP/3] Request body too large (%zu + %zu > %d)",
                stream->recv_buf_len, datalen, MAX_REQUEST_BODY);
        return NGHTTP3_ERR_CALLBACK_FAILURE;  /* Body too large */
    }

    /* Expand buffer if needed */
    if (stream->recv_buf_len + datalen > stream->recv_buf_size) {
        size_t new_size = stream->recv_buf_size * 2;
        if (new_size < stream->recv_buf_len + datalen) {
            new_size = stream->recv_buf_len + datalen;
        }

        /* Additional check: limit buffer size */
        if (new_size > MAX_REQUEST_BODY) {
            new_size = MAX_REQUEST_BODY;
        }

        uint8_t *new_buf = realloc(stream->recv_buf, new_size);
        if (!new_buf) {
            log_error("[HTTP/3] Failed to allocate receive buffer (%zu bytes)", new_size);
            /* Free original buffer to prevent leak, reset buffer state */
            free(stream->recv_buf);
            stream->recv_buf = NULL;
            stream->recv_buf_size = 0;
            stream->recv_buf_len = 0;
            return NGHTTP3_ERR_CALLBACK_FAILURE;
        }
        stream->recv_buf = new_buf;
        stream->recv_buf_size = new_size;
    }

    memcpy(stream->recv_buf + stream->recv_buf_len, data, datalen);
    stream->recv_buf_len += datalen;

    return 0;
}

/* nghttp3 callback: End of stream */
int http3_on_end_stream(nghttp3_conn *h3conn, int64_t stream_id,
                        void *user_data, void *stream_user_data) {
    (void)h3conn;
    (void)stream_user_data;

    quic_connection_t *conn = (quic_connection_t *)user_data;
    quic_stream_t *stream = quic_connection_find_stream(conn, stream_id);
    if (!stream) {
        return 0;
    }

    /* Process request with body */
    http3_handle_request(conn, stream, stream->method, stream->path,
                        stream->recv_buf, stream->recv_buf_len);

    return 0;
}

/* Main request handler */
void http3_handle_request(quic_connection_t *conn,
                          quic_stream_t *stream,
                          const char *method,
                          const char *path,
                          const uint8_t *body,
                          size_t body_len) {
    log_info("[HTTP/3] %s %s (body: %zu bytes)", method, path, body_len);

    /* Update server statistics */
    conn->server->total_requests++;

    /* Handle OPTIONS (CORS preflight) */
    if (strcmp(method, "OPTIONS") == 0) {
        /* 다중 origin 지원: 요청 Origin 매칭 */
        const char *origin = get_matched_cors_origin(stream->origin);
        const char *headers[][2] = {
            {"access-control-allow-origin", origin},
            {"vary", "Origin"},
            {"access-control-allow-methods", "GET, POST, PUT, DELETE, OPTIONS"},
            {"access-control-allow-headers", "Content-Type, Authorization"},
            {"access-control-allow-credentials", "true"},
            {"access-control-max-age", "86400"},
            {NULL, NULL}
        };
        quic_http3_send_headers(stream, 204, headers);
        quic_http3_send_body(stream, NULL, 0, true);
        return;
    }

    /* Route API requests */
    if (strncmp(path, "/api/", 5) == 0) {
        http3_handle_api_request(conn, stream, method, path, body, body_len);
        return;
    }

    /* Route streaming requests */
    if (strncmp(path, "/stream/", 8) == 0) {
        http3_handle_stream_request(conn, stream, path);
        return;
    }

    /* Route static file requests */
    if (strncmp(path, "/public/", 8) == 0) {
        http3_handle_static_file(conn, stream, path);
        return;
    }

    /* Phase 8.5: Route root path to index.html with CSP nonce */
    if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
        http3_serve_html_with_nonce(stream, "../frontend/dist/index.html");
        return;
    }

    /* Health check endpoint for QUIC connection warmup */
    if (strcmp(path, "/health") == 0 || strcmp(path, "/api/health") == 0) {
        const char *origin = get_matched_cors_origin(stream->origin);
        const char *headers[][2] = {
            {"access-control-allow-origin", origin},
            {"vary", "Origin"},
            {"access-control-allow-credentials", "true"},
            {"cache-control", "no-cache"},
            {"content-type", "application/json"},
            {NULL, NULL}
        };
        quic_http3_send_headers(stream, 200, headers);

        const char *json = "{\"status\":\"ok\",\"protocol\":\"h3\"}";
        quic_http3_send_body(stream, (const uint8_t *)json, strlen(json), true);
        log_info("[HTTP/3] Health check responded");
        return;
    }

    /* 404 Not Found */
    quic_http3_send_error(stream, 404, "Not Found");
}

/* Handle API requests */
static void http3_handle_api_request(quic_connection_t *conn,
                                     quic_stream_t *stream,
                                     const char *method,
                                     const char *path,
                                     const uint8_t *body,
                                     size_t body_len) {
    (void)conn;

    /* Parse path to get endpoint */
    const char *endpoint = path + 4;  /* Skip "/api" */

    /* Login endpoint (no auth required) */
    if (strcmp(endpoint, "/login") == 0 && strcmp(method, "POST") == 0) {
        http3_handle_login(stream, body, body_len);
        return;
    }

    /* Videos endpoint */
    if (strcmp(endpoint, "/videos") == 0 && strcmp(method, "GET") == 0) {
        http3_handle_videos(stream);
        return;
    }

    /* Default: Not Found */
    quic_http3_send_error(stream, 404, "API endpoint not found");
}

/* Handle login request */
static void http3_handle_login(quic_stream_t *stream,
                               const uint8_t *body, size_t body_len) {
    if (!body || body_len == 0) {
        quic_http3_send_error(stream, 400, "Request body required");
        return;
    }

    /* Parse JSON body */
    cJSON *json = cJSON_ParseWithLength((const char *)body, body_len);
    if (!json) {
        quic_http3_send_error(stream, 400, "Invalid JSON");
        return;
    }

    cJSON *username = cJSON_GetObjectItem(json, "username");
    cJSON *password = cJSON_GetObjectItem(json, "password");

    if (!cJSON_IsString(username) || !cJSON_IsString(password)) {
        cJSON_Delete(json);
        quic_http3_send_error(stream, 400, "Username and password required");
        return;
    }

    /* Authenticate user */
    int is_admin = 0;
    int user_id = db_authenticate_user(username->valuestring, password->valuestring);

    if (user_id < 0) {
        cJSON_Delete(json);
        quic_http3_send_error(stream, 401, "Invalid credentials");
        return;
    }

    /* Get admin status */
    db_get_user_admin_status(username->valuestring, password->valuestring, &is_admin);

    /* Generate JWT token */
    char *token = generate_jwt_token(user_id, is_admin);
    if (!token) {
        cJSON_Delete(json);
        quic_http3_send_error(stream, 500, "Failed to generate token");
        return;
    }

    /* Build response */
    cJSON *response = cJSON_CreateObject();
    cJSON_AddStringToObject(response, "token", token);
    cJSON_AddNumberToObject(response, "user_id", user_id);
    cJSON_AddBoolToObject(response, "is_admin", is_admin);

    char *response_str = cJSON_PrintUnformatted(response);
    http3_send_json(stream, 200, response_str);

    free(response_str);
    free(token);
    cJSON_Delete(response);
    cJSON_Delete(json);
}

/* Handle videos list request */
static void http3_handle_videos(quic_stream_t *stream) {
    /* Use heap allocation instead of stack to prevent stack overflow */
    #define HTTP3_VIDEO_LIST_BUFFER_SIZE 65536
    char *result = malloc(HTTP3_VIDEO_LIST_BUFFER_SIZE);
    if (!result) {
        quic_http3_send_error(stream, 500, "Memory allocation failed");
        return;
    }

    if (db_get_video_list(result, HTTP3_VIDEO_LIST_BUFFER_SIZE) != 0) {
        free(result);
        quic_http3_send_error(stream, 500, "Failed to fetch videos");
        return;
    }

    http3_send_json(stream, 200, result);
    free(result);
}

/* Parse Range header (bytes=start-end) - Security hardened for overflow protection */
static int http3_parse_range_header(const char *range_header, int64_t file_size,
                                    int64_t *out_start, int64_t *out_end) {
    /* Security: Validate file_size to prevent integer underflow/overflow */
    if (file_size <= 0 || file_size > (INT64_MAX / 2)) {
        return -1;
    }

    if (!range_header || strncmp(range_header, "bytes=", 6) != 0) {
        return -1;
    }

    const char *range = range_header + 6;
    int64_t start = 0, end = file_size - 1;
    char *endptr = NULL;

    if (range[0] == '-') {
        /* bytes=-500 means last 500 bytes */
        errno = 0;
        int64_t suffix_len = strtoll(range + 1, &endptr, 10);
        /* Security: Reject parse errors, overflow, zero, and negative values */
        if (endptr == range + 1 || errno == ERANGE || suffix_len <= 0) {
            return -1;
        }
        /* Security: Clamp suffix_len to file_size to prevent underflow */
        if (suffix_len > file_size) {
            suffix_len = file_size;
        }
        start = file_size - suffix_len;
    } else {
        /* bytes=start-end or bytes=start- */
        char *dash = strchr(range, '-');
        if (!dash) return -1;

        errno = 0;
        start = strtoll(range, &endptr, 10);
        /* Security: Reject parse errors, overflow, and negative values */
        if (endptr == range || errno == ERANGE || start < 0) {
            return -1;
        }

        if (dash[1] != '\0') {
            errno = 0;
            end = strtoll(dash + 1, &endptr, 10);
            /* Security: Check for parse errors, overflow, and invalid values */
            if (endptr == dash + 1 || errno == ERANGE || end < 0) {
                return -1;
            }
        }
    }

    /* Security: Strict range validation */
    if (start < 0 || start >= file_size) return -1;
    if (end < start) return -1;  /* Invalid range */
    if (end >= file_size) end = file_size - 1;  /* Clamp to file bounds */

    /* Security: Prevent Content-Length overflow when calculating (end - start + 1) */
    if (end > INT64_MAX - 1 || (end - start) > INT64_MAX - 1) return -1;

    *out_start = start;
    *out_end = end;
    return 0;
}

/* Handle video streaming request */
static void http3_handle_stream_request(quic_connection_t *conn,
                                        quic_stream_t *stream,
                                        const char *path) {
    (void)conn;

    /* Extract video ID from path */
    int video_id = 0;
    if (sscanf(path, "/stream/%d", &video_id) != 1) {
        log_error("[HTTP/3 STREAM] Invalid video ID in path: %s", path);
        quic_http3_send_error(stream, 400, "Invalid video ID");
        return;
    }
    /* Get video info from database */
    char result[4096];
    int db_ret = db_get_video_info(video_id, result, sizeof(result));
    if (db_ret != 0) {
        log_error("[HTTP/3] Video %d not found", video_id);
        quic_http3_send_error(stream, 404, "Video not found");
        return;
    }

    /* Parse result to get file path */
    cJSON *json = cJSON_Parse(result);
    if (!json) {
        quic_http3_send_error(stream, 500, "Internal error");
        return;
    }

    cJSON *file_path_json = cJSON_GetObjectItem(json, "file_path");
    if (!cJSON_IsString(file_path_json)) {
        cJSON_Delete(json);
        quic_http3_send_error(stream, 404, "Video not found");
        return;
    }

    /* Security: Validate file path to prevent directory traversal */
    char safe_path[512];
    if (validate_path(file_path_json->valuestring, safe_path, sizeof(safe_path)) != 0) {
        log_error("[HTTP/3 SECURITY] Path traversal attempt blocked: %s", file_path_json->valuestring);
        cJSON_Delete(json);
        quic_http3_send_error(stream, 403, "Forbidden");
        return;
    }

    /* Build full file path (server runs from backend/, files are in ../public/) */
    char full_path[512];
    snprintf(full_path, sizeof(full_path), "../%s", safe_path);
    log_info("[HTTP/3] Stream video %d: %s", video_id, full_path);

    /* Use unified file serving with automatic Range detection */
    http3_serve_file(stream, full_path);
    cJSON_Delete(json);
}

/* Handle static file request - now with Range support */
static void http3_handle_static_file(quic_connection_t *conn,
                                     quic_stream_t *stream,
                                     const char *path) {
    (void)conn;

    /* Security: Validate path to prevent directory traversal
     * path starts with "/public/", so we validate the part after "/" */
    const char *relative_path = path + 1;  /* Skip leading "/" -> "public/..." */
    char safe_path[512];
    if (validate_path(relative_path, safe_path, sizeof(safe_path)) != 0) {
        log_error("[HTTP/3 SECURITY] Path traversal attempt blocked: %s", path);
        quic_http3_send_error(stream, 403, "Forbidden");
        return;
    }

    /* Build full file path */
    char file_path[512];
    snprintf(file_path, sizeof(file_path), "../%s", safe_path);

    /* Use unified file serving with automatic Range detection */
    http3_serve_file(stream, file_path);
}

/* Send JSON response */
int http3_send_json(quic_stream_t *stream, int status, const char *json) {
    return quic_http3_send_response(stream, status, "application/json",
                                    (const uint8_t *)json, strlen(json));
}

/* ============================================================================
 * Unified File Serving Function
 *
 * Automatically detects Range header and sends appropriate response:
 * - 206 Partial Content with Content-Range if Range header present
 * - 200 OK full file if no Range header
 *
 * This eliminates code duplication between http3_send_file() and
 * http3_send_file_range(), ensuring consistent Range handling across
 * all file serving endpoints (/stream/, /public/).
 * ============================================================================
 */
int http3_serve_file(quic_stream_t *stream, const char *path) {
    /* Check concurrent file stream limit */
    if (stream->conn) {
        int active_file_streams = 0;
        quic_stream_t *s = stream->conn->streams;
        while (s) {
            if (s->is_file_stream && s->state == QUIC_STREAM_STATE_OPEN) {
                active_file_streams++;
            }
            s = s->next;
        }
        if (active_file_streams >= MAX_CONCURRENT_FILE_STREAMS) {
            log_info("[HTTP/3] Too many concurrent file streams (%d/%d), rejecting request",
                   active_file_streams, MAX_CONCURRENT_FILE_STREAMS);
            return quic_http3_send_error(stream, 503, "Too many concurrent streams");
        }
    }

    /* Open file */
    FILE *file = fopen(path, "rb");
    if (!file) {
        return quic_http3_send_error(stream, 404, "File not found");
    }

    /* Get file size */
    fseek(file, 0, SEEK_END);
    int64_t file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    /* Determine content type from extension */
    const char *ext = strrchr(path, '.');
    const char *content_type = "application/octet-stream";
    if (ext) {
        if (strcmp(ext, ".mp4") == 0) content_type = "video/mp4";
        else if (strcmp(ext, ".webm") == 0) content_type = "video/webm";
        else if (strcmp(ext, ".mkv") == 0) content_type = "video/x-matroska";
        else if (strcmp(ext, ".avi") == 0) content_type = "video/x-msvideo";
        else if (strcmp(ext, ".mov") == 0) content_type = "video/quicktime";
        else if (strcmp(ext, ".jpg") == 0 || strcmp(ext, ".jpeg") == 0)
            content_type = "image/jpeg";
        else if (strcmp(ext, ".png") == 0) content_type = "image/png";
        else if (strcmp(ext, ".gif") == 0) content_type = "image/gif";
    }

    /* Check for Range header - this is the key decision point */
    bool has_range = (stream->range_header[0] != '\0');
    int64_t range_start = 0;
    int64_t range_end = file_size - 1;
    int http_status = 200;

    if (has_range) {
        /* Parse Range header */
        if (http3_parse_range_header(stream->range_header, file_size,
                                     &range_start, &range_end) != 0) {
            fclose(file);
            return quic_http3_send_error(stream, 416, "Range Not Satisfiable");
        }
        http_status = 206;  /* Partial Content */
    }

    int64_t content_length = range_end - range_start + 1;

    /* Allocate double buffers for async streaming */
    if (quic_init_file_stream_buffers(stream) < 0) {
        fclose(file);
        return quic_http3_send_error(stream, 500, "Memory allocation failed");
    }

    /* Store file handle and metadata in stream for async reading */
    stream->file_handle = file;
    stream->file_offset = range_start;
    stream->file_length = content_length;
    stream->file_sent = 0;
    stream->file_read = 0;
    stream->file_provided = 0;
    stream->eof_flag_set = false;
    stream->acked_offset = 0;
    stream->is_file_stream = true;

    /* Seek to range start */
    if (range_start > 0) {
        fseek(file, (long)range_start, SEEK_SET);
    }

    /* Build header values in stream's persistent buffers to avoid use-after-free
     * (nghttp3 may reference these pointers after function returns) */
    snprintf(stream->content_length_str, sizeof(stream->content_length_str),
             "%lld", (long long)content_length);

    /* 다중 origin 지원: 요청 Origin 매칭 */
    const char *origin = get_matched_cors_origin(stream->origin);

    /* Build headers array - different for 200 vs 206 */
    if (has_range) {
        /* 206 Partial Content - include Content-Range header */
        snprintf(stream->content_range_str, sizeof(stream->content_range_str),
                 "bytes %lld-%lld/%lld",
                 (long long)range_start, (long long)range_end, (long long)file_size);

        const char *headers[][2] = {
            {"content-type", content_type},
            {"content-length", stream->content_length_str},
            {"content-range", stream->content_range_str},
            {"accept-ranges", "bytes"},
            {"access-control-allow-origin", origin},
            {"access-control-allow-credentials", "true"},
            {"access-control-expose-headers", "Content-Length, Content-Range, Accept-Ranges"},
            {"vary", "Origin"},
            {NULL, NULL}
        };

        if (quic_http3_send_headers(stream, http_status, headers) < 0) {
            goto cleanup_error;
        }

        /* DEBUG: Range 요청은 시킹 시 빈번하게 발생하므로 DEBUG 레벨 */
        log_debug("[HTTP/3] 206 Range: %s (bytes %lld-%lld/%lld)",
               path, (long long)range_start, (long long)range_end, (long long)file_size);
    } else {
        /* 200 OK - full file, no Content-Range */
        const char *headers[][2] = {
            {"content-type", content_type},
            {"content-length", stream->content_length_str},
            {"accept-ranges", "bytes"},
            {"access-control-allow-origin", origin},
            {"access-control-allow-credentials", "true"},
            {"access-control-expose-headers", "Content-Length, Accept-Ranges"},
            {"vary", "Origin"},
            {NULL, NULL}
        };

        if (quic_http3_send_headers(stream, http_status, headers) < 0) {
            goto cleanup_error;
        }

        /* DEBUG: 파일 서빙 로그 (빈번함) */
        log_debug("[HTTP/3] 200 OK: %s (%lld bytes)", path, (long long)file_size);
    }

    /* Data will be sent via quic_read_data_callback when nghttp3 requests it */
    return 0;

cleanup_error:
    fclose(file);
    quic_cleanup_file_stream_buffers(stream);
    stream->file_handle = NULL;
    stream->is_file_stream = false;
    return -1;
}

/* Send file with Range support (206 Partial Content) */
int http3_send_file_range(quic_stream_t *stream, const char *path,
                          const char *range_header) {
    /* Check concurrent file stream limit */
    if (stream->conn) {
        int active_file_streams = 0;
        quic_stream_t *s = stream->conn->streams;
        while (s) {
            if (s->is_file_stream && s->state == QUIC_STREAM_STATE_OPEN) {
                active_file_streams++;
            }
            s = s->next;
        }
        if (active_file_streams >= MAX_CONCURRENT_FILE_STREAMS) {
            log_info("[HTTP/3] Too many concurrent file streams (%d/%d), rejecting request",
                   active_file_streams, MAX_CONCURRENT_FILE_STREAMS);
            return quic_http3_send_error(stream, 503, "Too many concurrent streams");
        }
    }

    FILE *file = fopen(path, "rb");
    if (!file) {
        return quic_http3_send_error(stream, 404, "File not found");
    }

    /* Get file size */
    fseek(file, 0, SEEK_END);
    int64_t file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    /* Parse Range header */
    int64_t range_start = 0, range_end = file_size - 1;
    if (http3_parse_range_header(range_header, file_size, &range_start, &range_end) != 0) {
        fclose(file);
        return quic_http3_send_error(stream, 416, "Range Not Satisfiable");
    }

    int64_t content_length = range_end - range_start + 1;

    /* Determine content type */
    const char *ext = strrchr(path, '.');
    const char *content_type = "application/octet-stream";
    if (ext) {
        if (strcmp(ext, ".mp4") == 0) content_type = "video/mp4";
        else if (strcmp(ext, ".webm") == 0) content_type = "video/webm";
        else if (strcmp(ext, ".mkv") == 0) content_type = "video/x-matroska";
        else if (strcmp(ext, ".jpg") == 0 || strcmp(ext, ".jpeg") == 0)
            content_type = "image/jpeg";
        else if (strcmp(ext, ".png") == 0) content_type = "image/png";
    }

    /* Allocate double buffers for async streaming */
    if (quic_init_file_stream_buffers(stream) < 0) {
        fclose(file);
        return quic_http3_send_error(stream, 500, "Memory allocation failed");
    }

    /* Store file handle and metadata in stream for async reading */
    stream->file_handle = file;
    stream->file_offset = range_start;
    stream->file_length = content_length;
    stream->file_sent = 0;
    stream->file_read = 0;
    stream->file_provided = 0;   /* Reset EOF tracking */
    stream->eof_flag_set = false;
    stream->acked_offset = 0;
    stream->is_file_stream = true;

    /* Seek to range start */
    fseek(file, (long)range_start, SEEK_SET);

    /* Build Content-Range header - use stream's persistent buffer to avoid use-after-free
     * nghttp3 may reference these pointers after function returns */
    snprintf(stream->content_range_str, sizeof(stream->content_range_str),
             "bytes %lld-%lld/%lld",
             (long long)range_start, (long long)range_end, (long long)file_size);

    snprintf(stream->content_length_str, sizeof(stream->content_length_str),
             "%lld", (long long)content_length);

    /* 다중 origin 지원: 요청 Origin 매칭 */
    const char *origin = get_matched_cors_origin(stream->origin);

    /* Send 206 Partial Content headers */
    const char *headers[][2] = {
        {"content-type", content_type},
        {"content-length", stream->content_length_str},
        {"content-range", stream->content_range_str},
        {"accept-ranges", "bytes"},
        {"access-control-allow-origin", origin},
        {"access-control-allow-credentials", "true"},
        {"access-control-expose-headers", "Content-Length, Content-Range, Accept-Ranges"},
        {"vary", "Origin"},
        {NULL, NULL}
    };

    if (quic_http3_send_headers(stream, 206, headers) < 0) {
        /* Cleanup on header send failure */
        fclose(file);
        quic_cleanup_file_stream_buffers(stream);
        stream->file_handle = NULL;
        stream->is_file_stream = false;
        return -1;
    }

    /* DEBUG: Range 스트리밍 로그 (빈번함) */
    log_debug("[HTTP/3] Range streaming: %s (bytes %lld-%lld/%lld)",
           path, (long long)range_start, (long long)range_end, (long long)file_size);

    return 0;
}

/* Send file response - async chunked streaming version
 * Instead of loading the entire file into memory, this stores the FILE handle
 * in the stream and sends data in chunks via quic_read_data_callback.
 */
int http3_send_file(quic_stream_t *stream, const char *path,
                    int64_t offset, int64_t length) {
    /* Check concurrent file stream limit */
    if (stream->conn) {
        int active_file_streams = 0;
        quic_stream_t *s = stream->conn->streams;
        while (s) {
            if (s->is_file_stream && s->state == QUIC_STREAM_STATE_OPEN) {
                active_file_streams++;
            }
            s = s->next;
        }
        if (active_file_streams >= MAX_CONCURRENT_FILE_STREAMS) {
            log_info("[HTTP/3] Too many concurrent file streams (%d/%d), rejecting request",
                   active_file_streams, MAX_CONCURRENT_FILE_STREAMS);
            return quic_http3_send_error(stream, 503, "Too many concurrent streams");
        }
    }

    FILE *file = fopen(path, "rb");
    if (!file) {
        return quic_http3_send_error(stream, 404, "File not found");
    }

    /* Get file size */
    fseek(file, 0, SEEK_END);
    int64_t file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    /* Calculate range */
    if (offset < 0) offset = 0;
    if (length < 0 || offset + length > file_size) {
        length = file_size - offset;
    }

    /* Determine content type */
    const char *ext = strrchr(path, '.');
    const char *content_type = "application/octet-stream";
    if (ext) {
        if (strcmp(ext, ".mp4") == 0) content_type = "video/mp4";
        else if (strcmp(ext, ".webm") == 0) content_type = "video/webm";
        else if (strcmp(ext, ".mkv") == 0) content_type = "video/x-matroska";
        else if (strcmp(ext, ".jpg") == 0 || strcmp(ext, ".jpeg") == 0)
            content_type = "image/jpeg";
        else if (strcmp(ext, ".png") == 0) content_type = "image/png";
    }

    /* Allocate double buffers for async streaming */
    if (quic_init_file_stream_buffers(stream) < 0) {
        fclose(file);
        return quic_http3_send_error(stream, 500, "Memory allocation failed");
    }

    /* Store file handle and metadata in stream for async reading */
    stream->file_handle = file;
    stream->file_offset = offset;
    stream->file_length = length;
    stream->file_sent = 0;
    stream->file_read = 0;
    stream->file_provided = 0;
    stream->eof_flag_set = false;
    stream->acked_offset = 0;
    stream->is_file_stream = true;

    /* Seek to offset */
    if (offset > 0) {
        fseek(file, (long)offset, SEEK_SET);
    }

    /* Send headers */
    char content_length_str[32];
    snprintf(content_length_str, sizeof(content_length_str), "%lld",
             (long long)length);

    /* 다중 origin 지원: 요청 Origin 매칭 */
    const char *origin = get_matched_cors_origin(stream->origin);

    const char *headers[][2] = {
        {"content-type", content_type},
        {"content-length", content_length_str},
        {"accept-ranges", "bytes"},
        {"access-control-allow-origin", origin},
        {"access-control-allow-credentials", "true"},
        {"access-control-expose-headers", "Content-Length, Accept-Ranges"},
        {"vary", "Origin"},
        {NULL, NULL}
    };

    if (quic_http3_send_headers(stream, 200, headers) < 0) {
        /* Cleanup on header send failure */
        fclose(file);
        quic_cleanup_file_stream_buffers(stream);
        stream->file_handle = NULL;
        stream->is_file_stream = false;
        return -1;
    }

    /* Data will be sent via quic_read_data_callback when nghttp3 requests it */
    /* DEBUG: 파일 스트리밍 시작 로그 (빈번함) */
    log_debug("[HTTP/3] File streaming started: %s (%lld bytes)",
           path, (long long)length);

    return 0;
}

/*
 * CSP nonce를 삽입한 index.html 서빙 (Phase 8.5)
 * 플레이스홀더 %CSP_NONCE%를 실제 nonce 값으로 치환
 */
static int http3_serve_html_with_nonce(quic_stream_t *stream,
                                       const char *html_path) {
    /* 1. CSP nonce 생성 */
    char nonce[32];
    if (generate_csp_nonce(nonce, sizeof(nonce)) != 0) {
        quic_http3_send_error(stream, 500, "Nonce generation failed");
        return -1;
    }

    /* 2. index.html 파일 열기 */
    FILE *file = fopen(html_path, "rb");
    if (!file) {
        /* fallback 경로 시도 */
        char fallback_path[512];
        snprintf(fallback_path, sizeof(fallback_path), "../frontend/index.html");
        file = fopen(fallback_path, "rb");
        if (!file) {
            log_error("[HTTP/3] index.html not found: %s", html_path);
            quic_http3_send_error(stream, 404, "index.html not found");
            return -1;
        }
    }

    /* 3. 파일 크기 확인 */
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (file_size <= 0 || file_size > 1024 * 1024) {  /* 최대 1MB */
        fclose(file);
        quic_http3_send_error(stream, 500, "Invalid file size");
        return -1;
    }

    /* 4. 파일 내용 읽기 */
    char *html_content = (char*)malloc(file_size + 1);
    if (!html_content) {
        fclose(file);
        quic_http3_send_error(stream, 500, "Memory allocation failed");
        return -1;
    }

    size_t bytes_read = fread(html_content, 1, file_size, file);
    fclose(file);
    html_content[bytes_read] = '\0';

    /* 5. 플레이스홀더 치환 (%CSP_NONCE% -> 실제 nonce) */
    char *result = http3_replace_all_placeholder(html_content, "%CSP_NONCE%", nonce);
    free(html_content);

    if (!result) {
        quic_http3_send_error(stream, 500, "Template processing failed");
        return -1;
    }

    size_t result_len = strlen(result);

    /* 6. Content-Length 문자열 생성 */
    snprintf(stream->content_length_str, sizeof(stream->content_length_str),
             "%zu", result_len);

    /* 7. CSP 헤더 생성 (nonce 포함) */
    snprintf(stream->csp_header_buffer, sizeof(stream->csp_header_buffer),
             "default-src 'self'; script-src 'self' 'nonce-%s'; "
             "style-src 'self' 'nonce-%s'; img-src 'self' data: blob:; "
             "media-src 'self' blob:; connect-src 'self' ws: wss:",
             nonce, nonce);

    /* 8. 다중 origin 지원: 요청 Origin 매칭 */
    const char *origin = get_matched_cors_origin(stream->origin);

    /* 9. HTTP/3 헤더 배열 (보안 헤더 포함) */
    const char *headers[][2] = {
        {"content-type", "text/html; charset=utf-8"},
        {"content-length", stream->content_length_str},
        {"cache-control", "no-cache"},
        /* CORS 헤더 */
        {"access-control-allow-origin", origin},
        {"access-control-allow-credentials", "true"},
        {"vary", "Origin"},
        /* 보안 헤더 (Phase 8.5) */
        {"x-content-type-options", "nosniff"},
        {"x-frame-options", "DENY"},
        {"x-xss-protection", "1; mode=block"},
        {"strict-transport-security", "max-age=31536000; includeSubDomains"},
        {"content-security-policy", stream->csp_header_buffer},
        {"referrer-policy", "strict-origin-when-cross-origin"},
        {NULL, NULL}
    };

    /* 10. 헤더 전송 */
    if (quic_http3_send_headers(stream, 200, headers) < 0) {
        free(result);
        return -1;
    }

    /* 11. HTML 바디 전송 */
    if (quic_http3_send_body(stream, (const uint8_t*)result, result_len, true) < 0) {
        free(result);
        return -1;
    }

    free(result);
    log_info("[HTTP/3] Served index.html with CSP nonce");
    return 0;
}

#endif /* ENABLE_QUIC */
