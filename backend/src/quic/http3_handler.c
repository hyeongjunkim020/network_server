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
#include <cjson/cJSON.h>

/* Maximum request body size */
#define MAX_REQUEST_BODY (10 * 1024 * 1024)  /* 10MB */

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

/* nghttp3 callback: Receive header */
int http3_on_recv_header(nghttp3_conn *h3conn, int64_t stream_id,
                         int32_t token, nghttp3_rcbuf *name,
                         nghttp3_rcbuf *value, uint8_t flags,
                         void *user_data, void *stream_user_data) {
    (void)h3conn;
    (void)token;
    (void)flags;
    (void)stream_user_data;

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
    }

    return 0;
}

/* nghttp3 callback: End of headers */
int http3_on_end_headers(nghttp3_conn *h3conn, int64_t stream_id,
                         int fin, void *user_data, void *stream_user_data) {
    (void)h3conn;
    (void)stream_user_data;

    quic_connection_t *conn = (quic_connection_t *)user_data;
    quic_stream_t *stream = quic_connection_find_stream(conn, stream_id);

    if (fin && stream) {
        /* No body - process request immediately */
        http3_handle_request(conn, stream, stream->method, stream->path,
                            NULL, 0);
    }

    return 0;
}

/* nghttp3 callback: Receive data */
int http3_on_recv_data(nghttp3_conn *h3conn, int64_t stream_id,
                       const uint8_t *data, size_t datalen,
                       void *user_data, void *stream_user_data) {
    (void)h3conn;
    (void)stream_user_data;

    quic_connection_t *conn = (quic_connection_t *)user_data;
    quic_stream_t *stream = quic_connection_find_stream(conn, stream_id);
    if (!stream) {
        return 0;
    }
    nghttp3_conn_set_stream_user_data(h3conn, stream_id, stream);

    /* Append to receive buffer */
    if (stream->recv_buf_len + datalen > MAX_REQUEST_BODY) {
        fprintf(stderr, "[HTTP/3] Request body too large (%zu + %zu > %d)\n",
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
            fprintf(stderr, "[HTTP/3] Failed to allocate receive buffer (%zu bytes)\n", new_size);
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
    printf("[HTTP/3] %s %s (body: %zu bytes)\n", method, path, body_len);

    /* Update server statistics */
    conn->server->total_requests++;

    /* Handle OPTIONS (CORS preflight) */
    if (strcmp(method, "OPTIONS") == 0) {
        const char *headers[][2] = {
            {"access-control-allow-origin", "*"},
            {"access-control-allow-methods", "GET, POST, PUT, DELETE, OPTIONS"},
            {"access-control-allow-headers", "Content-Type, Authorization"},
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

/* Handle video streaming request */
static void http3_handle_stream_request(quic_connection_t *conn,
                                        quic_stream_t *stream,
                                        const char *path) {
    (void)conn;

    /* Extract video ID from path */
    int video_id = 0;
    if (sscanf(path, "/stream/%d", &video_id) != 1) {
        fprintf(stderr, "[HTTP/3 STREAM] Invalid video ID in path: %s\n", path);
        quic_http3_send_error(stream, 400, "Invalid video ID");
        return;
    }
    /* Get video info from database */
    char result[4096];
    int db_ret = db_get_video_info(video_id, result, sizeof(result));
    if (db_ret != 0) {
        fprintf(stderr, "[HTTP/3] Video %d not found\n", video_id);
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

    /* Build full file path (server runs from backend/, files are in ../public/) */
    char full_path[512];
    snprintf(full_path, sizeof(full_path), "../%s", file_path_json->valuestring);
    fprintf(stderr, "[HTTP/3] Stream video %d: %s\n", video_id, full_path);

    /* Send file (full content for now, Range support can be added) */
    http3_send_file(stream, full_path, 0, -1);
    cJSON_Delete(json);
}

/* Handle static file request */
static void http3_handle_static_file(quic_connection_t *conn,
                                     quic_stream_t *stream,
                                     const char *path) {
    (void)conn;

    /* Build full file path */
    char file_path[512];
    snprintf(file_path, sizeof(file_path), "..%s", path);

    http3_send_file(stream, file_path, 0, -1);
}

/* Send JSON response */
int http3_send_json(quic_stream_t *stream, int status, const char *json) {
    return quic_http3_send_response(stream, status, "application/json",
                                    (const uint8_t *)json, strlen(json));
}

/* Send file response */
int http3_send_file(quic_stream_t *stream, const char *path,
                    int64_t offset, int64_t length) {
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

    /* Send headers */
    char content_length_str[32];
    snprintf(content_length_str, sizeof(content_length_str), "%lld",
             (long long)length);

    const char *headers[][2] = {
        {"content-type", content_type},
        {"content-length", content_length_str},
        {"accept-ranges", "bytes"},
        {NULL, NULL}
    };

    if (quic_http3_send_headers(stream, 200, headers) < 0) {
        fclose(file);
        return -1;
    }

    /* Seek to offset */
    if (offset > 0) {
        fseek(file, (long)offset, SEEK_SET);
    }

    /* Send file content in chunks - use heap allocation to prevent stack overflow */
    #define HTTP3_FILE_BUFFER_SIZE 65536
    uint8_t *buffer = malloc(HTTP3_FILE_BUFFER_SIZE);
    if (!buffer) {
        fclose(file);
        return quic_http3_send_error(stream, 500, "Memory allocation failed");
    }

    int64_t remaining = length;
    int result = 0;
    while (remaining > 0) {
        size_t chunk_size = (remaining < (int64_t)HTTP3_FILE_BUFFER_SIZE) ?
                           (size_t)remaining : HTTP3_FILE_BUFFER_SIZE;
        size_t bytes_read = fread(buffer, 1, chunk_size, file);
        if (bytes_read == 0) {
            break;
        }

        bool fin = (remaining <= (int64_t)bytes_read);
        if (quic_http3_send_body(stream, buffer, bytes_read, fin) < 0) {
            result = -1;
            break;
        }

        remaining -= (int64_t)bytes_read;
    }

    free(buffer);
    fclose(file);
    return result;
}

#endif /* ENABLE_QUIC */
