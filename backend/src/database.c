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
#include "db_pool.h"
#include "auth.h"

// 전역 데이터베이스 연결 풀
static db_pool_t *g_db_pool = NULL;

// 기존 호환성을 위한 레거시 변수 (사용하지 않음)
sqlite3 *db_connection = NULL;
platform_mutex_t db_mutex;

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
    printf("DB 연결 풀 초기화 중: %s\n", g_config.db_path);
    g_db_pool = db_pool_create(g_config.db_path, &pool_config);

    if (g_db_pool == NULL) {
        fprintf(stderr, "[Error] DB 풀 생성 실패\n");
        return -1;
    }

    // 헬스 체크
    if (db_pool_health_check(g_db_pool) != 0) {
        fprintf(stderr, "[Error] DB 풀 헬스 체크 실패\n");
        db_pool_destroy(g_db_pool);
        g_db_pool = NULL;
        return -1;
    }

    // 레거시 뮤텍스 초기화 (호환성)
    platform_mutex_init(&db_mutex);

    printf("DB 연결 풀이 성공적으로 초기화되었습니다 (풀 크기: %d)\n", pool_config.pool_size);
    return 0;
}

/*
 * 데이터베이스 연결 정리
 */
void cleanup_database(void) {
    if (g_db_pool != NULL) {
        db_pool_destroy(g_db_pool);
        g_db_pool = NULL;
        printf("DB 연결 풀이 정리되었습니다\n");
    }

    // 레거시 정리 (호환성)
    if (db_connection) {
        sqlite3_close(db_connection);
        db_connection = NULL;
    }

    platform_mutex_destroy(&db_mutex);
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "[Error] 준비된 문 생성 실패: %s\n", sqlite3_errmsg(db));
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
        fprintf(stderr, "[Error] 세션 저장 실패: %s\n", sqlite3_errmsg(db));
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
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

    const char *sql = "DELETE FROM sessions WHERE expires_at < datetime('now')";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_exec(db, sql, NULL, NULL, &err_msg) == SQLITE_OK) {
        ret = 0;
    } else {
        fprintf(stderr, "Failed to cleanup sessions: %s\n", err_msg);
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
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

    const char *sql = "SELECT video_id, title, description, duration, view_count, upload_date "
                      "FROM videos ORDER BY upload_date DESC";

    // DB 풀에서 연결 획득
    sqlite3 *conn = db_pool_acquire(g_db_pool);
    if (!conn) {
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    strcpy(result, "[");
    int first = 1;

    if (sqlite3_prepare_v2(conn, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL 문 준비 실패: %s\n", sqlite3_errmsg(conn));
        db_pool_release(g_db_pool, conn);  // 연결 반환
        return -1;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW && strlen(result) < max_size - 500) {
        if (!first) strcat(result, ",");
        first = 0;

        char video_json[512];
        snprintf(video_json, sizeof(video_json),
                 "{\"video_id\":%d,\"title\":\"%s\",\"description\":\"%s\","
                 "\"duration\":%d,\"view_count\":%d,\"upload_date\":\"%s\"}",
                 sqlite3_column_int(stmt, 0),
                 sqlite3_column_text(stmt, 1),
                 sqlite3_column_text(stmt, 2) ? (const char *)sqlite3_column_text(stmt, 2) : "",
                 sqlite3_column_int(stmt, 3),
                 sqlite3_column_int(stmt, 4),
                 sqlite3_column_text(stmt, 5));
        strcat(result, video_json);
    }

    strcat(result, "]");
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

    const char *sql = "SELECT video_id, title, description, file_path, duration, view_count, upload_date "
                      "FROM videos WHERE video_id = ?";

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, video_id);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        snprintf(result, max_size,
                 "{\"video_id\":%d,\"title\":\"%s\",\"description\":\"%s\","
                 "\"file_path\":\"%s\",\"duration\":%d,\"view_count\":%d,\"upload_date\":\"%s\"}",
                 sqlite3_column_int(stmt, 0),
                 sqlite3_column_text(stmt, 1),
                 sqlite3_column_text(stmt, 2) ? (const char *)sqlite3_column_text(stmt, 2) : "",
                 sqlite3_column_text(stmt, 3),
                 sqlite3_column_int(stmt, 4),
                 sqlite3_column_int(stmt, 5),
                 sqlite3_column_text(stmt, 6));
        ret = 0;
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}

/*
 * 비디오 삭제
 */
int db_delete_video(int video_id, char *file_path, size_t path_size, char *thumb_path, size_t thumb_size) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!g_db_pool) return -1;

    // DB 풀에서 연결 획득
    sqlite3 *db = db_pool_acquire(g_db_pool);
    if (!db) {
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    // 먼저 파일 경로 가져오기
    const char *select_sql = "SELECT file_path, thumbnail_path FROM videos WHERE video_id = ?";

    if (sqlite3_prepare_v2(db, select_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, video_id);

        if (sqlite3_step(stmt) == SQLITE_ROW) {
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

    // 데이터베이스에서 삭제
    const char *delete_sql = "DELETE FROM videos WHERE video_id = ?";
    if (sqlite3_prepare_v2(db, delete_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, video_id);
        if (sqlite3_step(stmt) == SQLITE_DONE) {
            ret = 0;
        }
        sqlite3_finalize(stmt);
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    strcpy(result, "[");
    int first = 1;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "[Error] SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, user_id);

    while (sqlite3_step(stmt) == SQLITE_ROW && strlen(result) < max_size - 300) {
        if (!first) strcat(result, ",");
        first = 0;

        char history_json[256];
        snprintf(history_json, sizeof(history_json),
                 "{\"video_id\":%d,\"title\":\"%s\",\"position\":%d,\"last_watched\":\"%s\"}",
                 sqlite3_column_int(stmt, 0),
                 sqlite3_column_text(stmt, 1),
                 sqlite3_column_int(stmt, 2),
                 sqlite3_column_text(stmt, 3));
        strcat(result, history_json);
    }

    strcat(result, "]");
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    strcpy(result, "[");
    int first = 1;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "[Error] SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW && strlen(result) < max_size - 300) {
        if (!first) strcat(result, ",");
        first = 0;

        char rec_json[256];
        snprintf(rec_json, sizeof(rec_json),
                 "{\"video_id\":%d,\"title\":\"%s\",\"description\":\"%s\",\"view_count\":%d}",
                 sqlite3_column_int(stmt, 0),
                 sqlite3_column_text(stmt, 1),
                 sqlite3_column_text(stmt, 2) ? (const char *)sqlite3_column_text(stmt, 2) : "",
                 sqlite3_column_int(stmt, 3));
        strcat(result, rec_json);
    }

    strcat(result, "]");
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
        fprintf(stderr, "[Error] DB 연결 획득 실패\n");
        return -1;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "[Error] SQL 문 준비 실패: %s\n", sqlite3_errmsg(db));
        db_pool_release(g_db_pool, db);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, password, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
        printf("사용자 생성됨: %s\n", username);
    } else {
        fprintf(stderr, "[Error] 사용자 생성 실패: %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);

    // 연결 반환
    db_pool_release(g_db_pool, db);
    return ret;
}
