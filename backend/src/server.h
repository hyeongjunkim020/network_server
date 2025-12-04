/*
 * 서버 핵심 함수
 * HTTP 서버 및 요청 처리
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#ifndef SERVER_H
#define SERVER_H

#include "platform/platform_network.h"
#include "platform/platform_thread.h"
#include <stddef.h>

/**
 * 보안 HTTP 서버 시작
 *
 * @param port 수신 대기할 포트 번호
 * @return 성공 시 0, 실패 시 -1
 */
int start_server_secure(int port);

/**
 * 보안 HTTP 서버 정상 종료
 */
void stop_server_secure(void);

/**
 * 별도 스레드에서 클라이언트 연결 처리
 *
 * @param param 클라이언트 소켓 (socket_t로 캐스팅)
 * @return 스레드 반환값
 */
PLATFORM_THREAD_RETURN PLATFORM_THREAD_CALL handle_client_secure(void *param);

/**
 * 상태 코드와 컨텐츠가 포함된 HTTP 응답 전송
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param status_code HTTP 상태 코드 (200, 404, 500 등)
 * @param content_type MIME 타입 (예: "text/html", "application/json")
 * @param content 응답 본문 내용
 * @param content_length 컨텐츠 길이 (바이트)
 * @return 성공 시 0, 실패 시 -1
 */
int send_http_response(socket_t client_socket, int status_code,
                      const char *content_type, const char *content,
                      size_t content_length);

/**
 * Range 요청 구조체
 */
typedef struct {
    long start;
    long end;
    long total;
} http_range_t;

/**
 * Range 헤더 파싱
 *
 * @param range_str Range 헤더 값 (예: "bytes=0-1023")
 * @param range 출력 range 구조체
 * @param file_size 전체 파일 크기
 * @return 성공 시 0, 실패 시 -1
 */
int parse_range_header(const char *range_str, http_range_t *range, long file_size);

/**
 * 경로 검증 및 Range 지원이 포함된 파일 HTTP 응답 전송
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param base_dir 파일 서빙용 기본 디렉토리
 * @param filepath 요청된 파일 경로 (base_dir 기준 상대 경로)
 * @param range_str Range 헤더 값 (전체 파일은 NULL)
 * @return 성공 시 0, 실패 시 -1
 */
int send_file_response_secure_with_range(socket_t client_socket, const char *base_dir,
                              const char *filepath, const char *range_str);

/**
 * 경로 검증이 포함된 파일 HTTP 응답 전송 (하위 호환성)
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param base_dir 파일 서빙용 기본 디렉토리
 * @param filepath 요청된 파일 경로 (base_dir 기준 상대 경로)
 * @return 성공 시 0, 실패 시 -1
 */
int send_file_response_secure(socket_t client_socket, const char *base_dir,
                              const char *filepath);

/**
 * HTTP 요청 안전하게 파싱
 *
 * @param request 원시 HTTP 요청 문자열
 * @param method HTTP 메서드 출력 버퍼 (GET, POST 등)
 * @param method_size 메서드 버퍼 크기
 * @param path 요청 경로 출력 버퍼
 * @param path_size 경로 버퍼 크기
 * @param query 쿼리 문자열 출력 버퍼
 * @param query_size 쿼리 버퍼 크기
 * @return 성공 시 0, 실패 시 -1
 */
int parse_http_request_safe(const char *request, char *method, size_t method_size,
                            char *path, size_t path_size, char *query, size_t query_size);

/**
 * URL 디코드 문자열 안전하게 처리
 *
 * @param dst 대상 버퍼
 * @param src 소스 URL 인코딩 문자열
 * @param dst_size 대상 버퍼 크기
 */
void url_decode_safe(char *dst, const char *src, size_t dst_size);

/**
 * 디렉토리 탐색 공격 방지를 위한 파일 경로 검증
 *
 * @param base_dir 기본 디렉토리 경로
 * @param requested_path 사용자가 요청한 경로
 * @param safe_path 검증된 안전한 경로 출력 버퍼
 * @param safe_path_size safe_path 버퍼 크기
 * @return 성공 시 0, 경로가 유효하지 않으면 -1
 */
int validate_file_path(const char *base_dir, const char *requested_path,
                      char *safe_path, size_t safe_path_size);

/* ========== Phase 5.6: 스레드 풀 접근 함수 ========== */
#include "thread_pool.h"

/**
 * 서버 스레드 풀 getter (외부 모듈에서 비동기 작업 제출용)
 *
 * @return 스레드 풀 포인터, 초기화 전이면 NULL
 */
thread_pool_t* get_server_thread_pool(void);

#endif // SERVER_H
