/*
 * 보안 서버 코어 구현
 * 버퍼 오버플로우, 경로 탐색, 스레드 안전성 수정 완료
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include "platform/platform_network.h"
#include "platform/platform_thread.h"
#include "platform/platform_fs.h"
#include "server.h"
#include "thread_pool.h"  // 스레드 풀 추가
#include "config.h"
#include "api.h"
#include "auth.h"

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_SERVER
#include "logger.h"

#ifdef ENABLE_QUIC
#include "platform/platform_quic.h"
#endif

static socket_t server_socket = INVALID_SOCKET_VALUE;
volatile int server_running = 0;

// 스레드 풀 인스턴스
static thread_pool_t *server_thread_pool = NULL;
#define THREAD_POOL_SIZE 10      // 워커 스레드 개수
#define TASK_QUEUE_SIZE 100      // 대기 큐 크기

// HTTP 요청 읽기 제한 (Phase 4: 보안 강화)
#define MAX_HEADER_SIZE 8192         // 8KB 최대 헤더 크기
#define MAX_BODY_SIZE (2ULL * 1024 * 1024 * 1024)  // 2GB 최대 바디 크기 (영상 업로드 지원)
#define RECV_TIMEOUT_MS 30000        // 30초 수신 타임아웃

/*
 * HTTP 헤더 빌더 구조체 (Phase 4.6: strcat 대체)
 * 버퍼 오버플로우 방지를 위한 안전한 헤더 빌딩
 */
typedef struct {
    char *buffer;
    size_t size;
    size_t used;
} http_header_builder_t;

/*
 * 헤더 빌더 초기화
 */
static void header_builder_init(http_header_builder_t *builder, char *buffer, size_t size) {
    builder->buffer = buffer;
    builder->size = size;
    builder->used = 0;
    if (size > 0) buffer[0] = '\0';
}

/*
 * 헤더에 문자열 안전하게 추가
 * 반환: 성공 시 0, 버퍼 부족 시 -1
 */
static int header_builder_append(http_header_builder_t *builder, const char *str) {
    if (!builder || !str) return -1;

    size_t len = strlen(str);
    size_t remaining = builder->size - builder->used;

    if (len >= remaining) {
        // 버퍼 부족 - 가능한 만큼만 추가
        if (remaining > 1) {
            memcpy(builder->buffer + builder->used, str, remaining - 1);
            builder->used = builder->size - 1;
            builder->buffer[builder->used] = '\0';
        }
        return -1;
    }

    memcpy(builder->buffer + builder->used, str, len);
    builder->used += len;
    builder->buffer[builder->used] = '\0';
    return 0;
}

/*
 * printf 스타일로 헤더에 안전하게 추가
 * 반환: 성공 시 0, 버퍼 부족 시 -1
 */
static int header_builder_appendf(http_header_builder_t *builder, const char *fmt, ...) {
    if (!builder || !fmt) return -1;

    size_t remaining = builder->size - builder->used;
    if (remaining <= 1) return -1;

    va_list args;
    va_start(args, fmt);
    int written = vsnprintf(builder->buffer + builder->used, remaining, fmt, args);
    va_end(args);

    if (written < 0) return -1;

    if ((size_t)written >= remaining) {
        // 잘림 발생
        builder->used = builder->size - 1;
        builder->buffer[builder->used] = '\0';
        return -1;
    }

    builder->used += written;
    return 0;
}

/*
 * 문자열 내 모든 플레이스홀더를 실제 값으로 치환 (Phase 8.3)
 * 반환: 새로 할당된 결과 문자열 (호출자가 free 해야 함), 실패 시 NULL
 */
static char* replace_all_placeholder(const char *source, const char *placeholder, const char *replacement) {
    if (!source || !placeholder || !replacement) return NULL;

    size_t src_len = strlen(source);
    size_t ph_len = strlen(placeholder);
    size_t rep_len = strlen(replacement);

    if (ph_len == 0) {
        // 빈 플레이스홀더 - 원본 복사
        char *result = (char*)malloc(src_len + 1);
        if (result) strcpy(result, source);
        return result;
    }

    // 플레이스홀더 개수 세기
    int count = 0;
    const char *pos = source;
    while ((pos = strstr(pos, placeholder)) != NULL) {
        count++;
        pos += ph_len;
    }

    if (count == 0) {
        // 플레이스홀더 없음 - 원본 복사
        char *result = (char*)malloc(src_len + 1);
        if (result) strcpy(result, source);
        return result;
    }

    // 결과 버퍼 할당 (크기 변화 고려)
    size_t result_size = src_len + (count * (rep_len > ph_len ? rep_len - ph_len : 0)) + 1;
    char *result = (char*)malloc(result_size);
    if (!result) return NULL;

    // 치환 수행
    char *dest = result;
    pos = source;
    const char *next;

    while ((next = strstr(pos, placeholder)) != NULL) {
        // 플레이스홀더 전까지 복사
        size_t chunk_len = next - pos;
        memcpy(dest, pos, chunk_len);
        dest += chunk_len;

        // 치환 값 복사
        memcpy(dest, replacement, rep_len);
        dest += rep_len;

        pos = next + ph_len;
    }

    // 나머지 복사
    strcpy(dest, pos);

    return result;
}

/*
 * CSP nonce를 삽입한 index.html 서빙 (Phase 8.3)
 * 플레이스홀더 %CSP_NONCE%를 실제 nonce 값으로 치환
 */
int send_index_html_with_csp_nonce(socket_t client_socket, const char *base_dir) {
    // 1. CSP nonce 생성
    char nonce[32];
    if (generate_csp_nonce(nonce, sizeof(nonce)) != 0) {
        return send_http_response(client_socket, 500, "text/plain",
                                  "Nonce generation failed", 24);
    }

    // 2. index.html 파일 경로 구성
    char full_path[512];
    snprintf(full_path, sizeof(full_path), "%s/dist/index.html", base_dir);

    // 3. 파일 열기
    FILE *file = fopen(full_path, "rb");
    if (!file) {
        // fallback: dist 없이 직접 시도
        snprintf(full_path, sizeof(full_path), "%s/index.html", base_dir);
        file = fopen(full_path, "rb");
        if (!file) {
            log_error("index.html not found: %s", full_path);
            return send_http_response(client_socket, 404, "text/plain",
                                      "index.html not found", 20);
        }
    }

    // 4. 파일 크기 확인
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (file_size <= 0 || file_size > 1024 * 1024) {  // 최대 1MB
        fclose(file);
        return send_http_response(client_socket, 500, "text/plain",
                                  "Invalid file size", 17);
    }

    // 5. 파일 내용 읽기
    char *html_content = (char*)malloc(file_size + 1);
    if (!html_content) {
        fclose(file);
        return send_http_response(client_socket, 500, "text/plain",
                                  "Memory allocation failed", 24);
    }

    size_t bytes_read = fread(html_content, 1, file_size, file);
    fclose(file);
    html_content[bytes_read] = '\0';

    // 6. 플레이스홀더 치환 (%CSP_NONCE% -> 실제 nonce)
    char *result = replace_all_placeholder(html_content, "%CSP_NONCE%", nonce);
    free(html_content);

    if (!result) {
        return send_http_response(client_socket, 500, "text/plain",
                                  "Template processing failed", 26);
    }

    size_t result_len = strlen(result);

    // 7. HTTP 헤더 생성 (nonce 포함 CSP)
    char headers[4096];
    snprintf(headers, sizeof(headers),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-cache\r\n",
        result_len);

    add_cors_headers(headers, sizeof(headers), NULL);
    add_security_headers_with_nonce(headers, sizeof(headers), nonce);

#ifdef ENABLE_QUIC
    extern void add_alt_svc_header(char *response, size_t response_size);
    add_alt_svc_header(headers, sizeof(headers));
#endif

    // 버퍼 오버플로우 방지: 안전한 헤더 종결
    size_t hdr_len = strlen(headers);
    if (hdr_len + 2 < sizeof(headers)) {
        headers[hdr_len] = '\r';
        headers[hdr_len + 1] = '\n';
        headers[hdr_len + 2] = '\0';
    }

    // 8. 응답 전송
    platform_socket_send(client_socket, headers, (int)strlen(headers), 0);
    platform_socket_send(client_socket, result, (int)result_len, 0);

    free(result);
    return 0;
}

/*
 * HTTP 헤더에서 특정 헤더 값 추출
 * 반환: 성공 시 0, 실패 시 -1
 */
static int get_header_value(const char *request, const char *header_name,
                            char *value, size_t value_size) {
    if (!request || !header_name || !value || value_size == 0) return -1;

    value[0] = '\0';

    // 헤더 이름 검색 (대소문자 구분 없이)
    const char *p = request;
    size_t name_len = strlen(header_name);

    while ((p = strchr(p, '\n')) != NULL) {
        p++;  // 줄바꿈 건너뛰기

        // 헤더 끝 확인
        if (*p == '\r' || *p == '\n' || *p == '\0') break;

        // 헤더 이름 비교 (대소문자 무시)
        int match = 1;
        for (size_t i = 0; i < name_len && match; i++) {
            if (tolower((unsigned char)p[i]) != tolower((unsigned char)header_name[i])) {
                match = 0;
            }
        }

        if (match && p[name_len] == ':') {
            // 값 시작 위치
            const char *val_start = p + name_len + 1;
            while (*val_start == ' ' || *val_start == '\t') val_start++;

            // 값 끝 위치
            const char *val_end = val_start;
            while (*val_end && *val_end != '\r' && *val_end != '\n') val_end++;

            size_t val_len = val_end - val_start;
            if (val_len >= value_size) val_len = value_size - 1;

            memcpy(value, val_start, val_len);
            value[val_len] = '\0';
            return 0;
        }
    }

    return -1;
}

/*
 * Content-Length 헤더 파싱
 * 반환: Content-Length 값, 없거나 오류 시 -1
 */
static long parse_content_length(const char *request) {
    char value[32];
    if (get_header_value(request, "Content-Length", value, sizeof(value)) != 0) {
        return -1;
    }

    char *endptr;
    long length = strtol(value, &endptr, 10);

    // 유효성 검사
    if (endptr == value || *endptr != '\0' || length < 0) {
        return -1;
    }

    return length;
}

/*
 * Transfer-Encoding: chunked 확인
 * 반환: chunked면 1, 아니면 0
 */
static int is_chunked_transfer(const char *request) {
    char value[64];
    if (get_header_value(request, "Transfer-Encoding", value, sizeof(value)) != 0) {
        return 0;
    }

    // "chunked" 포함 여부 확인 (대소문자 무시)
    char lower[64];
    for (size_t i = 0; i < sizeof(lower) - 1 && value[i]; i++) {
        lower[i] = tolower((unsigned char)value[i]);
        lower[i + 1] = '\0';
    }

    return strstr(lower, "chunked") != NULL ? 1 : 0;
}

/*
 * HTTP 요청 전체 수신 (헤더 + 바디)
 * Phase 4: 보안 강화 - 크기 제한 및 루프 기반 수신
 *
 * 반환: 수신된 총 바이트 수, 오류 시 -1
 * 오류 코드: -413 = Payload Too Large
 */
static int recv_http_request(socket_t client_socket, char **out_buffer, size_t *out_size) {
    if (!out_buffer || !out_size) return -1;

    *out_buffer = NULL;
    *out_size = 0;

    // 초기 버퍼 할당 (헤더 수신용)
    size_t buffer_size = MAX_HEADER_SIZE;
    char *buffer = (char*)malloc(buffer_size);
    if (!buffer) return -1;

    size_t total_received = 0;
    int header_end_found = 0;
    char *header_end_ptr = NULL;
    size_t header_size = 0;

    // 1단계: 헤더 수신 (최대 8KB)
    while (!header_end_found && total_received < MAX_HEADER_SIZE) {
        int bytes = platform_socket_recv(client_socket,
                                         buffer + total_received,
                                         (int)(buffer_size - total_received - 1),
                                         0);
        if (bytes <= 0) {
            free(buffer);
            return -1;
        }

        total_received += bytes;
        buffer[total_received] = '\0';

        // 헤더 끝 검색 (\r\n\r\n)
        header_end_ptr = strstr(buffer, "\r\n\r\n");
        if (header_end_ptr) {
            header_end_found = 1;
            header_size = (header_end_ptr - buffer) + 4;
        }
    }

    if (!header_end_found) {
        // 헤더가 8KB를 초과함
        free(buffer);
        return -1;
    }

    // 2단계: Content-Length 확인
    long content_length = parse_content_length(buffer);
    int is_chunked = is_chunked_transfer(buffer);

    // chunked는 현재 지원하지 않음 (향후 구현)
    if (is_chunked) {
        // chunked 요청은 일단 현재 버퍼만 반환
        *out_buffer = buffer;
        *out_size = total_received;
        return (int)total_received;
    }

    // Content-Length가 없거나 0이면 헤더만 반환
    if (content_length <= 0) {
        *out_buffer = buffer;
        *out_size = total_received;
        return (int)total_received;
    }

    // 3단계: 바디 크기 제한 확인 (업로드 엔드포인트는 별도 처리)
    // 일반 API는 10MB 제한
    if (content_length > MAX_BODY_SIZE) {
        free(buffer);
        return -413;  // Payload Too Large
    }

    // 4단계: 전체 요청 크기에 맞게 버퍼 재할당
    size_t total_expected = header_size + (size_t)content_length;
    if (total_expected > buffer_size) {
        char *new_buffer = (char*)realloc(buffer, total_expected + 1);
        if (!new_buffer) {
            free(buffer);
            return -1;
        }
        buffer = new_buffer;
        buffer_size = total_expected + 1;
    }

    // 5단계: 나머지 바디 수신
    while (total_received < total_expected) {
        int bytes = platform_socket_recv(client_socket,
                                         buffer + total_received,
                                         (int)(total_expected - total_received),
                                         0);
        if (bytes <= 0) {
            free(buffer);
            return -1;
        }
        total_received += bytes;
    }

    buffer[total_received] = '\0';
    *out_buffer = buffer;
    *out_size = total_received;
    return (int)total_received;
}

#ifdef ENABLE_QUIC
/*
 * Alt-Svc 헤더 추가 (HTTP/3 지원 광고)
 * 브라우저에게 QUIC/HTTP3 사용 가능함을 알림
 * quic_alt_svc_port가 설정된 경우 외부 포트를 광고 (Docker 포트 매핑 지원)
 */
void add_alt_svc_header(char *headers, size_t headers_size) {
    if (g_config.quic_enabled && g_config.quic_port > 0) {
        // Alt-Svc 헤더는 외부 포트를 광고해야 함 (Docker 포트 매핑 시)
        int alt_svc_port = (g_config.quic_alt_svc_port > 0)
                         ? g_config.quic_alt_svc_port
                         : g_config.quic_port;

        char alt_svc[128];
        snprintf(alt_svc, sizeof(alt_svc),
                 "Alt-Svc: h3=\":%d\"; ma=86400\r\n",
                 alt_svc_port);

        size_t current_len = strlen(headers);
        size_t alt_svc_len = strlen(alt_svc);
        if (current_len + alt_svc_len < headers_size) {
            strcat(headers, alt_svc);
        }
    }
}
#endif

static const char* get_effective_upload_dir(void) {
    return (g_config.upload_dir[0] != '\0') ? g_config.upload_dir : DEFAULT_UPLOAD_DIR;
}

static const char* get_effective_thumbnail_dir(void) {
    return (g_config.thumbnail_dir[0] != '\0') ? g_config.thumbnail_dir : DEFAULT_THUMBNAIL_DIR;
}

/*
 * 서버 스레드 풀 초기화
 */
static int init_server_thread_pool() {
    if (server_thread_pool != NULL) {
        return 0;  // 이미 초기화됨
    }

    server_thread_pool = thread_pool_create(THREAD_POOL_SIZE, TASK_QUEUE_SIZE);
    if (server_thread_pool == NULL) {
        log_error("스레드 풀 생성 실패");
        return -1;
    }

    log_info("스레드 풀 초기화 완료: %d 워커 스레드, 큐 크기 %d",
             THREAD_POOL_SIZE, TASK_QUEUE_SIZE);
    return 0;
}

/*
 * 서버 스레드 풀 정리
 */
static void cleanup_server_thread_pool() {
    if (server_thread_pool != NULL) {
        int completed, rejected;
        thread_pool_get_stats(server_thread_pool, &completed, &rejected);
        log_info("스레드 풀 통계: 완료=%d, 거부=%d", completed, rejected);

        thread_pool_destroy(server_thread_pool, true);  // 우아한 종료
        server_thread_pool = NULL;
    }
}

/*
 * 서버 스레드 풀 getter (Phase 5.6: 외부 모듈에서 비동기 작업 제출용)
 */
thread_pool_t* get_server_thread_pool(void) {
    return server_thread_pool;
}

/*
 * 경계 검사를 포함한 안전한 URL 디코딩
 */
void url_decode_safe(char *dst, const char *src, size_t dst_size) {
    size_t dst_idx = 0;
    char a, b;

    while (*src && dst_idx < dst_size - 1) {
        if ((*src == '%') &&
            ((a = src[1]) && (b = src[2])) &&
            (isxdigit(a) && isxdigit(b))) {
            if (a >= 'a') a -= 'a'-'A';
            if (a >= 'A') a -= ('A' - 10);
            else a -= '0';
            if (b >= 'a') b -= 'a'-'A';
            if (b >= 'A') b -= ('A' - 10);
            else b -= '0';
            dst[dst_idx++] = 16*a+b;
            src += 3;
        } else if (*src == '+') {
            dst[dst_idx++] = ' ';
            src++;
        } else {
            dst[dst_idx++] = *src++;
        }
    }
    dst[dst_idx] = '\0';
}

/*
 * 스레드 안전한 HTTP 헤더 추출
 */
char* get_range_header_safe(const char *request, char *range_value, size_t range_size) {
    const char *range_line = strstr(request, "Range:");
    if (!range_line) {
        range_line = strstr(request, "range:");
    }
    if (!range_line) return NULL;

    const char *line_end = strstr(range_line, "\r\n");
    if (!line_end) return NULL;

    const char *value_start = range_line + 6;
    while (*value_start == ' ') value_start++;

    size_t len = line_end - value_start;
    if (len >= range_size) len = range_size - 1;

    strncpy(range_value, value_start, len);
    range_value[len] = '\0';

    return range_value;
}

/*
 * 경계 검사를 포함한 안전한 HTTP 요청 파싱
 */
int parse_http_request_safe(const char *request, char *method, size_t method_size,
                            char *path, size_t path_size, char *query, size_t query_size) {
    char first_line[512];
    const char *line_end;

    // 첫 번째 줄 안전하게 추출
    line_end = strstr(request, "\r\n");
    if (!line_end) return -1;

    size_t line_len = line_end - request;
    if (line_len >= sizeof(first_line)) return -1;

    strncpy(first_line, request, line_len);
    first_line[line_len] = '\0';

    // 메서드 파싱
    char *token = strtok(first_line, " ");
    if (!token) return -1;
    strncpy(method, token, method_size - 1);
    method[method_size - 1] = '\0';

    // 경로 파싱
    token = strtok(NULL, " ");
    if (!token) return -1;

    // 쿼리 문자열 분리
    char *query_start = strchr(token, '?');
    if (query_start) {
        *query_start = '\0';
        strncpy(query, query_start + 1, query_size - 1);
        query[query_size - 1] = '\0';
    } else {
        query[0] = '\0';
    }

    strncpy(path, token, path_size - 1);
    path[path_size - 1] = '\0';

    return 0;
}

/*
 * 경로 탐색 공격 방지를 위한 파일 경로 검증 및 정규화
 */
int validate_file_path(const char *base_dir, const char *requested_path, char *safe_path, size_t safe_path_size) {
    if (!base_dir || !requested_path || !safe_path || safe_path_size == 0) {
        return -1;
    }

    const char *relative = requested_path;
    while (*relative == '/' || *relative == '\\') {
        relative++;
    }
    if (!*relative) {
        return -1;
    }

    char combined[512];
    if (platform_path_join(base_dir, relative, combined, sizeof(combined)) != 0) {
        return -1;
    }

    char resolved_path[512];
    if (platform_get_absolute_path(combined, resolved_path, sizeof(resolved_path)) != 0) {
        return -1;
    }

    char base_resolved[512];
    if (platform_get_absolute_path(base_dir, base_resolved, sizeof(base_resolved)) != 0) {
        return -1;
    }

    size_t base_len = strlen(base_resolved);
#ifdef _WIN32
    int cmp = _strnicmp(resolved_path, base_resolved, base_len);
#else
    int cmp = strncmp(resolved_path, base_resolved, base_len);
#endif
    if (cmp != 0 || (resolved_path[base_len] != '\0' && resolved_path[base_len] != '/' && resolved_path[base_len] != '\\')) {
        log_warn("경로 탐색 공격 시도 차단됨: %s", requested_path);
        return -1;
    }

    strncpy(safe_path, resolved_path, safe_path_size - 1);
    safe_path[safe_path_size - 1] = '\0';
    return 0;
}

/*
 * 상태 코드에서 HTTP 상태 텍스트 가져오기
 */
static const char* get_status_text(int status_code) {
    switch (status_code) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 206: return "Partial Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 413: return "Payload Too Large";
        case 416: return "Range Not Satisfiable";
        case 500: return "Internal Server Error";
        case 502: return "Bad Gateway";
        case 503: return "Service Unavailable";
        default: return "Unknown";
    }
}

/*
 * 상태와 콘텐츠를 포함한 HTTP 응답 전송
 */
int send_http_response(socket_t client_socket, int status_code,
                      const char *content_type, const char *content,
                      size_t content_length) {
    char headers[2048];
    const char *status_text = get_status_text(status_code);

    // HTTP 응답 헤더 생성
    snprintf(headers, sizeof(headers),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n",
        status_code, status_text, content_type, content_length);

    // CORS와 보안 헤더 추가
    add_cors_headers(headers, sizeof(headers), NULL);
    add_security_headers(headers, sizeof(headers));
#ifdef ENABLE_QUIC
    add_alt_svc_header(headers, sizeof(headers));
#endif

    // 버퍼 오버플로우 방지: 안전한 헤더 종결
    size_t hdr_len = strlen(headers);
    if (hdr_len + 2 < sizeof(headers)) {
        headers[hdr_len] = '\r';
        headers[hdr_len + 1] = '\n';
        headers[hdr_len + 2] = '\0';
    }

    // 헤더 전송
    int sent = platform_socket_send(client_socket, headers, (int)strlen(headers), 0);
    if (sent <= 0) {
        return -1;
    }

    // 콘텐츠가 있으면 전송
    if (content && content_length > 0) {
        sent = platform_socket_send(client_socket, content, (int)content_length, 0);
        if (sent <= 0) {
            return -1;
        }
    }

    return 0;
}

/*
 * Range 헤더 분석 (예: "bytes=0-1023" 또는 "bytes=1024-")
 */
int parse_range_header(const char *range_str, http_range_t *range, long file_size) {
    if (!range_str || !range) return -1;

    // "bytes="로 시작하는지 확인
    if (strncmp(range_str, "bytes=", 6) != 0) {
        return -1;
    }

    const char *range_spec = range_str + 6;
    char *dash = strchr(range_spec, '-');

    if (!dash) return -1;

    // 시작 위치 분석
    if (dash == range_spec) {
        // 뒤에서부터: "-500"은 마지막 500바이트 의미
        range->end = file_size - 1;
        range->start = file_size - atol(dash + 1);
        if (range->start < 0) range->start = 0;
    } else {
        range->start = atol(range_spec);

        if (*(dash + 1) == '\0') {
            // "1024-"는 1024부터 끝까지
            range->end = file_size - 1;
        } else {
            // "1024-2047"는 특정 범위 지정
            range->end = atol(dash + 1);
        }
    }

    // 범위 유효성 검사
    if (range->start < 0 || range->start >= file_size) {
        return -1;
    }
    if (range->end >= file_size) {
        range->end = file_size - 1;
    }
    if (range->start > range->end) {
        return -1;
    }

    range->total = file_size;
    return 0;
}

/*
 * 비디오 스트리밍 접근 인증 검증
 * JWT 쿠키를 확인하여 인증된 사용자인지 검증
 * 반환: 성공 시 0, 실패 시 -1
 */
static int validate_video_access(const char *request) {
    if (!request) return -1;

    // Cookie 헤더 추출
    char cookie_header[4096] = {0};
    if (get_header_value(request, "Cookie", cookie_header, sizeof(cookie_header)) != 0) {
        log_debug("[VideoAuth] 쿠키 헤더 없음");
        return -1;
    }

    // JWT 토큰 추출
    char token[2048] = {0};
    if (extract_cookie_value(cookie_header, "jwt", token, sizeof(token)) != 0) {
        log_debug("[VideoAuth] JWT 쿠키 없음");
        return -1;
    }

    // JWT 토큰 검증
    jwt_token_t decoded;
    if (validate_jwt_token(token, &decoded) != 0) {
        log_debug("[VideoAuth] JWT 토큰 유효하지 않음");
        return -1;
    }

    log_debug("[VideoAuth] 인증 성공 - user_id: %d", decoded.user_id);
    return 0;  // 인증 성공
}

/*
 * 경로 검증과 Range 지원을 포함한 파일 전송
 */
int send_file_response_secure_with_range(socket_t client_socket, const char *base_dir,
                                         const char *filepath, const char *range_str) {
    char safe_path[512];

    // 경로 검증
    if (validate_file_path(base_dir, filepath, safe_path, sizeof(safe_path)) != 0) {
        send_http_response(client_socket, 404, "text/plain", "File not found", 14);
        return -1;
    }

    // 파일 열기
    FILE *file = fopen(safe_path, "rb");
    if (!file) {
        send_http_response(client_socket, 404, "text/plain", "File not found", 14);
        return -1;
    }

    // 파일 크기 가져오기
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    // 콘텐츠 타입 결정
    const char *content_type = "application/octet-stream";
    if (strstr(safe_path, ".html")) content_type = "text/html";
    else if (strstr(safe_path, ".css")) content_type = "text/css";
    else if (strstr(safe_path, ".js")) content_type = "application/javascript";
    else if (strstr(safe_path, ".jpg") || strstr(safe_path, ".jpeg")) content_type = "image/jpeg";
    else if (strstr(safe_path, ".png")) content_type = "image/png";
    else if (strstr(safe_path, ".mp4")) content_type = "video/mp4";
    else if (strstr(safe_path, ".json")) content_type = "application/json";

    char headers[2048];
    http_range_t range;
    int is_range_request = 0;

    // Range 요청인지 확인
    if (range_str && strlen(range_str) > 0) {
        if (parse_range_header(range_str, &range, file_size) == 0) {
            is_range_request = 1;
        }
    }

    if (is_range_request) {
        // 206 Partial Content 응답 전송
        long content_length = range.end - range.start + 1;

        snprintf(headers, sizeof(headers),
            "HTTP/1.1 206 Partial Content\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %ld\r\n"
            "Content-Range: bytes %ld-%ld/%ld\r\n"
            "Accept-Ranges: bytes\r\n",
            content_type, content_length, range.start, range.end, file_size);

        add_cors_headers(headers, sizeof(headers), NULL);
        add_security_headers(headers, sizeof(headers));
#ifdef ENABLE_QUIC
        add_alt_svc_header(headers, sizeof(headers));
#endif

        // 버퍼 오버플로우 방지: 안전한 헤더 추가
        size_t hdr_len = strlen(headers);
        snprintf(headers + hdr_len, sizeof(headers) - hdr_len, "Cache-Control: no-cache\r\n\r\n");

        platform_socket_send(client_socket, headers, (int)strlen(headers), 0);

        // 시작 위치로 이동
        fseek(file, range.start, SEEK_SET);

        // 지정된 범위만 전송
        char buffer[4096];
        long bytes_to_send = content_length;
        while (bytes_to_send > 0) {
            size_t chunk_size = (bytes_to_send < sizeof(buffer)) ? bytes_to_send : sizeof(buffer);
            size_t bytes_read = fread(buffer, 1, chunk_size, file);
            if (bytes_read == 0) break;

            platform_socket_send(client_socket, buffer, (int)bytes_read, 0);
            bytes_to_send -= bytes_read;
        }
    } else {
        // 전체 파일 전송 (200 OK)
        snprintf(headers, sizeof(headers),
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %ld\r\n"
            "Accept-Ranges: bytes\r\n",  // Range 지원 명시
            content_type, file_size);

        add_cors_headers(headers, sizeof(headers), NULL);
        add_security_headers(headers, sizeof(headers));
#ifdef ENABLE_QUIC
        add_alt_svc_header(headers, sizeof(headers));
#endif

        // 버퍼 오버플로우 방지: 안전한 헤더 추가
        size_t hdr_len = strlen(headers);
        snprintf(headers + hdr_len, sizeof(headers) - hdr_len, "Cache-Control: public, max-age=3600\r\n\r\n");

        platform_socket_send(client_socket, headers, (int)strlen(headers), 0);

        // 파일 전체를 전송
        char buffer[4096];
        size_t bytes_read;
        while ((bytes_read = fread(buffer, 1, sizeof(buffer), file)) > 0) {
            platform_socket_send(client_socket, buffer, (int)bytes_read, 0);
        }
    }

    fclose(file);
    return 0;
}

/*
 * 경로 검증을 포함한 파일 전송 (하위 호환성)
 */
int send_file_response_secure(socket_t client_socket, const char *base_dir, const char *filepath) {
    return send_file_response_secure_with_range(client_socket, base_dir, filepath, NULL);
}

/*
 * 스레드 안전한 클라이언트 처리 핸들러
 * Phase 4: 개선된 HTTP 요청 수신 (크기 제한 및 루프 기반)
 */
PLATFORM_THREAD_RETURN PLATFORM_THREAD_CALL handle_client_secure(void *param) {
    socket_t client_socket = (socket_t)(intptr_t)param;
    unsigned long thread_id = platform_thread_get_current_id();
    char *buffer = NULL;
    size_t buffer_size = 0;

    // Phase 4: 개선된 HTTP 요청 수신
    int bytes_received = recv_http_request(client_socket, &buffer, &buffer_size);

    // 오류 처리
    if (bytes_received == -413) {
        // Payload Too Large
        send_http_response(client_socket, 413, "text/plain",
                          "Request payload too large", 25);
        platform_socket_close(client_socket);
        log_warn("[Thread %lu] 413 Payload Too Large", thread_id);
        return PLATFORM_THREAD_RETURN_VALUE;
    }

    if (bytes_received <= 0 || !buffer) {
        if (buffer) free(buffer);
        platform_socket_close(client_socket);
        return PLATFORM_THREAD_RETURN_VALUE;
    }

    // 파싱을 위한 스레드 로컬 스토리지 사용
    char method[16];
    char path[256];
    char query[256];
    char decoded_path[512];
    char range_value[256];

    // 요청을 안전하게 파싱
    if (parse_http_request_safe(buffer, method, sizeof(method),
                                path, sizeof(path), query, sizeof(query)) == 0) {

        // CORS: 현재 요청의 Origin 설정 (스레드 로컬 저장소)
        set_current_request_origin(buffer);

        log_debug("[Thread %lu] %s %s", thread_id, method, path);

        // URL을 안전하게 디코딩
        url_decode_safe(decoded_path, path, sizeof(decoded_path));

        // Range 헤더 가져오기 (스레드 안전)
        char *range_header = get_range_header_safe(buffer, range_value, sizeof(range_value));

        const char *upload_base = get_effective_upload_dir();
        const char *thumbnail_base = get_effective_thumbnail_dir();

        // 요청 라우팅
        if (strcmp(decoded_path, "/") == 0 || strcmp(decoded_path, "/index.html") == 0) {
            // Phase 8.3: CSP nonce를 포함한 index.html 서빙
            send_index_html_with_csp_nonce(client_socket, "../frontend");
        }
        else if (strncmp(decoded_path, "/api/", 5) == 0) {
            // API 요청 - 인증 헤더 추출을 위해 전체 요청 전달
            char *body_start = strstr(buffer, "\r\n\r\n");
            char *body = body_start ? body_start + 4 : "";

            // 보안 API 핸들러 사용
            extern int handle_api_request_secure(socket_t, const char*, const char*, const char*, const char*);
            handle_api_request_secure(client_socket, decoded_path, method, body, buffer);
        }
        else if (strncmp(decoded_path, "/stream/", 8) == 0) {
            // /stream/{video_id} - QUIC 호환 스트리밍 (HTTP/1.1 fallback)
            // 🔒 비디오 접근 인증 검증
            if (validate_video_access(buffer) != 0) {
                log_warn("[Stream] 인증되지 않은 비디오 접근 시도: %s", decoded_path);
                send_http_response(client_socket, 401, "application/json",
                    "{\"success\":false,\"message\":\"인증 필요\"}", 43);
                goto cleanup;
            }

            int video_id = 0;
            if (sscanf(decoded_path + 8, "%d", &video_id) == 1 && video_id > 0) {
                char file_path[512] = {0};
                extern int db_get_video_file_path(int video_id, char *path, size_t path_size);
                if (db_get_video_file_path(video_id, file_path, sizeof(file_path)) == 0) {
                    // file_path는 "public/videos/filename.mp4" 형태
                    // upload_base는 "/public/videos" 이므로 파일명만 추출
                    const char *filename = strrchr(file_path, '/');
                    if (filename) {
                        filename++;  // '/' 다음 문자로 이동
                    } else {
                        filename = file_path;
                    }
                    log_info("[Stream] 비디오 %d 스트리밍: %s", video_id, filename);
                    send_file_response_secure_with_range(client_socket, upload_base, filename, range_header);
                } else {
                    log_warn("[Stream] 비디오 %d를 찾을 수 없음", video_id);
                    send_http_response(client_socket, 404, "text/plain", "Video not found", 15);
                }
            } else {
                log_warn("[Stream] 잘못된 비디오 ID: %s", decoded_path);
                send_http_response(client_socket, 400, "text/plain", "Invalid video ID", 16);
            }
        }
        else if (strncmp(decoded_path, "/public/videos/", 15) == 0) {
            // 🔒 비디오 접근 인증 검증
            if (validate_video_access(buffer) != 0) {
                log_warn("[Video] 인증되지 않은 비디오 접근 시도: %s", decoded_path);
                send_http_response(client_socket, 401, "application/json",
                    "{\"success\":false,\"message\":\"인증 필요\"}", 43);
                goto cleanup;
            }

            const char *file = decoded_path + 15;
            send_file_response_secure_with_range(client_socket, upload_base, file, range_header);
        }
        else if (strncmp(decoded_path, "/public/thumbnails/", 19) == 0) {
            const char *file = decoded_path + 19;
            send_file_response_secure_with_range(client_socket, thumbnail_base, file, range_header);
        }
        else if (strncmp(decoded_path, "/public/", 8) == 0) {
            // 기타 공개 파일 - 기존 정적 디렉터리에서 처리
            const char *file = decoded_path + 8;
            send_file_response_secure_with_range(client_socket, "../public", file, range_header);
        }
        else {
            // 정적 파일
            send_file_response_secure_with_range(client_socket, "../frontend", decoded_path, range_header);
        }
    } else {
        send_http_response(client_socket, 400, "text/plain", "Bad Request", 11);
    }

cleanup:
    free(buffer);
    platform_socket_close(client_socket);
    log_debug("[Thread %lu] 클라이언트 연결 종료", thread_id);

    return PLATFORM_THREAD_RETURN_VALUE;
}

/*
 * 보안 서버 시작 함수
 */
int start_server_secure(int port) {
    struct sockaddr_in server_addr;
    int opt = 1;

    // 설정 불러오기
    load_env_config();

    // 스레드 풀 초기화
    if (init_server_thread_pool() != 0) {
        log_error("스레드 풀 초기화 실패");
        return -1;
    }

    // 소켓 생성
    server_socket = platform_socket_create(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET_VALUE) {
        log_error("소켓 생성 실패. 오류 코드: %d", platform_socket_get_last_error());
        return -1;
    }

    // 소켓 옵션 설정
    if (platform_socket_setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR,
                                   (char*)&opt, sizeof(opt)) < 0) {
        log_warn("setsockopt 실패");
    }

    // 바인딩
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (platform_socket_bind(server_socket, (struct sockaddr*)&server_addr,
                            sizeof(server_addr)) == SOCKET_ERROR_VALUE) {
        log_error("바인딩 실패. 오류 코드: %d", platform_socket_get_last_error());
        platform_socket_close(server_socket);
        return -1;
    }

    // 리스닝 시작
    if (platform_socket_listen(server_socket, MAX_CLIENTS) == SOCKET_ERROR_VALUE) {
        log_error("리스닝 실패. 오류 코드: %d", platform_socket_get_last_error());
        platform_socket_close(server_socket);
        return -1;
    }

    log_info("보안 서버가 %d 포트에서 대기 중입니다", port);
    server_running = 1;

    // 메인 수락 루프
    while (server_running) {
        struct sockaddr_in client_addr;
        int client_addr_len = sizeof(client_addr);
        socket_t client_socket;

        // 연결 수락
        client_socket = platform_socket_accept(server_socket, (struct sockaddr*)&client_addr, &client_addr_len);
        if (client_socket == INVALID_SOCKET_VALUE) {
            if (server_running) {
                log_error("연결 수락 실패. 오류 코드: %d", platform_socket_get_last_error());
            }
            continue;
        }

        log_debug("새 클라이언트가 연결되었습니다");

        // 스레드 풀에 작업 제출
        if (thread_pool_submit(server_thread_pool, client_socket) != 0) {
            log_warn("작업 큐가 가득 찼습니다. 연결을 거부합니다");

            // 과부하 상황에서 클라이언트에게 503 Service Unavailable 응답 전송
            const char *response = "HTTP/1.1 503 Service Unavailable\r\n"
                                  "Content-Type: text/plain\r\n"
                                  "Content-Length: 21\r\n"
                                  "Connection: close\r\n"
                                  "\r\n"
                                  "Server overloaded\r\n";
            platform_socket_send(client_socket, response, (int)strlen(response), 0);
            platform_socket_close(client_socket);
        } else {
            /* 작업이 성공적으로 큐에 추가됨
             * 중요: 소켓은 워커 스레드(handle_client_secure)에서 처리 완료 후 닫힘
             * 여기서 소켓을 닫으면 안 됨! (워커가 이미 닫힌 소켓으로 작업하게 됨) */
            int queue_size = thread_pool_get_queue_size(server_thread_pool);
            if (queue_size > TASK_QUEUE_SIZE * 0.8) {
                log_warn("작업 큐 사용률 높음: %d/%d",
                         queue_size, TASK_QUEUE_SIZE);
                /* 소켓을 닫지 않음 - 워커 스레드에서 처리함 */
            }
        }
    }

    // 스레드 풀 종료
    cleanup_server_thread_pool();

    platform_socket_close(server_socket);
    return 0;
}

/*
 * 보안 서버 종료 함수
 */
void stop_server_secure() {
    server_running = 0;
    if (server_socket != INVALID_SOCKET_VALUE) {
        platform_socket_close(server_socket);
        server_socket = INVALID_SOCKET_VALUE;
    }

    // 스레드 풀 정리
    log_info("스레드 풀 정리 중...");
    cleanup_server_thread_pool();
    log_info("서버 종료 완료");
}
