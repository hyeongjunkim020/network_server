#include "api_utils.h"
#include "api.h"  // send_json_response 및 authenticate_request 용도
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// ==================== JSON 응답 헬퍼 ====================

int send_error_response(socket_t client_socket, int status_code, const char *message) {
    char response[512];
    snprintf(response, sizeof(response),
             "{\"success\":false,\"message\":\"%s\"}", message);
    return send_json_response(client_socket, status_code, response, strlen(response));
}

int send_success_response(socket_t client_socket, const char *data) {
    if (data && strlen(data) > 0) {
        return send_json_response(client_socket, 200, data, strlen(data));
    }

    const char *response = "{\"success\":true}";
    return send_json_response(client_socket, 200, response, strlen(response));
}

int send_success_with_data(socket_t client_socket, const char *key, const char *value) {
    char response[4096];
    snprintf(response, sizeof(response),
             "{\"success\":true,\"%s\":%s}", key, value);
    return send_json_response(client_socket, 200, response, strlen(response));
}

int send_unauthorized_response(socket_t client_socket) {
    return send_error_response(client_socket, 401, "인증 필요");
}

int send_admin_required_response(socket_t client_socket) {
    return send_error_response(client_socket, 403, "관리자 권한 필요");
}

int send_not_found_response(socket_t client_socket, const char *resource) {
    char message[256];
    snprintf(message, sizeof(message), "%s을(를) 찾을 수 없음",
             resource ? resource : "리소스");
    return send_error_response(client_socket, 404, message);
}

int send_bad_request_response(socket_t client_socket, const char *details) {
    return send_error_response(client_socket, 400,
                              details ? details : "잘못된 요청");
}

int send_server_error_response(socket_t client_socket, const char *details) {
    return send_error_response(client_socket, 500,
                              details ? details : "내부 서버 오류");
}

int send_conflict_response(socket_t client_socket, const char *message) {
    return send_error_response(client_socket, 409,
                              message ? message : "충돌");
}

// ==================== JSON 파싱 헬퍼 ====================

int json_parse_string(const char *json, const char *key, char *out_value, size_t max_len) {
    if (!json || !key || !out_value) return -1;

    char search_key[128];
    snprintf(search_key, sizeof(search_key), "\"%s\":", key);

    const char *start = strstr(json, search_key);
    if (!start) return -1;

    start += strlen(search_key);
    while (*start == ' ' || *start == '\t') start++;

    if (*start != '"') return -1;
    start++;

    const char *end = strchr(start, '"');
    if (!end) return -1;

    size_t len = end - start;
    if (len >= max_len) len = max_len - 1;

    strncpy(out_value, start, len);
    out_value[len] = '\0';

    return 0;
}

int json_parse_int(const char *json, const char *key, int *out_value) {
    if (!json || !key || !out_value) return -1;

    char search_key[128];
    snprintf(search_key, sizeof(search_key), "\"%s\":", key);

    const char *start = strstr(json, search_key);
    if (!start) return -1;

    start += strlen(search_key);
    while (*start == ' ' || *start == '\t') start++;

    char *end;
    long value = strtol(start, &end, 10);
    if (start == end) return -1;

    *out_value = (int)value;
    return 0;
}

int json_parse_double(const char *json, const char *key, double *out_value) {
    if (!json || !key || !out_value) return -1;

    char search_key[128];
    snprintf(search_key, sizeof(search_key), "\"%s\":", key);

    const char *start = strstr(json, search_key);
    if (!start) return -1;

    start += strlen(search_key);
    while (*start == ' ' || *start == '\t') start++;

    char *end;
    double value = strtod(start, &end);
    if (start == end) return -1;

    *out_value = value;
    return 0;
}

bool json_parse_bool(const char *json, const char *key, bool *out_value) {
    if (!json || !key || !out_value) return false;

    char search_key[128];
    snprintf(search_key, sizeof(search_key), "\"%s\":", key);

    const char *start = strstr(json, search_key);
    if (!start) return false;

    start += strlen(search_key);
    while (*start == ' ' || *start == '\t') start++;

    if (strncmp(start, "true", 4) == 0) {
        *out_value = true;
        return true;
    } else if (strncmp(start, "false", 5) == 0) {
        *out_value = false;
        return true;
    }

    return false;
}

char* json_extract_object(const char *json, const char *key) {
    if (!json || !key) return NULL;

    char search_key[128];
    snprintf(search_key, sizeof(search_key), "\"%s\":", key);

    const char *start = strstr(json, search_key);
    if (!start) return NULL;

    start += strlen(search_key);
    while (*start == ' ' || *start == '\t') start++;

    if (*start != '{' && *start != '[') return NULL;

    int depth = 0;
    const char *p = start;
    const char *end = NULL;

    char open = *start;
    char close = (open == '{') ? '}' : ']';

    while (*p) {
        if (*p == open) depth++;
        else if (*p == close) {
            depth--;
            if (depth == 0) {
                end = p + 1;
                break;
            }
        }
        p++;
    }

    if (!end) return NULL;

    size_t len = end - start;
    char *result = malloc(len + 1);
    if (!result) return NULL;

    strncpy(result, start, len);
    result[len] = '\0';

    return result;
}

// ==================== 요청 유효성 검사 헬퍼 ====================

bool validate_json_request(const char *body, const char *required_fields[], int field_count) {
    if (!body || !required_fields) return false;

    for (int i = 0; i < field_count; i++) {
        char search_key[128];
        snprintf(search_key, sizeof(search_key), "\"%s\":", required_fields[i]);

        if (!strstr(body, search_key)) {
            return false;
        }
    }

    return true;
}

bool validate_credentials(const char *json, char *username, size_t username_len,
                         char *password, size_t password_len) {
    if (!json || !username || !password) return false;

    if (json_parse_string(json, "username", username, username_len) != 0) {
        return false;
    }

    if (json_parse_string(json, "password", password, password_len) != 0) {
        return false;
    }

    // 기본 유효성 검사
    if (strlen(username) < 3 || strlen(password) < 6) {
        return false;
    }

    return true;
}

// ==================== 응답 생성 헬퍼 ====================

char* build_json_response(bool success, const char *message, const char *data) {
    size_t size = 1024;
    if (data) size += strlen(data);

    char *response = malloc(size);
    if (!response) return NULL;

    if (data) {
        snprintf(response, size,
                 "{\"success\":%s,\"message\":\"%s\",\"data\":%s}",
                 success ? "true" : "false",
                 message ? message : "",
                 data);
    } else if (message) {
        snprintf(response, size,
                 "{\"success\":%s,\"message\":\"%s\"}",
                 success ? "true" : "false",
                 message);
    } else {
        snprintf(response, size,
                 "{\"success\":%s}",
                 success ? "true" : "false");
    }

    return response;
}

char* build_json_array(const char *items[], int count) {
    if (!items || count <= 0) return strdup("[]");

    // 필요한 크기 계산
    size_t total_size = 3; // "[]" + null 종료자
    for (int i = 0; i < count; i++) {
        if (items[i]) {
            total_size += strlen(items[i]) + 1; // 항목 + 쉼표
        }
    }

    char *result = malloc(total_size);
    if (!result) return NULL;

    strcpy(result, "[");
    for (int i = 0; i < count; i++) {
        if (items[i]) {
            strcat(result, items[i]);
            if (i < count - 1) {
                strcat(result, ",");
            }
        }
    }
    strcat(result, "]");

    return result;
}

// ==================== 인증 미들웨어 패턴 ====================

int with_authentication(socket_t client_socket, const char *request,
                       const char *body, api_handler_t handler) {
    session_t session;

    if (authenticate_request(request, &session) != 0) {
        return send_unauthorized_response(client_socket);
    }

    return handler(client_socket, &session, body);
}

int with_admin_auth(socket_t client_socket, const char *request,
                   const char *body, api_handler_t handler) {
    session_t session;

    if (authenticate_request(request, &session) != 0) {
        return send_unauthorized_response(client_socket);
    }

    if (!session.is_admin) {
        return send_admin_required_response(client_socket);
    }

    return handler(client_socket, &session, body);
}