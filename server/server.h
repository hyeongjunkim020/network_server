/*
 * Server Core Header
 */

#ifndef SERVER_H
#define SERVER_H

#include <winsock2.h>

#define MAX_CLIENTS 100
#define BUFFER_SIZE 8192
#define THREAD_POOL_SIZE 10

// 서버 함수
int start_server(int port);
void stop_server();

// 클라이언트 처리
DWORD WINAPI handle_client(LPVOID client_socket);

// HTTP 요청 처리
int parse_http_request(const char *request, char *method, char *path, char *query);
int send_http_response(SOCKET client_socket, int status_code, const char *content_type,
                       const char *body, size_t body_len);
int send_file_response(SOCKET client_socket, const char *filepath);
int send_file_response_range(SOCKET client_socket, const char *filepath, const char *range_header);
int parse_range_header(const char *range_header, long *start, long *end, long file_size);
char* get_range_header(const char *request);
void url_decode(char *dst, const char *src);

// 데이터베이스 함수
int init_database();
void cleanup_database();

#endif // SERVER_H
