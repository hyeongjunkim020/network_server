#ifndef DB_POOL_H
#define DB_POOL_H

#include <sqlite3.h>
#include <time.h>
#include <stdbool.h>
#include "platform/platform_thread.h"

// DB 연결 상태
typedef enum {
    CONN_IDLE = 0,        // 대기 중
    CONN_IN_USE = 1,      // 사용 중
    CONN_ERROR = 2        // 에러 상태
} conn_state_t;

// 개별 DB 연결 구조체
typedef struct db_connection_s {
    sqlite3 *db;              // SQLite 연결 핸들
    conn_state_t state;       // 연결 상태
    time_t last_used;         // 마지막 사용 시간
    time_t created_at;        // 연결 생성 시간
    unsigned long thread_id;  // 현재 사용 중인 스레드 ID
    int error_count;          // 에러 발생 횟수
    int query_count;          // 쿼리 실행 횟수
} db_connection_t;

// DB 연결 풀 구조체
typedef struct db_pool_s {
    db_connection_t *connections;  // 연결 배열
    int pool_size;                 // 풀 크기
    int active_count;              // 현재 사용 중인 연결 수

    // 동기화
    platform_mutex_t mutex;
    platform_cond_t cond_available;

    // 설정
    char *db_path;                 // DB 파일 경로
    int busy_timeout;              // SQLite busy timeout (ms)
    int max_retry;                 // 최대 재시도 횟수
    time_t max_conn_lifetime;      // 연결 최대 수명 (초)

    // 통계
    int total_acquisitions;        // 총 연결 획득 횟수
    int total_releases;            // 총 연결 반환 횟수
    int total_errors;              // 총 에러 횟수
    int wait_count;                // 대기 발생 횟수
    double avg_wait_time;          // 평균 대기 시간 (ms)

    // 상태
    bool shutdown;                 // 종료 플래그
} db_pool_t;

// DB 풀 설정 구조체
typedef struct db_pool_config_s {
    int pool_size;                 // 풀 크기 (기본: 5)
    int busy_timeout;              // SQLite busy timeout (기본: 5000ms)
    int max_retry;                 // 최대 재시도 (기본: 3)
    time_t max_conn_lifetime;      // 연결 수명 (기본: 3600초)
    bool enable_wal;               // WAL 모드 활성화 (기본: true)
    bool enable_foreign_keys;      // 외래키 활성화 (기본: true)
} db_pool_config_t;

// 기본 설정값
#define DEFAULT_POOL_SIZE 5
#define DEFAULT_BUSY_TIMEOUT 5000
#define DEFAULT_MAX_RETRY 3
#define DEFAULT_MAX_CONN_LIFETIME 3600
#define DEFAULT_ACQUIRE_TIMEOUT 10000  // 10초

// DB 풀 관리 함수
db_pool_t* db_pool_create(const char *db_path, const db_pool_config_t *config);
void db_pool_destroy(db_pool_t *pool);

// 연결 관리 함수
sqlite3* db_pool_acquire(db_pool_t *pool);
sqlite3* db_pool_acquire_timeout(db_pool_t *pool, int timeout_ms);
int db_pool_release(db_pool_t *pool, sqlite3 *db);

// 유지보수 함수
int db_pool_validate_connection(db_pool_t *pool, sqlite3 *db);
int db_pool_refresh_connection(db_pool_t *pool, int index);
void db_pool_cleanup_idle(db_pool_t *pool, time_t idle_time);

// 통계 및 모니터링
void db_pool_get_stats(db_pool_t *pool, int *active, int *idle, int *error);
void db_pool_print_stats(db_pool_t *pool);
int db_pool_health_check(db_pool_t *pool);

// 트랜잭션 헬퍼
int db_pool_begin_transaction(sqlite3 *db);
int db_pool_commit_transaction(sqlite3 *db);
int db_pool_rollback_transaction(sqlite3 *db);

// 유틸리티 매크로
#define DB_POOL_WITH_CONN(pool, db, code) \
    do { \
        sqlite3 *db = db_pool_acquire(pool); \
        if (db) { \
            code \
            db_pool_release(pool, db); \
        } \
    } while(0)

#endif // DB_POOL_H