/*
 * 인증 및 보안 구현
 * OpenSSL HMAC-SHA256 기반 JWT 토큰과 bcrypt 비밀번호 검증
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <openssl/hmac.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>  // CRYPTO_memcmp for constant-time comparison
#include <cjson/cJSON.h>
#include "auth.h"
#include "database.h"
#include "config.h"
#include "platform/platform_fs.h"

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_AUTH
#include "logger.h"

// 전역 설정
server_config_t g_config = {0};

static int is_absolute_path(const char *path) {
    if (!path || !*path) return 0;
#ifdef _WIN32
    if ((strlen(path) > 2) && path[1] == ':' && (path[2] == '\\' || path[2] == '/')) {
        return 1;
    }
    return path[0] == '\\' || path[0] == '/';
#else
    return path[0] == '/';
#endif
}

static void normalize_directory_path(char *path,
                                     size_t size,
                                     const char *env_dir,
                                     const char *fallback_relative) {
    char buffer[512];

    if ((!path || !*path) && fallback_relative && *fallback_relative) {
        strncpy(path, fallback_relative, size - 1);
        path[size - 1] = '\0';
    }

    if (!path || !*path) return;

    if (is_absolute_path(path)) {
        if (platform_get_absolute_path(path, buffer, sizeof(buffer)) == 0) {
            strncpy(path, buffer, size - 1);
            path[size - 1] = '\0';
        }
        return;
    }

    if (env_dir && *env_dir) {
        if (platform_path_join(env_dir, path, buffer, sizeof(buffer)) == 0) {
            char normalized[512];
            if (platform_get_absolute_path(buffer, normalized, sizeof(normalized)) == 0) {
                strncpy(path, normalized, size - 1);
                path[size - 1] = '\0';
                return;
            }
        }
    }

    if (platform_get_absolute_path(path, buffer, sizeof(buffer)) == 0) {
        strncpy(path, buffer, size - 1);
        path[size - 1] = '\0';
    }
}

// JWT를 위한 간단한 base64 인코딩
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

            for(size_t k = 0; k < 4; k++)
                output[j++] = base64_chars[array_4[k]];
            i = 0;
        }
    }

    if (i) {
        for(size_t k = i; k < 3; k++)
            array_3[k] = '\0';

        array_4[0] = (array_3[0] & 0xfc) >> 2;
        array_4[1] = ((array_3[0] & 0x03) << 4) + ((array_3[1] & 0xf0) >> 4);
        array_4[2] = ((array_3[1] & 0x0f) << 2) + ((array_3[2] & 0xc0) >> 6);

        for(size_t k = 0; k < i + 1; k++)
            output[j++] = base64_chars[array_4[k]];

        while(i++ < 3)
            output[j++] = '=';
    }

    output[j] = '\0';
}

/*
 * bcrypt를 사용한 비밀번호 해싱
 */
int hash_password(const char *password, char *hash, size_t hash_size) {
    char salt[64];
    char *result;
    unsigned char random_data[16];

    if (!password || !hash || hash_size < 61) {
        return -1;
    }

    /* 암호학적으로 안전한 난수 생성 (OpenSSL RAND_bytes)
     * - 크로스 플랫폼 지원 (Windows, Linux, macOS)
     * - 플랫폼별 적절한 엔트로피 소스 사용
     * - /dev/urandom 또는 srand(time()) 같은 취약한 방법 대신 사용 */
    if (RAND_bytes(random_data, sizeof(random_data)) != 1) {
        log_error("암호학적 난수 생성 실패 (OpenSSL RAND_bytes)");
        return -1;
    }

    // 설정에서 bcrypt 라운드를 사용하여 salt 생성
    result = _crypt_gensalt_blowfish_rn("$2b$", g_config.bcrypt_rounds,
                                        (const char *)random_data, 16,
                                        salt, sizeof(salt));
    if (!result) {
        log_error("bcrypt salt 생성 실패");
        return -1;
    }

    // 생성된 salt로 비밀번호 해싱
    result = _crypt_blowfish_rn(password, salt, hash, hash_size);
    if (!result) {
        log_error("비밀번호 해싱 실패");
        return -1;
    }

    return 0;
}

/*
 * bcrypt 해시와 비밀번호 검증
 */
int verify_password(const char *password, const char *hash) {
    char output[128];
    char *result;

    if (!password || !hash) {
        return 0;
    }

    /* bcrypt 해시 형식 검증 ($2a$, $2b$, $2y$ 형식)
     * 보안 개선: 평문 비밀번호 비교 제거
     * - strcmp()는 Timing Attack에 취약
     * - 평문 저장 허용은 근본적 보안 위험 */
    if (hash[0] != '$' || hash[1] != '2') {
        log_warn("비-bcrypt 해시 형식 감지됨. 데이터베이스의 비밀번호 해시를 확인하세요.");
        return 0;  /* 보안상 무조건 실패 처리 */
    }

    // bcrypt로 검증
    result = _crypt_blowfish_rn(password, hash, output, sizeof(output));
    if (!result) {
        return 0;
    }

    // 결과와 원본 해시 비교 (Timing Attack 방어를 위한 constant-time 비교)
    size_t hash_len = strlen(hash);
    size_t output_len = strlen(output);
    if (hash_len != output_len) {
        return 0;  // 길이가 다르면 실패
    }
    return (CRYPTO_memcmp(output, hash, hash_len) == 0) ? 1 : 0;
}

/*
 * OpenSSL을 사용한 JWT 서명용 HMAC-SHA256
 */
static int hmac_sha256(const char *key, const char *data, unsigned char *output) {
    unsigned int output_len;

    unsigned char *result = HMAC(EVP_sha256(),
                                  key, (int)strlen(key),
                                  (const unsigned char *)data, strlen(data),
                                  output, &output_len);

    if (!result) {
        log_error("HMAC-SHA256 계산 실패");
        return -1;
    }

    return 0;
}

/*
 * JWT 토큰 생성
 * 주의: 반환된 토큰은 호출자가 free() 해야 합니다.
 */
char* generate_jwt_token(int user_id, int is_admin) {
    char *token = malloc(1024);  // 동적 할당으로 thread-safe 보장
    if (!token) {
        log_error("메모리 할당 실패: JWT token");
        return NULL;
    }

    char header[256];
    char payload[512];
    char signature[256];
    unsigned char sig_bytes[32];

    // 헤더 생성
    snprintf(header, sizeof(header), "{\"alg\":\"HS256\",\"typ\":\"JWT\"}");

    // 만료 시간을 포함한 페이로드 생성
    time_t now = time(NULL);
    time_t exp = now + g_config.jwt_expiry_seconds;
    snprintf(payload, sizeof(payload),
             "{\"user_id\":%d,\"is_admin\":%s,\"iat\":%ld,\"exp\":%ld}",
             user_id, is_admin ? "true" : "false", (long)now, (long)exp);

    // 헤더와 페이로드를 Base64 인코딩 (JWT용 URL-safe, 패딩 제거)
    char header_b64[512];
    char payload_b64[1024];
    base64_encode((unsigned char*)header, strlen(header), header_b64);
    base64_encode((unsigned char*)payload, strlen(payload), payload_b64);

    // JWT용 base64에서 패딩 제거 (URL-safe base64)
    char *p;
    if ((p = strchr(header_b64, '=')) != NULL) *p = '\0';
    if ((p = strchr(payload_b64, '=')) != NULL) *p = '\0';

    // 서명 생성
    char data[2048];
    snprintf(data, sizeof(data), "%s.%s", header_b64, payload_b64);
    if (hmac_sha256(g_config.jwt_secret, data, sig_bytes) != 0) {
        log_error("JWT 서명 생성 실패");
        free(token);  // 메모리 해제
        return NULL;
    }
    base64_encode(sig_bytes, 32, signature);

    // 서명도 패딩 제거
    if ((p = strchr(signature, '=')) != NULL) *p = '\0';

    // 토큰으로 조합
    snprintf(token, 1024, "%s.%s.%s", header_b64, payload_b64, signature);

    return token;
}

/*
 * Base64 디코딩 함수
 */
static int base64_decode(const char *input, unsigned char *output, size_t *output_len) {
    static const unsigned char decode_table[256] = {
        ['A'] = 0, ['B'] = 1, ['C'] = 2, ['D'] = 3, ['E'] = 4, ['F'] = 5,
        ['G'] = 6, ['H'] = 7, ['I'] = 8, ['J'] = 9, ['K'] = 10, ['L'] = 11,
        ['M'] = 12, ['N'] = 13, ['O'] = 14, ['P'] = 15, ['Q'] = 16, ['R'] = 17,
        ['S'] = 18, ['T'] = 19, ['U'] = 20, ['V'] = 21, ['W'] = 22, ['X'] = 23,
        ['Y'] = 24, ['Z'] = 25, ['a'] = 26, ['b'] = 27, ['c'] = 28, ['d'] = 29,
        ['e'] = 30, ['f'] = 31, ['g'] = 32, ['h'] = 33, ['i'] = 34, ['j'] = 35,
        ['k'] = 36, ['l'] = 37, ['m'] = 38, ['n'] = 39, ['o'] = 40, ['p'] = 41,
        ['q'] = 42, ['r'] = 43, ['s'] = 44, ['t'] = 45, ['u'] = 46, ['v'] = 47,
        ['w'] = 48, ['x'] = 49, ['y'] = 50, ['z'] = 51, ['0'] = 52, ['1'] = 53,
        ['2'] = 54, ['3'] = 55, ['4'] = 56, ['5'] = 57, ['6'] = 58, ['7'] = 59,
        ['8'] = 60, ['9'] = 61, ['+'] = 62, ['/'] = 63
    };

    size_t input_len = strlen(input);
    size_t padding = 0;

    // 명시적 패딩 문자('=') 확인
    if (input_len > 0 && input[input_len - 1] == '=') {
        padding++;
        if (input_len > 1 && input[input_len - 2] == '=') {
            padding++;
        }
    }
    // 패딩이 제거된 base64의 경우 입력 길이로 패딩 수 추론
    else {
        size_t remainder = input_len % 4;
        if (remainder == 1) {
            // 유효하지 않은 base64 (1문자 남는 경우는 불가능)
            return -1;
        } else if (remainder == 2) {
            // 원래 2개 패딩이 있었음 (1바이트 데이터)
            padding = 2;
        } else if (remainder == 3) {
            // 원래 1개 패딩이 있었음 (2바이트 데이터)
            padding = 1;
        }
        // remainder == 0이면 패딩 없음
    }

    // 패딩을 고려한 출력 길이 계산
    // 4문자 base64 → 3바이트, 패딩 1개 → 2바이트, 패딩 2개 → 1바이트
    size_t padded_len = input_len + padding;  // 패딩이 있었을 때의 길이
    *output_len = (padded_len * 3) / 4 - padding;
    size_t j = 0;

    for (size_t i = 0; i < input_len; i += 4) {
        uint32_t value = 0;
        int chars_in_block = 0;

        for (int k = 0; k < 4 && i + k < input_len; k++) {
            if (input[i + k] == '=') break;
            value = (value << 6) | decode_table[(unsigned char)input[i + k]];
            chars_in_block++;
        }

        // 마지막 불완전한 블록 처리 (패딩이 제거된 경우)
        if (chars_in_block < 4 && i + 4 >= input_len) {
            // 남은 비트를 왼쪽으로 시프트하여 정렬
            value <<= (4 - chars_in_block) * 6;
        }

        if (j < *output_len) output[j++] = (value >> 16) & 0xFF;
        if (j < *output_len) output[j++] = (value >> 8) & 0xFF;
        if (j < *output_len) output[j++] = value & 0xFF;
    }

    return 0;
}

/*
 * JWT 토큰 검증 및 파싱
 */
int validate_jwt_token(const char *token, jwt_token_t *decoded) {
    if (!token || !decoded) return -1;

    // 토큰을 부분으로 분할
    char token_copy[1024];
    strncpy(token_copy, token, sizeof(token_copy) - 1);
    token_copy[sizeof(token_copy) - 1] = '\0';

    char *header = strtok(token_copy, ".");
    char *payload = strtok(NULL, ".");
    char *signature = strtok(NULL, ".");

    if (!header || !payload || !signature) {
        return -1;
    }

    // 서명 검증
    char data[2048];
    snprintf(data, sizeof(data), "%s.%s", header, payload);
    unsigned char expected_sig[32];
    char expected_sig_b64[256];

    if (hmac_sha256(g_config.jwt_secret, data, expected_sig) != 0) {
        return -1;
    }
    base64_encode(expected_sig, 32, expected_sig_b64);

    // 비교를 위해 예상 서명의 패딩 제거
    char *exp_p;
    if ((exp_p = strchr(expected_sig_b64, '=')) != NULL) *exp_p = '\0';

    // 서명 비교 (Timing Attack 방어를 위한 constant-time 비교)
    size_t sig_len = strlen(signature);
    size_t expected_len = strlen(expected_sig_b64);
    if (sig_len != expected_len || CRYPTO_memcmp(signature, expected_sig_b64, sig_len) != 0) {
        log_error("JWT 서명 검증 실패");
        log_debug("Expected: %s", expected_sig_b64);
        log_debug("Got: %s", signature);
        return -1;
    }

    // 페이로드 디코딩 및 파싱
    unsigned char payload_decoded[1024];
    size_t payload_len;
    if (base64_decode(payload, payload_decoded, &payload_len) != 0) {
        return -1;
    }
    payload_decoded[payload_len] = '\0';

    // cJSON을 사용한 JSON 페이로드 파싱
    cJSON *payload_json = cJSON_Parse((const char*)payload_decoded);
    if (!payload_json) {
        log_error("JWT 페이로드 JSON 파싱 실패");
        return -1;
    }

    // user_id 추출
    cJSON *user_id_item = cJSON_GetObjectItem(payload_json, "user_id");
    if (user_id_item && cJSON_IsNumber(user_id_item)) {
        decoded->user_id = user_id_item->valueint;
    } else {
        cJSON_Delete(payload_json);
        return -1;
    }

    // is_admin 추출
    cJSON *is_admin_item = cJSON_GetObjectItem(payload_json, "is_admin");
    if (is_admin_item && cJSON_IsBool(is_admin_item)) {
        decoded->is_admin = cJSON_IsTrue(is_admin_item) ? 1 : 0;
    } else {
        decoded->is_admin = 0;
    }

    // 만료 시간 추출
    cJSON *exp_item = cJSON_GetObjectItem(payload_json, "exp");
    if (exp_item && cJSON_IsNumber(exp_item)) {
        decoded->expires_at = (time_t)exp_item->valuedouble;
    } else {
        cJSON_Delete(payload_json);
        return -1;
    }

    cJSON_Delete(payload_json);

    // 만료 확인
    if (decoded->expires_at < time(NULL)) {
        log_debug("JWT 토큰이 만료되었습니다");
        return -1;
    }

    return 0;
}

/*
 * Authorization 헤더에서 토큰 추출
 */
int extract_token_from_header(const char *auth_header, char *token, size_t token_size) {
    if (!auth_header || !token) return -1;

    // "Bearer " 접두사 확인
    const char *bearer = "Bearer ";
    if (strncmp(auth_header, bearer, strlen(bearer)) != 0) {
        return -1;
    }

    // 토큰 추출
    const char *token_start = auth_header + strlen(bearer);
    strncpy(token, token_start, token_size - 1);
    token[token_size - 1] = '\0';

    // 뒤따르는 공백 제거
    size_t len = strlen(token);
    while (len > 0 && isspace((unsigned char)token[len - 1])) {
        token[--len] = '\0';
    }

    return 0;
}

/*
 * 디렉토리 탐색 공격을 방지하기 위한 파일 경로 검증
 */
int validate_path(const char *path, char *safe_path, size_t safe_path_size) {
    if (!path || !safe_path) return -1;

    // 디렉토리 탐색 시도 확인
    if (strstr(path, "..") != NULL ||
        strstr(path, "\\..") != NULL ||
        strstr(path, "/..") != NULL) {
        return -1;
    }

    // 절대 경로 확인
    if (path[0] == '/' || path[0] == '\\' ||
        (strlen(path) > 1 && path[1] == ':')) {
        return -1;
    }

    // 안전한 경로로 복사
    strncpy(safe_path, path, safe_path_size - 1);
    safe_path[safe_path_size - 1] = '\0';

    // 추가 검증: 특정 문자만 허용
    for (size_t i = 0; i < strlen(safe_path); i++) {
        char c = safe_path[i];
        if (!isalnum((unsigned char)c) && c != '/' && c != '\\' && c != '.' &&
            c != '-' && c != '_' && c != ' ') {
            return -1;
        }
    }

    return 0;
}

/*
 * 명령어 인젝션을 방지하기 위한 파일명 검증
 */
int sanitize_filename(const char *filename, char *safe_filename, size_t safe_size) {
    if (!filename || !safe_filename) return -1;

    size_t j = 0;
    for (size_t i = 0; i < strlen(filename) && j < safe_size - 1; i++) {
        char c = filename[i];
        // 안전한 문자만 허용
        if (isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_') {
            safe_filename[j++] = c;
        } else if (c == ' ') {
            safe_filename[j++] = '_';  // 공백을 언더스코어로 변경
        }
        // 위험한 문자는 건너뜀
    }
    safe_filename[j] = '\0';

    // 빈 결과 확인
    if (j == 0) {
        return -1;
    }

    return 0;
}

/*
 * 명령어 인자의 안전성 확인
 */
int is_safe_command_arg(const char *arg) {
    if (!arg) return 0;

    // 위험한 문자/패턴 목록
    const char *dangerous[] = {
        ";", "&", "|", "`", "$", "(", ")", "{", "}",
        "[", "]", "<", ">", "\\", "\n", "\r", "\"", "'",
        "&&", "||", "../", "..\\", NULL
    };

    for (int i = 0; dangerous[i] != NULL; i++) {
        if (strstr(arg, dangerous[i]) != NULL) {
            return 0;  // 안전하지 않음
        }
    }

    return 1;  // 안전함
}

/*
 * HTTP 응답에 보안 헤더 추가
 */
void add_security_headers(char *response, size_t response_size) {
    char security_headers[2048];
    /* CSP 정책: .env의 CSP_POLICY 사용, 없으면 기본값 */
    const char *csp = g_config.csp_policy[0] ? g_config.csp_policy :
                      "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; "
                      "img-src 'self' data: blob:; media-src 'self' blob:";

    snprintf(security_headers, sizeof(security_headers),
        "X-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\n"
        "X-XSS-Protection: 1; mode=block\r\n"
        "Strict-Transport-Security: max-age=31536000; includeSubDomains\r\n"
        "Content-Security-Policy: %s\r\n"
        "Referrer-Policy: strict-origin-when-cross-origin\r\n",
        csp);

    strncat(response, security_headers, response_size - strlen(response) - 1);
}

/*
 * CSP nonce 생성 (매 요청마다 고유한 nonce)
 * 16바이트 암호학적 난수 -> base64 인코딩 (22-24자)
 */
int generate_csp_nonce(char *nonce, size_t nonce_size) {
    if (!nonce || nonce_size < 25) {
        log_error("CSP nonce 버퍼 크기 부족 (최소 25바이트 필요)");
        return -1;
    }

    unsigned char random_bytes[16];  // 128비트 = 16바이트
    if (RAND_bytes(random_bytes, sizeof(random_bytes)) != 1) {
        log_error("CSP nonce 생성 실패 (RAND_bytes)");
        return -1;
    }

    // base64 인코딩 (16바이트 -> 24자)
    base64_encode(random_bytes, sizeof(random_bytes), nonce);
    return 0;
}

/*
 * nonce를 포함한 보안 헤더 추가 (CSP에 nonce 적용)
 * HTML 응답에 사용 - 'unsafe-inline' 대신 'nonce-{값}' 사용
 */
void add_security_headers_with_nonce(char *response, size_t response_size, const char *nonce) {
    char security_headers[2048];

    // nonce가 없으면 기존 함수 사용 (fallback)
    if (!nonce || strlen(nonce) == 0) {
        add_security_headers(response, response_size);
        return;
    }

    // nonce 기반 CSP 정책 ('unsafe-inline' 제거)
    snprintf(security_headers, sizeof(security_headers),
        "X-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\n"
        "X-XSS-Protection: 1; mode=block\r\n"
        "Strict-Transport-Security: max-age=31536000; includeSubDomains\r\n"
        "Content-Security-Policy: default-src 'self'; "
            "script-src 'self' 'nonce-%s'; "
            "style-src 'self' 'nonce-%s'; "
            "img-src 'self' data: blob:; "
            "media-src 'self' blob:; "
            "connect-src 'self' ws: wss:\r\n"
        "Referrer-Policy: strict-origin-when-cross-origin\r\n",
        nonce, nonce);

    strncat(response, security_headers, response_size - strlen(response) - 1);
}

/*
 * 스레드 로컬 Origin 저장소 (다중 스레드 환경에서 안전)
 */
static __thread char tls_current_origin[256] = {0};

/*
 * 현재 요청의 Origin 설정 (요청 처리 시작 시 호출)
 */
void set_current_request_origin(const char *request) {
    tls_current_origin[0] = '\0';
    if (request) {
        const char *origin = extract_origin_header(request);
        if (origin && origin[0]) {
            strncpy(tls_current_origin, origin, sizeof(tls_current_origin) - 1);
            tls_current_origin[sizeof(tls_current_origin) - 1] = '\0';
        }
    }
}

/*
 * 현재 요청의 Origin 반환 (내부용)
 */
static const char* get_current_request_origin(void) {
    return tls_current_origin[0] ? tls_current_origin : NULL;
}

/*
 * Origin 헤더 추출
 * 요청에서 Origin 헤더 값을 추출하여 반환 (정적 버퍼 사용)
 */
const char* extract_origin_header(const char *request) {
    static __thread char origin_buffer[256];
    origin_buffer[0] = '\0';

    if (!request) return origin_buffer;

    const char *origin_start = strstr(request, "Origin:");
    if (!origin_start) {
        origin_start = strstr(request, "origin:");
    }
    if (!origin_start) return origin_buffer;

    origin_start += 7;  // "Origin:" 건너뛰기
    while (*origin_start == ' ') origin_start++;  // 공백 건너뛰기

    const char *origin_end = strstr(origin_start, "\r\n");
    if (!origin_end) {
        origin_end = origin_start + strlen(origin_start);
    }

    size_t len = origin_end - origin_start;
    if (len >= sizeof(origin_buffer)) len = sizeof(origin_buffer) - 1;

    strncpy(origin_buffer, origin_start, len);
    origin_buffer[len] = '\0';

    return origin_buffer;
}

/*
 * CORS 헤더 추가
 * 다중 origin 지원: 요청의 Origin이 허용 목록에 있으면 해당 origin 사용
 */
void add_cors_headers(char *response, size_t response_size, const char *request_origin) {
    if (!g_config.cors_origin[0]) {
        log_fatal("CORS_ORIGIN not configured - this should not happen");
        return;
    }

    /* NULL이면 스레드 로컬 저장소에서 Origin 가져오기 */
    if (!request_origin || !request_origin[0]) {
        request_origin = get_current_request_origin();
    }

    const char *allowed_origin = NULL;
    static __thread char first_origin[256];

    // 요청 origin이 허용 목록에 있는지 확인
    if (request_origin && request_origin[0]) {
        char origins_copy[256];
        strncpy(origins_copy, g_config.cors_origin, sizeof(origins_copy) - 1);
        origins_copy[sizeof(origins_copy) - 1] = '\0';

        char *saveptr;
        char *token = strtok_r(origins_copy, ",", &saveptr);
        while (token) {
            // 공백 제거
            while (*token == ' ') token++;
            if (strcmp(token, request_origin) == 0) {
                allowed_origin = request_origin;
                break;
            }
            token = strtok_r(NULL, ",", &saveptr);
        }
    }

    // 일치하는 origin이 없으면 첫 번째 origin 사용
    if (!allowed_origin) {
        char origins_copy[256];
        strncpy(origins_copy, g_config.cors_origin, sizeof(origins_copy) - 1);
        origins_copy[sizeof(origins_copy) - 1] = '\0';

        char *comma = strchr(origins_copy, ',');
        if (comma) *comma = '\0';

        strncpy(first_origin, origins_copy, sizeof(first_origin) - 1);
        first_origin[sizeof(first_origin) - 1] = '\0';
        allowed_origin = first_origin;
    }

    char cors_headers[512];
    snprintf(cors_headers, sizeof(cors_headers),
        "Access-Control-Allow-Origin: %s\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type, Authorization, X-CSRF-Token\r\n"
        "Access-Control-Allow-Credentials: true\r\n"
        "Access-Control-Max-Age: 86400\r\n"
        "Vary: Origin\r\n",
        allowed_origin);

    strncat(response, cors_headers, response_size - strlen(response) - 1);
}

/*
 * CSRF 토큰 생성 (Double Submit Cookie 패턴)
 * 32바이트 랜덤 값을 hex 문자열로 변환
 */
int generate_csrf_token(char *token, size_t token_size) {
    if (!token || token_size < 65) return -1;

    unsigned char random_bytes[32];
    if (RAND_bytes(random_bytes, sizeof(random_bytes)) != 1) {
        log_error("CSRF 토큰 생성 실패");
        return -1;
    }

    for (int i = 0; i < 32; i++) {
        snprintf(token + (i * 2), 3, "%02x", random_bytes[i]);
    }
    token[64] = '\0';
    return 0;
}

/*
 * CSRF 토큰 검증 (Double Submit Cookie 패턴)
 * Cookie의 csrf_token과 헤더의 X-CSRF-Token 비교
 */
int verify_csrf_token(const char *cookie_token, const char *header_token) {
    if (!cookie_token || !header_token) return 0;

    size_t cookie_len = strlen(cookie_token);
    size_t header_len = strlen(header_token);

    if (cookie_len != header_len || cookie_len == 0) return 0;

    // Constant-time 비교로 타이밍 공격 방어
    return (CRYPTO_memcmp(cookie_token, header_token, cookie_len) == 0) ? 1 : 0;
}

/*
 * Set-Cookie 헤더로 JWT 쿠키 설정
 * HttpOnly, Secure, SameSite=None 속성 포함
 * Domain=.hibiscus.biz로 모든 서브도메인에서 쿠키 공유 (QUIC 스트리밍 지원)
 */
void add_jwt_cookie_header(char *response, size_t response_size, const char *token, int max_age) {
    char cookie_header[1024];

    // 프로덕션 환경: HTTPS 필수이므로 Secure 플래그 추가
    // Secure 플래그: HTTPS 연결에서만 쿠키 전송 (MITM 공격 방지)
    // SameSite=None + Secure: 크로스 사이트(서브도메인 간) 쿠키 전송 허용
    // Domain=.hibiscus.biz: streamingapi, quicstreamingapi 등 모든 서브도메인에서 쿠키 공유
    snprintf(cookie_header, sizeof(cookie_header),
        "Set-Cookie: jwt=%s; HttpOnly; Secure; SameSite=None; Domain=.hibiscus.biz; Path=/; Max-Age=%d\r\n",
        token, max_age);

    strncat(response, cookie_header, response_size - strlen(response) - 1);
}

/*
 * Set-Cookie 헤더로 CSRF 토큰 쿠키 설정
 * JavaScript에서 읽을 수 있도록 HttpOnly 미포함
 * Domain=.hibiscus.biz로 모든 서브도메인에서 쿠키 공유
 */
void add_csrf_cookie_header(char *response, size_t response_size, const char *token, int max_age) {
    char cookie_header[512];

    snprintf(cookie_header, sizeof(cookie_header),
        "Set-Cookie: csrf_token=%s; Secure; SameSite=None; Domain=.hibiscus.biz; Path=/; Max-Age=%d\r\n",
        token, max_age);

    strncat(response, cookie_header, response_size - strlen(response) - 1);
}

/*
 * 쿠키 삭제용 Set-Cookie 헤더 추가 (로그아웃 시)
 * Domain=.hibiscus.biz로 모든 서브도메인에서 쿠키 삭제
 */
void add_clear_cookies_header(char *response, size_t response_size) {
    const char *clear_headers =
        "Set-Cookie: jwt=; HttpOnly; Secure; SameSite=None; Domain=.hibiscus.biz; Path=/; Max-Age=0\r\n"
        "Set-Cookie: csrf_token=; Secure; SameSite=None; Domain=.hibiscus.biz; Path=/; Max-Age=0\r\n";

    strncat(response, clear_headers, response_size - strlen(response) - 1);
}

/*
 * Cookie 헤더에서 특정 쿠키 값 추출
 */
int extract_cookie_value(const char *cookie_header, const char *cookie_name,
                         char *value, size_t value_size) {
    if (!cookie_header || !cookie_name || !value) return -1;

    // "cookie_name=" 패턴 검색
    char pattern[128];
    snprintf(pattern, sizeof(pattern), "%s=", cookie_name);

    const char *start = strstr(cookie_header, pattern);
    if (!start) return -1;

    start += strlen(pattern);

    // 세미콜론 또는 문자열 끝까지 값 복사
    size_t i = 0;
    while (start[i] != '\0' && start[i] != ';' && start[i] != ' ' && i < value_size - 1) {
        value[i] = start[i];
        i++;
    }
    value[i] = '\0';

    return (i > 0) ? 0 : -1;
}

/* 사용 중인 .env 파일 경로를 기억해서 JWT_SECRET 저장 시 동일 파일을 갱신 */
static char g_env_path[512] = ".env";

/*
 * JWT_SECRET 자동 생성 (Phase 1.5)
 * 48바이트 난수 → 64자 base64 문자열
 */
static int generate_jwt_secret_auto(char *buffer, size_t buffer_size) {
    unsigned char random_bytes[48];  // 48바이트 → 64자 base64 출력

    if (buffer_size < 65) {
        log_error("JWT_SECRET 버퍼가 너무 작습니다");
        return -1;
    }

    if (RAND_bytes(random_bytes, sizeof(random_bytes)) != 1) {
        log_error("JWT_SECRET 생성을 위한 난수 생성 실패 (OpenSSL RAND_bytes)");
        return -1;
    }

    // base64 인코딩 (기존 함수 활용)
    base64_encode(random_bytes, sizeof(random_bytes), buffer);

    return 0;
}

/*
 * .env 파일에 JWT_SECRET 저장 (Phase 1.5)
 * 기존 파일 내용을 읽고, JWT_SECRET 라인을 추가/업데이트
 */
static int save_jwt_secret_to_env(const char *env_path, const char *jwt_secret) {
    const char *path = (env_path && env_path[0]) ? env_path : ".env";

    FILE *env_file = fopen(path, "r");
    if (!env_file) {
        // 파일이 없으면 새로 생성하여 추가
        env_file = fopen(path, "w");
        if (!env_file) {
            log_error(".env 파일 생성 실패");
            return -1;
        }
        fprintf(env_file, "# Auto-generated JWT_SECRET\n");
        fprintf(env_file, "JWT_SECRET=%s\n", jwt_secret);
        fclose(env_file);
        return 0;
    }

    // 기존 파일 내용 읽기
    char content[16384] = {0};  // 최대 16KB
    size_t total_read = 0;
    size_t bytes_read;
    while ((bytes_read = fread(content + total_read, 1, sizeof(content) - total_read - 1, env_file)) > 0) {
        total_read += bytes_read;
        if (total_read >= sizeof(content) - 1) break;
    }
    content[total_read] = '\0';
    fclose(env_file);

    // JWT_SECRET 라인이 이미 있는지 확인
    char *jwt_line = strstr(content, "JWT_SECRET=");
    if (jwt_line) {
        // 이미 존재하면 덮어쓰지 않음 (비어있는 경우만 처리됨)
        return 0;
    }

    // JWT_SECRET 추가
    env_file = fopen(path, "a");
    if (!env_file) {
        log_error(".env 파일 열기 실패");
        return -1;
    }

    fprintf(env_file, "\n# Auto-generated JWT_SECRET (서버 첫 시작 시 자동 생성됨)\n");
    fprintf(env_file, "JWT_SECRET=%s\n", jwt_secret);
    fclose(env_file);

    return 0;
}

/*
 * .env 파일에서 설정 불러오기
 */
int load_env_config(void) {
    // 설정 초기화
    memset(&g_config, 0, sizeof(g_config));

    /* .env 파일 검색: 1) 현재 디렉터리 2) backend/.env (루트에서 실행하는 경우) */
    const char *env_candidates[] = {".env", "backend/.env", "../backend/.env", NULL};
    FILE *env_file = NULL;
    const char *found_env_path = NULL;

    for (int i = 0; env_candidates[i]; i++) {
        env_file = fopen(env_candidates[i], "r");
        if (env_file) {
            found_env_path = env_candidates[i];
            break;
        }
    }

    if (!env_file) {
        /* 로거 초기화 전이므로 fprintf 유지 */
        fprintf(stderr, "[Error] .env 파일을 찾을 수 없습니다\n");
        fprintf(stderr, "실행 디렉터리(%s) 기준 .env 또는 backend/.env를 찾지 못했습니다\n", ".");
        fprintf(stderr, "필요한 설정이 포함된 .env 파일이 있는지 확인하세요\n");
        return -1;
    }

    /* 사용 중인 .env 경로 저장 (JWT_SECRET 자동 저장 시 동일 파일 사용) */
    strncpy(g_env_path, found_env_path, sizeof(g_env_path) - 1);
    g_env_path[sizeof(g_env_path) - 1] = '\0';

    char env_dir[512] = {0};
    char env_path_buf[512];
    if (platform_get_absolute_path(g_env_path, env_path_buf, sizeof(env_path_buf)) == 0) {
        strncpy(env_dir, env_path_buf, sizeof(env_dir) - 1);
        env_dir[sizeof(env_dir) - 1] = '\0';
        char *forward = strrchr(env_dir, '/');
        char *back = strrchr(env_dir, '\\');
        char *sep = forward;
        if (!sep || (back && back > sep)) {
            sep = back;
        }
        if (sep) {
            *sep = '\0';
        }
    }

    char line[512];
    while (fgets(line, sizeof(line), env_file)) {
        // 주석과 빈 줄 건너뛰기
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }

        // KEY=VALUE 파싱
        char *key = strtok(line, "=");
        char *value = strtok(NULL, "\n\r");

        if (key && value) {
            // 공백 제거
            while (*key == ' ') key++;
            while (*value == ' ') value++;

            // 설정 값 지정
            if (strcmp(key, "JWT_SECRET") == 0) {
                strncpy(g_config.jwt_secret, value, sizeof(g_config.jwt_secret) - 1);
            } else if (strcmp(key, "JWT_EXPIRY") == 0) {
                // 시간 형식 파싱 (예: "24h", "7d", "3600s")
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
                /* 환경변수가 있으면 우선 사용 (docker-compose environment 지원) */
                const char *env_cors = getenv("CORS_ORIGIN");
                if (env_cors && env_cors[0]) {
                    strncpy(g_config.cors_origin, env_cors, sizeof(g_config.cors_origin) - 1);
                } else {
                    strncpy(g_config.cors_origin, value, sizeof(g_config.cors_origin) - 1);
                }
            } else if (strcmp(key, "CSP_POLICY") == 0) {
                strncpy(g_config.csp_policy, value, sizeof(g_config.csp_policy) - 1);
            } else if (strcmp(key, "SESSION_TIMEOUT") == 0) {
                g_config.session_timeout = atoi(value);
            } else if (strcmp(key, "FFMPEG_PATH") == 0) {
                strncpy(g_config.ffmpeg_path, value, sizeof(g_config.ffmpeg_path) - 1);
            } else if (strcmp(key, "FFPROBE_PATH") == 0) {
                strncpy(g_config.ffprobe_path, value, sizeof(g_config.ffprobe_path) - 1);
            } else if (strcmp(key, "THUMBNAIL_TIME_OFFSET") == 0) {
                g_config.thumbnail_time_offset = atoi(value);
            }
#ifdef ENABLE_QUIC
            // QUIC/HTTP3 설정
            else if (strcmp(key, "QUIC_ENABLED") == 0) {
                g_config.quic_enabled = (strcmp(value, "true") == 0 || strcmp(value, "1") == 0);
            } else if (strcmp(key, "QUIC_PORT") == 0) {
                g_config.quic_port = atoi(value);
            } else if (strcmp(key, "QUIC_ALT_SVC_PORT") == 0) {
                g_config.quic_alt_svc_port = atoi(value);
            } else if (strcmp(key, "QUIC_CERT_PATH") == 0) {
                const char *env_cert = getenv("QUIC_CERT_PATH");
                if (env_cert && env_cert[0]) {
                    strncpy(g_config.quic_cert_path, env_cert, sizeof(g_config.quic_cert_path) - 1);
                } else {
                    strncpy(g_config.quic_cert_path, value, sizeof(g_config.quic_cert_path) - 1);
                }
            } else if (strcmp(key, "QUIC_KEY_PATH") == 0) {
                const char *env_key = getenv("QUIC_KEY_PATH");
                if (env_key && env_key[0]) {
                    strncpy(g_config.quic_key_path, env_key, sizeof(g_config.quic_key_path) - 1);
                } else {
                    strncpy(g_config.quic_key_path, value, sizeof(g_config.quic_key_path) - 1);
                }
            } else if (strcmp(key, "QUIC_ENABLE_0RTT") == 0) {
                g_config.quic_enable_0rtt = (strcmp(value, "true") == 0 || strcmp(value, "1") == 0);
            } else if (strcmp(key, "QUIC_CONGESTION_CONTROL") == 0) {
                if (strcmp(value, "bbr") == 0) {
                    g_config.quic_cc_algo = 1;  // BBR
                } else {
                    g_config.quic_cc_algo = 0;  // CUBIC (default)
                }
            } else if (strcmp(key, "QUIC_ENABLE_MIGRATION") == 0) {
                g_config.quic_enable_migration = (strcmp(value, "true") == 0 || strcmp(value, "1") == 0);
            }
#endif
            // Logging 설정
            if (strcmp(key, "LOG_LEVEL") == 0) {
                if (strcasecmp(value, "debug") == 0) {
                    g_config.log_level = 0;  // LOG_LEVEL_DEBUG
                } else if (strcasecmp(value, "info") == 0) {
                    g_config.log_level = 1;  // LOG_LEVEL_INFO
                } else if (strcasecmp(value, "warn") == 0 || strcasecmp(value, "warning") == 0) {
                    g_config.log_level = 2;  // LOG_LEVEL_WARN
                } else if (strcasecmp(value, "error") == 0) {
                    g_config.log_level = 3;  // LOG_LEVEL_ERROR
                } else if (strcasecmp(value, "fatal") == 0) {
                    g_config.log_level = 4;  // LOG_LEVEL_FATAL
                } else if (strcasecmp(value, "none") == 0 || strcasecmp(value, "off") == 0) {
                    g_config.log_level = 5;  // LOG_LEVEL_NONE
                } else {
                    g_config.log_level = DEFAULT_LOG_LEVEL;
                }
            } else if (strcmp(key, "LOG_FILE") == 0) {
                strncpy(g_config.log_file, value, sizeof(g_config.log_file) - 1);
            } else if (strcmp(key, "LOG_MAX_SIZE") == 0) {
                g_config.log_max_size = (size_t)atoll(value);
            } else if (strcmp(key, "LOG_BACKUP_COUNT") == 0) {
                g_config.log_backup_count = atoi(value);
            }
        }
    }
    fclose(env_file);

    normalize_directory_path(g_config.db_path, sizeof(g_config.db_path), env_dir, DEFAULT_DB_PATH);
    normalize_directory_path(g_config.upload_dir, sizeof(g_config.upload_dir), env_dir, DEFAULT_UPLOAD_DIR);
    normalize_directory_path(g_config.thumbnail_dir, sizeof(g_config.thumbnail_dir), env_dir, DEFAULT_THUMBNAIL_DIR);
    normalize_directory_path(g_config.temp_upload_dir, sizeof(g_config.temp_upload_dir), env_dir, DEFAULT_TEMP_UPLOAD_DIR);  // Phase 5.3

#ifdef ENABLE_QUIC
    // QUIC 인증서 경로 정규화
    if (g_config.quic_cert_path[0] != '\0') {
        normalize_directory_path(g_config.quic_cert_path, sizeof(g_config.quic_cert_path), env_dir, NULL);
    }
    if (g_config.quic_key_path[0] != '\0') {
        normalize_directory_path(g_config.quic_key_path, sizeof(g_config.quic_key_path), env_dir, NULL);
    }

    // QUIC 기본값 설정
    if (g_config.quic_enabled && g_config.quic_port == 0) {
        g_config.quic_port = DEFAULT_QUIC_PORT;
    }
    // Alt-Svc 포트 기본값: 설정되지 않으면 quic_port 사용 (하위 호환성)
    if (g_config.quic_enabled && g_config.quic_alt_svc_port == 0) {
        g_config.quic_alt_svc_port = g_config.quic_port;
    }
#endif

    // Logging 경로 정규화 및 기본값 설정
    if (g_config.log_file[0] != '\0') {
        normalize_directory_path(g_config.log_file, sizeof(g_config.log_file), env_dir, NULL);
    } else {
        normalize_directory_path(g_config.log_file, sizeof(g_config.log_file), env_dir, DEFAULT_LOG_FILE);
    }
    if (g_config.log_max_size == 0) {
        g_config.log_max_size = DEFAULT_LOG_MAX_SIZE;
    }
    if (g_config.log_backup_count == 0) {
        g_config.log_backup_count = DEFAULT_LOG_BACKUP_COUNT;
    }

    // 필수 설정 검증 및 JWT_SECRET 자동 생성 (Phase 1.5)
    if (strlen(g_config.jwt_secret) == 0) {
        printf("[보안] JWT_SECRET이 설정되지 않았습니다. 자동 생성합니다...\n");

        if (generate_jwt_secret_auto(g_config.jwt_secret, sizeof(g_config.jwt_secret)) != 0) {
            fprintf(stderr, "[Error] JWT_SECRET 자동 생성 실패\n");
            return -1;
        }

        // .env 파일에 저장
        if (save_jwt_secret_to_env(g_env_path, g_config.jwt_secret) == 0) {
            printf("[보안] JWT_SECRET을 .env 파일에 저장했습니다\n");
        } else {
            printf("[경고] JWT_SECRET을 .env에 저장하지 못했습니다 (메모리에만 유지)\n");
        }

        printf("[보안] 생성된 JWT_SECRET 길이: %zu자\n", strlen(g_config.jwt_secret));
    }

    // Phase 9.1: CORS_ORIGIN 필수 검증 - 미설정 시 서버 시작 차단
    if (!g_config.cors_origin[0]) {
        fprintf(stderr, "[CRITICAL] CORS_ORIGIN is not configured in .env\n");
        fprintf(stderr, "[CRITICAL] Please set CORS_ORIGIN to your frontend URL\n");
        fprintf(stderr, "[CRITICAL] Example: CORS_ORIGIN=http://localhost:5173\n");
        fprintf(stderr, "[CRITICAL] Server cannot start without CORS configuration.\n");
        return -1;
    }

    if (g_config.server_port == 0) {
        fprintf(stderr, "[Error] SERVER_PORT가 설정되지 않았습니다\n");
        return -1;
    }

    if (g_config.server_port < 1 || g_config.server_port > 65535) {
        fprintf(stderr, "[Error] SERVER_PORT는 1에서 65535 사이여야 합니다\n");
        return -1;
    }

    if (strlen(g_config.db_path) == 0) {
        fprintf(stderr, "[Error] SQLITE_DB_PATH가 설정되지 않았습니다\n");
        return -1;
    }

    printf(".env 파일에서 설정을 불러왔습니다\n");
    printf("  서버 포트: %d\n", g_config.server_port);
    printf("  데이터베이스 경로: %s\n", g_config.db_path);
    printf("  CORS 오리진: %s\n", g_config.cors_origin);
    printf("  JWT 만료 시간: %d 초\n", g_config.jwt_expiry_seconds);

#ifdef ENABLE_QUIC
    if (g_config.quic_enabled) {
        printf("  QUIC 포트: %d\n", g_config.quic_port);
        printf("  QUIC 인증서: %s\n", g_config.quic_cert_path);
        printf("  QUIC 0-RTT: %s\n", g_config.quic_enable_0rtt ? "활성화" : "비활성화");
        printf("  QUIC 혼잡 제어: %s\n", g_config.quic_cc_algo == 1 ? "BBR" : "CUBIC");
        printf("  QUIC 연결 이관: %s\n", g_config.quic_enable_migration ? "활성화" : "비활성화");
    }
#endif

    return 0;
}

/*
 * 새 세션 생성
 */
int create_session(int user_id, int is_admin, const char *ip_address, session_t *session) {
    if (!session) return -1;

    // 암호학적으로 안전한 세션 ID 생성 (OpenSSL RAND_bytes)
    unsigned char random_bytes[32];
    if (RAND_bytes(random_bytes, sizeof(random_bytes)) != 1) {
        LOG_ERROR(LOG_CAT_SESSION, "세션 ID 생성을 위한 난수 생성 실패");
        return -1;
    }

    // 32바이트 → 64자 hex 문자열로 변환
    char hex_id[65];
    for (int i = 0; i < 32; i++) {
        snprintf(hex_id + (i * 2), 3, "%02x", random_bytes[i]);
    }
    hex_id[64] = '\0';

    strncpy(session->session_id, hex_id, sizeof(session->session_id) - 1);
    session->session_id[sizeof(session->session_id) - 1] = '\0';

    session->user_id = user_id;
    session->is_admin = is_admin;
    session->created_at = time(NULL);
    session->expires_at = session->created_at + g_config.session_timeout;

    if (ip_address) {
        strncpy(session->ip_address, ip_address, sizeof(session->ip_address) - 1);
        session->ip_address[sizeof(session->ip_address) - 1] = '\0';
    }

    // 데이터베이스에 세션 저장
    return db_save_session(session);
}

/*
 * 세션 검증
 */
int validate_session(const char *session_id, session_t *session) {
    if (!session_id || !session) return -1;

    // 데이터베이스에서 세션 불러오기
    if (db_load_session(session_id, session) != 0) {
        return -1;
    }

    // 만료 확인
    if (session->expires_at < time(NULL)) {
        // 세션 만료됨
        db_delete_session(session_id);
        return -1;
    }

    return 0;
}

/*
 * 세션 삭제
 */
int delete_session(const char *session_id) {
    return db_delete_session(session_id);
}

/*
 * 만료된 세션 정리
 */
int cleanup_expired_sessions(void) {
    return db_cleanup_expired_sessions();
}
