#ifndef PLATFORM_NETWORK_H
#define PLATFORM_NETWORK_H

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef SOCKET socket_t;
    #define INVALID_SOCKET_VALUE INVALID_SOCKET
    #define SOCKET_ERROR_VALUE SOCKET_ERROR
#else
    #include <sys/socket.h>
    #include <sys/types.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <errno.h>
    #include <fcntl.h>
    typedef int socket_t;
    #define INVALID_SOCKET_VALUE -1
    #define SOCKET_ERROR_VALUE -1
#endif

/**
 * 플랫폼 독립적인 네트워크 초기화
 * Windows: WSAStartup() 호출
 * POSIX: NOP (no operation)
 *
 * @return 0 성공, -1 실패
 */
int platform_network_init(void);

/**
 * 플랫폼 독립적인 네트워크 정리
 * Windows: WSACleanup() 호출
 * POSIX: NOP
 */
void platform_network_cleanup(void);

/**
 * 소켓 생성
 *
 * @param domain AF_INET (IPv4) 또는 AF_INET6 (IPv6)
 * @param type SOCK_STREAM (TCP) 또는 SOCK_DGRAM (UDP)
 * @param protocol 일반적으로 0 (자동 선택)
 * @return 소켓 디스크립터, 실패 시 INVALID_SOCKET_VALUE
 */
socket_t platform_socket_create(int domain, int type, int protocol);

/**
 * 소켓을 주소에 바인딩
 *
 * @param sock 소켓 디스크립터
 * @param addr 소켓 주소 구조체 포인터
 * @param addrlen 주소 구조체 크기
 * @return 0 성공, SOCKET_ERROR_VALUE 실패
 */
int platform_socket_bind(socket_t sock, const struct sockaddr *addr, int addrlen);

/**
 * 연결 대기 (리스닝)
 *
 * @param sock 소켓 디스크립터
 * @param backlog 대기 큐 크기
 * @return 0 성공, SOCKET_ERROR_VALUE 실패
 */
int platform_socket_listen(socket_t sock, int backlog);

/**
 * 클라이언트 연결 수락
 *
 * @param sock 리스닝 소켓 디스크립터
 * @param addr 클라이언트 주소 저장 포인터 (NULL 가능)
 * @param addrlen 주소 구조체 크기 포인터 (NULL 가능)
 * @return 클라이언트 소켓 디스크립터, 실패 시 INVALID_SOCKET_VALUE
 */
socket_t platform_socket_accept(socket_t sock, struct sockaddr *addr, int *addrlen);

/**
 * 데이터 전송
 *
 * @param sock 소켓 디스크립터
 * @param buf 전송할 데이터 버퍼
 * @param len 데이터 길이
 * @param flags 전송 플래그 (일반적으로 0)
 * @return 전송된 바이트 수, 실패 시 SOCKET_ERROR_VALUE
 */
int platform_socket_send(socket_t sock, const char *buf, int len, int flags);

/**
 * 데이터 수신
 *
 * @param sock 소켓 디스크립터
 * @param buf 수신 버퍼
 * @param len 버퍼 크기
 * @param flags 수신 플래그 (일반적으로 0)
 * @return 수신된 바이트 수, 0 연결 종료, SOCKET_ERROR_VALUE 실패
 */
int platform_socket_recv(socket_t sock, char *buf, int len, int flags);

/**
 * 소켓 닫기
 *
 * @param sock 소켓 디스크립터
 * @return 0 성공, SOCKET_ERROR_VALUE 실패
 */
int platform_socket_close(socket_t sock);

/**
 * 소켓을 non-blocking 모드로 설정
 *
 * @param sock 소켓 디스크립터
 * @return 0 성공, -1 실패
 */
int platform_socket_set_nonblocking(socket_t sock);

/**
 * 마지막 소켓 에러 코드 가져오기
 *
 * @return 에러 코드
 */
int platform_socket_get_last_error(void);

/**
 * 소켓 옵션 설정 (setsockopt wrapper)
 *
 * @param sock 소켓 디스크립터
 * @param level 프로토콜 레벨 (SOL_SOCKET 등)
 * @param optname 옵션 이름
 * @param optval 옵션 값 포인터
 * @param optlen 옵션 값 크기
 * @return 0 성공, SOCKET_ERROR_VALUE 실패
 */
int platform_socket_setsockopt(socket_t sock, int level, int optname,
                               const void *optval, int optlen);

#endif // PLATFORM_NETWORK_H
