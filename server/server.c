/*
 * Server Core Implementation
 * TCP Multi-threaded Server
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <winsock2.h>
#include <windows.h>
#include "server.h"
#include "config.h"
#include "api.h"

static SOCKET server_socket = INVALID_SOCKET;
static volatile int server_running = 0;

/*
 * 서버 시작 함수
 */
int start_server(int port) {
    struct sockaddr_in server_addr;
    int opt = 1;

    // 소켓 생성
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET) {
        fprintf(stderr, "Socket creation failed. Error: %d\n", WSAGetLastError());
        return -1;
    }

    // SO_REUSEADDR 옵션 설정
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR,
                   (char*)&opt, sizeof(opt)) < 0) {
        fprintf(stderr, "setsockopt failed\n");
    }

    // 서버 주소 설정
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    // 바인드
    if (bind(server_socket, (struct sockaddr*)&server_addr,
             sizeof(server_addr)) == SOCKET_ERROR) {
        fprintf(stderr, "Bind failed. Error: %d\n", WSAGetLastError());
        closesocket(server_socket);
        return -1;
    }

    // 리슨
    if (listen(server_socket, MAX_CLIENTS) == SOCKET_ERROR) {
        fprintf(stderr, "Listen failed. Error: %d\n", WSAGetLastError());
        closesocket(server_socket);
        return -1;
    }

    printf("Server is listening on port %d\n", port);
    server_running = 1;

    // 클라이언트 연결 수락 루프
    while (server_running) {
        struct sockaddr_in client_addr;
        int client_addr_len = sizeof(client_addr);
        SOCKET client_socket;
        HANDLE thread;
        DWORD thread_id;

        // 클라이언트 연결 수락
        client_socket = accept(server_socket, (struct sockaddr*)&client_addr,
                              &client_addr_len);

        if (client_socket == INVALID_SOCKET) {
            if (server_running) {
                fprintf(stderr, "Accept failed. Error: %d\n", WSAGetLastError());
            }
            continue;
        }

        printf("New client connected\n");

        // 새 스레드 생성하여 클라이언트 처리
        thread = CreateThread(NULL, 0, handle_client,
                            (LPVOID)client_socket, 0, &thread_id);

        if (thread == NULL) {
            fprintf(stderr, "Thread creation failed\n");
            closesocket(client_socket);
        } else {
            CloseHandle(thread); // 스레드 핸들은 즉시 닫음 (detached)
        }
    }

    closesocket(server_socket);
    return 0;
}

/*
 * 서버 중지 함수
 */
void stop_server() {
    server_running = 0;
    if (server_socket != INVALID_SOCKET) {
        closesocket(server_socket);
    }
}

/*
 * URL 디코딩 함수
 */
void url_decode(char *dst, const char *src) {
    char a, b;
    while (*src) {
        if ((*src == '%') &&
            ((a = src[1]) && (b = src[2])) &&
            (isxdigit(a) && isxdigit(b))) {
            if (a >= 'a') a -= 'a'-'A';
            if (a >= 'A') a -= ('A' - 10);
            else a -= '0';
            if (b >= 'a') b -= 'a'-'A';
            if (b >= 'A') b -= ('A' - 10);
            else b -= '0';
            *dst++ = 16*a+b;
            src+=3;
        } else if (*src == '+') {
            *dst++ = ' ';
            src++;
        } else {
            *dst++ = *src++;
        }
    }
    *dst++ = '\0';
}

/*
 * HTTP 헤더에서 Range 추출
 */
char* get_range_header(const char *request) {
    const char *range_line = strstr(request, "Range:");
    if (range_line == NULL) {
        range_line = strstr(request, "range:");
    }
    if (range_line == NULL) return NULL;

    const char *line_end = strstr(range_line, "\r\n");
    if (line_end == NULL) return NULL;

    static char range_value[256];
    const char *value_start = range_line + 6; // "Range:" 건너뛰기
    while (*value_start == ' ') value_start++; // 공백 건너뛰기

    int len = line_end - value_start;
    if (len >= sizeof(range_value)) len = sizeof(range_value) - 1;

    strncpy(range_value, value_start, len);
    range_value[len] = '\0';

    return range_value;
}

/*
 * 클라이언트 처리 스레드 함수
 */
DWORD WINAPI handle_client(LPVOID param) {
    SOCKET client_socket = (SOCKET)param;
    char buffer[BUFFER_SIZE];
    int bytes_received;

    // HTTP 요청 수신
    bytes_received = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);

    if (bytes_received > 0) {
        buffer[bytes_received] = '\0';

        char method[16], path[256], query[256];

        // HTTP 요청 파싱
        if (parse_http_request(buffer, method, path, query) == 0) {
            printf("Request: %s %s\n", method, path);

            // URL 디코딩
            char decoded_path[512];
            url_decode(decoded_path, path);

            // Range 헤더 추출
            char *range_header = get_range_header(buffer);

            // 라우팅 처리
            if (strcmp(decoded_path, "/") == 0 || strcmp(decoded_path, "/index.html") == 0) {
                send_file_response(client_socket, "../client/index.html");
            }
            else if (strncmp(decoded_path, "/api/", 5) == 0) {
                // API 요청 처리
                // POST body 추출
                char *body_start = strstr(buffer, "\r\n\r\n");
                char *body = body_start ? body_start + 4 : "";
                handle_api_request(client_socket, decoded_path, method, body);
            }
            else if (strncmp(decoded_path, "/public/", 8) == 0) {
                // public 폴더의 파일 제공 (동영상, 썸네일 등) - Range 지원
                char filepath[512];
                snprintf(filepath, sizeof(filepath), "..%s", decoded_path);

                // 비디오 파일은 Range 지원
                if (strstr(filepath, ".mp4") || strstr(filepath, ".webm") || strstr(filepath, ".mkv")) {
                    send_file_response_range(client_socket, filepath, range_header);
                } else {
                    send_file_response(client_socket, filepath);
                }
            }
            else if (strncmp(decoded_path, "/videos/", 8) == 0) {
                // 비디오 스트리밍 처리 (추후 구현)
                send_http_response(client_socket, 404, "text/plain",
                                 "Not Found", 9);
            }
            else {
                // 정적 파일 제공 (client 폴더)
                char filepath[512];
                snprintf(filepath, sizeof(filepath), "../client%s", decoded_path);
                send_file_response(client_socket, filepath);
            }
        } else {
            send_http_response(client_socket, 400, "text/plain",
                             "Bad Request", 11);
        }
    }

    closesocket(client_socket);
    printf("Client disconnected\n");

    return 0;
}

/*
 * HTTP 요청 파싱
 */
int parse_http_request(const char *request, char *method, char *path, char *query) {
    char *line_end;
    char first_line[512];

    // 첫 번째 줄 추출
    line_end = strstr(request, "\r\n");
    if (line_end == NULL) return -1;

    int line_len = line_end - request;
    if (line_len >= sizeof(first_line)) return -1;

    strncpy(first_line, request, line_len);
    first_line[line_len] = '\0';

    // Method와 Path 파싱
    char *token = strtok(first_line, " ");
    if (token == NULL) return -1;
    strcpy(method, token);

    token = strtok(NULL, " ");
    if (token == NULL) return -1;

    // Query string 분리
    char *query_start = strchr(token, '?');
    if (query_start != NULL) {
        *query_start = '\0';
        strcpy(query, query_start + 1);
    } else {
        query[0] = '\0';
    }

    strcpy(path, token);

    return 0;
}

/*
 * HTTP 응답 전송
 */
int send_http_response(SOCKET client_socket, int status_code,
                      const char *content_type, const char *body, size_t body_len) {
    char header[512];
    const char *status_text;

    switch (status_code) {
        case 200: status_text = "OK"; break;
        case 206: status_text = "Partial Content"; break;
        case 400: status_text = "Bad Request"; break;
        case 401: status_text = "Unauthorized"; break;
        case 404: status_text = "Not Found"; break;
        case 500: status_text = "Internal Server Error"; break;
        default: status_text = "Unknown"; break;
    }

    snprintf(header, sizeof(header),
             "HTTP/1.1 %d %s\r\n"
             "Content-Type: %s\r\n"
             "Content-Length: %zu\r\n"
             "Connection: close\r\n"
             "\r\n",
             status_code, status_text, content_type, body_len);

    send(client_socket, header, strlen(header), 0);
    if (body != NULL && body_len > 0) {
        send(client_socket, body, body_len, 0);
    }

    return 0;
}

/*
 * 파일 응답 전송
 */
int send_file_response(SOCKET client_socket, const char *filepath) {
    // UTF-8 경로를 Windows 와이드 문자로 변환
    wchar_t wfilepath[512];
    MultiByteToWideChar(CP_UTF8, 0, filepath, -1, wfilepath, 512);

    FILE *file = _wfopen(wfilepath, L"rb");

    if (file == NULL) {
        send_http_response(client_socket, 404, "text/plain",
                         "File Not Found", 14);
        return -1;
    }

    // 파일 크기 확인
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    // Content-Type 결정
    const char *content_type = "text/html";
    if (strstr(filepath, ".css")) content_type = "text/css";
    else if (strstr(filepath, ".js")) content_type = "application/javascript";
    else if (strstr(filepath, ".jpg") || strstr(filepath, ".jpeg"))
        content_type = "image/jpeg";
    else if (strstr(filepath, ".png")) content_type = "image/png";
    else if (strstr(filepath, ".mp4")) content_type = "video/mp4";

    // 헤더 전송
    char header[512];
    snprintf(header, sizeof(header),
             "HTTP/1.1 200 OK\r\n"
             "Content-Type: %s\r\n"
             "Content-Length: %ld\r\n"
             "Connection: close\r\n"
             "\r\n",
             content_type, file_size);

    send(client_socket, header, strlen(header), 0);

    // 파일 내용 전송
    char buffer[BUFFER_SIZE];
    size_t bytes_read;

    while ((bytes_read = fread(buffer, 1, BUFFER_SIZE, file)) > 0) {
        send(client_socket, buffer, bytes_read, 0);
    }

    fclose(file);
    return 0;
}

/*
 * Range 헤더 파싱
 */
int parse_range_header(const char *range_header, long *start, long *end, long file_size) {
    if (range_header == NULL) return -1;

    // "bytes=" 찾기
    const char *bytes = strstr(range_header, "bytes=");
    if (bytes == NULL) return -1;

    bytes += 6; // "bytes=" 건너뛰기

    // 시작-끝 파싱
    const char *dash = strchr(bytes, '-');
    if (dash == NULL) return -1;

    // 시작 위치
    if (bytes != dash) {
        *start = atol(bytes);
    } else {
        *start = 0;
    }

    // 끝 위치
    if (*(dash + 1) != '\0' && *(dash + 1) != '\r' && *(dash + 1) != '\n') {
        *end = atol(dash + 1);
    } else {
        *end = file_size - 1;
    }

    return 0;
}

/*
 * Range 요청 처리 파일 응답 전송
 */
int send_file_response_range(SOCKET client_socket, const char *filepath, const char *range_header) {
    // UTF-8 경로를 Windows 와이드 문자로 변환
    wchar_t wfilepath[512];
    MultiByteToWideChar(CP_UTF8, 0, filepath, -1, wfilepath, 512);

    FILE *file = _wfopen(wfilepath, L"rb");

    if (file == NULL) {
        send_http_response(client_socket, 404, "text/plain",
                         "File Not Found", 14);
        printf("File not found: %s\n", filepath);
        return -1;
    }

    // 파일 크기 확인
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    // Range 파싱
    long start = 0, end = file_size - 1;
    int has_range = 0;

    if (range_header != NULL && parse_range_header(range_header, &start, &end, file_size) == 0) {
        has_range = 1;
        if (start >= file_size || end >= file_size || start > end) {
            fclose(file);
            char error_header[256];
            snprintf(error_header, sizeof(error_header),
                     "HTTP/1.1 416 Range Not Satisfiable\r\n"
                     "Content-Range: bytes */%ld\r\n"
                     "\r\n",
                     file_size);
            send(client_socket, error_header, strlen(error_header), 0);
            return -1;
        }
    }

    // Content-Type 결정
    const char *content_type = "text/html";
    if (strstr(filepath, ".css")) content_type = "text/css";
    else if (strstr(filepath, ".js")) content_type = "application/javascript";
    else if (strstr(filepath, ".jpg") || strstr(filepath, ".jpeg"))
        content_type = "image/jpeg";
    else if (strstr(filepath, ".png")) content_type = "image/png";
    else if (strstr(filepath, ".mp4")) content_type = "video/mp4";

    long content_length = end - start + 1;

    // 헤더 전송
    char header[512];
    if (has_range) {
        snprintf(header, sizeof(header),
                 "HTTP/1.1 206 Partial Content\r\n"
                 "Content-Type: %s\r\n"
                 "Content-Length: %ld\r\n"
                 "Content-Range: bytes %ld-%ld/%ld\r\n"
                 "Accept-Ranges: bytes\r\n"
                 "Connection: close\r\n"
                 "\r\n",
                 content_type, content_length, start, end, file_size);
    } else {
        snprintf(header, sizeof(header),
                 "HTTP/1.1 200 OK\r\n"
                 "Content-Type: %s\r\n"
                 "Content-Length: %ld\r\n"
                 "Accept-Ranges: bytes\r\n"
                 "Connection: close\r\n"
                 "\r\n",
                 content_type, file_size);
    }

    send(client_socket, header, strlen(header), 0);

    // 시작 위치로 이동
    fseek(file, start, SEEK_SET);

    // 파일 내용 전송
    char buffer[BUFFER_SIZE];
    long remaining = content_length;
    size_t bytes_to_read;
    size_t bytes_read;

    while (remaining > 0) {
        bytes_to_read = (remaining < BUFFER_SIZE) ? remaining : BUFFER_SIZE;
        bytes_read = fread(buffer, 1, bytes_to_read, file);

        if (bytes_read == 0) break;

        send(client_socket, buffer, bytes_read, 0);
        remaining -= bytes_read;
    }

    fclose(file);
    if (has_range) {
        printf("Range request: %ld-%ld/%ld (%ld bytes)\n", start, end, file_size, content_length);
    }
    return 0;
}
