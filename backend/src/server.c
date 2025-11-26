/*
 * 보안 서버 코어 구현
 * 버퍼 오버플로우, 경로 탐색, 스레드 안전성 수정 완료
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "platform/platform_network.h"
#include "platform/platform_thread.h"
#include "platform/platform_fs.h"
#include "server.h"
#include "thread_pool.h"  // 스레드 풀 추가
#include "config.h"
#include "api.h"
#include "auth.h"

#ifdef ENABLE_QUIC
#include "platform/platform_quic.h"
#endif

static socket_t server_socket = INVALID_SOCKET_VALUE;
volatile int server_running = 0;

// 스레드 풀 인스턴스
static thread_pool_t *server_thread_pool = NULL;
#define THREAD_POOL_SIZE 10      // 워커 스레드 개수
#define TASK_QUEUE_SIZE 100      // 대기 큐 크기

#ifdef ENABLE_QUIC
/*
 * Alt-Svc 헤더 추가 (HTTP/3 지원 광고)
 * 브라우저에게 QUIC/HTTP3 사용 가능함을 알림
 */
static void add_alt_svc_header(char *headers, size_t headers_size) {
    if (g_config.quic_enabled && g_config.quic_port > 0) {
        char alt_svc[128];
        snprintf(alt_svc, sizeof(alt_svc),
                 "Alt-Svc: h3=\":%d\"; ma=86400\r\n",
                 g_config.quic_port);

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
        fprintf(stderr, "[Error] 스레드 풀 생성 실패\n");
        return -1;
    }

    printf("[Info] 스레드 풀 초기화 완료: %d 워커 스레드, 큐 크기 %d\n",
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
        printf("[Info] 스레드 풀 통계: 완료=%d, 거부=%d\n", completed, rejected);

        thread_pool_destroy(server_thread_pool, true);  // 우아한 종료
        server_thread_pool = NULL;
    }
}

// 이전의 add_thread_to_pool 관련 코드는 더 이상 필요 없음
#if 0
static int add_thread_to_pool(platform_thread_t thread, unsigned long thread_id) {
    platform_mutex_lock(&thread_pool_mutex);

    for (int i = 0; i < MAX_THREADS; i++) {
        if (!thread_pool[i].in_use) {
            thread_pool[i].thread = thread;
            thread_pool[i].thread_id = thread_id;
            thread_pool[i].in_use = 1;
            platform_mutex_unlock(&thread_pool_mutex);
            return 0;
        }
    }

    platform_mutex_unlock(&thread_pool_mutex);
    return -1; // 풀이 가득 참
}

/*
 * 풀에서 스레드 제거
 */
static void remove_thread_from_pool(unsigned long thread_id) {
    platform_mutex_lock(&thread_pool_mutex);

    for (int i = 0; i < MAX_THREADS; i++) {
        if (thread_pool[i].in_use && thread_pool[i].thread_id == thread_id) {
            thread_pool[i].in_use = 0;
            // 참고: 스레드가 이미 분리되어 있어 join이 필요 없음
            break;
        }
    }

    platform_mutex_unlock(&thread_pool_mutex);
}

// 이전 스레드 관리 코드 - 더 이상 필요 없음
#endif  // 0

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
        fprintf(stderr, "[Warning] 경로 탐색 공격 시도 차단됨: %s\n", requested_path);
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
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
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
    add_cors_headers(headers, sizeof(headers));
    add_security_headers(headers, sizeof(headers));
#ifdef ENABLE_QUIC
    add_alt_svc_header(headers, sizeof(headers));
#endif
    strcat(headers, "\r\n");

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

        add_cors_headers(headers, sizeof(headers));
        add_security_headers(headers, sizeof(headers));
#ifdef ENABLE_QUIC
        add_alt_svc_header(headers, sizeof(headers));
#endif
        strcat(headers, "Cache-Control: no-cache\r\n");
        strcat(headers, "\r\n");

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

        add_cors_headers(headers, sizeof(headers));
        add_security_headers(headers, sizeof(headers));
#ifdef ENABLE_QUIC
        add_alt_svc_header(headers, sizeof(headers));
#endif
        strcat(headers, "Cache-Control: public, max-age=3600\r\n");
        strcat(headers, "\r\n");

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
 */
PLATFORM_THREAD_RETURN PLATFORM_THREAD_CALL handle_client_secure(void *param) {
    socket_t client_socket = (socket_t)(intptr_t)param;
    unsigned long thread_id = platform_thread_get_current_id();
    char *buffer = (char*)malloc(BUFFER_SIZE);

    if (!buffer) {
        platform_socket_close(client_socket);
        // 스레드 풀 사용 시 제거 불필요 - 워커 스레드는 재사용됨
        return PLATFORM_THREAD_RETURN_VALUE;
    }

    // 요청 받기
    int bytes_received = platform_socket_recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received > 0) {
        buffer[bytes_received] = '\0';

        // 파싱을 위한 스레드 로컬 스토리지 사용
        char method[16];
        char path[256];
        char query[256];
        char decoded_path[512];
        char range_value[256];

        // 요청을 안전하게 파싱
        if (parse_http_request_safe(buffer, method, sizeof(method),
                                    path, sizeof(path), query, sizeof(query)) == 0) {

            printf("[Thread %lu] %s %s\n", thread_id, method, path);

            // URL을 안전하게 디코딩
            url_decode_safe(decoded_path, path, sizeof(decoded_path));

            // Range 헤더 가져오기 (스레드 안전)
            char *range_header = get_range_header_safe(buffer, range_value, sizeof(range_value));

            const char *upload_base = get_effective_upload_dir();
            const char *thumbnail_base = get_effective_thumbnail_dir();

            // 요청 라우팅
            if (strcmp(decoded_path, "/") == 0 || strcmp(decoded_path, "/index.html") == 0) {
                send_file_response_secure_with_range(client_socket, "../frontend", "index.html", range_header);
            }
            else if (strncmp(decoded_path, "/api/", 5) == 0) {
                // API 요청 - 인증 헤더 추출을 위해 전체 요청 전달
                char *body_start = strstr(buffer, "\r\n\r\n");
                char *body = body_start ? body_start + 4 : "";

                // 보안 API 핸들러 사용
                extern int handle_api_request_secure(socket_t, const char*, const char*, const char*, const char*);
                handle_api_request_secure(client_socket, decoded_path, method, body, buffer);
            }
            else if (strncmp(decoded_path, "/public/videos/", 15) == 0) {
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
    }

    free(buffer);
    platform_socket_close(client_socket);
    printf("[Thread %lu] 클라이언트 연결 종료\n", thread_id);

    // 스레드 풀 사용 시 제거 불필요 - 워커 스레드는 재사용됨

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
        fprintf(stderr, "[Error] 스레드 풀 초기화 실패\n");
        return -1;
    }

    // 소켓 생성
    server_socket = platform_socket_create(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET_VALUE) {
        fprintf(stderr, "[Error] 소켓 생성 실패. 오류 코드: %d\n", platform_socket_get_last_error());
        return -1;
    }

    // 소켓 옵션 설정
    if (platform_socket_setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR,
                                   (char*)&opt, sizeof(opt)) < 0) {
        fprintf(stderr, "[Warning] setsockopt 실패\n");
    }

    // 바인딩
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (platform_socket_bind(server_socket, (struct sockaddr*)&server_addr,
                            sizeof(server_addr)) == SOCKET_ERROR_VALUE) {
        fprintf(stderr, "[Error] 바인딩 실패. 오류 코드: %d\n", platform_socket_get_last_error());
        platform_socket_close(server_socket);
        return -1;
    }

    // 리스닝 시작
    if (platform_socket_listen(server_socket, MAX_CLIENTS) == SOCKET_ERROR_VALUE) {
        fprintf(stderr, "[Error] 리스닝 실패. 오류 코드: %d\n", platform_socket_get_last_error());
        platform_socket_close(server_socket);
        return -1;
    }

    printf("보안 서버가 %d 포트에서 대기 중입니다\n", port);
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
                fprintf(stderr, "[Error] 연결 수락 실패. 오류 코드: %d\n", platform_socket_get_last_error());
            }
            continue;
        }

        printf("새 클라이언트가 연결되었습니다\n");

        // 스레드 풀에 작업 제출
        if (thread_pool_submit(server_thread_pool, client_socket) != 0) {
            fprintf(stderr, "[Warning] 작업 큐가 가득 찼습니다. 연결을 거부합니다\n");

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
            // 작업이 성공적으로 큐에 추가됨
            int queue_size = thread_pool_get_queue_size(server_thread_pool);
            if (queue_size > TASK_QUEUE_SIZE * 0.8) {
                fprintf(stderr, "[Warning] 작업 큐 사용률 높음: %d/%d\n",
                       queue_size, TASK_QUEUE_SIZE);
                platform_socket_close(client_socket);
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
    printf("스레드 풀 정리 중...\n");
    cleanup_server_thread_pool();
    printf("서버 종료 완료\n");
}
