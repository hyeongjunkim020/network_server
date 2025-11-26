/*
 * 보안 API 구현
 * 모든 엔드포인트는 JWT 인증으로 보호됨
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include "platform/platform_network.h"
#include "platform/platform_fs.h"
#include "api.h"
#include "api_utils.h"  // 새로운 유틸리티 헤더
#include "auth.h"
#include "database.h"
#include "thumbnail.h"
#include "config.h"
#include "path_utils.h"

// 관리자 핸들러 함수 선언
int handle_admin_get_users_secure(socket_t client_socket, const char *request);
int handle_admin_add_user_secure(socket_t client_socket, const char *body, const char *request);
int handle_admin_delete_user_secure(socket_t client_socket, const char *user_id_str, const char *request);
int handle_admin_update_user_admin_secure(socket_t client_socket, const char *user_id_str, const char *body, const char *request);
int handle_admin_reset_password_secure(socket_t client_socket, const char *user_id_str, const char *body, const char *request);
int handle_admin_get_videos_secure(socket_t client_socket, const char *request);
int handle_admin_delete_video_secure(socket_t client_socket, const char *video_id_str, const char *request);
int handle_admin_scan_videos_secure(socket_t client_socket, const char *request);
int handle_admin_stats_secure(socket_t client_socket, const char *request);

/*
 * HTTP 요청에서 Authorization 헤더 추출
 */
static int get_auth_header(const char *request, char *auth_header, size_t auth_size) {
    const char *auth_line = strstr(request, "Authorization:");
    if (!auth_line) {
        auth_line = strstr(request, "authorization:");
    }
    if (!auth_line) return -1;

    const char *line_end = strstr(auth_line, "\r\n");
    if (!line_end) return -1;

    const char *value_start = auth_line + 14; // "Authorization:" 건너뛰기
    while (*value_start == ' ') value_start++;

    size_t len = line_end - value_start;
    if (len >= auth_size) len = auth_size - 1;

    strncpy(auth_header, value_start, len);
    auth_header[len] = '\0';

    return 0;
}

/*
 * 요청 인증 및 세션 정보 가져오기
 */
int authenticate_request(const char *request, session_t *session) {
    char auth_header[256];
    char token[512];
    jwt_token_t decoded;

    // Authorization 헤더 가져오기
    if (get_auth_header(request, auth_header, sizeof(auth_header)) != 0) {
        return -1;
    }

    // 토큰 추출
    if (extract_token_from_header(auth_header, token, sizeof(token)) != 0) {
        return -1;
    }

    // JWT 토큰 검증
    if (validate_jwt_token(token, &decoded) != 0) {
        return -1;
    }

    // 세션 정보 설정
    session->user_id = decoded.user_id;
    session->is_admin = decoded.is_admin;
    session->expires_at = decoded.expires_at;

    return 0;
}

/*
 * 인증 실패 응답 전송
 */
static void send_unauthorized(socket_t client_socket) {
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

    platform_socket_send(client_socket, headers, (int)strlen(headers), 0);
    platform_socket_send(client_socket, response, (int)strlen(response), 0);
}

/*
 * 안전한 JSON 문자열 파싱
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
 * 비밀번호 해싱을 사용한 로그인 요청 처리
 */
int handle_login_secure(socket_t client_socket, const char *body) {
    char username[64];
    char password[128];
    char password_hash[256];
    char response[512];
    int user_id;
    int is_admin;

    // 요청 본문 검증 및 파싱
    if (!validate_credentials(body, username, sizeof(username), password, sizeof(password))) {
        return send_bad_request_response(client_socket, "Invalid credentials format");
    }

    // 데이터베이스에서 사용자 정보 가져오기
    if (db_get_user_by_username(username, &user_id, password_hash, sizeof(password_hash), &is_admin) != 0) {
        return send_error_response(client_socket, 401, "Invalid credentials");
    }

    // 비밀번호 검증
    if (!verify_password(password, password_hash)) {
        return send_error_response(client_socket, 401, "Invalid credentials");
    }

    // JWT 토큰 생성
    char *token = generate_jwt_token(user_id, is_admin);
    if (!token) {
        return send_server_error_response(client_socket, "Failed to generate JWT token");
    }

    // 세션 생성
    session_t new_session;
    create_session(user_id, is_admin, "127.0.0.1", &new_session);

    // JWT 토큰과 함께 성공 응답 전송
    snprintf(response, sizeof(response),
        "{\"success\":true,\"userId\":%d,\"isAdmin\":%s,\"token\":\"%s\",\"sessionId\":\"%s\"}",
        user_id, is_admin ? "true" : "false", token, new_session.session_id);

    send_json_response(client_socket, 200, response, strlen(response));

    // JWT token 메모리 해제
    free(token);

    return 0;
}

/*
 * 사용자 등록 요청 처리
 */
int handle_register_secure(socket_t client_socket, const char *body) {
    char username[64];
    char password[128];
    char password_hash[128];
    char response[256];

    // 요청 본문 검증 및 파싱
    if (!validate_credentials(body, username, sizeof(username), password, sizeof(password))) {
        return send_bad_request_response(client_socket, "Invalid registration data");
    }

    // bcrypt로 비밀번호 해싱
    if (hash_password(password, password_hash, sizeof(password_hash)) != 0) {
        return send_server_error_response(client_socket, "Password hashing failed");
    }

    // 해싱된 비밀번호로 사용자 생성 (is_admin 기본값 0)
    if (db_create_user(username, password_hash) != 0) {
        return send_conflict_response(client_socket, "User already exists");
    }

    // 성공 응답 전송
    snprintf(response, sizeof(response),
        "{\"success\":true,\"message\":\"User created successfully\",\"username\":\"%s\"}",
        username);

    send_json_response(client_socket, 201, response, strlen(response));
    return 0;
}

/*
 * 보호된 비디오 목록 요청 처리
 */
int handle_get_videos_secure(socket_t client_socket, const char *request) {
    session_t session;

    // 요청 인증
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // 비디오 목록 가져오기
    char result[8192];
    if (db_get_video_list(result, sizeof(result)) != 0) {
        const char *error = "{\"success\":false,\"videos\":[]}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    // 응답 전송
    char response[10240];
    snprintf(response, sizeof(response), "{\"success\":true,\"videos\":%s}", result);
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * 보호된 비디오 정보 요청 처리
 */
int handle_get_video_info_secure(socket_t client_socket, const char *body, const char *request) {
    session_t session;
    int video_id;

    // 요청 인증
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // 비디오 ID 파싱
    if (json_parse_int(body, "videoId", &video_id) != 0 || video_id <= 0) {
        const char *error = "{\"success\":false,\"message\":\"Invalid video ID\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 비디오 정보 가져오기
    char result[2048];
    if (db_get_video_info(video_id, result, sizeof(result)) != 0) {
        const char *error = "{\"success\":false,\"message\":\"Video not found\"}";
        send_json_response(client_socket, 404, error, strlen(error));
        return -1;
    }

    // 사용자의 시청 위치 가져오기
    int watch_position = db_get_watch_position(session.user_id, video_id);

    // 응답 전송 (시청 위치 포함)
    char response[3072];
    snprintf(response, sizeof(response), "{\"success\":true,\"video\":%s,\"watchPosition\":%d}", result, watch_position);
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * 보호된 비디오 삭제 요청 처리 (관리자 전용)
 */
int handle_delete_video_secure(socket_t client_socket, const char *body, const char *request) {
    session_t session;
    int video_id;
    char file_path[512];
    char thumb_path[512];

    // 관리자 권한 필요 - 매크로 사용
    REQUIRE_ADMIN(client_socket, request, &session);

    // 비디오 ID 파싱
    if (json_parse_int(body, "videoId", &video_id) != 0) {
        return send_bad_request_response(client_socket, "Invalid video ID");
    }

    // 데이터베이스에서 삭제하고 파일 경로 가져오기
    if (db_delete_video(video_id, file_path, sizeof(file_path), thumb_path, sizeof(thumb_path)) != 0) {
        return send_server_error_response(client_socket, "Failed to delete video");
    }

    extern server_config_t g_config;

    // 실제 파일 삭제 (경로 변환 포함)
    if (file_path[0]) {
        char resolved_path[512];
        if (resolve_public_storage_path(file_path, "public/videos", g_config.upload_dir,
                                        resolved_path, sizeof(resolved_path)) == 0) {
            platform_delete_file(resolved_path);
        }
    }

    if (thumb_path[0]) {
        char resolved_thumb[512];
        if (resolve_public_storage_path(thumb_path, "public/thumbnails", g_config.thumbnail_dir,
                                        resolved_thumb, sizeof(resolved_thumb)) == 0) {
            platform_delete_file(resolved_thumb);
        }
    }

    const char *success = "{\"success\":true,\"message\":\"Video deleted successfully\"}";
    send_json_response(client_socket, 200, success, strlen(success));

    return 0;
}

/*
 * 보호된 비디오 이름 변경 요청 처리 (관리자 전용)
 */
int handle_rename_video_secure(socket_t client_socket, const char *body, const char *request) {
    session_t session;
    int video_id;
    char new_title[256];

    // 요청 인증
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // 관리자 권한 확인
    if (!session.is_admin) {
        const char *error = "{\"success\":false,\"message\":\"Admin access required\"}";
        send_json_response(client_socket, 403, error, strlen(error));
        return -1;
    }

    // 요청 파싱
    if (json_parse_int(body, "videoId", &video_id) != 0 ||
        parse_json_string_safe(body, "newTitle", new_title, sizeof(new_title)) != 0 ||
        video_id <= 0) {
        const char *error = "{\"success\":false,\"message\":\"Invalid request\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 데이터베이스 업데이트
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
 * 보호된 시청 기록 저장 처리
 */
int handle_save_watch_history_secure(socket_t client_socket, const char *body, const char *request) {
    session_t session;

    // 요청 인증
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // 요청 파싱
    int video_id;
    double position;
    if (json_parse_int(body, "videoId", &video_id) != 0 ||
        json_parse_double(body, "position", &position) != 0) {

        const char *error = "{\"success\":false,\"message\":\"Invalid request\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 데이터베이스에 저장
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
 * 보호된 시청 기록 조회 처리
 */
int handle_get_watch_history_secure(socket_t client_socket, const char *request) {
    session_t session;

    // 요청 인증
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // 시청 기록 가져오기
    char result[4096];
    if (db_get_user_watch_history(session.user_id, result, sizeof(result)) != 0) {
        const char *error = "{\"success\":false,\"history\":[]}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    // 응답 전송
    char response[5120];
    snprintf(response, sizeof(response), "{\"success\":true,\"history\":%s}", result);
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * CORS preflight를 위한 OPTIONS 요청 처리
 */
int handle_options_request(socket_t client_socket) {
    char headers[1024];

    snprintf(headers, sizeof(headers),
        "HTTP/1.1 204 No Content\r\n");

    add_cors_headers(headers, sizeof(headers));
    strcat(headers, "\r\n");

    platform_socket_send(client_socket, headers, (int)strlen(headers), 0);
    return 0;
}

/*
 * 보안 헤더와 함께 JSON 응답 전송
 */
int send_json_response(socket_t client_socket, int status_code, const char *json, size_t json_len) {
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
#ifdef ENABLE_QUIC
    // Alt-Svc 헤더 추가 (QUIC/HTTP3 지원 광고)
    if (g_config.quic_enabled && g_config.quic_port > 0) {
        char alt_svc[128];
        snprintf(alt_svc, sizeof(alt_svc),
                 "Alt-Svc: h3=\":%d\"; ma=86400\r\n",
                 g_config.quic_port);
        size_t current_len = strlen(headers);
        size_t alt_svc_len = strlen(alt_svc);
        if (current_len + alt_svc_len < sizeof(headers)) {
            strcat(headers, alt_svc);
        }
    }
#endif
    strcat(headers, "\r\n");

    platform_socket_send(client_socket, headers, (int)strlen(headers), 0);
    platform_socket_send(client_socket, json, (int)json_len, 0);

    return 0;
}

/*
 * 인증이 포함된 메인 API 요청 핸들러
 */
int handle_api_request_secure(socket_t client_socket, const char *path, const char *method,
                              const char *body, const char *full_request) {

    // CORS preflight를 위한 OPTIONS 처리
    if (strcmp(method, "OPTIONS") == 0) {
        return handle_options_request(client_socket);
    }

    // 공개 엔드포인트 (인증 불필요)
    if (strcmp(path, "/api/login") == 0 && strcmp(method, "POST") == 0) {
        return handle_login_secure(client_socket, body);
    }

    if (strcmp(path, "/api/register") == 0 && strcmp(method, "POST") == 0) {
        return handle_register_secure(client_socket, body);
    }

    if (strcmp(path, "/api/logout") == 0 && strcmp(method, "POST") == 0) {
        return handle_logout_secure(client_socket, full_request);
    }

    // 나머지 모든 엔드포인트는 인증 필요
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

    if (strcmp(path, "/api/continue-watching") == 0 && strcmp(method, "GET") == 0) {
        return handle_continue_watching_secure(client_socket, full_request);
    }

    if (strcmp(path, "/api/history") == 0 && strcmp(method, "GET") == 0) {
        return handle_watch_history_secure(client_socket, full_request);
    }

    if (strcmp(path, "/api/files") == 0 && strcmp(method, "GET") == 0) {
        return handle_files_secure(client_socket, full_request);
    }

    if (strcmp(path, "/api/files/stats") == 0 && strcmp(method, "GET") == 0) {
        return handle_files_stats_secure(client_socket, full_request);
    }

    // watch-history 별칭 (프론트엔드 호환성)
    if (strcmp(path, "/api/watch-history") == 0 && strcmp(method, "POST") == 0) {
        return handle_save_watch_history_secure(client_socket, body, full_request);
    }

    // 업로드 엔드포인트 (관리자 전용)
    if (strcmp(path, "/api/upload") == 0 && strcmp(method, "POST") == 0) {
        size_t content_length = body ? strlen(body) : 0;
        return handle_upload_secure(client_socket, body, content_length, full_request);
    }

    // ============================================
    // 관리자 API 엔드포인트 라우팅
    // ============================================

    // 관리자 - 사용자 관리
    if (strcmp(path, "/api/admin/users") == 0 && strcmp(method, "GET") == 0) {
        return handle_admin_get_users_secure(client_socket, full_request);
    }

    if (strcmp(path, "/api/admin/users") == 0 && strcmp(method, "POST") == 0) {
        return handle_admin_add_user_secure(client_socket, body, full_request);
    }

    // /api/admin/users/:id 패턴 처리
    if (strncmp(path, "/api/admin/users/", 17) == 0) {
        const char *user_id = path + 17;  // "/api/admin/users/" 건너뛰기

        if (strcmp(method, "DELETE") == 0) {
            return handle_admin_delete_user_secure(client_socket, user_id, full_request);
        }

        // /api/admin/users/:id/admin 처리
        const char *rest = strchr(user_id, '/');
        if (rest && strcmp(rest, "/admin") == 0) {
            char id_str[32];
            size_t id_len = rest - user_id;
            if (id_len < sizeof(id_str)) {
                strncpy(id_str, user_id, id_len);
                id_str[id_len] = '\0';

                if (strcmp(method, "PUT") == 0) {
                    return handle_admin_update_user_admin_secure(client_socket, id_str, body, full_request);
                }
            }
        }

        // /api/admin/users/:id/password 처리
        if (rest && strcmp(rest, "/password") == 0) {
            char id_str[32];
            size_t id_len = rest - user_id;
            if (id_len < sizeof(id_str)) {
                strncpy(id_str, user_id, id_len);
                id_str[id_len] = '\0';

                if (strcmp(method, "PUT") == 0) {
                    return handle_admin_reset_password_secure(client_socket, id_str, body, full_request);
                }
            }
        }
    }

    // 관리자 - 영상 관리
    if (strcmp(path, "/api/admin/videos") == 0 && strcmp(method, "GET") == 0) {
        return handle_admin_get_videos_secure(client_socket, full_request);
    }

    if (strcmp(path, "/api/admin/videos/scan") == 0 && strcmp(method, "POST") == 0) {
        return handle_admin_scan_videos_secure(client_socket, full_request);
    }

    // /api/admin/videos/:id 패턴 처리
    if (strncmp(path, "/api/admin/videos/", 18) == 0) {
        const char *video_id = path + 18;  // "/api/admin/videos/" 건너뛰기

        // scan 엔드포인트가 아닌 경우만 처리
        if (strcmp(video_id, "scan") != 0 && strcmp(method, "DELETE") == 0) {
            return handle_admin_delete_video_secure(client_socket, video_id, full_request);
        }
    }

    // 관리자 - 통계
    if (strcmp(path, "/api/admin/stats") == 0 && strcmp(method, "GET") == 0) {
        return handle_admin_stats_secure(client_socket, full_request);
    }

    // /api/videos/:id/progress 패턴 처리
    if (strncmp(path, "/api/videos/", 12) == 0) {
        const char *rest = path + 12; // "/api/videos/" 건너뛰기
        char video_id[32];
        const char *slash = strchr(rest, '/');

        if (slash && strcmp(slash, "/progress") == 0) {
            // video_id 추출
            size_t id_len = slash - rest;
            if (id_len < sizeof(video_id)) {
                strncpy(video_id, rest, id_len);
                video_id[id_len] = '\0';
                return handle_video_progress_secure(client_socket, video_id, method, body, full_request);
            }
        }
    }

    // 알 수 없는 엔드포인트
    const char *error = "{\"success\":false,\"message\":\"Endpoint not found\"}";
    send_json_response(client_socket, 404, error, strlen(error));
    return -1;
}

/*
 * 이어보기 엔드포인트 처리
 * 사용자의 진행률이 90% 미만인 비디오 반환
 */
int handle_continue_watching_secure(socket_t client_socket, const char *request) {
    session_t session;

    // 요청 인증
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // 시청 진행률이 있는 비디오 가져오기
    sqlite3 *db;
    if (sqlite3_open_v2(g_config.db_path, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        const char *error = "{\"success\":false,\"message\":\"Database error\"}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    const char *sql = "SELECT v.video_id, v.title, v.description, v.file_path, v.thumbnail_path, "
                      "v.duration, w.position, w.last_watched "
                      "FROM videos v "
                      "INNER JOIN watch_history w ON v.video_id = w.video_id "
                      "WHERE w.user_id = ? AND w.position > 0 "
                      "AND (v.duration IS NULL OR v.duration <= 0 OR w.position < v.duration * 0.9) "
                      "ORDER BY w.last_watched DESC LIMIT 20";

    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        sqlite3_close(db);
        const char *error = "{\"success\":false,\"message\":\"Query error\"}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    sqlite3_bind_int(stmt, 1, session.user_id);

    // JSON 응답 구성
    char response[8192];
    char videos_json[7000];
    int offset = 0;
    offset += snprintf(videos_json + offset, sizeof(videos_json) - offset, "[");

    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) {
            offset += snprintf(videos_json + offset, sizeof(videos_json) - offset, ",");
        }
        first = 0;

        int video_id = sqlite3_column_int(stmt, 0);
        const char *title = (const char*)sqlite3_column_text(stmt, 1);
        const char *description = (const char*)sqlite3_column_text(stmt, 2);
        const char *file_path = (const char*)sqlite3_column_text(stmt, 3);
        const char *thumbnail_path = (const char*)sqlite3_column_text(stmt, 4);
        char normalized_file[512];
        char normalized_thumb[512];
        normalize_public_path(file_path, normalized_file, sizeof(normalized_file), "public/videos");
        normalize_public_path(thumbnail_path, normalized_thumb, sizeof(normalized_thumb), "public/thumbnails");
        int duration = sqlite3_column_int(stmt, 5);
        int position = sqlite3_column_int(stmt, 6);
        const char *last_watched = (const char*)sqlite3_column_text(stmt, 7);

        offset += snprintf(videos_json + offset, sizeof(videos_json) - offset,
                          "{\"video_id\":%d,\"title\":\"%s\",\"description\":\"%s\","
                          "\"file_path\":\"%s\",\"thumbnail_path\":\"%s\","
                          "\"duration\":%d,\"position\":%d,\"last_watched\":\"%s\","
                          "\"progress\":%.1f}",
                          video_id, title ? title : "", description ? description : "",
                          normalized_file[0] ? normalized_file : "",
                          normalized_thumb[0] ? normalized_thumb : "",
                          duration, position, last_watched ? last_watched : "",
                          duration > 0 ? (position * 100.0 / duration) : 0.0);
    }

    offset += snprintf(videos_json + offset, sizeof(videos_json) - offset, "]");

    sqlite3_finalize(stmt);
    sqlite3_close(db);

    snprintf(response, sizeof(response), "{\"success\":true,\"videos\":%s}", videos_json);
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * 시청 기록 엔드포인트 처리
 * 사용자의 전체 시청 기록 반환
 */
int handle_watch_history_secure(socket_t client_socket, const char *request) {
    // 기존 handle_get_watch_history_secure의 별칭
    return handle_get_watch_history_secure(client_socket, request);
}

/*
 * 비디오 진행률 엔드포인트 처리
 * GET: 비디오의 현재 진행률 가져오기
 * POST: 비디오 진행률 업데이트
 */
int handle_video_progress_secure(socket_t client_socket, const char *video_id,
                                 const char *method, const char *body,
                                 const char *request) {
    session_t session;

    // 요청 인증
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // video_id를 정수로 변환
    int vid = atoi(video_id);
    if (vid <= 0) {
        const char *error = "{\"success\":false,\"message\":\"Invalid video ID\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    if (strcmp(method, "GET") == 0) {
        // 비디오 진행률 가져오기
        sqlite3 *db;
        if (sqlite3_open_v2(g_config.db_path, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
            const char *error = "{\"success\":false,\"message\":\"Database error\"}";
            send_json_response(client_socket, 500, error, strlen(error));
            return -1;
        }

        const char *sql = "SELECT position, last_watched FROM watch_history "
                          "WHERE user_id = ? AND video_id = ?";

        sqlite3_stmt *stmt;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
            sqlite3_close(db);
            const char *error = "{\"success\":false,\"message\":\"Query error\"}";
            send_json_response(client_socket, 500, error, strlen(error));
            return -1;
        }

        sqlite3_bind_int(stmt, 1, session.user_id);
        sqlite3_bind_int(stmt, 2, vid);

        char response[512];
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            int position = sqlite3_column_int(stmt, 0);
            const char *last_watched = (const char*)sqlite3_column_text(stmt, 1);

            snprintf(response, sizeof(response),
                    "{\"success\":true,\"video_id\":%d,\"position\":%d,\"last_watched\":\"%s\"}",
                    vid, position, last_watched ? last_watched : "");
        } else {
            snprintf(response, sizeof(response),
                    "{\"success\":true,\"video_id\":%d,\"position\":0,\"last_watched\":null}",
                    vid);
        }

        sqlite3_finalize(stmt);
        sqlite3_close(db);

        send_json_response(client_socket, 200, response, strlen(response));

    } else if (strcmp(method, "POST") == 0) {
        // 비디오 진행률 업데이트
        // JSON 본문을 파싱하여 position 가져오기
        int position = 0;
        if (body) {
            // position을 위한 간단한 JSON 파싱
            const char *pos_str = strstr(body, "\"position\"");
            if (pos_str) {
                pos_str = strchr(pos_str, ':');
                if (pos_str) {
                    position = atoi(pos_str + 1);
                }
            }
        }

        // 시청 기록 업데이트 또는 삽입
        sqlite3 *db;
        if (sqlite3_open(g_config.db_path, &db) != SQLITE_OK) {
            const char *error = "{\"success\":false,\"message\":\"Database error\"}";
            send_json_response(client_socket, 500, error, strlen(error));
            return -1;
        }

        const char *sql = "INSERT OR REPLACE INTO watch_history "
                          "(user_id, video_id, position, last_watched) "
                          "VALUES (?, ?, ?, CURRENT_TIMESTAMP)";

        sqlite3_stmt *stmt;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
            sqlite3_close(db);
            const char *error = "{\"success\":false,\"message\":\"Update error\"}";
            send_json_response(client_socket, 500, error, strlen(error));
            return -1;
        }

        sqlite3_bind_int(stmt, 1, session.user_id);
        sqlite3_bind_int(stmt, 2, vid);
        sqlite3_bind_int(stmt, 3, position);

        char response[256];
        if (sqlite3_step(stmt) == SQLITE_DONE) {
            snprintf(response, sizeof(response),
                    "{\"success\":true,\"message\":\"Progress updated\",\"position\":%d}",
                    position);
            send_json_response(client_socket, 200, response, strlen(response));
        } else {
            const char *error = "{\"success\":false,\"message\":\"Failed to update progress\"}";
            send_json_response(client_socket, 500, error, strlen(error));
        }

        sqlite3_finalize(stmt);
        sqlite3_close(db);

    } else {
        const char *error = "{\"success\":false,\"message\":\"Method not allowed\"}";
        send_json_response(client_socket, 405, error, strlen(error));
        return -1;
    }

    return 0;
}

/*
 * 파일 업로드 핸들러
 * multipart/form-data 형식의 비디오 파일 업로드 처리
 */
int handle_upload_secure(socket_t client_socket, const char *body,
                         size_t content_length, const char *full_request) {
    session_t session;

    // 요청 인증
    if (authenticate_request(full_request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // 관리자 권한 확인
    if (!session.is_admin) {
        const char *error = "{\"success\":false,\"message\":\"Admin access required\"}";
        send_json_response(client_socket, 403, error, strlen(error));
        return -1;
    }

    // Content-Type 헤더 확인
    const char *content_type = strstr(full_request, "Content-Type:");
    if (!content_type) {
        const char *error = "{\"success\":false,\"message\":\"Content-Type header missing\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // multipart/form-data 확인
    if (!strstr(content_type, "multipart/form-data")) {
        const char *error = "{\"success\":false,\"message\":\"Expected multipart/form-data\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // TODO: multipart 파싱 및 파일 저장 로직 구현
    // 현재는 기본 응답만 반환
    const char *response = "{\"success\":true,\"message\":\"Upload endpoint ready\",\"note\":\"Implementation in progress\"}";
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * 로그아웃 요청 처리
 * JWT 토큰 무효화 및 세션 종료
 */
int handle_logout_secure(socket_t client_socket, const char *request) {
    session_t session;

    // 요청 인증 (선택적 - 로그아웃은 실패해도 괜찮음)
    if (authenticate_request(request, &session) == 0) {
        // 세션이 있으면 제거
        // TODO: 세션 테이블에서 제거
    }

    // 성공 응답 전송 (항상 성공)
    const char *response = "{\"success\":true,\"message\":\"Logged out successfully\"}";
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * 파일 목록 요청 처리
 * 비디오 파일 목록과 통계 반환
 */
int handle_files_secure(socket_t client_socket, const char *request) {
    session_t session;

    // 요청 인증
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // 관리자만 파일 목록 접근 가능
    if (!session.is_admin) {
        const char *error = "{\"success\":false,\"message\":\"Admin access required\"}";
        send_json_response(client_socket, 403, error, strlen(error));
        return -1;
    }

    // 비디오 디렉토리의 파일 목록 가져오기
    char response[8192];
    char files_json[7000];
    int offset = 0;

    offset += snprintf(files_json + offset, sizeof(files_json) - offset, "[");

    // TODO: 실제 파일 시스템에서 파일 목록 읽기
    // 현재는 샘플 데이터 반환
    offset += snprintf(files_json + offset, sizeof(files_json) - offset,
        "{\"name\":\"sample1.mp4\",\"size\":1048576,\"modified\":\"2025-11-13T00:00:00Z\"},"
        "{\"name\":\"sample2.mp4\",\"size\":2097152,\"modified\":\"2025-11-13T00:00:00Z\"}");

    offset += snprintf(files_json + offset, sizeof(files_json) - offset, "]");

    snprintf(response, sizeof(response),
        "{\"success\":true,\"files\":%s,\"total_size\":3145728,\"file_count\":2}",
        files_json);
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * 파일 통계 요청 처리
 */
int handle_files_stats_secure(socket_t client_socket, const char *request) {
    session_t session;

    // 요청 인증
    if (authenticate_request(request, &session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    // 통계 정보 반환
    const char *response = "{\"success\":true,\"total_files\":10,\"total_size\":104857600,"
                          "\"total_videos\":8,\"total_thumbnails\":8,\"disk_usage\":\"10%\"}";
    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * ============================================
 * 관리자 API 엔드포인트
 * ============================================
 */

/*
 * 관리자 권한 확인 헬퍼 함수
 */
static int require_admin(socket_t client_socket, const char *request, session_t *session) {
    if (authenticate_request(request, session) != 0) {
        send_unauthorized(client_socket);
        return -1;
    }

    if (!session->is_admin) {
        const char *response = "{\"success\":false,\"message\":\"Admin privileges required\"}";
        send_json_response(client_socket, 403, response, strlen(response));
        return -1;
    }

    return 0;
}

/*
 * 관리자 - 모든 사용자 목록
 */
int handle_admin_get_users_secure(socket_t client_socket, const char *request) {
    session_t session;

    if (require_admin(client_socket, request, &session) != 0) {
        return -1;
    }

    char result[8192];
    if (db_get_all_users(result, sizeof(result)) == 0) {
        char response[8500];
        snprintf(response, sizeof(response), "{\"success\":true,\"users\":%s}", result);
        send_json_response(client_socket, 200, response, strlen(response));
    } else {
        const char *error = "{\"success\":false,\"message\":\"Failed to get users\"}";
        send_json_response(client_socket, 500, error, strlen(error));
    }

    return 0;
}

/*
 * 관리자 - 사용자 추가
 */
int handle_admin_add_user_secure(socket_t client_socket, const char *body, const char *request) {
    session_t session;

    if (require_admin(client_socket, request, &session) != 0) {
        return -1;
    }

    // JSON 파싱
    char username[128], password[128], email[256];
    int is_admin = 0;

    if (parse_json_string_safe(body, "username", username, sizeof(username)) != 0 ||
        parse_json_string_safe(body, "password", password, sizeof(password)) != 0) {
        const char *error = "{\"success\":false,\"message\":\"Username and password required\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 이메일은 선택사항
    if (parse_json_string_safe(body, "email", email, sizeof(email)) != 0) {
        email[0] = '\0';
    }

    // is_admin 파싱 (선택사항)
    char admin_str[16];
    if (parse_json_string_safe(body, "is_admin", admin_str, sizeof(admin_str)) == 0) {
        is_admin = (strcmp(admin_str, "true") == 0 || strcmp(admin_str, "1") == 0) ? 1 : 0;
    }

    // 사용자 추가
    int user_id = db_add_user(username, password, email, is_admin);
    if (user_id > 0) {
        char response[512];
        snprintf(response, sizeof(response),
                 "{\"success\":true,\"message\":\"User created\",\"user_id\":%d}", user_id);
        send_json_response(client_socket, 200, response, strlen(response));
    } else {
        const char *error = "{\"success\":false,\"message\":\"Failed to create user\"}";
        send_json_response(client_socket, 500, error, strlen(error));
    }

    return 0;
}

/*
 * 관리자 - 사용자 삭제
 */
int handle_admin_delete_user_secure(socket_t client_socket, const char *user_id_str, const char *request) {
    session_t session;

    if (require_admin(client_socket, request, &session) != 0) {
        return -1;
    }

    int user_id = atoi(user_id_str);
    if (user_id <= 0) {
        const char *error = "{\"success\":false,\"message\":\"Invalid user ID\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 자기 자신 삭제 방지
    if (user_id == session.user_id) {
        const char *error = "{\"success\":false,\"message\":\"Cannot delete your own account\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 최소 1명 관리자 유지 확인
    char username[128], password_hash[256];
    int is_admin;
    if (db_get_user_by_id(user_id, username, sizeof(username),
                          password_hash, sizeof(password_hash), &is_admin) == 0) {
        if (is_admin && db_count_admin_users() <= 1) {
            const char *error = "{\"success\":false,\"message\":\"Cannot delete last admin\"}";
            send_json_response(client_socket, 400, error, strlen(error));
            return -1;
        }
    }

    // 사용자 삭제
    if (db_delete_user(user_id) == 0) {
        const char *response = "{\"success\":true,\"message\":\"User deleted\"}";
        send_json_response(client_socket, 200, response, strlen(response));
    } else {
        const char *error = "{\"success\":false,\"message\":\"Failed to delete user\"}";
        send_json_response(client_socket, 500, error, strlen(error));
    }

    return 0;
}

/*
 * 관리자 - 사용자 권한 업데이트
 */
int handle_admin_update_user_admin_secure(socket_t client_socket, const char *user_id_str,
                                          const char *body, const char *request) {
    session_t session;

    if (require_admin(client_socket, request, &session) != 0) {
        return -1;
    }

    int user_id = atoi(user_id_str);
    if (user_id <= 0) {
        const char *error = "{\"success\":false,\"message\":\"Invalid user ID\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // is_admin 값 파싱
    char admin_str[16];
    if (parse_json_string_safe(body, "is_admin", admin_str, sizeof(admin_str)) != 0) {
        const char *error = "{\"success\":false,\"message\":\"is_admin field required\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    int is_admin = (strcmp(admin_str, "true") == 0 || strcmp(admin_str, "1") == 0) ? 1 : 0;

    // 자기 자신의 관리자 권한 제거 방지
    if (user_id == session.user_id && !is_admin) {
        const char *error = "{\"success\":false,\"message\":\"Cannot remove your own admin status\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 최소 1명 관리자 유지 확인
    if (!is_admin) {
        char username[128], password_hash[256];
        int current_is_admin;
        if (db_get_user_by_id(user_id, username, sizeof(username),
                              password_hash, sizeof(password_hash), &current_is_admin) == 0) {
            if (current_is_admin && db_count_admin_users() <= 1) {
                const char *error = "{\"success\":false,\"message\":\"Cannot remove last admin\"}";
                send_json_response(client_socket, 400, error, strlen(error));
                return -1;
            }
        }
    }

    // 권한 업데이트
    if (db_update_user_admin_status(user_id, is_admin) == 0) {
        const char *response = "{\"success\":true,\"message\":\"User admin status updated\"}";
        send_json_response(client_socket, 200, response, strlen(response));
    } else {
        const char *error = "{\"success\":false,\"message\":\"Failed to update user\"}";
        send_json_response(client_socket, 500, error, strlen(error));
    }

    return 0;
}

/*
 * 관리자 - 사용자 비밀번호 재설정
 */
int handle_admin_reset_password_secure(socket_t client_socket, const char *user_id_str,
                                       const char *body, const char *request) {
    session_t session;

    if (require_admin(client_socket, request, &session) != 0) {
        return -1;
    }

    int user_id = atoi(user_id_str);
    if (user_id <= 0) {
        const char *error = "{\"success\":false,\"message\":\"Invalid user ID\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 새 비밀번호 파싱
    char new_password[128];
    if (parse_json_string_safe(body, "password", new_password, sizeof(new_password)) != 0) {
        const char *error = "{\"success\":false,\"message\":\"New password required\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 비밀번호 업데이트
    if (db_update_user_password(user_id, new_password) == 0) {
        const char *response = "{\"success\":true,\"message\":\"Password reset successful\"}";
        send_json_response(client_socket, 200, response, strlen(response));
    } else {
        const char *error = "{\"success\":false,\"message\":\"Failed to reset password\"}";
        send_json_response(client_socket, 500, error, strlen(error));
    }

    return 0;
}

/*
 * 관리자 - 영상 목록 (상세)
 */
int handle_admin_get_videos_secure(socket_t client_socket, const char *request) {
    session_t session;

    if (require_admin(client_socket, request, &session) != 0) {
        return -1;
    }

    char result[16384];
    if (db_get_all_videos_detailed(result, sizeof(result)) == 0) {
        char response[16500];
        snprintf(response, sizeof(response), "{\"success\":true,\"videos\":%s}", result);
        send_json_response(client_socket, 200, response, strlen(response));
    } else {
        const char *error = "{\"success\":false,\"message\":\"Failed to get videos\"}";
        send_json_response(client_socket, 500, error, strlen(error));
    }

    return 0;
}

/*
 * 관리자 - 영상 삭제 (DB에서만)
 */
int handle_admin_delete_video_secure(socket_t client_socket, const char *video_id_str, const char *request) {
    session_t session;

    if (require_admin(client_socket, request, &session) != 0) {
        return -1;
    }

    int video_id = atoi(video_id_str);
    if (video_id <= 0) {
        const char *error = "{\"success\":false,\"message\":\"Invalid video ID\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 영상 DB에서 제거
    if (db_remove_video(video_id) == 0) {
        const char *response = "{\"success\":true,\"message\":\"Video removed from database\"}";
        send_json_response(client_socket, 200, response, strlen(response));
        printf("[Admin] 영상 DB 제거: ID %d (파일은 유지됨)\n", video_id);
    } else {
        const char *error = "{\"success\":false,\"message\":\"Failed to remove video\"}";
        send_json_response(client_socket, 500, error, strlen(error));
    }

    return 0;
}

/*
 * 관리자 - 영상 스캔
 */
int handle_admin_scan_videos_secure(socket_t client_socket, const char *request) {
    session_t session;
    extern server_config_t g_config;
#ifdef _WIN32
    extern int scan_and_register_videos_win(const char *video_dir, const char *thumbnail_dir);
#endif

    if (require_admin(client_socket, request, &session) != 0) {
        return -1;
    }

    printf("[Admin] 영상 폴더 스캔 요청 (사용자 ID: %d)\n", session.user_id);

    // 폴더 스캔 및 DB 동기화
    int count =
#ifdef _WIN32
        scan_and_register_videos_win(g_config.upload_dir, g_config.thumbnail_dir);
#else
        scan_and_register_videos(g_config.upload_dir, g_config.thumbnail_dir);
#endif

    char response[256];
    if (count >= 0) {
        snprintf(response, sizeof(response),
                 "{\"success\":true,\"message\":\"Scan completed\",\"videos_added\":%d}", count);
        send_json_response(client_socket, 200, response, strlen(response));
    } else {
        const char *error = "{\"success\":false,\"message\":\"Scan failed\"}";
        send_json_response(client_socket, 500, error, strlen(error));
    }

    return 0;
}

/*
 * 관리자 - 시스템 통계
 */
int handle_admin_stats_secure(socket_t client_socket, const char *request) {
    session_t session;

    if (require_admin(client_socket, request, &session) != 0) {
        return -1;
    }

    char result[1024];
    if (db_get_system_stats(result, sizeof(result)) == 0) {
        char response[1200];
        snprintf(response, sizeof(response), "{\"success\":true,\"stats\":%s}", result);
        send_json_response(client_socket, 200, response, strlen(response));
    } else {
        const char *error = "{\"success\":false,\"message\":\"Failed to get stats\"}";
        send_json_response(client_socket, 500, error, strlen(error));
    }

    return 0;
}
