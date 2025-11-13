#ifndef API_UTILS_H
#define API_UTILS_H

#include "config.h"
#include "platform/platform_network.h"  // socket_t용
#include "auth.h"  // session_t용
#include <stdbool.h>
#include <stddef.h>

// JSON 응답 헬퍼 함수
int send_error_response(socket_t client_socket, int status_code, const char *message);
int send_success_response(socket_t client_socket, const char *data);
int send_success_with_data(socket_t client_socket, const char *key, const char *value);
int send_unauthorized_response(socket_t client_socket);
int send_admin_required_response(socket_t client_socket);
int send_not_found_response(socket_t client_socket, const char *resource);
int send_bad_request_response(socket_t client_socket, const char *details);
int send_server_error_response(socket_t client_socket, const char *details);
int send_conflict_response(socket_t client_socket, const char *message);

// JSON 파싱 헬퍼 함수
int json_parse_string(const char *json, const char *key, char *out_value, size_t max_len);
int json_parse_int(const char *json, const char *key, int *out_value);
int json_parse_double(const char *json, const char *key, double *out_value);
bool json_parse_bool(const char *json, const char *key, bool *out_value);
char* json_extract_object(const char *json, const char *key);

// 요청 검증 헬퍼 함수
bool validate_json_request(const char *body, const char *required_fields[], int field_count);
bool validate_credentials(const char *json, char *username, size_t username_len,
                         char *password, size_t password_len);

// 응답 생성 헬퍼 함수
char* build_json_response(bool success, const char *message, const char *data);
char* build_json_array(const char *items[], int count);

// 인증 미들웨어 패턴
typedef int (*api_handler_t)(socket_t client_socket, session_t *session, const char *body);

int with_authentication(socket_t client_socket, const char *request,
                       const char *body, api_handler_t handler);
int with_admin_auth(socket_t client_socket, const char *request,
                   const char *body, api_handler_t handler);

// 공통 패턴을 위한 유틸리티 매크로
#define REQUIRE_AUTH(client, request, session_ptr) \
    do { \
        if (authenticate_request(request, session_ptr) != 0) { \
            return send_unauthorized_response(client); \
        } \
    } while(0)

#define REQUIRE_ADMIN(client, request, session_ptr) \
    do { \
        if (authenticate_request(request, session_ptr) != 0) { \
            return send_unauthorized_response(client); \
        } \
        if (!(session_ptr)->is_admin) { \
            return send_admin_required_response(client); \
        } \
    } while(0)

#endif // API_UTILS_H