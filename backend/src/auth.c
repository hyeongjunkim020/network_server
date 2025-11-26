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
#include <cjson/cJSON.h>
#include "auth.h"
#include "database.h"
#include "config.h"
#include "platform/platform_fs.h"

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
    FILE *urandom;

    if (!password || !hash || hash_size < 61) {
        return -1;
    }

    // salt 생성을 위한 난수 데이터 생성
    urandom = fopen("/dev/urandom", "rb");
    if (!urandom) {
        // 대체 방법: 시간 기반 의사 난수 사용
        srand((unsigned)time(NULL));
        for (int i = 0; i < 16; i++) {
            random_data[i] = (unsigned char)(rand() % 256);
        }
    } else {
        if (fread(random_data, 1, 16, urandom) != 16) {
            fclose(urandom);
            fprintf(stderr, "[Error] 난수 데이터 읽기 실패\n");
            return -1;
        }
        fclose(urandom);
    }

    // 설정에서 bcrypt 라운드를 사용하여 salt 생성
    result = _crypt_gensalt_blowfish_rn("$2b$", g_config.bcrypt_rounds,
                                        (const char *)random_data, 16,
                                        salt, sizeof(salt));
    if (!result) {
        fprintf(stderr, "[Error] bcrypt salt 생성 실패\n");
        return -1;
    }

    // 생성된 salt로 비밀번호 해싱
    result = _crypt_blowfish_rn(password, salt, hash, hash_size);
    if (!result) {
        fprintf(stderr, "[Error] 비밀번호 해싱 실패\n");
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

    // $2로 시작하는지 확인 (bcrypt 형식)
    if (hash[0] != '$' || hash[1] != '2') {
        // 평문 비밀번호 비교 (초기 설정용)
        return strcmp(password, hash) == 0 ? 1 : 0;
    }

    // bcrypt로 검증
    result = _crypt_blowfish_rn(password, hash, output, sizeof(output));
    if (!result) {
        return 0;
    }

    // 결과와 원본 해시 비교
    return (strcmp(output, hash) == 0) ? 1 : 0;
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
        fprintf(stderr, "[Error] HMAC-SHA256 계산 실패\n");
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
        fprintf(stderr, "[Error] 메모리 할당 실패: JWT token\n");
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
        fprintf(stderr, "[Error] JWT 서명 생성 실패\n");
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

    // 서명 비교
    if (strcmp(signature, expected_sig_b64) != 0) {
        fprintf(stderr, "[Error] JWT 서명 검증 실패\n");
        fprintf(stderr, "Expected: %s\n", expected_sig_b64);
        fprintf(stderr, "Got: %s\n", signature);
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
        fprintf(stderr, "[Error] JWT 페이로드 JSON 파싱 실패\n");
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
        fprintf(stderr, "[Error] JWT 토큰이 만료되었습니다\n");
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
 * CORS 헤더 추가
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
 * .env 파일에서 설정 불러오기
 */
int load_env_config(void) {
    // 설정 초기화
    memset(&g_config, 0, sizeof(g_config));

    // .env 파일 불러오기 시도
    FILE *env_file = fopen(".env", "r");
    if (!env_file) {
        fprintf(stderr, "[Error] .env 파일을 찾을 수 없습니다\n");
        fprintf(stderr, "필요한 설정이 포함된 .env 파일이 있는지 확인하세요\n");
        return -1;
    }

    char env_dir[512] = {0};
    char env_path[512];
    if (platform_get_absolute_path(".env", env_path, sizeof(env_path)) == 0) {
        strncpy(env_dir, env_path, sizeof(env_dir) - 1);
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
                strncpy(g_config.cors_origin, value, sizeof(g_config.cors_origin) - 1);
            } else if (strcmp(key, "SESSION_TIMEOUT") == 0) {
                g_config.session_timeout = atoi(value);
            } else if (strcmp(key, "RATE_LIMIT_WINDOW") == 0) {
                g_config.rate_limit_window = atoi(value);
            } else if (strcmp(key, "RATE_LIMIT_MAX_REQUESTS") == 0) {
                g_config.rate_limit_max = atoi(value);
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
            } else if (strcmp(key, "QUIC_CERT_PATH") == 0) {
                strncpy(g_config.quic_cert_path, value, sizeof(g_config.quic_cert_path) - 1);
            } else if (strcmp(key, "QUIC_KEY_PATH") == 0) {
                strncpy(g_config.quic_key_path, value, sizeof(g_config.quic_key_path) - 1);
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
        }
    }
    fclose(env_file);

    normalize_directory_path(g_config.db_path, sizeof(g_config.db_path), env_dir, DEFAULT_DB_PATH);
    normalize_directory_path(g_config.upload_dir, sizeof(g_config.upload_dir), env_dir, DEFAULT_UPLOAD_DIR);
    normalize_directory_path(g_config.thumbnail_dir, sizeof(g_config.thumbnail_dir), env_dir, DEFAULT_THUMBNAIL_DIR);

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
#endif

    // 필수 설정 검증
    if (strlen(g_config.jwt_secret) == 0) {
        fprintf(stderr, "[Error] JWT_SECRET이 설정되지 않았습니다\n");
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

    // 간단한 세션 ID 생성
    snprintf(session->session_id, sizeof(session->session_id),
             "%d_%ld_%d", user_id, (long)time(NULL), rand());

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
