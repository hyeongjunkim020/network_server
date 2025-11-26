/*
 * 인증 및 보안 모듈
 * JWT 토큰 관리 및 비밀번호 해싱
 */

#ifndef AUTH_H
#define AUTH_H

#include <time.h>
#include "bcrypt/crypt_blowfish.h"

// JWT 토큰 구조체
typedef struct jwt_token_s {
    char *token;
    int user_id;
    int is_admin;
    time_t expires_at;
} jwt_token_t;

// 세션 구조체
typedef struct session_s {
    char session_id[65];  // 64자 + null 종료 문자
    int user_id;
    int is_admin;
    time_t created_at;
    time_t expires_at;
    char ip_address[46];  // IPv6 지원
} session_t;

// 비밀번호 해싱 함수
int hash_password(const char *password, char *hash, size_t hash_size);
int verify_password(const char *password, const char *hash);

// JWT 함수
char* generate_jwt_token(int user_id, int is_admin);
int validate_jwt_token(const char *token, jwt_token_t *decoded);
int extract_token_from_header(const char *auth_header, char *token, size_t token_size);

// 세션 관리
int create_session(int user_id, int is_admin, const char *ip_address, session_t *session);
int validate_session(const char *session_id, session_t *session);
int delete_session(const char *session_id);
int cleanup_expired_sessions(void);

// 보안 유틸리티
int validate_path(const char *path, char *safe_path, size_t safe_path_size);
int sanitize_filename(const char *filename, char *safe_filename, size_t safe_size);
int generate_secure_random(char *buffer, size_t size);
int is_safe_command_arg(const char *arg);

// 요청 속도 제한
int check_rate_limit(const char *ip_address);
int increment_rate_limit(const char *ip_address);

// CORS 및 보안 헤더
void add_security_headers(char *response, size_t response_size);
void add_cors_headers(char *response, size_t response_size);

// 설정 파일 로딩
int load_env_config(void);

// 전역 설정 구조체
typedef struct server_config_s {
    char jwt_secret[256];
    int jwt_expiry_seconds;
    int bcrypt_rounds;
    int server_port;
    char db_path[256];
    char upload_dir[256];
    char thumbnail_dir[256];
    char cors_origin[256];
    int session_timeout;
    int rate_limit_window;
    int rate_limit_max;
    char ffmpeg_path[256];
    char ffprobe_path[256];
    int thumbnail_time_offset;
#ifdef ENABLE_QUIC
    // QUIC/HTTP3 설정
    int quic_enabled;
    int quic_port;
    char quic_cert_path[256];
    char quic_key_path[256];
    int quic_enable_0rtt;
    int quic_cc_algo;           // 0: cubic, 1: bbr
    int quic_enable_migration;
#endif
} server_config_t;

extern server_config_t g_config;

#endif // AUTH_H
