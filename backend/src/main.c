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

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_SERVER
#include "logger.h"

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
        LOG_INFO(LOG_CAT_SESSION, "만료된 세션이 제거되었습니다");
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

    // 로거 초기화 (load_env_config 직후)
    {
        logger_config_t log_cfg = logger_default_config();
        log_cfg.min_level = (log_level_t)g_config.log_level;
        log_cfg.enable_file = (g_config.log_file[0] != '\0');
        if (log_cfg.enable_file) {
            strncpy(log_cfg.log_file_path, g_config.log_file, sizeof(log_cfg.log_file_path) - 1);
        }
        log_cfg.max_file_size = g_config.log_max_size;
        log_cfg.backup_count = g_config.log_backup_count;

        if (logger_init(&log_cfg) != 0) {
            fprintf(stderr, "[Error] 로거 초기화 실패\n");
            return 1;
        }
        log_info("로거 초기화 완료 (레벨: %s, 파일: %s)",
                 logger_level_name(log_cfg.min_level),
                 log_cfg.enable_file ? log_cfg.log_file_path : "disabled");
    }

    // 설정에서 포트 가져오기
    extern server_config_t g_config;
    if (g_config.server_port > 0) {
        port = g_config.server_port;
    }

    // 네트워크 서브시스템 초기화
    log_info("네트워크 서브시스템 초기화 중...");
    if (platform_network_init() != 0) {
        log_error("네트워크 초기화 실패");
        return 1;
    }

    // 데이터베이스 초기화
    LOG_INFO(LOG_CAT_DATABASE, "데이터베이스 초기화 중...");
    if (init_database() != 0) {
        LOG_ERROR(LOG_CAT_DATABASE, "데이터베이스 초기화 실패");
        platform_network_cleanup();
        return 1;
    }

    // 관리자 비밀번호 보안 형식 확인
    LOG_INFO(LOG_CAT_AUTH, "비밀번호 보안 점검 중...");
    char password_hash[256];
    int admin_id, is_admin;
    if (db_get_user_by_username("admin", &admin_id, password_hash, sizeof(password_hash), &is_admin) == 0) {
        // bcrypt 형식 ($2a$, $2b$, $2y$)인지 확인
        if (strncmp(password_hash, "$2", 2) == 0 && strlen(password_hash) >= 60) {
            LOG_INFO(LOG_CAT_AUTH, "관리자 비밀번호가 bcrypt로 보호되고 있습니다");
        } else {
            // 비-bcrypt 형식 감지 (평문 또는 기타 취약한 해시)
            LOG_FATAL(LOG_CAT_AUTH, "관리자 비밀번호가 안전하지 않은 형식입니다!");
            LOG_FATAL(LOG_CAT_AUTH, "데이터베이스를 재초기화하거나 비밀번호를 bcrypt로 마이그레이션하세요.");
            LOG_FATAL(LOG_CAT_AUTH, "실행: sqlite3 data/ott_streaming.db < backend/scripts/schema.sql");
        }
    }

    // 세션 정리 스레드 시작
    LOG_INFO(LOG_CAT_SESSION, "세션 정리 스레드 시작 중...");
    platform_thread_t cleanup_thread;
    if (platform_thread_create(&cleanup_thread, session_cleanup_thread, NULL) == 0) {
        platform_thread_detach(&cleanup_thread);
    }

    // 필요한 디렉토리 생성
    log_info("필수 디렉토리 생성 중...");
    platform_create_directory(g_config.upload_dir);
    platform_create_directory(g_config.thumbnail_dir);
    platform_create_directory("../logs");

    // 기존 영상 파일 스캔 및 DB 등록 (플랫폼 통합)
    LOG_INFO(LOG_CAT_SCAN, "기존 영상 파일 스캔 중...");
    int videos_found = scan_and_register_videos(g_config.upload_dir, g_config.thumbnail_dir);
    if (videos_found > 0) {
        LOG_INFO(LOG_CAT_SCAN, "%d개의 새 영상이 데이터베이스에 등록되었습니다", videos_found);
    } else if (videos_found == 0) {
        LOG_DEBUG(LOG_CAT_SCAN, "새로 등록할 영상이 없습니다");
    } else {
        LOG_WARN(LOG_CAT_SCAN, "영상 스캔 중 오류가 발생했습니다");
    }

    // 서버 설정 표시
    log_info("서버 설정:");
    log_info("  포트: %d", port);
    log_info("  데이터베이스: %s", g_config.db_path);
    log_info("  업로드 디렉토리: %s", g_config.upload_dir);
    log_info("  썸네일 디렉토리: %s", g_config.thumbnail_dir);
    log_info("  CORS 오리진: %s", g_config.cors_origin);
    log_info("  JWT 만료시간: %d 초", g_config.jwt_expiry_seconds);
    log_info("  Bcrypt 라운드: %d", g_config.bcrypt_rounds);
    log_info("  세션 타임아웃: %d 초", g_config.session_timeout);

    // 보안 기능 상태
    log_info("보안 기능:");
    log_info("  JWT 인증: 활성화");
    log_info("  Bcrypt 비밀번호 해싱: 활성화");
    log_info("  경로 탐색 공격 방어: 활성화");
    log_info("  명령어 인젝션 방어: 활성화");
    log_info("  버퍼 오버플로우 방어: 활성화");
    log_info("  스레드 안전성: 활성화");
    log_info("  CORS 헤더: 활성화");
    log_info("  보안 헤더: 활성화");
    log_info("  세션 관리: 활성화");
#ifdef ENABLE_QUIC
    if (g_config.quic_enabled) {
        LOG_INFO(LOG_CAT_QUIC, "QUIC/HTTP3: 활성화 (포트 %d)", g_config.quic_port);
        LOG_INFO(LOG_CAT_QUIC, "TLS 1.3: 활성화");
        if (g_config.quic_enable_0rtt) {
            LOG_INFO(LOG_CAT_QUIC, "0-RTT 재연결: 활성화");
        }
        if (g_config.quic_cc_algo == 1) {
            LOG_INFO(LOG_CAT_QUIC, "BBR 혼잡 제어: 활성화");
        }
        if (g_config.quic_enable_migration) {
            LOG_INFO(LOG_CAT_QUIC, "연결 이관: 활성화");
        }
    }
#endif

#ifdef ENABLE_QUIC
    // QUIC/HTTP3 서버 시작
    if (g_config.quic_enabled) {
        LOG_INFO(LOG_CAT_QUIC, "QUIC/HTTP3 서버 초기화 중...");

        // QUIC 서브시스템 초기화
        if (quic_init() < 0) {
            LOG_ERROR(LOG_CAT_QUIC, "QUIC 서브시스템 초기화 실패");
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
                    LOG_INFO(LOG_CAT_QUIC, "QUIC 서버가 %d 포트에서 시작되었습니다", g_config.quic_port);
                } else {
                    LOG_ERROR(LOG_CAT_QUIC, "QUIC 서버 스레드 시작 실패");
                    quic_server_destroy(g_quic_server);
                    g_quic_server = NULL;
                }
            } else {
                LOG_ERROR(LOG_CAT_QUIC, "QUIC 서버 생성 실패");
            }
        }
    }
#endif

    // 서버 시작
    log_info("보안 서버를 %d 포트에서 시작합니다...", port);
    log_info("서버를 종료하려면 Ctrl+C를 누르세요");
    log_info("========================================");

    ret = start_server_secure(port);

    if (ret != 0) {
        log_error("서버 시작 실패");
    }

    // 정리 작업
    log_info("서버 종료 중...");

#ifdef ENABLE_QUIC
    // QUIC 서버 정리
    if (g_quic_server) {
        LOG_INFO(LOG_CAT_QUIC, "QUIC 서버 정리 중...");
        quic_server_stop(g_quic_server);
        platform_thread_join(&g_quic_thread);
        quic_server_destroy(g_quic_server);
        g_quic_server = NULL;
        quic_cleanup();
        LOG_INFO(LOG_CAT_QUIC, "QUIC 서버 정리 완료");
    }
#endif

    cleanup_database();
    platform_network_cleanup();

    // 로거 정리 (마지막에 수행)
    log_info("서버 종료 완료");
    logger_cleanup();

    /* 로거 종료 후에는 printf 사용 */
    printf("[서버] 서버 종료 완료\n");
    return ret;
}
