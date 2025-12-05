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

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_API
#include "logger.h"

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
 * HTTP 요청에서 특정 헤더 값 추출 (제네릭)
 * header_name 예: "X-CSRF-Token", "Content-Type"
 */
static int get_header_value(const char *request, const char *header_name, char *value, size_t value_size) {
    if (!request || !header_name || !value || value_size == 0) return -1;

    // HTTP 헤더 섹션의 끝 찾기 (본문과 분리)
    // 헤더는 \r\n\r\n 이전까지만 검색해야 함 (본문의 Content-Type과 혼동 방지)
    const char *header_end = strstr(request, "\r\n\r\n");
    size_t search_len = header_end ? (size_t)(header_end - request) : strlen(request);

    // 대소문자 구분 없이 검색
    char pattern[128];
    snprintf(pattern, sizeof(pattern), "%s:", header_name);

    // 헤더 섹션 내에서만 검색
    const char *header_line = NULL;
    const char *search_ptr = request;
    while (search_ptr < request + search_len) {
        const char *found = strstr(search_ptr, pattern);
        if (found && found < request + search_len) {
            header_line = found;
            break;
        }
        break;
    }

    if (!header_line) {
        // 소문자로도 시도
        char lower_pattern[128];
        size_t len = strlen(header_name);
        for (size_t i = 0; i < len && i < sizeof(lower_pattern) - 2; i++) {
            lower_pattern[i] = (header_name[i] >= 'A' && header_name[i] <= 'Z')
                ? header_name[i] + 32 : header_name[i];
        }
        lower_pattern[len] = ':';
        lower_pattern[len + 1] = '\0';

        search_ptr = request;
        while (search_ptr < request + search_len) {
            const char *found = strstr(search_ptr, lower_pattern);
            if (found && found < request + search_len) {
                header_line = found;
                break;
            }
            break;
        }
    }
    if (!header_line) return -1;

    const char *line_end = strstr(header_line, "\r\n");
    if (!line_end) return -1;

    // 헤더 이름과 ':' 건너뛰기
    const char *value_start = strchr(header_line, ':');
    if (!value_start || value_start >= line_end) return -1;
    value_start++;  // ':' 건너뛰기
    while (*value_start == ' ' && value_start < line_end) value_start++;

    size_t copy_len = line_end - value_start;
    if (copy_len >= value_size) copy_len = value_size - 1;

    strncpy(value, value_start, copy_len);
    value[copy_len] = '\0';

    return 0;
}

/*
 * 클라이언트 IP 주소 추출
 * 우선순위: X-Forwarded-For > X-Real-IP > getpeername
 * 프록시/로드밸런서 환경에서 실제 클라이언트 IP를 얻기 위함
 */
static void get_client_ip(socket_t sock, const char *full_request, char *ip_out, size_t ip_len) {
    if (!ip_out || ip_len == 0) return;
    ip_out[0] = '\0';

    // 1. X-Forwarded-For 헤더 확인 (프록시 환경)
    char xff[256] = {0};
    if (full_request && get_header_value(full_request, "X-Forwarded-For", xff, sizeof(xff)) == 0 && xff[0]) {
        // 첫 번째 IP 추출 (콤마로 분리된 경우: "client, proxy1, proxy2")
        char *comma = strchr(xff, ',');
        if (comma) *comma = '\0';
        // 앞뒤 공백 제거
        char *start = xff;
        while (*start == ' ') start++;
        char *end = start + strlen(start) - 1;
        while (end > start && *end == ' ') *end-- = '\0';
        strncpy(ip_out, start, ip_len - 1);
        ip_out[ip_len - 1] = '\0';
        return;
    }

    // 2. X-Real-IP 헤더 확인
    char xri[64] = {0};
    if (full_request && get_header_value(full_request, "X-Real-IP", xri, sizeof(xri)) == 0 && xri[0]) {
        strncpy(ip_out, xri, ip_len - 1);
        ip_out[ip_len - 1] = '\0';
        return;
    }

    // 3. 소켓에서 직접 추출 (getpeername)
    struct sockaddr_in addr;
    socklen_t addr_len = sizeof(addr);
    if (getpeername(sock, (struct sockaddr*)&addr, &addr_len) == 0) {
        inet_ntop(AF_INET, &addr.sin_addr, ip_out, (socklen_t)ip_len);
        return;
    }

    // 4. 실패 시 기본값
    strncpy(ip_out, "unknown", ip_len - 1);
    ip_out[ip_len - 1] = '\0';
}

/*
 * HTTP 요청에서 Cookie 헤더 추출
 */
static int get_cookie_header(const char *request, char *cookie_header, size_t cookie_size) {
    const char *cookie_line = strstr(request, "Cookie:");
    if (!cookie_line) {
        cookie_line = strstr(request, "cookie:");
    }
    if (!cookie_line) return -1;

    const char *line_end = strstr(cookie_line, "\r\n");
    if (!line_end) return -1;

    const char *value_start = cookie_line + 7; // "Cookie:" 건너뛰기
    while (*value_start == ' ') value_start++;

    size_t len = line_end - value_start;
    if (len >= cookie_size) len = cookie_size - 1;

    strncpy(cookie_header, value_start, len);
    cookie_header[len] = '\0';

    return 0;
}

/*
 * 요청 인증 및 세션 정보 가져오기
 * 1) Authorization 헤더 우선 확인
 * 2) Cookie에서 JWT 추출 (HttpOnly 쿠키 지원)
 */
int authenticate_request(const char *request, session_t *session) {
    char token[512] = {0};
    jwt_token_t decoded;

    // 방법 1: Authorization 헤더에서 토큰 추출 (하위 호환성)
    char auth_header[256];
    if (get_auth_header(request, auth_header, sizeof(auth_header)) == 0) {
        if (extract_token_from_header(auth_header, token, sizeof(token)) == 0) {
            // Authorization 헤더에서 토큰을 찾음
        }
    }

    // 방법 2: Cookie에서 JWT 추출 (HttpOnly 쿠키 지원)
    if (token[0] == '\0') {
        char cookie_header[1024];
        if (get_cookie_header(request, cookie_header, sizeof(cookie_header)) == 0) {
            if (extract_cookie_value(cookie_header, "jwt", token, sizeof(token)) != 0) {
                return -1;  // 토큰을 찾을 수 없음
            }
        } else {
            return -1;  // 인증 정보 없음
        }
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

    add_cors_headers(headers, sizeof(headers), NULL);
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
int handle_login_secure(socket_t client_socket, const char *body, const char *full_request) {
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

    // CSRF 토큰 생성
    char csrf_token[65];
    if (generate_csrf_token(csrf_token, sizeof(csrf_token)) != 0) {
        free(token);
        return send_server_error_response(client_socket, "Failed to generate CSRF token");
    }

    // 클라이언트 IP 추출 (프록시 환경 지원)
    char client_ip[64] = {0};
    get_client_ip(client_socket, full_request, client_ip, sizeof(client_ip));

    // 세션 생성
    session_t new_session;
    create_session(user_id, is_admin, client_ip, &new_session);

    // JSON 응답 본문 (하위 호환성 유지: 토큰도 본문에 포함)
    snprintf(response, sizeof(response),
        "{\"success\":true,\"userId\":%d,\"isAdmin\":%s,\"token\":\"%s\",\"sessionId\":\"%s\",\"csrfToken\":\"%s\"}",
        user_id, is_admin ? "true" : "false", token, new_session.session_id, csrf_token);

    // Set-Cookie 헤더 포함 응답 전송
    char headers[2048];
    snprintf(headers, sizeof(headers),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n",
        strlen(response));

    // JWT 쿠키 추가 (HttpOnly)
    add_jwt_cookie_header(headers, sizeof(headers), token, g_config.jwt_expiry_seconds);
    // CSRF 쿠키 추가 (JavaScript에서 읽을 수 있도록)
    add_csrf_cookie_header(headers, sizeof(headers), csrf_token, g_config.jwt_expiry_seconds);
    add_cors_headers(headers, sizeof(headers), extract_origin_header(full_request));
    add_security_headers(headers, sizeof(headers));
    strcat(headers, "\r\n");

    platform_socket_send(client_socket, headers, (int)strlen(headers), 0);
    platform_socket_send(client_socket, response, (int)strlen(response), 0);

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
    REQUIRE_AUTH(client_socket, request, &session);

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
    REQUIRE_AUTH(client_socket, request, &session);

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
 * DB 삭제 후 파일 삭제 (파일 삭제 실패 시 경고 로깅)
 */
int handle_delete_video_secure(socket_t client_socket, const char *body, const char *request) {
    session_t session;
    int video_id;
    char file_path[512] = {0};
    char thumb_path[512] = {0};
    int file_delete_failed = 0;

    // 관리자 권한 필요 - 매크로 사용
    REQUIRE_ADMIN(client_socket, request, &session);

    // 비디오 ID 파싱
    if (json_parse_int(body, "videoId", &video_id) != 0) {
        return send_bad_request_response(client_socket, "Invalid video ID");
    }

    // 데이터베이스에서 삭제하고 파일 경로 가져오기
    int db_result = db_delete_video(video_id, file_path, sizeof(file_path), thumb_path, sizeof(thumb_path));
    if (db_result != 0) {
        if (db_result == -2) {
            return send_not_found_response(client_socket, "비디오");
        }
        return send_server_error_response(client_socket, "Failed to delete video from database");
    }

    extern server_config_t g_config;

    // 실제 비디오 파일 삭제 (경로 변환 포함)
    if (file_path[0]) {
        char resolved_path[512];
        if (resolve_public_storage_path(file_path, "public/videos", g_config.upload_dir,
                                        resolved_path, sizeof(resolved_path)) == 0) {
            if (platform_delete_file(resolved_path) != 0) {
                log_warn("비디오 파일 삭제 실패 (수동 정리 필요): %s", resolved_path);
                file_delete_failed = 1;
            } else {
                log_info("비디오 파일 삭제 완료: %s", resolved_path);
            }
        } else {
            log_warn("비디오 파일 경로 해석 실패: %s", file_path);
            file_delete_failed = 1;
        }
    }

    // 썸네일 파일 삭제
    if (thumb_path[0]) {
        char resolved_thumb[512];
        if (resolve_public_storage_path(thumb_path, "public/thumbnails", g_config.thumbnail_dir,
                                        resolved_thumb, sizeof(resolved_thumb)) == 0) {
            if (platform_delete_file(resolved_thumb) != 0) {
                log_warn("썸네일 파일 삭제 실패 (수동 정리 필요): %s", resolved_thumb);
                file_delete_failed = 1;
            } else {
                log_info("썸네일 파일 삭제 완료: %s", resolved_thumb);
            }
        } else {
            log_warn("썸네일 파일 경로 해석 실패: %s", thumb_path);
        }
    }

    // 응답 (파일 삭제 실패 시 경고 포함)
    if (file_delete_failed) {
        const char *warning = "{\"success\":true,\"message\":\"Video deleted from database. Some files may require manual cleanup.\",\"warning\":\"file_cleanup_needed\"}";
        send_json_response(client_socket, 200, warning, strlen(warning));
    } else {
        const char *success = "{\"success\":true,\"message\":\"Video deleted successfully\"}";
        send_json_response(client_socket, 200, success, strlen(success));
    }

    return 0;
}

/*
 * 보호된 비디오 이름 변경 요청 처리 (관리자 전용)
 */
int handle_rename_video_secure(socket_t client_socket, const char *body, const char *request) {
    session_t session;
    int video_id;
    char new_title[256];
    REQUIRE_ADMIN(client_socket, request, &session);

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
    REQUIRE_AUTH(client_socket, request, &session);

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
    REQUIRE_AUTH(client_socket, request, &session);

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
int handle_options_request(socket_t client_socket, const char *full_request) {
    char headers[1024];

    snprintf(headers, sizeof(headers),
        "HTTP/1.1 204 No Content\r\n");

    add_cors_headers(headers, sizeof(headers), extract_origin_header(full_request));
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

    add_cors_headers(headers, sizeof(headers), NULL);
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
        return handle_options_request(client_socket, full_request);
    }

    // 공개 엔드포인트 (인증 불필요)
    if (strcmp(path, "/api/login") == 0 && strcmp(method, "POST") == 0) {
        return handle_login_secure(client_socket, body, full_request);
    }

    if (strcmp(path, "/api/register") == 0 && strcmp(method, "POST") == 0) {
        return handle_register_secure(client_socket, body);
    }

    // ===== CSRF 토큰 검증 (POST/PUT/DELETE 요청) =====
    // login, register는 위에서 이미 처리됨 (CSRF 토큰 없음)
    if (strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0 || strcmp(method, "DELETE") == 0) {
        // 1. Cookie에서 csrf_token 추출
        char cookie_header[1024] = {0};
        char cookie_csrf[128] = {0};
        if (get_cookie_header(full_request, cookie_header, sizeof(cookie_header)) == 0) {
            extract_cookie_value(cookie_header, "csrf_token", cookie_csrf, sizeof(cookie_csrf));
        }

        // 2. 헤더에서 X-CSRF-Token 추출
        char header_csrf[128] = {0};
        get_header_value(full_request, "X-CSRF-Token", header_csrf, sizeof(header_csrf));

        // 3. 검증 (두 토큰이 모두 있고 일치해야 함)
        if (!verify_csrf_token(cookie_csrf, header_csrf)) {
            log_warn("CSRF 토큰 검증 실패: cookie=[%.8s...], header=[%.8s...], cookie_len=%zu, header_len=%zu",
                     cookie_csrf[0] ? cookie_csrf : "없음",
                     header_csrf[0] ? header_csrf : "없음",
                     strlen(cookie_csrf),
                     strlen(header_csrf));
            const char *error = "{\"success\":false,\"message\":\"CSRF token validation failed\"}";
            send_json_response(client_socket, 403, error, strlen(error));
            return 0;
        }
    }
    // ===== CSRF 검증 끝 =====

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
        // Content-Length 헤더에서 실제 길이 파싱 (바이너리 데이터는 strlen 사용 불가)
        char cl_value[32];
        size_t content_length = 0;
        if (get_header_value(full_request, "Content-Length", cl_value, sizeof(cl_value)) == 0) {
            content_length = (size_t)strtoul(cl_value, NULL, 10);
        }
        // body 포인터 위치 계산 (헤더 끝 이후)
        const char *body_start = strstr(full_request, "\r\n\r\n");
        if (body_start) {
            body_start += 4;  // "\r\n\r\n" 건너뛰기
            return handle_upload_secure(client_socket, body_start, content_length, full_request);
        }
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
    REQUIRE_AUTH(client_socket, request, &session);

    // 시청 진행률이 있는 비디오 가져오기 (DB 풀 사용)
    db_pool_t *pool = db_get_pool();
    if (!pool) {
        const char *error = "{\"success\":false,\"message\":\"Database pool not initialized\"}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    sqlite3 *db = db_pool_acquire(pool);
    if (!db) {
        const char *error = "{\"success\":false,\"message\":\"Database connection unavailable\"}";
        send_json_response(client_socket, 503, error, strlen(error));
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
        db_pool_release(pool, db);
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

        // JSON Injection 방지: 문자열 이스케이프 적용
        char escaped_title[512];
        char escaped_desc[1024];
        char escaped_last_watched[64];
        json_escape_string(title, escaped_title, sizeof(escaped_title));
        json_escape_string(description, escaped_desc, sizeof(escaped_desc));
        json_escape_string(last_watched, escaped_last_watched, sizeof(escaped_last_watched));

        offset += snprintf(videos_json + offset, sizeof(videos_json) - offset,
                          "{\"video_id\":%d,\"title\":\"%s\",\"description\":\"%s\","
                          "\"file_path\":\"%s\",\"thumbnail_path\":\"%s\","
                          "\"duration\":%d,\"position\":%d,\"last_watched\":\"%s\","
                          "\"progress\":%.1f}",
                          video_id, escaped_title, escaped_desc,
                          normalized_file[0] ? normalized_file : "",
                          normalized_thumb[0] ? normalized_thumb : "",
                          duration, position, escaped_last_watched,
                          duration > 0 ? (position * 100.0 / duration) : 0.0);
    }

    offset += snprintf(videos_json + offset, sizeof(videos_json) - offset, "]");

    sqlite3_finalize(stmt);
    db_pool_release(pool, db);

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
    REQUIRE_AUTH(client_socket, request, &session);

    // video_id를 정수로 변환
    int vid = atoi(video_id);
    if (vid <= 0) {
        const char *error = "{\"success\":false,\"message\":\"Invalid video ID\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // DB 풀에서 연결 획득
    db_pool_t *pool = db_get_pool();
    if (!pool) {
        const char *error = "{\"success\":false,\"message\":\"Database pool not initialized\"}";
        send_json_response(client_socket, 500, error, strlen(error));
        return -1;
    }

    sqlite3 *db = db_pool_acquire(pool);
    if (!db) {
        const char *error = "{\"success\":false,\"message\":\"Database connection unavailable\"}";
        send_json_response(client_socket, 503, error, strlen(error));
        return -1;
    }

    if (strcmp(method, "GET") == 0) {
        // 비디오 진행률 가져오기
        const char *sql = "SELECT position, last_watched FROM watch_history "
                          "WHERE user_id = ? AND video_id = ?";

        sqlite3_stmt *stmt;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
            db_pool_release(pool, db);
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
        db_pool_release(pool, db);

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
        const char *sql = "INSERT OR REPLACE INTO watch_history "
                          "(user_id, video_id, position, last_watched) "
                          "VALUES (?, ?, ?, CURRENT_TIMESTAMP)";

        sqlite3_stmt *stmt;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
            db_pool_release(pool, db);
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
        db_pool_release(pool, db);

    } else {
        db_pool_release(pool, db);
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
    REQUIRE_ADMIN(client_socket, full_request, &session);

    // Content-Type 헤더 확인 (대소문자 구분 없이 - HTTP/2, Cloudflare 프록시 호환)
    char content_type_str[512];
    if (get_header_value(full_request, "Content-Type", content_type_str, sizeof(content_type_str)) != 0) {
        log_error("[UPLOAD DEBUG] Content-Type header not found in request");
        const char *error = "{\"success\":false,\"message\":\"Content-Type header missing\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 디버그: 실제 수신된 Content-Type 값 로깅
    log_info("[UPLOAD DEBUG] Received Content-Type: '%s'", content_type_str);

    // multipart/form-data 확인 (대소문자 구분 없이 - RFC 2045: MIME 타입은 case-insensitive)
    // content_type_str을 소문자로 변환하여 비교
    char content_type_lower[512];
    size_t ct_len = strlen(content_type_str);
    if (ct_len >= sizeof(content_type_lower)) ct_len = sizeof(content_type_lower) - 1;
    for (size_t i = 0; i < ct_len; i++) {
        content_type_lower[i] = (char)tolower((unsigned char)content_type_str[i]);
    }
    content_type_lower[ct_len] = '\0';

    // 디버그: 소문자 변환 결과 로깅
    log_info("[UPLOAD DEBUG] Lowercase Content-Type: '%s'", content_type_lower);

    if (!strstr(content_type_lower, "multipart/form-data")) {
        log_error("[UPLOAD DEBUG] multipart/form-data not found in Content-Type");
        const char *error = "{\"success\":false,\"message\":\"Expected multipart/form-data\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    log_info("[UPLOAD DEBUG] Content-Type validation passed");

    // multipart.c의 handle_upload_multipart 호출
    extern int handle_upload_multipart(socket_t, const char*, const char*, size_t, const char*);
    return handle_upload_multipart(client_socket, content_type_str, body, content_length, full_request);
}

/*
 * 로그아웃 요청 처리
 * JWT 토큰 무효화 및 세션 종료
 * Phase 7: HttpOnly 쿠키 클리어 추가
 */
int handle_logout_secure(socket_t client_socket, const char *request) {
    session_t session;

    // 요청 인증 (선택적 - 로그아웃은 실패해도 괜찮음)
    if (authenticate_request(request, &session) == 0) {
        // 세션 테이블에서 제거
        delete_session(session.session_id);
    }

    // 응답 헤더 빌드 (쿠키 클리어 포함)
    char headers[2048];
    snprintf(headers, sizeof(headers),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/json\r\n");

    // 쿠키 클리어 헤더 추가
    add_clear_cookies_header(headers, sizeof(headers));
    add_cors_headers(headers, sizeof(headers), extract_origin_header(request));
    add_security_headers(headers, sizeof(headers));

    const char *response_body = "{\"success\":true,\"message\":\"Logged out successfully\"}";
    size_t body_len = strlen(response_body);

    // Content-Length 추가 및 헤더 종료
    char content_length[64];
    snprintf(content_length, sizeof(content_length), "Content-Length: %zu\r\n\r\n", body_len);
    strncat(headers, content_length, sizeof(headers) - strlen(headers) - 1);

    // 헤더 전송
    platform_socket_send(client_socket, headers, (int)strlen(headers), 0);

    // 바디 전송
    platform_socket_send(client_socket, response_body, (int)body_len, 0);

    return 0;
}

/*
 * 파일 목록 콜백 데이터 구조
 */
typedef struct {
    char *buffer;
    size_t buffer_size;
    size_t offset;
    int count;
    long long total_size;
    const char *base_dir;
} file_list_context_t;

/*
 * 파일 목록 콜백 함수
 */
static int file_list_callback(const char *filename, void *user_data) {
    file_list_context_t *ctx = (file_list_context_t *)user_data;
    if (!ctx || !filename) return -1;

    // 숨김 파일 및 디렉토리 건너뛰기
    if (filename[0] == '.') return 0;

    // 비디오 확장자 확인
    const char *ext = strrchr(filename, '.');
    if (!ext) return 0;

    int is_video = (strcasecmp(ext, ".mp4") == 0 || strcasecmp(ext, ".mkv") == 0 ||
                   strcasecmp(ext, ".avi") == 0 || strcasecmp(ext, ".mov") == 0 ||
                   strcasecmp(ext, ".webm") == 0);
    if (!is_video) return 0;

    // 파일 전체 경로 생성
    char full_path[512];
    snprintf(full_path, sizeof(full_path), "%s/%s", ctx->base_dir, filename);

    // 파일 크기 가져오기
    long long file_size = platform_get_file_size(full_path);
    if (file_size < 0) file_size = 0;

    ctx->total_size += file_size;

    // JSON 항목 추가
    if (ctx->offset < ctx->buffer_size - 200) {
        if (ctx->count > 0) {
            ctx->buffer[ctx->offset++] = ',';
        }
        int written = snprintf(ctx->buffer + ctx->offset, ctx->buffer_size - ctx->offset,
            "{\"name\":\"%s\",\"size\":%lld}", filename, file_size);
        if (written > 0) {
            ctx->offset += written;
            ctx->count++;
        }
    }

    return 0;
}

/*
 * 파일 목록 요청 처리
 * 비디오 파일 목록과 통계 반환
 */
int handle_files_secure(socket_t client_socket, const char *request) {
    session_t session;
    REQUIRE_ADMIN(client_socket, request, &session);

    // 파일 목록 버퍼 준비
    char files_json[16384];
    files_json[0] = '[';

    file_list_context_t ctx = {
        .buffer = files_json + 1,  // '[' 다음부터 시작
        .buffer_size = sizeof(files_json) - 2,  // ']' + '\0' 공간
        .offset = 0,
        .count = 0,
        .total_size = 0,
        .base_dir = g_config.upload_dir
    };

    // 디렉토리 순회
    platform_list_directory(g_config.upload_dir, file_list_callback, &ctx);

    // JSON 배열 닫기
    files_json[ctx.offset + 1] = ']';
    files_json[ctx.offset + 2] = '\0';

    // 응답 생성
    char response[20000];
    snprintf(response, sizeof(response),
        "{\"success\":true,\"files\":%s,\"total_size\":%lld,\"file_count\":%d}",
        files_json, ctx.total_size, ctx.count);

    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * 통계 콜백 데이터 구조
 */
typedef struct {
    int video_count;
    int thumbnail_count;
    long long total_size;
    const char *base_dir;
} stats_context_t;

/*
 * 통계 콜백 함수
 */
static int stats_callback(const char *filename, void *user_data) {
    stats_context_t *ctx = (stats_context_t *)user_data;
    if (!ctx || !filename || filename[0] == '.') return 0;

    const char *ext = strrchr(filename, '.');
    if (!ext) return 0;

    // 비디오 파일 확인
    int is_video = (strcasecmp(ext, ".mp4") == 0 || strcasecmp(ext, ".mkv") == 0 ||
                   strcasecmp(ext, ".avi") == 0 || strcasecmp(ext, ".mov") == 0 ||
                   strcasecmp(ext, ".webm") == 0);
    // 썸네일 파일 확인
    int is_thumb = (strcasecmp(ext, ".jpg") == 0 || strcasecmp(ext, ".png") == 0 ||
                   strcasecmp(ext, ".webp") == 0);

    if (is_video || is_thumb) {
        char full_path[512];
        snprintf(full_path, sizeof(full_path), "%s/%s", ctx->base_dir, filename);
        long long file_size = platform_get_file_size(full_path);
        if (file_size > 0) ctx->total_size += file_size;

        if (is_video) ctx->video_count++;
        if (is_thumb) ctx->thumbnail_count++;
    }

    return 0;
}

/*
 * 파일 통계 요청 처리
 */
int handle_files_stats_secure(socket_t client_socket, const char *request) {
    session_t session;
    REQUIRE_AUTH(client_socket, request, &session);

    // 비디오 디렉토리 통계
    stats_context_t video_ctx = {0, 0, 0, g_config.upload_dir};
    platform_list_directory(g_config.upload_dir, stats_callback, &video_ctx);

    // 썸네일 디렉토리 통계
    stats_context_t thumb_ctx = {0, 0, 0, g_config.thumbnail_dir};
    platform_list_directory(g_config.thumbnail_dir, stats_callback, &thumb_ctx);

    // 전체 통계 계산
    int total_files = video_ctx.video_count + thumb_ctx.thumbnail_count;
    long long total_size = video_ctx.total_size + thumb_ctx.total_size;

    // 응답 생성
    char response[512];
    snprintf(response, sizeof(response),
        "{\"success\":true,\"total_files\":%d,\"total_size\":%lld,"
        "\"total_videos\":%d,\"total_thumbnails\":%d}",
        total_files, total_size, video_ctx.video_count, thumb_ctx.thumbnail_count);

    send_json_response(client_socket, 200, response, strlen(response));

    return 0;
}

/*
 * ============================================
 * 관리자 API 엔드포인트
 * ============================================
 */

/*
 * 관리자 - 모든 사용자 목록
 */
int handle_admin_get_users_secure(socket_t client_socket, const char *request) {
    session_t session;
    REQUIRE_ADMIN(client_socket, request, &session);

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
    REQUIRE_ADMIN(client_socket, request, &session);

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
    REQUIRE_ADMIN(client_socket, request, &session);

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
    REQUIRE_ADMIN(client_socket, request, &session);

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
    REQUIRE_ADMIN(client_socket, request, &session);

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
    REQUIRE_ADMIN(client_socket, request, &session);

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
    REQUIRE_ADMIN(client_socket, request, &session);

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
        LOG_INFO(LOG_CAT_ADMIN, "영상 DB 제거: ID %d (파일은 유지됨)", video_id);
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
    REQUIRE_ADMIN(client_socket, request, &session);

    LOG_INFO(LOG_CAT_ADMIN, "영상 폴더 스캔 요청 (사용자 ID: %d)", session.user_id);

    // 폴더 스캔 및 DB 동기화 (플랫폼 통합)
    int count = scan_and_register_videos(g_config.upload_dir, g_config.thumbnail_dir);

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
    REQUIRE_ADMIN(client_socket, request, &session);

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
