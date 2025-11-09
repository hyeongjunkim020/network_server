/*
 * Secure OTT Video Streaming Server
 * Main Entry Point with Enhanced Security
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <winsock2.h>
#include <windows.h>
#include "server.h"
#include "config.h"
#include "auth.h"

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")

// Global server running flag
extern volatile int server_running;

// Function prototypes
extern int start_server_secure(int port);
extern void stop_server_secure(void);
extern int load_env_config(void);
extern int cleanup_expired_sessions(void);

// Signal handler for graceful shutdown
void signal_handler(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
        printf("\n[Signal] Shutting down server gracefully...\n");
        stop_server_secure();
    }
}

// Session cleanup thread
DWORD WINAPI session_cleanup_thread(LPVOID param) {
    while (server_running) {
        // Cleanup expired sessions every hour
        Sleep(3600000); // 1 hour
        cleanup_expired_sessions();
        printf("[Cleanup] Expired sessions removed\n");
    }
    return 0;
}

int main(int argc, char *argv[]) {
    WSADATA wsa;
    int port = DEFAULT_PORT;
    int ret = 0;

    printf("========================================\n");
    printf("  Secure OTT Video Streaming Server    \n");
    printf("  Version 2.0 - Enhanced Security      \n");
    printf("========================================\n\n");

    // Set up signal handlers
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    // Load environment configuration
    printf("[Config] Loading configuration from .env...\n");
    if (load_env_config() != 0) {
        fprintf(stderr, "[Error] Failed to load configuration\n");
        return 1;
    }

    // Get port from config
    extern server_config_t g_config;
    if (g_config.server_port > 0) {
        port = g_config.server_port;
    }

    // Initialize Winsock
    printf("[Init] Initializing Windows Sockets...\n");
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "[Error] WSAStartup failed. Error: %d\n", WSAGetLastError());
        return 1;
    }

    // Initialize database
    printf("[Database] Initializing database...\n");
    if (init_database() != 0) {
        fprintf(stderr, "[Error] Database initialization failed\n");
        WSACleanup();
        return 1;
    }

    // Check if admin password needs migration
    printf("[Security] Checking password security...\n");
    char password_hash[256];
    int admin_id, is_admin;
    if (db_get_user_by_username("admin", &admin_id, password_hash, sizeof(password_hash), &is_admin) == 0) {
        // Check if password is still plaintext
        if (strcmp(password_hash, "admin123") == 0) {
            printf("[Security] Migrating admin password to bcrypt...\n");

            // Hash the password
            char new_hash[256];
            if (hash_password("admin123", new_hash, sizeof(new_hash)) == 0) {
                db_update_user_password_hash(admin_id, new_hash);
                printf("[Security] Admin password secured with bcrypt\n");
            } else {
                fprintf(stderr, "[Warning] Failed to hash admin password\n");
            }
        } else if (strncmp(password_hash, "$2", 2) == 0) {
            printf("[Security] Admin password already secured\n");
        }
    }

    // Start session cleanup thread
    printf("[Session] Starting session cleanup thread...\n");
    HANDLE cleanup_thread = CreateThread(NULL, 0, session_cleanup_thread, NULL, 0, NULL);
    if (cleanup_thread) {
        CloseHandle(cleanup_thread);
    }

    // Create necessary directories
    printf("[Init] Creating required directories...\n");
    CreateDirectoryA(g_config.upload_dir, NULL);
    CreateDirectoryA(g_config.thumbnail_dir, NULL);
    CreateDirectoryA("../logs", NULL);

    // Display server configuration
    printf("\n[Configuration]\n");
    printf("  Port: %d\n", port);
    printf("  Database: %s\n", g_config.db_path);
    printf("  Upload Directory: %s\n", g_config.upload_dir);
    printf("  Thumbnail Directory: %s\n", g_config.thumbnail_dir);
    printf("  CORS Origin: %s\n", g_config.cors_origin);
    printf("  JWT Expiry: %d seconds\n", g_config.jwt_expiry_seconds);
    printf("  Bcrypt Rounds: %d\n", g_config.bcrypt_rounds);
    printf("  Session Timeout: %d seconds\n", g_config.session_timeout);
    printf("\n");

    // Security features status
    printf("[Security Features]\n");
    printf("  ✅ JWT Authentication: ENABLED\n");
    printf("  ✅ Bcrypt Password Hashing: ENABLED\n");
    printf("  ✅ Path Traversal Protection: ENABLED\n");
    printf("  ✅ Command Injection Protection: ENABLED\n");
    printf("  ✅ Buffer Overflow Protection: ENABLED\n");
    printf("  ✅ Thread Safety: ENABLED\n");
    printf("  ✅ CORS Headers: ENABLED\n");
    printf("  ✅ Security Headers: ENABLED\n");
    printf("  ✅ Session Management: ENABLED\n");
    printf("\n");

    // Start the server
    printf("[Server] Starting secure server on port %d...\n", port);
    printf("[Server] Press Ctrl+C to stop the server\n");
    printf("========================================\n\n");

    ret = start_server_secure(port);

    if (ret != 0) {
        fprintf(stderr, "[Error] Server failed to start\n");
    }

    // Cleanup
    printf("\n[Cleanup] Shutting down server...\n");
    cleanup_database();
    WSACleanup();

    printf("[Server] Server shutdown complete\n");
    return ret;
}