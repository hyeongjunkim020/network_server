#include "db_pool.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_DB_POOL
#include "logger.h"

// WAL 모드 및 최적화 설정 적용
static int configure_connection(sqlite3 *db, const db_pool_config_t *config) {
    char *err_msg = NULL;

    // WAL 모드 활성화 (동시 읽기 성능 향상)
    if (config->enable_wal) {
        if (sqlite3_exec(db, "PRAGMA journal_mode=WAL;", NULL, NULL, &err_msg) != SQLITE_OK) {
            log_error("[DB Pool] WAL 모드 설정 실패: %s", err_msg);
            sqlite3_free(err_msg);
            return -1;
        }
    }

    // 동기화 모드 설정 (NORMAL은 안전하면서도 빠름)
    sqlite3_exec(db, "PRAGMA synchronous=NORMAL;", NULL, NULL, NULL);

    // 캐시 크기 설정 (음수는 KB 단위)
    sqlite3_exec(db, "PRAGMA cache_size=-2000;", NULL, NULL, NULL);

    // 외래키 제약 활성화
    if (config->enable_foreign_keys) {
        sqlite3_exec(db, "PRAGMA foreign_keys=ON;", NULL, NULL, NULL);
    }

    // Busy timeout 설정
    sqlite3_busy_timeout(db, config->busy_timeout);

    // 메모리 맵 I/O 활성화 (성능 향상)
    sqlite3_exec(db, "PRAGMA mmap_size=30000000;", NULL, NULL, NULL);

    // 자동 체크포인트 설정 (1000 페이지마다)
    sqlite3_exec(db, "PRAGMA wal_autocheckpoint=1000;", NULL, NULL, NULL);

    return 0;
}

// 개별 연결 생성
static int create_connection(db_pool_t *pool, int index, const db_pool_config_t *config) {
    db_connection_t *conn = &pool->connections[index];

    // SQLite 연결 열기
    if (sqlite3_open(pool->db_path, &conn->db) != SQLITE_OK) {
        log_error("[DB Pool] 연결 %d 생성 실패: %s", index, sqlite3_errmsg(conn->db));
        sqlite3_close(conn->db);
        conn->db = NULL;
        return -1;
    }

    // 연결 설정 적용
    if (configure_connection(conn->db, config) != 0) {
        sqlite3_close(conn->db);
        conn->db = NULL;
        return -1;
    }

    // 연결 메타데이터 초기화
    conn->state = CONN_IDLE;
    conn->created_at = time(NULL);
    conn->last_used = conn->created_at;
    conn->thread_id = 0;
    conn->error_count = 0;
    conn->query_count = 0;

    return 0;
}

// DB 풀 생성
db_pool_t* db_pool_create(const char *db_path, const db_pool_config_t *config) {
    if (!db_path) {
        log_error("[DB Pool] DB 경로가 NULL입니다");
        return NULL;
    }

    // 기본 설정 사용
    db_pool_config_t default_config = {
        .pool_size = DEFAULT_POOL_SIZE,
        .busy_timeout = DEFAULT_BUSY_TIMEOUT,
        .max_retry = DEFAULT_MAX_RETRY,
        .max_conn_lifetime = DEFAULT_MAX_CONN_LIFETIME,
        .enable_wal = true,
        .enable_foreign_keys = true
    };

    if (!config) {
        config = &default_config;
    }

    // 풀 구조체 할당
    db_pool_t *pool = (db_pool_t*)calloc(1, sizeof(db_pool_t));
    if (!pool) {
        log_error("[DB Pool] 메모리 할당 실패");
        return NULL;
    }

    // 설정 저장
    pool->db_path = strdup(db_path);
    pool->pool_size = config->pool_size;
    pool->busy_timeout = config->busy_timeout;
    pool->max_retry = config->max_retry;
    pool->max_conn_lifetime = config->max_conn_lifetime;
    pool->active_count = 0;
    pool->shutdown = false;

    // 동기화 객체 초기화
    if (platform_mutex_init(&pool->mutex) != 0) {
        free(pool->db_path);
        free(pool);
        return NULL;
    }

    if (platform_cond_init(&pool->cond_available) != 0) {
        platform_mutex_destroy(&pool->mutex);
        free(pool->db_path);
        free(pool);
        return NULL;
    }

    // 연결 배열 할당
    pool->connections = (db_connection_t*)calloc(pool->pool_size, sizeof(db_connection_t));
    if (!pool->connections) {
        platform_cond_destroy(&pool->cond_available);
        platform_mutex_destroy(&pool->mutex);
        free(pool->db_path);
        free(pool);
        return NULL;
    }

    // 모든 연결 생성
    int created = 0;
    for (int i = 0; i < pool->pool_size; i++) {
        if (create_connection(pool, i, config) == 0) {
            created++;
        } else {
            log_error("[DB Pool] 연결 %d 생성 실패", i);
        }
    }

    if (created == 0) {
        log_error("[DB Pool] 연결을 하나도 생성하지 못했습니다");
        db_pool_destroy(pool);
        return NULL;
    }

    log_info("[DB Pool] 생성 완료: %d/%d 연결, WAL 모드 %s",
           created, config->pool_size, config->enable_wal ? "활성" : "비활성");

    return pool;
}

// 연결 획득
sqlite3* db_pool_acquire(db_pool_t *pool) {
    return db_pool_acquire_timeout(pool, DEFAULT_ACQUIRE_TIMEOUT);
}

// 타임아웃 설정 가능한 연결 획득
sqlite3* db_pool_acquire_timeout(db_pool_t *pool, int timeout_ms) {
    if (!pool || pool->shutdown) {
        return NULL;
    }

    platform_mutex_lock(&pool->mutex);

    time_t start_time = time(NULL);
    pool->total_acquisitions++;

    while (1) {
        // 사용 가능한 연결 찾기
        for (int i = 0; i < pool->pool_size; i++) {
            db_connection_t *conn = &pool->connections[i];

            if (conn->state == CONN_IDLE && conn->db != NULL) {
                // 연결 수명 체크
                time_t age = time(NULL) - conn->created_at;
                if (age > pool->max_conn_lifetime) {
                    // 오래된 연결은 재생성
                    db_pool_refresh_connection(pool, i);
                    continue;
                }

                // 연결 상태 검증
                if (sqlite3_db_readonly(conn->db, NULL) < 0) {
                    // 연결이 닫혀있으면 재생성
                    db_pool_refresh_connection(pool, i);
                    continue;
                }

                // 연결 할당
                conn->state = CONN_IN_USE;
                conn->last_used = time(NULL);
                conn->thread_id = platform_thread_get_current_id();
                pool->active_count++;

                platform_mutex_unlock(&pool->mutex);
                return conn->db;
            }
        }

        /* 타임아웃 체크
         * 참고: time()은 초 단위 정밀도만 제공
         * timeout_ms를 초 단위로 변환하여 비교 (밀리초 → 초) */
        int timeout_sec = (timeout_ms + 999) / 1000;  /* 올림 처리 */
        if ((time(NULL) - start_time) >= timeout_sec) {
            pool->total_errors++;
            platform_mutex_unlock(&pool->mutex);
            log_error("[DB Pool] 연결 획득 타임아웃 (%d ms ≈ %d초)", timeout_ms, timeout_sec);
            return NULL;
        }

        // 대기
        pool->wait_count++;
        platform_cond_wait(&pool->cond_available, &pool->mutex);

        if (pool->shutdown) {
            platform_mutex_unlock(&pool->mutex);
            return NULL;
        }
    }
}

// 연결 반환
int db_pool_release(db_pool_t *pool, sqlite3 *db) {
    if (!pool || !db) {
        return -1;
    }

    platform_mutex_lock(&pool->mutex);
    pool->total_releases++;

    // 해당 연결 찾기
    for (int i = 0; i < pool->pool_size; i++) {
        db_connection_t *conn = &pool->connections[i];

        if (conn->db == db) {
            // 활성 트랜잭션 체크 및 롤백
            if (sqlite3_get_autocommit(db) == 0) {
                log_error("[DB Pool] 경고: 활성 트랜잭션 자동 롤백");
                sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
            }

            // 상태 업데이트
            conn->state = CONN_IDLE;
            conn->thread_id = 0;
            pool->active_count--;

            // 대기 중인 스레드에 신호
            platform_cond_signal(&pool->cond_available);

            platform_mutex_unlock(&pool->mutex);
            return 0;
        }
    }

    platform_mutex_unlock(&pool->mutex);
    log_error("[DB Pool] 경고: 풀에 속하지 않은 연결 반환 시도");
    return -1;
}

// 연결 검증
int db_pool_validate_connection(db_pool_t *pool, sqlite3 *db) {
    if (!db) return -1;

    // 간단한 쿼리로 연결 상태 확인
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, "SELECT 1", -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        return -1;
    }

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    return (rc == SQLITE_ROW) ? 0 : -1;
}

// 연결 재생성
int db_pool_refresh_connection(db_pool_t *pool, int index) {
    if (!pool || index < 0 || index >= pool->pool_size) {
        return -1;
    }

    db_connection_t *conn = &pool->connections[index];

    // 기존 연결 닫기
    if (conn->db) {
        sqlite3_close(conn->db);
        conn->db = NULL;
    }

    // 새 연결 생성
    db_pool_config_t config = {
        .pool_size = pool->pool_size,
        .busy_timeout = pool->busy_timeout,
        .max_retry = pool->max_retry,
        .max_conn_lifetime = pool->max_conn_lifetime,
        .enable_wal = true,
        .enable_foreign_keys = true
    };

    if (create_connection(pool, index, &config) != 0) {
        conn->state = CONN_ERROR;
        return -1;
    }

    log_info("[DB Pool] 연결 %d 재생성 완료", index);
    return 0;
}

// 유휴 연결 정리
void db_pool_cleanup_idle(db_pool_t *pool, time_t idle_time) {
    if (!pool) return;

    platform_mutex_lock(&pool->mutex);
    time_t now = time(NULL);

    for (int i = 0; i < pool->pool_size; i++) {
        db_connection_t *conn = &pool->connections[i];

        if (conn->state == CONN_IDLE && conn->db != NULL) {
            if (now - conn->last_used > idle_time) {
                log_info("[DB Pool] 연결 %d 유휴 시간 초과로 재생성", i);
                db_pool_refresh_connection(pool, i);
            }
        }
    }

    platform_mutex_unlock(&pool->mutex);
}

// 통계 조회
void db_pool_get_stats(db_pool_t *pool, int *active, int *idle, int *error) {
    if (!pool) return;

    platform_mutex_lock(&pool->mutex);

    int act = 0, idl = 0, err = 0;
    for (int i = 0; i < pool->pool_size; i++) {
        switch (pool->connections[i].state) {
            case CONN_IN_USE:
                act++;
                break;
            case CONN_IDLE:
                idl++;
                break;
            case CONN_ERROR:
                err++;
                break;
        }
    }

    if (active) *active = act;
    if (idle) *idle = idl;
    if (error) *error = err;

    platform_mutex_unlock(&pool->mutex);
}

// 통계 출력
void db_pool_print_stats(db_pool_t *pool) {
    if (!pool) return;

    int active, idle, error;
    db_pool_get_stats(pool, &active, &idle, &error);

    log_info("========== DB Pool 통계 ==========");
    log_info("풀 크기: %d", pool->pool_size);
    log_info("활성 연결: %d", active);
    log_info("대기 연결: %d", idle);
    log_info("에러 연결: %d", error);
    log_info("총 획득: %d", pool->total_acquisitions);
    log_info("총 반환: %d", pool->total_releases);
    log_info("총 에러: %d", pool->total_errors);
    log_info("대기 횟수: %d", pool->wait_count);
    log_info("===================================");
}

// 헬스 체크
int db_pool_health_check(db_pool_t *pool) {
    if (!pool) return -1;

    platform_mutex_lock(&pool->mutex);

    int healthy_count = 0;
    for (int i = 0; i < pool->pool_size; i++) {
        db_connection_t *conn = &pool->connections[i];
        if (conn->db != NULL && conn->state != CONN_ERROR) {
            if (db_pool_validate_connection(pool, conn->db) == 0) {
                healthy_count++;
            } else {
                conn->state = CONN_ERROR;
            }
        }
    }

    platform_mutex_unlock(&pool->mutex);

    // 최소 50% 이상의 연결이 정상이어야 함
    return (healthy_count >= pool->pool_size / 2) ? 0 : -1;
}

// 트랜잭션 시작
int db_pool_begin_transaction(sqlite3 *db) {
    return sqlite3_exec(db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
}

// 트랜잭션 커밋
int db_pool_commit_transaction(sqlite3 *db) {
    return sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL);
}

// 트랜잭션 롤백
int db_pool_rollback_transaction(sqlite3 *db) {
    return sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
}

// DB 풀 파괴
void db_pool_destroy(db_pool_t *pool) {
    if (!pool) return;

    log_info("[DB Pool] 종료 시작...");

    // 종료 플래그 설정
    platform_mutex_lock(&pool->mutex);
    pool->shutdown = true;
    platform_cond_broadcast(&pool->cond_available);
    platform_mutex_unlock(&pool->mutex);

    // 모든 연결이 반환될 때까지 대기 (최대 5초)
    int wait_count = 0;
    while (pool->active_count > 0 && wait_count < 50) {
        platform_sleep_ms(100);
        wait_count++;
    }

    if (pool->active_count > 0) {
        log_error("[DB Pool] 경고: %d개 연결이 아직 사용 중", pool->active_count);
    }

    // 통계 출력
    db_pool_print_stats(pool);

    // 모든 연결 닫기
    for (int i = 0; i < pool->pool_size; i++) {
        if (pool->connections[i].db) {
            // WAL 체크포인트 실행
            sqlite3_wal_checkpoint(pool->connections[i].db, NULL);
            sqlite3_close(pool->connections[i].db);
        }
    }

    // 메모리 해제
    free(pool->connections);
    free(pool->db_path);
    platform_cond_destroy(&pool->cond_available);
    platform_mutex_destroy(&pool->mutex);
    free(pool);

    log_info("[DB Pool] 종료 완료");
}