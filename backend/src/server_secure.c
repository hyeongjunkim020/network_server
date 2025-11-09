/*
 * Secure Server Core Implementation
 * Fixed buffer overflows, path traversal, and thread safety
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
#include "auth.h"

static SOCKET server_socket = INVALID_SOCKET;
static volatile int server_running = 0;

// Thread-safe storage for thread handles
typedef struct {
    HANDLE thread;
    DWORD thread_id;
    int in_use;
} thread_info_t;

#define MAX_THREADS 100
static thread_info_t thread_pool[MAX_THREADS];
static CRITICAL_SECTION thread_pool_mutex;
static int thread_pool_initialized = 0;

/*
 * Initialize thread pool
 */
static void init_thread_pool() {
    if (!thread_pool_initialized) {
        InitializeCriticalSection(&thread_pool_mutex);
        memset(thread_pool, 0, sizeof(thread_pool));
        thread_pool_initialized = 1;
    }
}

/*
 * Add thread to pool for tracking
 */
static int add_thread_to_pool(HANDLE thread, DWORD thread_id) {
    EnterCriticalSection(&thread_pool_mutex);

    for (int i = 0; i < MAX_THREADS; i++) {
        if (!thread_pool[i].in_use) {
            thread_pool[i].thread = thread;
            thread_pool[i].thread_id = thread_id;
            thread_pool[i].in_use = 1;
            LeaveCriticalSection(&thread_pool_mutex);
            return 0;
        }
    }

    LeaveCriticalSection(&thread_pool_mutex);
    return -1; // Pool full
}

/*
 * Remove thread from pool
 */
static void remove_thread_from_pool(DWORD thread_id) {
    EnterCriticalSection(&thread_pool_mutex);

    for (int i = 0; i < MAX_THREADS; i++) {
        if (thread_pool[i].in_use && thread_pool[i].thread_id == thread_id) {
            thread_pool[i].in_use = 0;
            CloseHandle(thread_pool[i].thread);
            break;
        }
    }

    LeaveCriticalSection(&thread_pool_mutex);
}

/*
 * Cleanup all threads on shutdown
 */
static void cleanup_threads() {
    EnterCriticalSection(&thread_pool_mutex);

    for (int i = 0; i < MAX_THREADS; i++) {
        if (thread_pool[i].in_use) {
            // Signal threads to stop
            TerminateThread(thread_pool[i].thread, 0);
            CloseHandle(thread_pool[i].thread);
            thread_pool[i].in_use = 0;
        }
    }

    LeaveCriticalSection(&thread_pool_mutex);
    DeleteCriticalSection(&thread_pool_mutex);
}

/*
 * Safe URL decoding with bounds checking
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
 * Thread-safe HTTP header extraction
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
 * Safe HTTP request parsing with bounds checking
 */
int parse_http_request_safe(const char *request, char *method, size_t method_size,
                            char *path, size_t path_size, char *query, size_t query_size) {
    char first_line[512];
    const char *line_end;

    // Extract first line safely
    line_end = strstr(request, "\r\n");
    if (!line_end) return -1;

    size_t line_len = line_end - request;
    if (line_len >= sizeof(first_line)) return -1;

    strncpy(first_line, request, line_len);
    first_line[line_len] = '\0';

    // Parse method
    char *token = strtok(first_line, " ");
    if (!token) return -1;
    strncpy(method, token, method_size - 1);
    method[method_size - 1] = '\0';

    // Parse path
    token = strtok(NULL, " ");
    if (!token) return -1;

    // Split query string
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
 * Validate and normalize file path to prevent traversal
 */
int validate_file_path(const char *base_dir, const char *requested_path, char *safe_path, size_t safe_path_size) {
    char full_path[512];
    char resolved_path[512];

    // Build full path
    snprintf(full_path, sizeof(full_path), "%s/%s", base_dir, requested_path);

    // Normalize path (remove .., ., etc)
    if (!GetFullPathNameA(full_path, sizeof(resolved_path), resolved_path, NULL)) {
        return -1;
    }

    // Get canonical base directory
    char base_resolved[512];
    if (!GetFullPathNameA(base_dir, sizeof(base_resolved), base_resolved, NULL)) {
        return -1;
    }

    // Check if resolved path is within base directory
    if (strncmp(resolved_path, base_resolved, strlen(base_resolved)) != 0) {
        // Path traversal attempt detected
        fprintf(stderr, "Path traversal attempt blocked: %s\n", requested_path);
        return -1;
    }

    // Copy safe path
    strncpy(safe_path, resolved_path, safe_path_size - 1);
    safe_path[safe_path_size - 1] = '\0';

    return 0;
}

/*
 * Send file with path validation
 */
int send_file_response_secure(SOCKET client_socket, const char *base_dir, const char *filepath) {
    char safe_path[512];

    // Validate path
    if (validate_file_path(base_dir, filepath, safe_path, sizeof(safe_path)) != 0) {
        send_http_response(client_socket, 404, "text/plain", "File not found", 14);
        return -1;
    }

    // Open file
    FILE *file = fopen(safe_path, "rb");
    if (!file) {
        send_http_response(client_socket, 404, "text/plain", "File not found", 14);
        return -1;
    }

    // Get file size
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    // Determine content type
    const char *content_type = "application/octet-stream";
    if (strstr(safe_path, ".html")) content_type = "text/html";
    else if (strstr(safe_path, ".css")) content_type = "text/css";
    else if (strstr(safe_path, ".js")) content_type = "application/javascript";
    else if (strstr(safe_path, ".jpg") || strstr(safe_path, ".jpeg")) content_type = "image/jpeg";
    else if (strstr(safe_path, ".png")) content_type = "image/png";
    else if (strstr(safe_path, ".mp4")) content_type = "video/mp4";
    else if (strstr(safe_path, ".json")) content_type = "application/json";

    // Send headers with security headers
    char headers[2048];
    snprintf(headers, sizeof(headers),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %ld\r\n",
        content_type, file_size);

    add_cors_headers(headers, sizeof(headers));
    add_security_headers(headers, sizeof(headers));
    strcat(headers, "Cache-Control: public, max-age=3600\r\n");
    strcat(headers, "\r\n");

    send(client_socket, headers, strlen(headers), 0);

    // Send file content
    char buffer[4096];
    size_t bytes_read;
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        send(client_socket, buffer, bytes_read, 0);
    }

    fclose(file);
    return 0;
}

/*
 * Thread-safe client handler
 */
DWORD WINAPI handle_client_secure(LPVOID param) {
    SOCKET client_socket = (SOCKET)param;
    DWORD thread_id = GetCurrentThreadId();
    char *buffer = (char*)malloc(BUFFER_SIZE);

    if (!buffer) {
        closesocket(client_socket);
        remove_thread_from_pool(thread_id);
        return 1;
    }

    // Receive request
    int bytes_received = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received > 0) {
        buffer[bytes_received] = '\0';

        // Use thread-local storage for parsing
        char method[16];
        char path[256];
        char query[256];
        char decoded_path[512];
        char range_value[256];

        // Parse request safely
        if (parse_http_request_safe(buffer, method, sizeof(method),
                                    path, sizeof(path), query, sizeof(query)) == 0) {

            printf("[Thread %lu] %s %s\n", thread_id, method, path);

            // URL decode safely
            url_decode_safe(decoded_path, path, sizeof(decoded_path));

            // Get Range header (thread-safe)
            char *range_header = get_range_header_safe(buffer, range_value, sizeof(range_value));

            // Route request
            if (strcmp(decoded_path, "/") == 0 || strcmp(decoded_path, "/index.html") == 0) {
                send_file_response_secure(client_socket, "../frontend", "index.html");
            }
            else if (strncmp(decoded_path, "/api/", 5) == 0) {
                // API request - pass full request for auth header extraction
                char *body_start = strstr(buffer, "\r\n\r\n");
                char *body = body_start ? body_start + 4 : "";

                // Use secure API handler
                extern int handle_api_request_secure(SOCKET, const char*, const char*, const char*, const char*);
                handle_api_request_secure(client_socket, decoded_path, method, body, buffer);
            }
            else if (strncmp(decoded_path, "/public/", 8) == 0) {
                // Public files with path validation
                const char *file = decoded_path + 8;
                send_file_response_secure(client_socket, "../public", file);
            }
            else {
                // Static files
                send_file_response_secure(client_socket, "../frontend", decoded_path);
            }
        } else {
            send_http_response(client_socket, 400, "text/plain", "Bad Request", 11);
        }
    }

    free(buffer);
    closesocket(client_socket);
    printf("[Thread %lu] Client disconnected\n", thread_id);

    // Remove from thread pool
    remove_thread_from_pool(thread_id);

    return 0;
}

/*
 * Secure server start function
 */
int start_server_secure(int port) {
    struct sockaddr_in server_addr;
    int opt = 1;

    // Initialize thread pool
    init_thread_pool();

    // Load configuration
    load_env_config();

    // Create socket
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET) {
        fprintf(stderr, "Socket creation failed. Error: %d\n", WSAGetLastError());
        return -1;
    }

    // Set socket options
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR,
                   (char*)&opt, sizeof(opt)) < 0) {
        fprintf(stderr, "setsockopt failed\n");
    }

    // Bind
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (bind(server_socket, (struct sockaddr*)&server_addr,
             sizeof(server_addr)) == SOCKET_ERROR) {
        fprintf(stderr, "Bind failed. Error: %d\n", WSAGetLastError());
        closesocket(server_socket);
        return -1;
    }

    // Listen
    if (listen(server_socket, MAX_CLIENTS) == SOCKET_ERROR) {
        fprintf(stderr, "Listen failed. Error: %d\n", WSAGetLastError());
        closesocket(server_socket);
        return -1;
    }

    printf("Secure server listening on port %d\n", port);
    server_running = 1;

    // Main accept loop
    while (server_running) {
        struct sockaddr_in client_addr;
        int client_addr_len = sizeof(client_addr);
        SOCKET client_socket;

        // Accept connection
        client_socket = accept(server_socket, (struct sockaddr*)&client_addr, &client_addr_len);
        if (client_socket == INVALID_SOCKET) {
            if (server_running) {
                fprintf(stderr, "Accept failed. Error: %d\n", WSAGetLastError());
            }
            continue;
        }

        printf("New client connected from %s\n", inet_ntoa(client_addr.sin_addr));

        // Create thread for client
        DWORD thread_id;
        HANDLE thread = CreateThread(NULL, 0, handle_client_secure,
                                    (LPVOID)client_socket, 0, &thread_id);

        if (thread == NULL) {
            fprintf(stderr, "Thread creation failed\n");
            closesocket(client_socket);
        } else {
            // Add to thread pool for tracking
            if (add_thread_to_pool(thread, thread_id) != 0) {
                fprintf(stderr, "Thread pool full, rejecting connection\n");
                TerminateThread(thread, 0);
                CloseHandle(thread);
                closesocket(client_socket);
            }
        }
    }

    closesocket(server_socket);
    return 0;
}

/*
 * Secure server stop function
 */
void stop_server_secure() {
    server_running = 0;
    if (server_socket != INVALID_SOCKET) {
        closesocket(server_socket);
        server_socket = INVALID_SOCKET;
    }

    // Cleanup all threads
    printf("Cleaning up threads...\n");
    cleanup_threads();
    printf("Server shutdown complete\n");
}