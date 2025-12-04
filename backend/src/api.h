/*
 * API 엔드포인트 핸들러
 * JWT 인증을 사용하는 RESTful API
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#ifndef API_H
#define API_H

#include "platform/platform_network.h"
#include "auth.h"
#include <stddef.h>

/**
 * 메인 API 요청 라우터
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param path API 엔드포인트 경로 (예: "/api/login")
 * @param method HTTP 메서드 (GET, POST, PUT, DELETE)
 * @param body 요청 본문 내용
 * @param full_request 전체 HTTP 요청 (헤더 추출용)
 * @return 성공 시 0, 실패 시 -1
 */
int handle_api_request_secure(socket_t client_socket, const char *path,
                              const char *method, const char *body,
                              const char *full_request);

/**
 * 상태 코드와 함께 JSON 응답 전송
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param status_code HTTP 상태 코드
 * @param json JSON 문자열 내용
 * @param json_len JSON 문자열 길이
 * @return 성공 시 0, 실패 시 -1
 */
int send_json_response(socket_t client_socket, int status_code,
                      const char *json, size_t json_len);

/**
 * 요청 인증 및 세션 정보 가져오기
 *
 * @param request 전체 HTTP 요청
 * @param session 출력 세션 구조체
 * @return 성공 시 0, 실패 시 -1
 */
int authenticate_request(const char *request, session_t *session);

/**
 * 사용자 로그인 엔드포인트 처리
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param body 요청 본문 (사용자명과 비밀번호를 포함한 JSON)
 * @param full_request 전체 HTTP 요청 (클라이언트 IP 추출용)
 * @return 성공 시 0, 실패 시 -1
 */
int handle_login_secure(socket_t client_socket, const char *body, const char *full_request);

/**
 * 사용자 회원가입 엔드포인트 처리
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param body 요청 본문 (사용자명과 비밀번호를 포함한 JSON)
 * @return 성공 시 0, 실패 시 -1
 */
int handle_register_secure(socket_t client_socket, const char *body);

/**
 * 비디오 목록 가져오기 엔드포인트 처리 (인증 필요)
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_get_videos_secure(socket_t client_socket, const char *full_request);

/**
 * 비디오 업로드 엔드포인트 처리 (인증 필요)
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param body 요청 본문 (multipart/form-data)
 * @param content_length 헤더에서 가져온 컨텐츠 길이
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_upload_secure(socket_t client_socket, const char *body,
                        size_t content_length, const char *full_request);

/**
 * 비디오 삭제 엔드포인트 처리 (관리자 인증 필요)
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param video_id 삭제할 비디오 ID
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_delete_video_secure(socket_t client_socket, const char *video_id,
                               const char *full_request);

/**
 * 로그아웃 엔드포인트 처리
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_logout_secure(socket_t client_socket, const char *full_request);

/**
 * 이어보기 엔드포인트 처리 (인증 필요)
 * 사용자의 시청 진행 상태가 있는 비디오 목록 반환
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_continue_watching_secure(socket_t client_socket, const char *full_request);

/**
 * 시청 기록 엔드포인트 처리 (인증 필요)
 * 사용자의 전체 시청 기록 반환
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_watch_history_secure(socket_t client_socket, const char *full_request);

/**
 * 비디오 재생 진행 상태 엔드포인트 처리 (인증 필요)
 * GET: 비디오의 현재 진행 상태 가져오기
 * POST: 비디오의 진행 상태 업데이트
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param video_id 비디오 ID
 * @param method HTTP 메서드 (GET 또는 POST)
 * @param body 요청 본문 (POST용)
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_video_progress_secure(socket_t client_socket, const char *video_id,
                                 const char *method, const char *body,
                                 const char *full_request);

/**
 * 파일 목록 엔드포인트 처리 (인증 필요, 관리자 전용)
 * 비디오 파일 목록과 정보 반환
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_files_secure(socket_t client_socket, const char *full_request);

/**
 * 파일 통계 엔드포인트 처리 (인증 필요)
 * 파일 시스템 통계 정보 반환
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_files_stats_secure(socket_t client_socket, const char *full_request);

/**
 * 시청 기록 저장 엔드포인트 처리 (인증 필요)
 * 비디오의 현재 시청 위치 저장
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param body 요청 본문 (비디오 ID와 위치)
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_save_watch_history_secure(socket_t client_socket, const char *body,
                                     const char *full_request);

/**
 * 시청 기록 조회 엔드포인트 처리 (인증 필요)
 * 사용자의 시청 기록 조회
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_get_watch_history_secure(socket_t client_socket, const char *full_request);

/**
 * 비디오 정보 조회 엔드포인트 처리 (인증 필요)
 * 특정 비디오의 상세 정보 반환
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param body 요청 본문 (비디오 ID)
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_get_video_info_secure(socket_t client_socket, const char *body,
                                 const char *full_request);

/**
 * 비디오 이름 변경 엔드포인트 처리 (관리자 인증 필요)
 *
 * @param client_socket 클라이언트 소켓 디스크립터
 * @param body 요청 본문 (비디오 ID와 새 이름)
 * @param full_request 인증용 전체 HTTP 요청
 * @return 성공 시 0, 실패 시 -1
 */
int handle_rename_video_secure(socket_t client_socket, const char *body,
                               const char *full_request);

#endif // API_H
