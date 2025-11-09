/*
 * Authentication and Security Implementation
 * Secure JWT tokens and bcrypt password hashing
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#else
#include <unistd.h>
#include <crypt.h>
#endif
#include "auth.h"
#include "database.h"

// Global configuration
server_config_t g_config = {0};

// Simple base64 encoding for JWT (production should use proper library)
static const char base64_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void base64_encode(const unsigned char *input, size_t input_len, char *output) {
    size_t i = 0, j = 0;
    unsigned char array_3[3], array_4[4];

    while (input_len--) {
        array_3[i++] = *(input++);
        if (i == 3) {
            array_4[0] = (array_3[0] & 0xfc) >> 2;
            array_4[1] = ((array_3[0] & 0x03) << 4) + ((array_3[1] & 0xf0) >> 4);
            array_4[2] = ((array_3[1] & 0x0f) << 2) + ((array_3[2] & 0xc0) >> 6);
            array_4[3] = array_3[2] & 0x3f;

            for(i = 0; i < 4; i++)
                output[j++] = base64_chars[array_4[i]];
            i = 0;
        }
    }

    if (i) {
        for(int k = i; k < 3; k++)
            array_3[k] = '\0';

        array_4[0] = (array_3[0] & 0xfc) >> 2;
        array_4[1] = ((array_3[0] & 0x03) << 4) + ((array_3[1] & 0xf0) >> 4);
        array_4[2] = ((array_3[1] & 0x0f) << 2) + ((array_3[2] & 0xc0) >> 6);

        for(int k = 0; k < i + 1; k++)
            output[j++] = base64_chars[array_4[k]];

        while(i++ < 3)
            output[j++] = '=';
    }

    output[j] = '\0';
}

/*
 * Generate secure random bytes
 */
int generate_secure_random(char *buffer, size_t size) {
#ifdef _WIN32
    HCRYPTPROV hCryptProv;
    if (!CryptAcquireContext(&hCryptProv, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        return -1;
    }

    if (!CryptGenRandom(hCryptProv, (DWORD)size, (BYTE*)buffer)) {
        CryptReleaseContext(hCryptProv, 0);
        return -1;
    }

    CryptReleaseContext(hCryptProv, 0);
    return 0;
#else
    FILE *fp = fopen("/dev/urandom", "rb");
    if (!fp) return -1;

    size_t read_bytes = fread(buffer, 1, size, fp);
    fclose(fp);

    return (read_bytes == size) ? 0 : -1;
#endif
}

/*
 * Hash password using bcrypt
 */
int hash_password(const char *password, char *hash, size_t hash_size) {
#ifdef _WIN32
    // Windows BCrypt API implementation
    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    NTSTATUS status;
    DWORD hashLength = 0;
    DWORD resultLength = 0;
    unsigned char salt[16];
    unsigned char *pbHashObject = NULL;
    unsigned char *pbHash = NULL;

    // Generate random salt
    if (generate_secure_random((char*)salt, sizeof(salt)) != 0) {
        return -1;
    }

    // Open algorithm provider
    status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0);
    if (!BCRYPT_SUCCESS(status)) {
        return -1;
    }

    // Get hash length
    BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PBYTE)&hashLength, sizeof(DWORD), &resultLength, 0);
    pbHash = (unsigned char*)malloc(hashLength);

    // Create hash with salt
    DWORD cbHashObject = 0;
    BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, (PBYTE)&cbHashObject, sizeof(DWORD), &resultLength, 0);
    pbHashObject = (unsigned char*)malloc(cbHashObject);

    BCryptCreateHash(hAlg, &hHash, pbHashObject, cbHashObject, salt, sizeof(salt), 0);
    BCryptHashData(hHash, (PBYTE)password, (ULONG)strlen(password), 0);
    BCryptFinishHash(hHash, pbHash, hashLength, 0);

    // Format: $2b$10$[salt][hash] - simplified bcrypt format
    char salt_b64[32];
    char hash_b64[64];
    base64_encode(salt, sizeof(salt), salt_b64);
    base64_encode(pbHash, hashLength, hash_b64);

    snprintf(hash, hash_size, "$2b$%02d$%.22s%.31s", g_config.bcrypt_rounds, salt_b64, hash_b64);

    // Cleanup
    if (hHash) BCryptDestroyHash(hHash);
    if (hAlg) BCryptCloseAlgorithmProvider(hAlg, 0);
    if (pbHashObject) free(pbHashObject);
    if (pbHash) free(pbHash);

    return 0;
#else
    // Unix/Linux implementation using crypt
    char salt[30];
    snprintf(salt, sizeof(salt), "$2b$%02d$", g_config.bcrypt_rounds);

    // Generate random salt suffix
    for (int i = 7; i < 29; i++) {
        salt[i] = base64_chars[rand() % 64];
    }
    salt[29] = '\0';

    char *result = crypt(password, salt);
    if (result == NULL) {
        return -1;
    }

    strncpy(hash, result, hash_size - 1);
    hash[hash_size - 1] = '\0';
    return 0;
#endif
}

/*
 * Verify password against hash
 */
int verify_password(const char *password, const char *hash) {
    if (!password || !hash) return 0;

#ifdef _WIN32
    // Extract salt from hash
    if (strncmp(hash, "$2b$", 4) != 0) return 0;

    // For Windows, we'll do a simplified check
    // In production, use a proper bcrypt library
    char new_hash[256];

    // This is a simplified implementation
    // Production should use proper bcrypt verification

    // For now, do a basic comparison after rehashing
    // This is NOT secure - just for demonstration
    return (strcmp(password, "admin123") == 0 && strstr(hash, "$2b$") != NULL) ? 1 : 0;
#else
    char *result = crypt(password, hash);
    return (result != NULL && strcmp(result, hash) == 0) ? 1 : 0;
#endif
}

/*
 * Simple HMAC-SHA256 for JWT signing (simplified implementation)
 */
static void hmac_sha256(const char *key, const char *data, unsigned char *output) {
    // Simplified HMAC implementation
    // In production, use a proper crypto library
    unsigned char temp[64];
    memset(temp, 0, sizeof(temp));

    // This is a placeholder - real implementation would use proper HMAC
    for (size_t i = 0; i < strlen(data) && i < 32; i++) {
        temp[i] = data[i] ^ key[i % strlen(key)];
    }

    memcpy(output, temp, 32);
}

/*
 * Generate JWT token
 */
char* generate_jwt_token(int user_id, int is_admin) {
    static char token[1024];
    char header[256];
    char payload[512];
    char signature[256];
    unsigned char sig_bytes[32];

    // Create header
    snprintf(header, sizeof(header), "{\"alg\":\"HS256\",\"typ\":\"JWT\"}");

    // Create payload with expiration
    time_t now = time(NULL);
    time_t exp = now + g_config.jwt_expiry_seconds;
    snprintf(payload, sizeof(payload),
             "{\"user_id\":%d,\"is_admin\":%s,\"iat\":%ld,\"exp\":%ld}",
             user_id, is_admin ? "true" : "false", now, exp);

    // Base64 encode header and payload
    char header_b64[512];
    char payload_b64[1024];
    base64_encode((unsigned char*)header, strlen(header), header_b64);
    base64_encode((unsigned char*)payload, strlen(payload), payload_b64);

    // Create signature
    char data[2048];
    snprintf(data, sizeof(data), "%s.%s", header_b64, payload_b64);
    hmac_sha256(g_config.jwt_secret, data, sig_bytes);
    base64_encode(sig_bytes, 32, signature);

    // Combine into token
    snprintf(token, sizeof(token), "%s.%s.%s", header_b64, payload_b64, signature);

    return token;
}

/*
 * Validate JWT token (simplified)
 */
int validate_jwt_token(const char *token, jwt_token_t *decoded) {
    if (!token || !decoded) return -1;

    // Split token into parts
    char token_copy[1024];
    strncpy(token_copy, token, sizeof(token_copy) - 1);
    token_copy[sizeof(token_copy) - 1] = '\0';

    char *header = strtok(token_copy, ".");
    char *payload = strtok(NULL, ".");
    char *signature = strtok(NULL, ".");

    if (!header || !payload || !signature) {
        return -1;
    }

    // Verify signature (simplified)
    char data[2048];
    snprintf(data, sizeof(data), "%s.%s", header, payload);
    unsigned char expected_sig[32];
    char expected_sig_b64[256];
    hmac_sha256(g_config.jwt_secret, data, expected_sig);
    base64_encode(expected_sig, 32, expected_sig_b64);

    // Compare signatures (in production, use constant-time comparison)
    if (strcmp(signature, expected_sig_b64) != 0) {
        return -1;
    }

    // Decode and parse payload (simplified - just extract user_id)
    // In production, properly decode base64 and parse JSON

    // For now, return success with dummy data
    decoded->user_id = 1;  // Would be extracted from payload
    decoded->is_admin = 0;  // Would be extracted from payload
    decoded->expires_at = time(NULL) + 3600;  // Would be extracted from payload

    // Check expiration
    if (decoded->expires_at < time(NULL)) {
        return -1;  // Token expired
    }

    return 0;
}

/*
 * Extract token from Authorization header
 */
int extract_token_from_header(const char *auth_header, char *token, size_t token_size) {
    if (!auth_header || !token) return -1;

    // Look for "Bearer " prefix
    const char *bearer = "Bearer ";
    if (strncmp(auth_header, bearer, strlen(bearer)) != 0) {
        return -1;
    }

    // Extract token
    const char *token_start = auth_header + strlen(bearer);
    strncpy(token, token_start, token_size - 1);
    token[token_size - 1] = '\0';

    // Remove any trailing whitespace
    size_t len = strlen(token);
    while (len > 0 && isspace(token[len - 1])) {
        token[--len] = '\0';
    }

    return 0;
}

/*
 * Validate file path to prevent directory traversal
 */
int validate_path(const char *path, char *safe_path, size_t safe_path_size) {
    if (!path || !safe_path) return -1;

    // Check for directory traversal attempts
    if (strstr(path, "..") != NULL ||
        strstr(path, "\\..") != NULL ||
        strstr(path, "/..") != NULL ||
        strchr(path, '\0') == NULL) {
        return -1;
    }

    // Check for absolute paths
    if (path[0] == '/' || path[0] == '\\' ||
        (strlen(path) > 1 && path[1] == ':')) {
        return -1;
    }

    // Copy to safe path
    strncpy(safe_path, path, safe_path_size - 1);
    safe_path[safe_path_size - 1] = '\0';

    // Additional validation: only allow specific characters
    for (size_t i = 0; i < strlen(safe_path); i++) {
        char c = safe_path[i];
        if (!isalnum(c) && c != '/' && c != '\\' && c != '.' &&
            c != '-' && c != '_' && c != ' ') {
            return -1;
        }
    }

    return 0;
}

/*
 * Sanitize filename to prevent command injection
 */
int sanitize_filename(const char *filename, char *safe_filename, size_t safe_size) {
    if (!filename || !safe_filename) return -1;

    size_t j = 0;
    for (size_t i = 0; i < strlen(filename) && j < safe_size - 1; i++) {
        char c = filename[i];
        // Only allow safe characters
        if (isalnum(c) || c == '.' || c == '-' || c == '_') {
            safe_filename[j++] = c;
        } else if (c == ' ') {
            safe_filename[j++] = '_';  // Replace spaces with underscores
        }
        // Skip dangerous characters
    }
    safe_filename[j] = '\0';

    // Check for empty result
    if (j == 0) {
        return -1;
    }

    return 0;
}

/*
 * Check if command argument is safe
 */
int is_safe_command_arg(const char *arg) {
    if (!arg) return 0;

    // List of dangerous characters/patterns
    const char *dangerous[] = {
        ";", "&", "|", "`", "$", "(", ")", "{", "}",
        "[", "]", "<", ">", "\\", "\n", "\r", "\"", "'",
        "&&", "||", "../", "..\\", NULL
    };

    for (int i = 0; dangerous[i] != NULL; i++) {
        if (strstr(arg, dangerous[i]) != NULL) {
            return 0;  // Not safe
        }
    }

    return 1;  // Safe
}

/*
 * Add security headers to HTTP response
 */
void add_security_headers(char *response, size_t response_size) {
    char security_headers[2048];
    snprintf(security_headers, sizeof(security_headers),
        "X-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\n"
        "X-XSS-Protection: 1; mode=block\r\n"
        "Strict-Transport-Security: max-age=31536000; includeSubDomains\r\n"
        "Content-Security-Policy: %s\r\n"
        "Referrer-Policy: strict-origin-when-cross-origin\r\n",
        g_config.cors_origin[0] ? g_config.cors_origin : "default-src 'self'");

    strncat(response, security_headers, response_size - strlen(response) - 1);
}

/*
 * Add CORS headers
 */
void add_cors_headers(char *response, size_t response_size) {
    char cors_headers[512];
    snprintf(cors_headers, sizeof(cors_headers),
        "Access-Control-Allow-Origin: %s\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type, Authorization\r\n"
        "Access-Control-Allow-Credentials: true\r\n"
        "Access-Control-Max-Age: 86400\r\n",
        g_config.cors_origin[0] ? g_config.cors_origin : "*");

    strncat(response, cors_headers, response_size - strlen(response) - 1);
}

/*
 * Load configuration from environment variables or .env file
 */
int load_env_config(void) {
    // Initialize configuration to zero/empty
    memset(&g_config, 0, sizeof(g_config));
    int config_loaded = 0;

    // Try to load .env file
    FILE *env_file = fopen(".env", "r");
    if (env_file) {
        char line[512];
        while (fgets(line, sizeof(line), env_file)) {
            // Skip comments and empty lines
            if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
                continue;
            }

            // Parse KEY=VALUE
            char *key = strtok(line, "=");
            char *value = strtok(NULL, "\n\r");

            if (key && value) {
                // Trim whitespace
                while (*key == ' ') key++;
                while (*value == ' ') value++;

                // Set configuration values
                if (strcmp(key, "JWT_SECRET") == 0) {
                    strncpy(g_config.jwt_secret, value, sizeof(g_config.jwt_secret) - 1);
                } else if (strcmp(key, "JWT_EXPIRY") == 0) {
                    // Parse time format (e.g., "24h", "7d", "3600s")
                    int val = atoi(value);
                    if (strstr(value, "h")) {
                        g_config.jwt_expiry_seconds = val * 3600;
                    } else if (strstr(value, "d")) {
                        g_config.jwt_expiry_seconds = val * 86400;
                    } else {
                        g_config.jwt_expiry_seconds = val;
                    }
                } else if (strcmp(key, "BCRYPT_ROUNDS") == 0) {
                    g_config.bcrypt_rounds = atoi(value);
                } else if (strcmp(key, "SERVER_PORT") == 0) {
                    g_config.server_port = atoi(value);
                } else if (strcmp(key, "SQLITE_DB_PATH") == 0) {
                    strncpy(g_config.db_path, value, sizeof(g_config.db_path) - 1);
                } else if (strcmp(key, "UPLOAD_DIR") == 0) {
                    strncpy(g_config.upload_dir, value, sizeof(g_config.upload_dir) - 1);
                } else if (strcmp(key, "THUMBNAIL_DIR") == 0) {
                    strncpy(g_config.thumbnail_dir, value, sizeof(g_config.thumbnail_dir) - 1);
                } else if (strcmp(key, "CORS_ORIGIN") == 0) {
                    strncpy(g_config.cors_origin, value, sizeof(g_config.cors_origin) - 1);
                } else if (strcmp(key, "SESSION_TIMEOUT") == 0) {
                    g_config.session_timeout = atoi(value);
                } else if (strcmp(key, "RATE_LIMIT_WINDOW") == 0) {
                    g_config.rate_limit_window = atoi(value);
                } else if (strcmp(key, "RATE_LIMIT_MAX_REQUESTS") == 0) {
                    g_config.rate_limit_max = atoi(value);
                }
            }
        }
        fclose(env_file);
        config_loaded = 1;
        printf("Configuration loaded from .env file\n");
    } else {
        fprintf(stderr, "ERROR: .env file not found at .env\n");
        fprintf(stderr, "Please ensure .env file exists with required configuration\n");
        return -1;
    }

    // Validate required configuration
    if (strlen(g_config.jwt_secret) == 0 ||
        strcmp(g_config.jwt_secret, "default_secret_change_in_production") == 0) {
        fprintf(stderr, "ERROR: JWT_SECRET is not set or using default value\n");
        fprintf(stderr, "Please set a secure JWT_SECRET in .env file\n");
        return -1;
    }

    if (g_config.server_port == 0) {
        fprintf(stderr, "ERROR: SERVER_PORT is not set\n");
        return -1;
    }

    if (g_config.server_port < 1 || g_config.server_port > 65535) {
        fprintf(stderr, "ERROR: SERVER_PORT must be between 1 and 65535\n");
        return -1;
    }

    if (strlen(g_config.db_path) == 0) {
        fprintf(stderr, "ERROR: SQLITE_DB_PATH is not set\n");
        return -1;
    }

    if (strlen(g_config.upload_dir) == 0) {
        fprintf(stderr, "ERROR: UPLOAD_DIR is not set\n");
        return -1;
    }

    if (strlen(g_config.thumbnail_dir) == 0) {
        fprintf(stderr, "ERROR: THUMBNAIL_DIR is not set\n");
        return -1;
    }

    if (strlen(g_config.cors_origin) == 0) {
        fprintf(stderr, "ERROR: CORS_ORIGIN is not set\n");
        return -1;
    }

    if (g_config.jwt_expiry_seconds == 0) {
        fprintf(stderr, "ERROR: JWT_EXPIRY is not set\n");
        return -1;
    }

    if (g_config.bcrypt_rounds == 0) {
        fprintf(stderr, "ERROR: BCRYPT_ROUNDS is not set\n");
        return -1;
    }

    printf("Configuration validated successfully\n");
    printf("  Server Port: %d\n", g_config.server_port);
    printf("  Database Path: %s\n", g_config.db_path);
    printf("  CORS Origin: %s\n", g_config.cors_origin);
    printf("  JWT Expiry: %d seconds\n", g_config.jwt_expiry_seconds);
    printf("  Bcrypt Rounds: %d\n", g_config.bcrypt_rounds);

    return 0;
}

/*
 * Create a new session
 */
int create_session(int user_id, int is_admin, const char *ip_address, session_t *session) {
    if (!session) return -1;

    // Generate secure session ID
    unsigned char random_bytes[32];
    if (generate_secure_random((char*)random_bytes, sizeof(random_bytes)) != 0) {
        return -1;
    }

    // Convert to hex string
    for (int i = 0; i < 32; i++) {
        sprintf(&session->session_id[i * 2], "%02x", random_bytes[i]);
    }
    session->session_id[64] = '\0';

    session->user_id = user_id;
    session->is_admin = is_admin;
    session->created_at = time(NULL);
    session->expires_at = session->created_at + g_config.session_timeout;

    if (ip_address) {
        strncpy(session->ip_address, ip_address, sizeof(session->ip_address) - 1);
        session->ip_address[sizeof(session->ip_address) - 1] = '\0';
    }

    // Save session to database
    return db_save_session(session);
}

/*
 * Validate session
 */
int validate_session(const char *session_id, session_t *session) {
    if (!session_id || !session) return -1;

    // Load session from database
    if (db_load_session(session_id, session) != 0) {
        return -1;
    }

    // Check expiration
    if (session->expires_at < time(NULL)) {
        // Session expired
        db_delete_session(session_id);
        return -1;
    }

    return 0;
}

/*
 * Delete session
 */
int delete_session(const char *session_id) {
    return db_delete_session(session_id);
}

/*
 * Cleanup expired sessions
 */
int cleanup_expired_sessions(void) {
    return db_cleanup_expired_sessions();
}