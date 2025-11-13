#include "platform_network.h"
#include <stdio.h>
#include <string.h>

int platform_network_init(void) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "[Error] WSAStartup 실패\n");
        return -1;
    }
    return 0;
#else
    // POSIX 시스템에서는 초기화 불필요
    return 0;
#endif
}

void platform_network_cleanup(void) {
#ifdef _WIN32
    WSACleanup();
#else
    // POSIX 시스템에서는 정리 불필요
#endif
}

socket_t platform_socket_create(int domain, int type, int protocol) {
    return socket(domain, type, protocol);
}

int platform_socket_bind(socket_t sock, const struct sockaddr *addr, int addrlen) {
#ifdef _WIN32
    return bind(sock, addr, addrlen);
#else
    return bind(sock, addr, (socklen_t)addrlen);
#endif
}

int platform_socket_listen(socket_t sock, int backlog) {
    return listen(sock, backlog);
}

socket_t platform_socket_accept(socket_t sock, struct sockaddr *addr, int *addrlen) {
#ifdef _WIN32
    return accept(sock, addr, addrlen);
#else
    socklen_t len = addrlen ? (socklen_t)*addrlen : 0;
    socket_t client = accept(sock, addr, addrlen ? &len : NULL);
    if (addrlen) *addrlen = (int)len;
    return client;
#endif
}

int platform_socket_send(socket_t sock, const char *buf, int len, int flags) {
#ifdef _WIN32
    return send(sock, buf, len, flags);
#else
    return (int)send(sock, buf, (size_t)len, flags);
#endif
}

int platform_socket_recv(socket_t sock, char *buf, int len, int flags) {
#ifdef _WIN32
    return recv(sock, buf, len, flags);
#else
    return (int)recv(sock, buf, (size_t)len, flags);
#endif
}

int platform_socket_close(socket_t sock) {
#ifdef _WIN32
    return closesocket(sock);
#else
    return close(sock);
#endif
}

int platform_socket_set_nonblocking(socket_t sock) {
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(sock, FIONBIO, &mode);
#else
    int flags = fcntl(sock, F_GETFL, 0);
    if (flags == -1) return -1;
    return fcntl(sock, F_SETFL, flags | O_NONBLOCK);
#endif
}

int platform_socket_get_last_error(void) {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

int platform_socket_setsockopt(socket_t sock, int level, int optname,
                               const void *optval, int optlen) {
#ifdef _WIN32
    return setsockopt(sock, level, optname, (const char*)optval, optlen);
#else
    return setsockopt(sock, level, optname, optval, (socklen_t)optlen);
#endif
}
