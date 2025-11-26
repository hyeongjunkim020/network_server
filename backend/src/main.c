/*
 * 보안 OTT 영상 스트리밍 서버
 * 강화된 보안 기능을 갖춘 메인 진입점
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include "platform/platform_network.h"
#include "platform/platform_thread.h"
#include "platform/platform_fs.h"
#include "server.h"
#include "config.h"
#include "auth.h"
#include "database.h"

#ifdef ENABLE_QUIC
#include "platform/platform_quic.h"
#include "quic/quic_server.h"
#endif

// 전역 서버 실행 플래그
extern volatile int server_running;

#ifdef ENABLE_QUIC
// QUIC 서버 인스턴스
static quic_server_t *g_quic_server = NULL;
static platform_thread_t g_quic_thread;
#endif

// 함수 프로토타입
extern int start_server_secure(int port);
extern void stop_server_secure(void);
extern int load_env_config(void);
extern int cleanup_expired_sessions(void);

// 우아한 종료를 위한 시그널 핸들러
void signal_handler(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
        printf("\n[시그널] 서버를 안전하게 종료합니다...\n");
#ifdef ENABLE_QUIC
        if (g_quic_server) {
            printf("[QUIC] QUIC 서버 종료 중...\n");
            quic_server_stop(g_quic_server);
        }
#endif
        stop_server_secure();
    }
}

// 세션 정리 스레드
PLATFORM_THREAD_RETURN session_cleanup_thread(void *param) {
    (void)param; // 미사용 매개변수 경고 억제
    while (server_running) {
        // 매 시간마다 만료된 세션 정리
        platform_sleep_ms(3600000); // 1시간
        cleanup_expired_sessions();
        printf("[정리] 만료된 세션이 제거되었습니다\n");
    }
    return PLATFORM_THREAD_RETURN_VALUE;
}

int main(int argc, char *argv[]) {
    int port = DEFAULT_PORT;
    int ret = 0;

    (void)argc; // 미사용 매개변수 경고 억제
    (void)argv;

    /* 로그가 파일로 리다이렉트될 때도 바로 flush 하도록 설정 */
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    printf("========================================\n");
    printf("  보안 OTT 영상 스트리밍 서버    \n");
    printf("  버전 2.0 - 강화된 보안        \n");
    printf("  크로스 플랫폼 에디션          \n");
    printf("========================================\n\n");

    // 시그널 핸들러 설정
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN); // prevent abrupt termination when clients drop connections
#endif

    // 환경 설정 불러오기
    printf("[설정] .env 파일에서 설정을 불러오는 중...\n");
    if (load_env_config() != 0) {
        fprintf(stderr, "[Error] 설정 불러오기 실패\n");
        return 1;
    }

    // 설정에서 포트 가져오기
    extern server_config_t g_config;
    if (g_config.server_port > 0) {
        port = g_config.server_port;
    }

    // 네트워크 서브시스템 초기화
    printf("[초기화] 네트워크 서브시스템 초기화 중...\n");
    if (platform_network_init() != 0) {
        fprintf(stderr, "[Error] 네트워크 초기화 실패\n");
        return 1;
    }

    // 데이터베이스 초기화
    printf("[데이터베이스] 데이터베이스 초기화 중...\n");
    if (init_database() != 0) {
        fprintf(stderr, "[Error] 데이터베이스 초기화 실패\n");
        platform_network_cleanup();
        return 1;
    }

    // 관리자 비밀번호 마이그레이션 필요 여부 확인
    printf("[보안] 비밀번호 보안 점검 중...\n");
    char password_hash[256];
    int admin_id, is_admin;
    if (db_get_user_by_username("admin", &admin_id, password_hash, sizeof(password_hash), &is_admin) == 0) {
        // 비밀번호가 여전히 평문인지 확인
        if (strcmp(password_hash, "admin123") == 0) {
            fprintf(stderr, "\n[WARNING] 관리자 비밀번호가 아직 평문입니다!\n");
            fprintf(stderr, "[WARNING] 다음 명령을 실행하세요: cd backend/scripts && node migrate_passwords.js\n");
            fprintf(stderr, "[WARNING] 이 명령은 비밀번호를 bcrypt 해싱으로 마이그레이션합니다\n\n");
        } else if (strncmp(password_hash, "$2", 2) == 0) {
            printf("[보안] 관리자 비밀번호가 이미 bcrypt로 보호되고 있습니다\n");
        }
    }

    // 세션 정리 스레드 시작
    printf("[세션] 세션 정리 스레드 시작 중...\n");
    platform_thread_t cleanup_thread;
    if (platform_thread_create(&cleanup_thread, session_cleanup_thread, NULL) == 0) {
        platform_thread_detach(&cleanup_thread);
    }

    // 필요한 디렉토리 생성
    printf("[초기화] 필수 디렉토리 생성 중...\n");
    platform_create_directory(g_config.upload_dir);
    platform_create_directory(g_config.thumbnail_dir);
    platform_create_directory("../logs");

    // 기존 영상 파일 스캔 및 DB 등록
    printf("[초기화] 기존 영상 파일 스캔 중...\n");
    #ifdef _WIN32
    extern int scan_and_register_videos_win(const char *video_dir, const char *thumbnail_dir);
    #endif
    int videos_found;
#ifdef _WIN32
    videos_found = scan_and_register_videos_win(g_config.upload_dir, g_config.thumbnail_dir);
#else
    videos_found = scan_and_register_videos(g_config.upload_dir, g_config.thumbnail_dir);
#endif
    if (videos_found > 0) {
        printf("[초기화] %d개의 새 영상이 데이터베이스에 등록되었습니다.\n", videos_found);
    } else if (videos_found == 0) {
        printf("[초기화] 새로 등록할 영상이 없습니다.\n");
    } else {
        printf("[경고] 영상 스캔 중 오류가 발생했습니다.\n");
    }

    // 서버 설정 표시
    printf("\n[설정]\n");
    printf("  포트: %d\n", port);
    printf("  데이터베이스: %s\n", g_config.db_path);
    printf("  업로드 디렉토리: %s\n", g_config.upload_dir);
    printf("  썸네일 디렉토리: %s\n", g_config.thumbnail_dir);
    printf("  CORS 오리진: %s\n", g_config.cors_origin);
    printf("  JWT 만료시간: %d 초\n", g_config.jwt_expiry_seconds);
    printf("  Bcrypt 라운드: %d\n", g_config.bcrypt_rounds);
    printf("  세션 타임아웃: %d 초\n", g_config.session_timeout);
    printf("\n");

    // 보안 기능 상태
    printf("[보안 기능]\n");
    printf("  ✅ JWT 인증: 활성화\n");
    printf("  ✅ Bcrypt 비밀번호 해싱: 활성화\n");
    printf("  ✅ 경로 탐색 공격 방어: 활성화\n");
    printf("  ✅ 명령어 인젝션 방어: 활성화\n");
    printf("  ✅ 버퍼 오버플로우 방어: 활성화\n");
    printf("  ✅ 스레드 안전성: 활성화\n");
    printf("  ✅ CORS 헤더: 활성화\n");
    printf("  ✅ 보안 헤더: 활성화\n");
    printf("  ✅ 세션 관리: 활성화\n");
#ifdef ENABLE_QUIC
    if (g_config.quic_enabled) {
        printf("  ✅ QUIC/HTTP3: 활성화 (포트 %d)\n", g_config.quic_port);
        printf("  ✅ TLS 1.3: 활성화\n");
        if (g_config.quic_enable_0rtt) {
            printf("  ✅ 0-RTT 재연결: 활성화\n");
        }
        if (g_config.quic_cc_algo == 1) {
            printf("  ✅ BBR 혼잡 제어: 활성화\n");
        }
        if (g_config.quic_enable_migration) {
            printf("  ✅ 연결 이관: 활성화\n");
        }
    }
#endif
    printf("\n");

#ifdef ENABLE_QUIC
    // QUIC/HTTP3 서버 시작
    if (g_config.quic_enabled) {
        printf("[QUIC] QUIC/HTTP3 서버 초기화 중...\n");

        // QUIC 서브시스템 초기화
        if (quic_init() < 0) {
            fprintf(stderr, "[QUIC] QUIC 서브시스템 초기화 실패\n");
        } else {
            // 설정 구성 (platform_quic.h의 구조체 사용)
            quic_server_config_t quic_config = {
                .port = g_config.quic_port,
                .cert_path = g_config.quic_cert_path,
                .key_path = g_config.quic_key_path,
                .idle_timeout_ms = QUIC_IDLE_TIMEOUT,
                .max_streams = QUIC_MAX_STREAMS,
                .enable_0rtt = g_config.quic_enable_0rtt ? true : false,
                .cc_algo = g_config.quic_cc_algo == 1 ? QUIC_CC_BBR : QUIC_CC_CUBIC,
                .enable_migration = g_config.quic_enable_migration ? true : false
            };

            g_quic_server = quic_server_create(&quic_config);
            if (g_quic_server) {
                if (platform_thread_create(&g_quic_thread, quic_server_thread_entry, g_quic_server) == 0) {
                    printf("[QUIC] QUIC 서버가 %d 포트에서 시작되었습니다\n", g_config.quic_port);
                } else {
                    fprintf(stderr, "[QUIC] QUIC 서버 스레드 시작 실패\n");
                    quic_server_destroy(g_quic_server);
                    g_quic_server = NULL;
                }
            } else {
                fprintf(stderr, "[QUIC] QUIC 서버 생성 실패\n");
            }
        }
    }
#endif

    // 서버 시작
    printf("[서버] 보안 서버를 %d 포트에서 시작합니다...\n", port);
    printf("[서버] 서버를 종료하려면 Ctrl+C를 누르세요\n");
    printf("========================================\n\n");

    ret = start_server_secure(port);

    if (ret != 0) {
        fprintf(stderr, "[Error] 서버 시작 실패\n");
    }

    // 정리 작업
    printf("\n[정리] 서버 종료 중...\n");

#ifdef ENABLE_QUIC
    // QUIC 서버 정리
    if (g_quic_server) {
        printf("[QUIC] QUIC 서버 정리 중...\n");
        quic_server_stop(g_quic_server);
        platform_thread_join(&g_quic_thread);
        quic_server_destroy(g_quic_server);
        g_quic_server = NULL;
        quic_cleanup();
        printf("[QUIC] QUIC 서버 정리 완료\n");
    }
#endif

    cleanup_database();
    platform_network_cleanup();

    printf("[서버] 서버 종료 완료\n");
    return ret;
}
