/*
 * Authentication and Security Module
 * JWT Token Management and Password Hashing
 */

#ifndef AUTH_H
#define AUTH_H

#include <time.h>

// JWT Token structure
typedef struct {
    char *token;
    int user_id;
    int is_admin;
    time_t expires_at;
} jwt_token_t;

// Session structure
typedef struct {
    char session_id[65];  // 64 chars + null terminator
    int user_id;
    int is_admin;
    time_t created_at;
    time_t expires_at;
    char ip_address[46];  // Support IPv6
} session_t;

// Password hashing functions
int hash_password(const char *password, char *hash, size_t hash_size);
int verify_password(const char *password, const char *hash);

// JWT functions
char* generate_jwt_token(int user_id, int is_admin);
int validate_jwt_token(const char *token, jwt_token_t *decoded);
int extract_token_from_header(const char *auth_header, char *token, size_t token_size);

// Session management
int create_session(int user_id, int is_admin, const char *ip_address, session_t *session);
int validate_session(const char *session_id, session_t *session);
int delete_session(const char *session_id);
int cleanup_expired_sessions(void);

// Security utilities
int validate_path(const char *path, char *safe_path, size_t safe_path_size);
int sanitize_filename(const char *filename, char *safe_filename, size_t safe_size);
int generate_secure_random(char *buffer, size_t size);
int is_safe_command_arg(const char *arg);

// Rate limiting
int check_rate_limit(const char *ip_address);
int increment_rate_limit(const char *ip_address);

// CORS and security headers
void add_security_headers(char *response, size_t response_size);
void add_cors_headers(char *response, size_t response_size);

// Configuration loading
int load_env_config(void);

// Global configuration structure
typedef struct {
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
} server_config_t;

extern server_config_t g_config;

#endif // AUTH_H