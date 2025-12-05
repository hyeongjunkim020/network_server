/*
 * 데이터베이스 구현
 * DB 연결 풀을 사용한 고성능 데이터베이스 함수
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include "platform/platform_thread.h"
#include "database.h"
#include "path_utils.h"
#include "db_pool.h"
#include "auth.h"

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_DATABASE
#include "logger.h"

// 전역 데이터베이스 연결 풀
static db_pool_t *g_db_pool = NULL;

/*
 * DB 풀 접근 함수
 * api.c 등 외부 모듈에서 DB 풀에 접근할 수 있도록 제공
 */
db_pool_t* db_get_pool(void) {
    return g_db_pool;
}

/*
 * JSON 문자열 이스케이프 (RFC 8259 준수)
 * 보안: JSON Injection 방지를 위해 특수문자 이스케이프
 * - " → \"
 * - \ → \\
 * - 제어문자(0x00-0x1F) → \uXXXX
 *
 * 외부 모듈(api.c 등)에서도 사용 가능하도록 public 함수로 변경
 */
void json_escape_string(const char *src, char *dest, size_t dest_size) {
    if (!dest || dest_size == 0) {
        return;
    }

    if (!src) {
        dest[0] = '\0';
        return;
    }

    size_t di = 0;
    for (size_t si = 0; src[si] && di < dest_size - 1; si++) {
        unsigned char c = (unsigned char)src[si];

        /* 최악의 경우 6자 필요 (\uXXXX) */
        if (di >= dest_size - 6) break;

        switch (c) {
            case '"':  dest[di++] = '\\'; dest[di++] = '"'; break;
            case '\\': dest[di++] = '\\'; dest[di++] = '\\'; break;
            case '\b': dest[di++] = '\\'; dest[di++] = 'b'; break;
            case '\f': dest[di++] = '\\'; dest[di++] = 'f'; break;
            case '\n': dest[di++] = '\\'; dest[di++] = 'n'; break;
            case '\r': dest[di++] = '\\'; dest[di++] = 'r'; break;
            case '\t': dest[di++] = '\\'; dest[di++] = 't'; break;
            default:
                if (c < 0x20) {
                    /* 제어 문자는 \uXXXX 형식으로 이스케이프 */
                    int written = snprintf(dest + di, dest_size - di, "\\u%04x", c);
                    if (written > 0) di += (size_t)written;
                } else {
                    dest[di++] = (char)c;
                }
        }
    }
    dest[di] = '\0';
}

static void update_video_metadata_if_needed(int video_id, double duration, sqlite3_int64 file_size) {
    if (!g_db_pool || video_id <= 0) return;
    if (duration <= 0 && file_size <= 0) return;

    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) return;

    const char *sql = "UPDATE videos SET "
                      "duration = CASE WHEN ?1 > 0 THEN ?1 ELSE duration END, "
                      "file_size = CASE WHEN ?2 > 0 THEN ?2 ELSE file_size END "
                      "WHERE video_id = ?3";

    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        db_pool_release(g_db_pool, db);
        return;
    }

    sqlite3_bind_double(stmt, 1, duration);
    sqlite3_bind_int64(stmt, 2, file_size);
    sqlite3_bind_int(stmt, 3, video_id);

    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    db_pool_release(g_db_pool, db);
}

/*
 * 데이터베이스 연결 초기화 (DB 풀 사용)
 */
int init_database(void) {
    extern server_config_t g_config;

    // 이미 초기화되어 있으면 스킵
    if (g_db_pool != NULL) {
        return 0;
    }

    // DB 풀 설정
    db_pool_config_t pool_config = {
        .pool_size = 5,                    // 5개 연결 (읽기 작업 병렬 처리)
        .busy_timeout = 5000,               // 5초 대기
        .max_retry = 3,                     // 최대 3번 재시도
        .max_conn_lifetime = 3600,          // 1시간마다 연결 재생성
        .enable_wal = true,                 // WAL 모드 활성화 (중요!)
        .enable_foreign_keys = true         // 외래키 제약 활성화
    };

    // DB 풀 생성
    log_info("DB 연결 풀 초기화 중: %s", g_config.db_path);
    g_db_pool = db_pool_create(g_config.db_path, &pool_config);

    if (g_db_pool == NULL) {
        log_error("DB 풀 생성 실패");
        return -1;
    }

    // 헬스 체크
    if (db_pool_health_check(g_db_pool) != 0) {
        log_error("DB 풀 헬스 체크 실패");
        db_pool_destroy(g_db_pool);
        g_db_pool = NULL;
        return -1;
    }

    log_info("DB 연결 풀이 성공적으로 초기화되었습니다 (풀 크기: %d)", pool_config.pool_size);
    return 0;
}

/*
 * 데이터베이스 연결 정리
 */
void cleanup_database(void) {
    if (g_db_pool != NULL) {
        db_pool_destroy(g_db_pool);
        g_db_pool = NULL;
        log_info("DB 연결 풀이 정리되었습니다");
    }
}

/*
 * 세션을 데이터베이스에 저장
 */
int db_save_session(const session_t *session) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!session || !g_db_pool) return -1;

    const char *sql = "INSERT OR REPLACE INTO sessions (session_id, user_id, created_at, expires_at) "
                      "VALUES (?, ?, ?, ?)";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("준비된 문 생성 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, session->session_id, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, session->user_id);
    sqlite3_bind_int64(stmt, 3, session->created_at);
    sqlite3_bind_int64(stmt, 4, session->expires_at);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
    } else {
        log_error("세션 저장 실패: %s", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 데이터베이스에서 세션 불러오기
 */
int db_load_session(const char *session_id, session_t *session) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!session_id || !session || !g_db_pool) return -1;

    const char *sql = "SELECT session_id, user_id, created_at, expires_at "
                      "FROM sessions WHERE session_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, session_id, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        strncpy(session->session_id, (const char *)sqlite3_column_text(stmt, 0), 64);
        session->session_id[64] = '\0';
        session->user_id = sqlite3_column_int(stmt, 1);
        session->created_at = sqlite3_column_int64(stmt, 2);
        session->expires_at = sqlite3_column_int64(stmt, 3);

        // 사용자 관리자 상태 가져오기
        sqlite3_stmt *user_stmt;
        const char *user_sql = "SELECT is_admin FROM users WHERE user_id = ?";
        if (sqlite3_prepare_v2(db, user_sql, -1, &user_stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(user_stmt, 1, session->user_id);
            if (sqlite3_step(user_stmt) == SQLITE_ROW) {
                session->is_admin = sqlite3_column_int(user_stmt, 0);
            }
            sqlite3_finalize(user_stmt);
        }

        ret = 0;
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 데이터베이스에서 세션 삭제
 */
int db_delete_session(const char *session_id) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!session_id || !g_db_pool) return -1;

    const char *sql = "DELETE FROM sessions WHERE session_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, session_id, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 만료된 세션 정리
 */
int db_cleanup_expired_sessions(void) {
    char *err_msg = NULL;
    int ret = -1;

    if (!g_db_pool) return -1;

    // Unix epoch 정수 비교로 세션 만료 확인 (datetime 문자열 비교 대신)
    const char *sql = "DELETE FROM sessions WHERE expires_at < strftime('%s', 'now')";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_exec(db, sql, NULL, NULL, &err_msg) == SQLITE_OK) {
        ret = 0;
    } else {
        log_error("Failed to cleanup sessions: %s", err_msg);
        sqlite3_free(err_msg);
    }

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 사용자 이름으로 사용자 정보 가져오기
 */
int db_get_user_by_username(const char *username, int *user_id, char *password_hash, size_t hash_size, int *is_admin) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!username || !g_db_pool) return -1;

    const char *sql = "SELECT user_id, password, is_admin FROM users WHERE username = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        if (user_id) *user_id = sqlite3_column_int(stmt, 0);
        if (password_hash) {
            const char *hash = (const char *)sqlite3_column_text(stmt, 1);
            if (hash) {
                strncpy(password_hash, hash, hash_size - 1);
                password_hash[hash_size - 1] = '\0';
            }
        }
        if (is_admin) *is_admin = sqlite3_column_int(stmt, 2);
        ret = 0;
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 사용자 비밀번호 해시 업데이트
 */
int db_update_user_password_hash(int user_id, const char *password_hash) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!password_hash || !g_db_pool) return -1;

    const char *sql = "UPDATE users SET password = ? WHERE user_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, password_hash, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, user_id);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * ID로 사용자 정보 가져오기
 */
int db_get_user_by_id(int user_id, char *username, size_t username_size, char *password_hash, size_t hash_size, int *is_admin) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!g_db_pool) return -1;

    const char *sql = "SELECT username, password, is_admin FROM users WHERE user_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, user_id);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        if (username) {
            const char *name = (const char *)sqlite3_column_text(stmt, 0);
            if (name) {
                strncpy(username, name, username_size - 1);
                username[username_size - 1] = '\0';
            }
        }
        if (password_hash) {
            const char *hash = (const char *)sqlite3_column_text(stmt, 1);
            if (hash) {
                strncpy(password_hash, hash, hash_size - 1);
                password_hash[hash_size - 1] = '\0';
            }
        }
        if (is_admin) *is_admin = sqlite3_column_int(stmt, 2);
        ret = 0;
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 비디오 목록 가져오기
 */
int db_get_video_list(char *result, size_t max_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!result || !g_db_pool) return -1;

    const char *sql = "SELECT video_id, title, description, duration, view_count, upload_date, thumbnail_path "
                      "FROM videos ORDER BY upload_date DESC";

    // DB 풀에서 연결 획득
    sqlite3 *conn = db_pool_acquire(g_db_pool);
    if (!conn) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    /* O(n) 문자열 빌드: pos로 현재 위치 추적 (strcat O(n²) 회피) */
    size_t pos = 0;
    result[pos++] = '[';

    if (sqlite3_prepare_v2(conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(conn));
        db_pool_release(g_db_pool, conn);  // 연결 반환
        return -1;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW && pos < max_size - 800) {
        if (pos > 1) result[pos++] = ',';

        char normalized_thumb[512];
        const char *raw_thumb = (const char *)sqlite3_column_text(stmt, 6);
        normalize_public_path(raw_thumb, normalized_thumb, sizeof(normalized_thumb), "public/thumbnails");

        /* JSON Injection 방지: 문자열 필드 이스케이프 */
        char escaped_title[256];
        char escaped_desc[256];
        json_escape_string((const char *)sqlite3_column_text(stmt, 1), escaped_title, sizeof(escaped_title));
        json_escape_string((const char *)sqlite3_column_text(stmt, 2), escaped_desc, sizeof(escaped_desc));

        int written = snprintf(result + pos, max_size - pos,
                 "{\"video_id\":%d,\"title\":\"%s\",\"description\":\"%s\","
                 "\"duration\":%d,\"view_count\":%d,\"upload_date\":\"%s\",\"thumbnail_path\":\"%s\"}",
                 sqlite3_column_int(stmt, 0),
                 escaped_title,
                 escaped_desc,
                 sqlite3_column_int(stmt, 3),
                 sqlite3_column_int(stmt, 4),
                 sqlite3_column_text(stmt, 5) ? (const char *)sqlite3_column_text(stmt, 5) : "",
                 normalized_thumb[0] ? normalized_thumb : "");
        if (written > 0 && (size_t)written < max_size - pos) {
            pos += (size_t)written;
        } else {
            break;  /* 버퍼 초과 시 중단 */
        }
    }

    result[pos++] = ']';
    result[pos] = '\0';
    ret = 0;

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, conn);
    return ret;
}

/*
 * 비디오 정보 가져오기
 */
int db_get_video_info(int video_id, char *result, size_t max_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!result || !g_db_pool) return -1;

    const char *sql = "SELECT video_id, title, description, file_path, duration, view_count, upload_date, thumbnail_path "
                      "FROM videos WHERE video_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, video_id);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        char normalized_file[512];
        char normalized_thumb[512];
        normalize_public_path((const char *)sqlite3_column_text(stmt, 3),
                              normalized_file, sizeof(normalized_file), "public/videos");
        normalize_public_path((const char *)sqlite3_column_text(stmt, 7),
                              normalized_thumb, sizeof(normalized_thumb), "public/thumbnails");

        /* JSON Injection 방지: 문자열 필드 이스케이프 */
        char escaped_title[256];
        char escaped_desc[256];
        json_escape_string((const char *)sqlite3_column_text(stmt, 1), escaped_title, sizeof(escaped_title));
        json_escape_string((const char *)sqlite3_column_text(stmt, 2), escaped_desc, sizeof(escaped_desc));

        snprintf(result, max_size,
                 "{\"video_id\":%d,\"title\":\"%s\",\"description\":\"%s\","
                 "\"file_path\":\"%s\",\"duration\":%d,\"view_count\":%d,"
                 "\"upload_date\":\"%s\",\"thumbnail_path\":\"%s\"}",
                 sqlite3_column_int(stmt, 0),
                 escaped_title,
                 escaped_desc,
                 normalized_file,
                 sqlite3_column_int(stmt, 4),
                 sqlite3_column_int(stmt, 5),
                 sqlite3_column_text(stmt, 6) ? (const char *)sqlite3_column_text(stmt, 6) : "",
                 normalized_thumb[0] ? normalized_thumb : "");
        ret = 0;
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 비디오 파일 경로 조회 (QUIC 호환 스트리밍용)
 * video_id로 파일 경로를 조회하여 HTTP/1.1과 HTTP/3 스트리밍에서 동일하게 사용
 * 반환값: 0=성공, -1=DB오류 또는 비디오 없음
 */
int db_get_video_file_path(int video_id, char *path, size_t path_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!path || path_size == 0 || !g_db_pool || video_id <= 0) return -1;

    const char *sql = "SELECT file_path FROM videos WHERE video_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("쿼리 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, video_id);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *file_path = (const char *)sqlite3_column_text(stmt, 0);
        if (file_path) {
            strncpy(path, file_path, path_size - 1);
            path[path_size - 1] = '\0';
            ret = 0;
            log_debug("비디오 %d 파일 경로: %s", video_id, path);
        }
    } else {
        log_warn("비디오 %d를 찾을 수 없음", video_id);
    }

    sqlite3_finalize(stmt);
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 비디오 삭제 (트랜잭션 + watch_history 정리)
 * 반환값: 0=성공, -1=DB오류, -2=비디오없음, -3=트랜잭션실패
 */
int db_delete_video(int video_id, char *file_path, size_t path_size, char *thumb_path, size_t thumb_size) {
    sqlite3_stmt *stmt;
    int ret = -1;
    int video_found = 0;

    if (!g_db_pool) return -1;

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    // 1. 먼저 파일 경로 가져오기 (트랜잭션 전)
    const char *select_sql = "SELECT file_path, thumbnail_path FROM videos WHERE video_id = ?";
    if (sqlite3_prepare_v2(db, select_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, video_id);

        if (sqlite3_step(stmt) == SQLITE_ROW) {
            video_found = 1;
            if (file_path) {
                const char *path = (const char *)sqlite3_column_text(stmt, 0);
                if (path) strncpy(file_path, path, path_size - 1);
            }
            if (thumb_path) {
                const char *path = (const char *)sqlite3_column_text(stmt, 1);
                if (path) strncpy(thumb_path, path, thumb_size - 1);
            }
        }
        sqlite3_finalize(stmt);
    }

    // 비디오가 없으면 -2 반환
    if (!video_found) {
        log_error("비디오 ID %d 를 찾을 수 없음", video_id);
        db_pool_release(g_db_pool, db);
        return -2;
    }

    // 2. 트랜잭션 시작
    if (db_pool_begin_transaction(db) != SQLITE_OK) {
        log_error("트랜잭션 시작 실패");
        db_pool_release(g_db_pool, db);
        return -3;
    }

    // 3. watch_history 먼저 삭제 (외래키 의존 테이블)
    const char *delete_history_sql = "DELETE FROM watch_history WHERE video_id = ?";
    if (sqlite3_prepare_v2(db, delete_history_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, video_id);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            log_error("watch_history 삭제 실패: %s", sqlite3_errmsg(db));
            sqlite3_finalize(stmt);
            db_pool_rollback_transaction(db);
            db_pool_release(g_db_pool, db);
            return -1;
        }
        int deleted_count = sqlite3_changes(db);
        if (deleted_count > 0) {
            log_info("watch_history에서 %d개 레코드 삭제 (video_id=%d)", deleted_count, video_id);
        }
        sqlite3_finalize(stmt);
    } else {
        log_error("watch_history 삭제 쿼리 준비 실패");
        db_pool_rollback_transaction(db);
        db_pool_release(g_db_pool, db);
        return -1;
    }

    // 4. videos 테이블에서 삭제
    const char *delete_sql = "DELETE FROM videos WHERE video_id = ?";
    if (sqlite3_prepare_v2(db, delete_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, video_id);
        if (sqlite3_step(stmt) == SQLITE_DONE) {
            ret = 0;
            log_info("비디오 DB에서 삭제됨: ID %d", video_id);
        } else {
            log_error("videos 삭제 실패: %s", sqlite3_errmsg(db));
        }
        sqlite3_finalize(stmt);
    }

    // 5. 트랜잭션 커밋 또는 롤백
    if (ret == 0) {
        if (db_pool_commit_transaction(db) != SQLITE_OK) {
            log_error("트랜잭션 커밋 실패");
            db_pool_rollback_transaction(db);
            ret = -3;
        }
    } else {
        db_pool_rollback_transaction(db);
    }

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 비디오 이름 변경
 */
int db_rename_video(int video_id, const char *new_title) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!new_title || !g_db_pool) return -1;

    const char *sql = "UPDATE videos SET title = ? WHERE video_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, new_title, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, video_id);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 시청 기록 저장
 */
int db_save_watch_history(int user_id, int video_id, double position) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!g_db_pool) return -1;

    const char *sql = "INSERT OR REPLACE INTO watch_history (user_id, video_id, position, last_watched) "
                      "VALUES (?, ?, ?, datetime('now'))";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, user_id);
    sqlite3_bind_int(stmt, 2, video_id);
    sqlite3_bind_double(stmt, 3, position);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 시청 위치 가져오기
 */
int db_get_watch_position(int user_id, int video_id) {
    sqlite3_stmt *stmt;
    int position = 0;

    if (!g_db_pool) return 0;

    const char *sql = "SELECT position FROM watch_history WHERE user_id = ? AND video_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        return 0;  // 연결 실패 시 기본값 반환
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, user_id);
        sqlite3_bind_int(stmt, 2, video_id);

        if (sqlite3_step(stmt) == SQLITE_ROW) {
            position = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return position;
}

/*
 * 사용자 시청 기록 가져오기
 */
int db_get_user_watch_history(int user_id, char *result, size_t max_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!result || !g_db_pool) return -1;

    const char *sql = "SELECT wh.video_id, v.title, wh.position, wh.last_watched "
                      "FROM watch_history wh "
                      "JOIN videos v ON wh.video_id = v.video_id "
                      "WHERE wh.user_id = ? "
                      "ORDER BY wh.last_watched DESC";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    /* O(n) 문자열 빌드: pos로 현재 위치 추적 (strcat O(n²) 회피) */
    size_t pos = 0;
    result[pos++] = '[';

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, user_id);

    while (sqlite3_step(stmt) == SQLITE_ROW && pos < max_size - 400) {
        if (pos > 1) result[pos++] = ',';

        /* JSON Injection 방지: title 이스케이프 */
        char escaped_title[256];
        json_escape_string((const char *)sqlite3_column_text(stmt, 1), escaped_title, sizeof(escaped_title));

        int written = snprintf(result + pos, max_size - pos,
                 "{\"video_id\":%d,\"title\":\"%s\",\"position\":%d,\"last_watched\":\"%s\"}",
                 sqlite3_column_int(stmt, 0),
                 escaped_title,
                 sqlite3_column_int(stmt, 2),
                 sqlite3_column_text(stmt, 3) ? (const char *)sqlite3_column_text(stmt, 3) : "");
        if (written > 0 && (size_t)written < max_size - pos) {
            pos += (size_t)written;
        } else {
            break;
        }
    }

    result[pos++] = ']';
    result[pos] = '\0';
    ret = 0;

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 추천 비디오 가져오기
 */
int db_get_recommendations(int user_id, char *result, size_t max_size) {
    // 간단한 추천: 조회수가 많은 비디오 반환
    (void)user_id; // 현재 미사용

    sqlite3_stmt *stmt;
    int ret = -1;

    if (!result || !g_db_pool) return -1;

    const char *sql = "SELECT video_id, title, description, view_count "
                      "FROM videos ORDER BY view_count DESC LIMIT 10";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    /* O(n) 문자열 빌드: pos로 현재 위치 추적 (strcat O(n²) 회피) */
    size_t pos = 0;
    result[pos++] = '[';

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW && pos < max_size - 500) {
        if (pos > 1) result[pos++] = ',';

        /* JSON Injection 방지: title, description 이스케이프 */
        char escaped_title[256];
        char escaped_desc[256];
        json_escape_string((const char *)sqlite3_column_text(stmt, 1), escaped_title, sizeof(escaped_title));
        json_escape_string((const char *)sqlite3_column_text(stmt, 2), escaped_desc, sizeof(escaped_desc));

        int written = snprintf(result + pos, max_size - pos,
                 "{\"video_id\":%d,\"title\":\"%s\",\"description\":\"%s\",\"view_count\":%d}",
                 sqlite3_column_int(stmt, 0),
                 escaped_title,
                 escaped_desc,
                 sqlite3_column_int(stmt, 3));
        if (written > 0 && (size_t)written < max_size - pos) {
            pos += (size_t)written;
        } else {
            break;
        }
    }

    result[pos++] = ']';
    result[pos] = '\0';
    ret = 0;

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 사용자 인증 (로그인에 사용)
 */
int db_authenticate_user(const char *username, const char *password) {
    char password_hash[256];
    int user_id;

    if (db_get_user_by_username(username, &user_id, password_hash, sizeof(password_hash), NULL) != 0) {
        return -1; // 사용자를 찾을 수 없음
    }

    // 비밀번호 비교
    if (verify_password(password, password_hash)) {
        return user_id;
    }

    return -1; // 잘못된 비밀번호
}

/*
 * 사용자 관리자 권한 확인
 */
int db_get_user_admin_status(const char *username, const char *password, int *is_admin) {
    char password_hash[256];
    int user_id;

    if (db_get_user_by_username(username, &user_id, password_hash, sizeof(password_hash), is_admin) != 0) {
        return -1;
    }

    if (!verify_password(password, password_hash)) {
        return -1;
    }

    return 0;
}

/*
 * 사용자 생성
 */
int db_create_user(const char *username, const char *password) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!username || !password || !g_db_pool) return -1;

    const char *sql = "INSERT INTO users (username, password, is_admin) VALUES (?, ?, 0)";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, password, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
        log_info("사용자 생성됨: %s", username);
    } else {
        log_error("사용자 생성 실패: %s", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * ============================================
 * 관리자 기능 - 사용자 관리
 * ============================================
 */

/*
 * 모든 사용자 목록 가져오기
 */
int db_get_all_users(char *result, size_t max_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!result || !g_db_pool) return -1;

    const char *sql = "SELECT user_id, username, email, is_admin, created_at FROM users ORDER BY created_at DESC";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    /* O(n) 문자열 빌드: pos로 현재 위치 추적 (strcat O(n²) 회피) */
    size_t pos = 0;
    result[pos++] = '[';

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW && pos < max_size - 600) {
        if (pos > 1) result[pos++] = ',';

        /* JSON Injection 방지: username, email 이스케이프 */
        char escaped_username[128];
        char escaped_email[256];
        json_escape_string((const char *)sqlite3_column_text(stmt, 1), escaped_username, sizeof(escaped_username));
        json_escape_string((const char *)sqlite3_column_text(stmt, 2), escaped_email, sizeof(escaped_email));

        int written = snprintf(result + pos, max_size - pos,
                 "{\"user_id\":%d,\"username\":\"%s\",\"email\":\"%s\","
                 "\"is_admin\":%d,\"created_at\":\"%s\"}",
                 sqlite3_column_int(stmt, 0),
                 escaped_username,
                 escaped_email,
                 sqlite3_column_int(stmt, 3),
                 sqlite3_column_text(stmt, 4) ? (const char *)sqlite3_column_text(stmt, 4) : "");
        if (written > 0 && (size_t)written < max_size - pos) {
            pos += (size_t)written;
        } else {
            break;
        }
    }

    result[pos++] = ']';
    result[pos] = '\0';
    ret = 0;

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 사용자 추가 (관리자가 추가)
 */
int db_add_user(const char *username, const char *password, const char *email, int is_admin) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!username || !password || !g_db_pool) return -1;

    // 먼저 bcrypt 해시 생성
    char password_hash[256];
    if (hash_password(password, password_hash, sizeof(password_hash)) != 0) {
        log_error("비밀번호 해시 생성 실패");
        return -1;
    }

    const char *sql = "INSERT INTO users (username, password, email, is_admin) VALUES (?, ?, ?, ?)";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, password_hash, -1, SQLITE_STATIC);
    if (email && strlen(email) > 0) {
        sqlite3_bind_text(stmt, 3, email, -1, SQLITE_STATIC);
    } else {
        sqlite3_bind_null(stmt, 3);
    }
    sqlite3_bind_int(stmt, 4, is_admin);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = (int)sqlite3_last_insert_rowid(db);
        LOG_INFO(LOG_CAT_ADMIN, "사용자 생성됨: %s (ID: %d, Admin: %d)", username, ret, is_admin);
    } else {
        log_error("사용자 생성 실패: %s", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 사용자 삭제
 */
int db_delete_user(int user_id) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!g_db_pool) return -1;

    // 먼저 관련 데이터 삭제 (외래키 제약)
    const char *delete_sessions_sql = "DELETE FROM sessions WHERE user_id = ?";
    const char *delete_watch_history_sql = "DELETE FROM watch_history WHERE user_id = ?";
    const char *delete_user_sql = "DELETE FROM users WHERE user_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    // 세션 삭제
    if (sqlite3_prepare_v2(db, delete_sessions_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, user_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    // 시청 기록 삭제
    if (sqlite3_prepare_v2(db, delete_watch_history_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, user_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    // 사용자 삭제
    if (sqlite3_prepare_v2(db, delete_user_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, user_id);
        if (sqlite3_step(stmt) == SQLITE_DONE) {
            ret = 0;
            LOG_INFO(LOG_CAT_ADMIN, "사용자 삭제됨: ID %d", user_id);
        }
        sqlite3_finalize(stmt);
    }

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 사용자 관리자 상태 업데이트
 */
int db_update_user_admin_status(int user_id, int is_admin) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!g_db_pool) return -1;

    const char *sql = "UPDATE users SET is_admin = ? WHERE user_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, is_admin);
    sqlite3_bind_int(stmt, 2, user_id);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
        LOG_INFO(LOG_CAT_ADMIN, "사용자 권한 업데이트: ID %d -> Admin: %d", user_id, is_admin);
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 사용자 비밀번호 업데이트 (관리자가 재설정)
 */
int db_update_user_password(int user_id, const char *new_password) {
    if (!new_password) return -1;

    // bcrypt 해시 생성
    char password_hash[256];
    if (hash_password(new_password, password_hash, sizeof(password_hash)) != 0) {
        log_error("비밀번호 해시 생성 실패");
        return -1;
    }

    // 기존 함수 재사용
    return db_update_user_password_hash(user_id, password_hash);
}

/*
 * 관리자 수 확인
 */
int db_count_admin_users() {
    sqlite3_stmt *stmt;
    int count = 0;

    if (!g_db_pool) return 0;

    const char *sql = "SELECT COUNT(*) FROM users WHERE is_admin = 1";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return 0;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return count;
}

/*
 * 사용자 이메일 가져오기
 */
int db_get_user_email(int user_id, char *email, size_t email_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!email || !g_db_pool) return -1;

    const char *sql = "SELECT email FROM users WHERE user_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, user_id);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *db_email = (const char *)sqlite3_column_text(stmt, 0);
            if (db_email) {
                strncpy(email, db_email, email_size - 1);
                email[email_size - 1] = '\0';
            } else {
                email[0] = '\0';
            }
            ret = 0;
        }
        sqlite3_finalize(stmt);
    }

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * ============================================
 * 관리자 기능 - 영상 관리
 * ============================================
 */

/*
 * 비디오 추가
 */
int db_add_video(const char *title, const char *file_path, const char *thumbnail_path, double duration, size_t file_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!title || !file_path || !g_db_pool) return -1;

    const char *sql = "INSERT INTO videos (title, file_path, thumbnail_path, duration, file_size, upload_date) "
                      "VALUES (?, ?, ?, ?, ?, datetime('now'))";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    char normalized_file_path[512];
    normalize_public_path(file_path, normalized_file_path, sizeof(normalized_file_path), "public/videos");

    char normalized_thumb_path[512];
    if (thumbnail_path && thumbnail_path[0]) {
        normalize_public_path(thumbnail_path, normalized_thumb_path, sizeof(normalized_thumb_path), "public/thumbnails");
    } else {
        normalized_thumb_path[0] = '\0';
    }

    sqlite3_bind_text(stmt, 1, title, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, normalized_file_path, -1, SQLITE_STATIC);
    if (normalized_thumb_path[0]) {
        sqlite3_bind_text(stmt, 3, normalized_thumb_path, -1, SQLITE_STATIC);
    } else {
        sqlite3_bind_null(stmt, 3);
    }
    sqlite3_bind_double(stmt, 4, duration);
    sqlite3_bind_int64(stmt, 5, file_size);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = (int)sqlite3_last_insert_rowid(db);
        LOG_INFO(LOG_CAT_ADMIN, "비디오 추가됨: %s (ID: %d)", title, ret);
    } else {
        log_error("비디오 추가 실패: %s", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 비디오 제거 (DB에서만)
 */
int db_remove_video(int video_id) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!g_db_pool) return -1;

    // 관련 데이터 삭제
    const char *delete_watch_history_sql = "DELETE FROM watch_history WHERE video_id = ?";
    const char *delete_video_sql = "DELETE FROM videos WHERE video_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    // 시청 기록 삭제
    if (sqlite3_prepare_v2(db, delete_watch_history_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, video_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    // 비디오 삭제
    if (sqlite3_prepare_v2(db, delete_video_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, video_id);
        if (sqlite3_step(stmt) == SQLITE_DONE) {
            ret = 0;
            LOG_INFO(LOG_CAT_ADMIN, "비디오 DB에서 제거됨: ID %d", video_id);
        }
        sqlite3_finalize(stmt);
    }

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 파일 경로로 비디오 존재 여부 확인
 */
int db_video_exists_by_path(const char *file_path) {
    sqlite3_stmt *stmt;
    int exists = 0;

    if (!file_path || !g_db_pool) return 0;

    char normalized[512];
    normalize_public_path(file_path, normalized, sizeof(normalized), "public/videos");

    const char *sql = "SELECT video_id FROM videos WHERE file_path = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        return 0;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, normalized, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            exists = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return exists;
}

/*
 * 기존 비디오의 파일/썸네일 경로 업데이트
 */
int db_update_video_paths(int video_id, const char *file_path, const char *thumb_path) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!g_db_pool || video_id <= 0) return -1;

    const char *sql = "UPDATE videos SET "
                      "file_path = COALESCE(?, file_path), "
                      "thumbnail_path = COALESCE(?, thumbnail_path) "
                      "WHERE video_id = ?";

    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    if (file_path && file_path[0]) {
        char normalized[512];
        normalize_public_path(file_path, normalized, sizeof(normalized), "public/videos");
        sqlite3_bind_text(stmt, 1, normalized, -1, SQLITE_STATIC);
    } else {
        sqlite3_bind_null(stmt, 1);
    }

    if (thumb_path && thumb_path[0]) {
        char normalized_thumb[512];
        normalize_public_path(thumb_path, normalized_thumb, sizeof(normalized_thumb), "public/thumbnails");
        sqlite3_bind_text(stmt, 2, normalized_thumb, -1, SQLITE_STATIC);
    } else {
        sqlite3_bind_null(stmt, 2);
    }

    sqlite3_bind_int(stmt, 3, video_id);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
    }

    sqlite3_finalize(stmt);
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * Phase 5.6: 비디오 썸네일 경로만 업데이트 (비동기 썸네일 생성용)
 */
int db_update_video_thumbnail(int video_id, const char *thumbnail_path) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!thumbnail_path || !g_db_pool || video_id <= 0) return -1;

    const char *sql = "UPDATE videos SET thumbnail_path = ? WHERE video_id = ?";

    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    // 경로 정규화
    char normalized_thumb[512];
    normalize_public_path(thumbnail_path, normalized_thumb, sizeof(normalized_thumb), "public/thumbnails");

    sqlite3_bind_text(stmt, 1, normalized_thumb, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, video_id);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
        log_debug("썸네일 경로 업데이트: video_id=%d, path=%s", video_id, normalized_thumb);
    } else {
        log_error("썸네일 업데이트 실패: %s", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 관리자용 상세 비디오 목록
 */
int db_get_all_videos_detailed(char *result, size_t max_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!result || !g_db_pool) return -1;

    const char *sql = "SELECT video_id, title, file_path, thumbnail_path, duration, file_size, "
                      "view_count, upload_date FROM videos ORDER BY upload_date DESC";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    /* O(n) 문자열 빌드: pos로 현재 위치 추적 (strcat O(n²) 회피) */
    size_t pos = 0;
    result[pos++] = '[';

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_error("SQL 문 준비 실패: %s", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW && pos < max_size - 800) {
        if (pos > 1) result[pos++] = ',';

        char normalized_file[512];
        char normalized_thumb[512];
        normalize_public_path((const char *)sqlite3_column_text(stmt, 2),
                              normalized_file, sizeof(normalized_file), "public/videos");
        normalize_public_path((const char *)sqlite3_column_text(stmt, 3),
                              normalized_thumb, sizeof(normalized_thumb), "public/thumbnails");

        /* JSON Injection 방지: title 이스케이프 */
        char escaped_title[256];
        json_escape_string((const char *)sqlite3_column_text(stmt, 1), escaped_title, sizeof(escaped_title));

        int written = snprintf(result + pos, max_size - pos,
                 "{\"video_id\":%d,\"title\":\"%s\",\"file_path\":\"%s\","
                 "\"thumbnail_path\":\"%s\",\"duration\":%.2f,\"file_size\":%lld,"
                 "\"view_count\":%d,\"upload_date\":\"%s\"}",
                 sqlite3_column_int(stmt, 0),
                 escaped_title,
                 normalized_file,
                 normalized_thumb[0] ? normalized_thumb : "",
                 sqlite3_column_double(stmt, 4),
                 sqlite3_column_int64(stmt, 5),
                 sqlite3_column_int(stmt, 6),
                 sqlite3_column_text(stmt, 7) ? (const char *)sqlite3_column_text(stmt, 7) : "");
        if (written > 0 && (size_t)written < max_size - pos) {
            pos += (size_t)written;
        } else {
            break;
        }
    }

    result[pos++] = ']';
    result[pos] = '\0';
    ret = 0;

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * ============================================
 * 관리자 기능 - 통계
 * ============================================
 */

/*
 * 시스템 통계 가져오기
 */
int db_get_system_stats(char *result, size_t max_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!result || !g_db_pool) return -1;

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        log_error("DB 연결 획득 실패");
        return -1;
    }

    int total_users = 0, admin_users = 0, total_videos = 0;
    long long total_storage = 0;
    int total_views = 0, active_sessions = 0;

    // 전체 사용자 수
    const char *user_count_sql = "SELECT COUNT(*) FROM users";
    if (sqlite3_prepare_v2(db, user_count_sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            total_users = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    // 관리자 수
    const char *admin_count_sql = "SELECT COUNT(*) FROM users WHERE is_admin = 1";
    if (sqlite3_prepare_v2(db, admin_count_sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            admin_users = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    // 전체 비디오 수
    const char *video_count_sql = "SELECT COUNT(*) FROM videos";
    if (sqlite3_prepare_v2(db, video_count_sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            total_videos = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    // 전체 저장 용량
    const char *storage_sql = "SELECT SUM(file_size) FROM videos";
    if (sqlite3_prepare_v2(db, storage_sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            total_storage = sqlite3_column_int64(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    // 전체 조회수
    const char *views_sql = "SELECT SUM(view_count) FROM videos";
    if (sqlite3_prepare_v2(db, views_sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            total_views = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    // 활성 세션 수 (Unix epoch 정수 비교)
    const char *session_sql = "SELECT COUNT(*) FROM sessions WHERE expires_at > strftime('%s', 'now')";
    if (sqlite3_prepare_v2(db, session_sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            active_sessions = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    // JSON 생성
    snprintf(result, max_size,
             "{\"total_users\":%d,\"admin_users\":%d,\"total_videos\":%d,"
             "\"total_storage\":%lld,\"total_views\":%d,\"active_sessions\":%d,"
             "\"storage_gb\":%.2f}",
             total_users, admin_users, total_videos,
             total_storage, total_views, active_sessions,
             total_storage / (1024.0 * 1024.0 * 1024.0));

    ret = 0;

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * ============================================
 * 영상 폴더 스캔 및 등록
 * ============================================
 */

#ifndef _WIN32
#include <dirent.h>
#endif
#include <sys/stat.h>
#include "thumbnail.h"

/*
 * 비디오 스캔 컨텍스트 (플랫폼 통합)
 */
typedef struct {
    const char *video_dir;
    const char *thumbnail_dir;
    int count;
} video_scan_context_t;

/*
 * 비디오 스캔 콜백 (플랫폼 통합)
 */
static int unified_video_scan_callback(const char *entry_name, void *user_data) {
    video_scan_context_t *ctx = (video_scan_context_t *)user_data;
    if (!ctx || !entry_name) return 0;

    // 파일 확장자 체크
    const char *ext = strrchr(entry_name, '.');
    if (!ext) return 0;

    // 비디오 파일인지 확인 (platform_strcasecmp 사용)
    if (platform_strcasecmp(ext, ".mp4") != 0 &&
        platform_strcasecmp(ext, ".mkv") != 0 &&
        platform_strcasecmp(ext, ".avi") != 0 &&
        platform_strcasecmp(ext, ".mov") != 0 &&
        platform_strcasecmp(ext, ".webm") != 0) {
        return 0;
    }

    // 원본 이름 저장
    char entry_name_copy[256];
    strncpy(entry_name_copy, entry_name, sizeof(entry_name_copy) - 1);
    entry_name_copy[sizeof(entry_name_copy) - 1] = '\0';

    char display_name[256];
    strncpy(display_name, entry_name_copy, sizeof(display_name) - 1);
    display_name[sizeof(display_name) - 1] = '\0';

    // 전체 경로 생성
    char file_path[512];
    if (platform_path_join(ctx->video_dir, entry_name_copy, file_path, sizeof(file_path)) != 0) {
        return 0;
    }

    char original_relative[512];
    snprintf(original_relative, sizeof(original_relative), "public/videos/%s", entry_name_copy);

    // 안전한 파일명 생성 및 필요 시 파일명 변경
    char safe_filename[256];
    build_safe_filename(entry_name_copy, safe_filename, sizeof(safe_filename), "video");
    if (strcmp(safe_filename, entry_name_copy) != 0) {
        ensure_unique_filename(ctx->video_dir, safe_filename, sizeof(safe_filename));
        char new_path[512];
        if (platform_path_join(ctx->video_dir, safe_filename, new_path, sizeof(new_path)) == 0) {
            if (rename(file_path, new_path) == 0) {
                strncpy(file_path, new_path, sizeof(file_path) - 1);
                file_path[sizeof(file_path) - 1] = '\0';
                strncpy(entry_name_copy, safe_filename, sizeof(entry_name_copy) - 1);
                entry_name_copy[sizeof(entry_name_copy) - 1] = '\0';
            }
        }
    }

    // 파일 정보 가져오기
    struct stat file_stat;
    if (stat(file_path, &file_stat) != 0) {
        LOG_ERROR(LOG_CAT_SCAN, "파일 정보 가져오기 실패: %s", file_path);
        return 0;
    }

    double duration = get_video_duration_safe(file_path);

    // HTTP 공개 경로
    char relative_file_path[512];
    snprintf(relative_file_path, sizeof(relative_file_path), "public/videos/%s", entry_name_copy);

    // 제목 및 썸네일 경로 준비
    char title[256];
    strncpy(title, display_name, sizeof(title) - 1);
    title[sizeof(title) - 1] = '\0';
    char *title_dot = strrchr(title, '.');
    if (title_dot) *title_dot = '\0';

    char slug_base[256];
    strncpy(slug_base, entry_name_copy, sizeof(slug_base) - 1);
    slug_base[sizeof(slug_base) - 1] = '\0';
    char *slug_dot = strrchr(slug_base, '.');
    if (slug_dot) *slug_dot = '\0';

    char thumb_relative[512];
    snprintf(thumb_relative, sizeof(thumb_relative), "public/thumbnails/%s.jpg",
             slug_base[0] ? slug_base : "thumbnail");

    // 이미 DB에 있는지 확인
    int existing_new = db_video_exists_by_path(relative_file_path);
    if (existing_new > 0) {
        update_video_metadata_if_needed(existing_new, duration, file_stat.st_size);
        LOG_DEBUG(LOG_CAT_SCAN, "이미 등록됨: %s", entry_name_copy);
        return 0;
    }

    // 기존 경로로 등록된 비디오가 있다면 경로 업데이트
    int existing_old = db_video_exists_by_path(original_relative);
    if (existing_old > 0) {
        if (generate_thumbnail_auto(file_path, ctx->thumbnail_dir) != 0) {
            LOG_WARN(LOG_CAT_SCAN, "썸네일 재생성 실패: %s", file_path);
        }
        db_update_video_paths(existing_old, relative_file_path, thumb_relative);
        update_video_metadata_if_needed(existing_old, duration, file_stat.st_size);
        LOG_INFO(LOG_CAT_SCAN, "파일명 정규화로 경로 업데이트: %s -> %s", original_relative, relative_file_path);
        return 0;
    }

    // 썸네일 생성
    if (generate_thumbnail_auto(file_path, ctx->thumbnail_dir) != 0) {
        LOG_WARN(LOG_CAT_SCAN, "썸네일 생성 실패: %s", file_path);
        thumb_relative[0] = '\0';
    }

    // DB에 등록
    if (db_add_video(title, relative_file_path, thumb_relative, duration, file_stat.st_size) > 0) {
        ctx->count++;
        LOG_INFO(LOG_CAT_SCAN, "새 비디오 등록: %s (%.1fMB, %.1f초)",
               title, file_stat.st_size / (1024.0 * 1024.0), duration);
    }

    return 0;
}

/*
 * 비디오 폴더 스캔 및 DB 동기화 (플랫폼 통합)
 */
int scan_and_register_videos(const char *video_dir, const char *thumbnail_dir) {
    if (!video_dir || !thumbnail_dir || !g_db_pool) return -1;

    video_scan_context_t ctx = {
        .video_dir = video_dir,
        .thumbnail_dir = thumbnail_dir,
        .count = 0
    };

    LOG_INFO(LOG_CAT_SCAN, "비디오 폴더 스캔 시작: %s", video_dir);

    if (platform_list_directory(video_dir, unified_video_scan_callback, &ctx) != 0) {
        LOG_ERROR(LOG_CAT_SCAN, "비디오 디렉토리 열기 실패: %s", video_dir);
        return -1;
    }

    LOG_INFO(LOG_CAT_SCAN, "완료: %d개 새 비디오 등록됨", ctx.count);
    return ctx.count;
}
