/*
 * OTT Video Streaming Server
 * Main Server Entry Point
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <windows.h>
#include "server.h"
#include "config.h"

#pragma comment(lib, "ws2_32.lib")

int main(int argc, char *argv[]) {
    WSADATA wsa;
    int port = DEFAULT_PORT;

    printf("=== OTT Video Streaming Server ===\n");

    // Winsock 초기화
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed. Error: %d\n", WSAGetLastError());
        return 1;
    }

    // 설정 파일 로드
    if (load_config("../config/server.conf") != 0) {
        fprintf(stderr, "Warning: Could not load config file. Using defaults.\n");
    }

    // 데이터베이스 초기화
    if (init_database() != 0) {
        fprintf(stderr, "Database initialization failed.\n");
        WSACleanup();
        return 1;
    }

    // 서버 시작
    printf("Starting server on port %d...\n", port);
    if (start_server(port) != 0) {
        fprintf(stderr, "Server start failed.\n");
        cleanup_database();
        WSACleanup();
        return 1;
    }

    // 정리
    cleanup_database();
    WSACleanup();

    printf("Server shutdown complete.\n");
    return 0;
}
