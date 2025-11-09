/*
 * Secure API Implementation
 * All endpoints protected with JWT authentication
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <winsock2.h>
#include <windows.h>
#include "api.h"
#include "auth.h"
#include "database.h"
#include "thumbnail.h"
#include "config.h"

/*
 * Extract Authorization header from HTTP request
 */
static int get_auth_header(const char *request, char *auth_header, size_t auth_size) {
    const char *auth_line = strstr(request, "Authorization:");
    if (!auth_line) {
        auth_line = strstr(request, "authorization:");
    }
    if (!auth_line) return -1;

    const char *line_end = strstr(auth_line, "\r\n");
    if (!line_end) return -1;

    const char *value_start = auth_line + 14; // Skip "Authorization:"
    while (*value_start == ' ') value_start++;

    size_t len = line_end - value_start;
    if (len >= auth_size) len = auth_size - 1;

    strncpy(auth_header, value_start, len);
    auth_header[len] = '\0';

    return 0;
}

/*
 * Authenticate request and get session info
 */
static int authenticate_request(const char *request, session_t *session) {
    char auth_header[256];
    char token[512];
    jwt_token_t decoded;

    // Get Authorization header
    if (get_auth_header(request, auth_header, sizeof(auth_header)) != 0) {
        return -1;
    }

    // Extract token
    if (extract_token_from_header(auth_header, token, sizeof(token)) != 0) {
        return -1;
    }

    // Validate JWT token
    if (validate_jwt_token(token, &decoded) != 0) {
        return -1;
    }

    // Fill session info
    session->user_id = decoded.user_id;
    session->is_admin = decoded.is_admin;
    session->expires_at = decoded.expires_at;

    return 0;
}

/*
 * Send unauthorized response
 */
static void send_unauthorized(SOCKET client_socket) {
    const char *response = "{\"success\":false,\"message\":\"Unauthorized\"}";
    char headers[1024];

    snprintf(headers, sizeof(headers),
        "HTTP/1.1 401 Unauthorized\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n",
        strlen(response));

    add_cors_headers(headers, sizeof(headers));
    add_security_headers(headers, sizeof(headers));
    strcat(headers, "\r\n");

    send(client_socket, headers, strlen(headers), 0);
    send(client_socket, response, strlen(response), 0);
}

/*
 * Safe JSON string parsing
 */
static int parse_json_string_safe(const char *json, const char *key, char *value, size_t value_size) {
    char search_key[128];
    snprintf(search_key, sizeof(search_key), "\"%s\":", key);

    const char *key_pos = strstr(json, search_key);
    if (!key_pos) return -1;

    const char *value_start = key_pos + strlen(search_key);
    while (*value_start == ' ' || *value_start == '\t') value_start++;

    if (*value_start != '"') return -1;
    value_start++;

    const char *value_end = strchr(value_start, '"');
    if (!value_end) return -1;

    size_t len = value_end - value_start;
    if (len >= value_size) len = value_size - 1;

    strncpy(value, value_start, len);
    value[len] = '\0';

    return 0;
}

/*
 * Handle login request with password hashing
 */
int handle_login_secure(SOCKET client_socket, const char *body) {
    char username[64];
    char password[128];
    char password_hash[256];
    char response[512];
    int user_id;
    int is_admin;

    // Parse request body
    if (parse_json_string_safe(body, "username", username, sizeof(username)) != 0 ||
        parse_json_string_safe(body, "password", password, sizeof(password)) != 0) {

        const char *error_response = "{\"success\":false,\"message\":\"Invalid request\"}";
        send_json_response(client_socket, 400, error_response, strlen(error_response));
        return -1;
    }

    // Get user from database
    if (db_get_user_by_username(username, &user_id, password_hash, sizeof(password_hash), &is_admin) != 0) {
        const char *error_response = "{\"success\":false,\"message\":\"Invalid credentials\"}";
        send_json_response(client_socket, 401, error_response, strlen(error_response));
        return -1;
    }

    // Verify password
    if (!verify_password(password, password_hash)) {
        const char *error_response = "{\"success\":false,\"message\":\"Invalid credentials\"}";
        send_json_response(client_socket, 401, error_response, strlen(error_response));
        return -1;
    }

    // Generate JWT token
    char *token = generate_jwt_token(user_id, is_admin);

    // Create session
    session_t new_session;
    create_session(user_id, is_admin, "127.0.0.1", &new_session);

    // Send success response with JWT token
    snprintf(response, sizeof(response),
        "{\"success\":true,\"userId\":%d,\"isAdmin\":%s,\"token\":\"%s\",\"sessionId\":\"%s\"}",
        user_id, is_admin ? "true" : "false", token, new_session.session_id);

    send_json_response(client_socket, 200, response, strlen(response));
    return 0;
}

/*
 * Handle protected video list request
 */
int handle_get_videos_secure(SOCKET client_socket, const char *request) {
    session_t session;

    // Authenticate request
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // Get video list
    char result[8192];
    if (db_get_video_list(result, sizeof(result)) != 0) {
        const char *error = "{\"success\":false,\"videos\":[]}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    // Send response
    char response[10240];
    snprintf(response, sizeof(response), "{\"success\":true,\"videos\":%s}", result);
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * Handle protected video info request
 */
int handle_get_video_info_secure(SOCKET client_socket, const char *body, const char *request) {
    session_t session;
    int video_id;

    // Authenticate request
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // Parse video ID safely
    char vid_str[32];
    if (parse_json_string_safe(body, "videoId", vid_str, sizeof(vid_str)) != 0) {
        video_id = atoi(body); // Fallback
    } else {
        video_id = atoi(vid_str);
    }

    // Get video info
    char result[2048];
    if (db_get_video_info(video_id, result, sizeof(result)) != 0) {
        const char *error = "{\"success\":false,\"message\":\"Video not found\"}";
        send_json_response(client_socket, 404, error, strlen(error));
        return -1;
    }

    // Send response
    char response[3072];
    snprintf(response, sizeof(response), "{\"success\":true,\"video\":%s}", result);
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * Handle protected delete video request (admin only)
 */
int handle_delete_video_secure(SOCKET client_socket, const char *body, const char *request) {
    session_t session;
    int video_id;
    char file_path[512];
    char thumb_path[512];

    // Authenticate request
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // Check admin permission
    if (!session.is_admin) {
        const char *error = "{\"success\":false,\"message\":\"Admin access required\"}";
        send_json_response(client_socket, 403, error, strlen(error));
        return -1;
    }

    // Parse video ID
    char vid_str[32];
    if (parse_json_string_safe(body, "videoId", vid_str, sizeof(vid_str)) != 0) {
        const char *error = "{\"success\":false,\"message\":\"Invalid request\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }
    video_id = atoi(vid_str);

    // Delete from database and get file paths
    if (db_delete_video(video_id, file_path, sizeof(file_path), thumb_path, sizeof(thumb_path)) != 0) {
        const char *error = "{\"success\":false,\"message\":\"Failed to delete video\"}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    // Delete physical files (with path validation)
    if (file_path[0]) {
        char safe_path[512];
        if (validate_path(file_path, safe_path, sizeof(safe_path)) == 0) {
            DeleteFileA(safe_path);
        }
    }

    if (thumb_path[0]) {
        char safe_path[512];
        if (validate_path(thumb_path, safe_path, sizeof(safe_path)) == 0) {
            DeleteFileA(safe_path);
        }
    }

    const char *success = "{\"success\":true,\"message\":\"Video deleted successfully\"}";
    send_json_response(client_socket, 200, success, strlen(success));

    return 0;
}

/*
 * Handle protected rename video request (admin only)
 */
int handle_rename_video_secure(SOCKET client_socket, const char *body, const char *request) {
    session_t session;
    int video_id;
    char new_title[256];

    // Authenticate request
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // Check admin permission
    if (!session.is_admin) {
        const char *error = "{\"success\":false,\"message\":\"Admin access required\"}";
        send_json_response(client_socket, 403, error, strlen(error));
        return -1;
    }

    // Parse request
    char vid_str[32];
    if (parse_json_string_safe(body, "videoId", vid_str, sizeof(vid_str)) != 0 ||
        parse_json_string_safe(body, "newTitle", new_title, sizeof(new_title)) != 0) {

        const char *error = "{\"success\":false,\"message\":\"Invalid request\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }
    video_id = atoi(vid_str);

    // Update in database
    if (db_rename_video(video_id, new_title) != 0) {
        const char *error = "{\"success\":false,\"message\":\"Failed to rename video\"}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    const char *success = "{\"success\":true,\"message\":\"Video renamed successfully\"}";
    send_json_response(client_socket, 200, success, strlen(success));

    return 0;
}

/*
 * Handle protected watch history save
 */
int handle_save_watch_history_secure(SOCKET client_socket, const char *body, const char *request) {
    session_t session;

    // Authenticate request
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // Parse request
    char vid_str[32];
    char pos_str[32];
    if (parse_json_string_safe(body, "videoId", vid_str, sizeof(vid_str)) != 0 ||
        parse_json_string_safe(body, "position", pos_str, sizeof(pos_str)) != 0) {

        const char *error = "{\"success\":false,\"message\":\"Invalid request\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    int video_id = atoi(vid_str);
    int position = atoi(pos_str);

    // Save to database
    if (db_save_watch_history(session.user_id, video_id, position) != 0) {
        const char *error = "{\"success\":false,\"message\":\"Failed to save watch history\"}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    const char *success = "{\"success\":true}";
    send_json_response(client_socket, 200, success, strlen(success));

    return 0;
}

/*
 * Handle protected watch history retrieval
 */
int handle_get_watch_history_secure(SOCKET client_socket, const char *request) {
    session_t session;

    // Authenticate request
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // Get watch history
    char result[4096];
    if (db_get_user_watch_history(session.user_id, result, sizeof(result)) != 0) {
        const char *error = "{\"success\":false,\"history\":[]}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    // Send response
    char response[5120];
    snprintf(response, sizeof(response), "{\"success\":true,\"history\":%s}", result);
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * Handle OPTIONS request for CORS preflight
 */
int handle_options_request(SOCKET client_socket) {
    char headers[1024];

    snprintf(headers, sizeof(headers),
        "HTTP/1.1 204 No Content\r\n");

    add_cors_headers(headers, sizeof(headers));
    strcat(headers, "\r\n");

    send(client_socket, headers, strlen(headers), 0);
    return 0;
}

/*
 * Send JSON response with security headers
 */
int send_json_response(SOCKET client_socket, int status_code, const char *json, size_t json_len) {
    char headers[2048];
    const char *status_text;

    switch (status_code) {
        case 200: status_text = "OK"; break;
        case 400: status_text = "Bad Request"; break;
        case 401: status_text = "Unauthorized"; break;
        case 403: status_text = "Forbidden"; break;
        case 404: status_text = "Not Found"; break;
        case 500: status_text = "Internal Server Error"; break;
        default: status_text = "Unknown"; break;
    }

    snprintf(headers, sizeof(headers),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n",
        status_code, status_text, json_len);

    add_cors_headers(headers, sizeof(headers));
    add_security_headers(headers, sizeof(headers));
    strcat(headers, "\r\n");

    send(client_socket, headers, strlen(headers), 0);
    send(client_socket, json, json_len, 0);

    return 0;
}

/*
 * Main API request handler with authentication
 */
int handle_api_request_secure(SOCKET client_socket, const char *path, const char *method,
                              const char *body, const char *full_request) {

    // Handle OPTIONS for CORS preflight
    if (strcmp(method, "OPTIONS") == 0) {
        return handle_options_request(client_socket);
    }

    // Public endpoints (no auth required)
    if (strcmp(path, "/api/login") == 0 && strcmp(method, "POST") == 0) {
        return handle_login_secure(client_socket, body);
    }

    if (strcmp(path, "/api/register") == 0 && strcmp(method, "POST") == 0) {
        return handle_register(client_socket, body);
    }

    // All other endpoints require authentication
    if (strcmp(path, "/api/videos") == 0 && strcmp(method, "GET") == 0) {
        return handle_get_videos_secure(client_socket, full_request);
    }

    if (strcmp(path, "/api/video/info") == 0 && strcmp(method, "POST") == 0) {
        return handle_get_video_info_secure(client_socket, body, full_request);
    }

    if (strcmp(path, "/api/video/delete") == 0 && strcmp(method, "DELETE") == 0) {
        return handle_delete_video_secure(client_socket, body, full_request);
    }

    if (strcmp(path, "/api/video/rename") == 0 && strcmp(method, "PUT") == 0) {
        return handle_rename_video_secure(client_socket, body, full_request);
    }

    if (strcmp(path, "/api/watch/save") == 0 && strcmp(method, "POST") == 0) {
        return handle_save_watch_history_secure(client_socket, body, full_request);
    }

    if (strcmp(path, "/api/watch/history") == 0 && strcmp(method, "GET") == 0) {
        return handle_get_watch_history_secure(client_socket, full_request);
    }

    // Unknown endpoint
    const char *error = "{\"success\":false,\"message\":\"Endpoint not found\"}";
    send_json_response(client_socket, 404, error, strlen(error));
    return -1;
}