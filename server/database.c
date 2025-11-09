/*
 * Database Implementation (MySQL)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mysql.h>
#include "database.h"
#include "config.h"

MYSQL *db_connection = NULL;

/*
 * 데이터베이스 초기화
 */
int init_database() {
    db_connection = mysql_init(NULL);

    if (db_connection == NULL) {
        fprintf(stderr, "mysql_init() failed\n");
        return -1;
    }

    // 환경 변수에서 MySQL 설정 읽기 (Docker 지원)
    const char *db_host = getenv("MYSQL_HOST");
    const char *db_user = getenv("MYSQL_USER");
    const char *db_pass = getenv("MYSQL_PASSWORD");
    const char *db_name = getenv("MYSQL_DATABASE");

    // 환경 변수가 없으면 기본값 사용
    if (db_host == NULL) db_host = DB_HOST;
    if (db_user == NULL) db_user = DB_USER;
    if (db_pass == NULL) db_pass = DB_PASS;
    if (db_name == NULL) db_name = DB_NAME;

    printf("Connecting to MySQL at %s...\n", db_host);

    // MySQL 연결
    if (mysql_real_connect(db_connection, db_host, db_user, db_pass,
                          db_name, 0, NULL, 0) == NULL) {
        fprintf(stderr, "mysql_real_connect() failed: %s\n",
                mysql_error(db_connection));
        mysql_close(db_connection);
        return -1;
    }

    printf("Connected to MySQL database\n");

    // UTF-8 설정
    mysql_set_character_set(db_connection, "utf8mb4");

    return 0;
}

/*
 * 데이터베이스 정리
 */
void cleanup_database() {
    if (db_connection != NULL) {
        mysql_close(db_connection);
        db_connection = NULL;
        printf("Database connection closed\n");
    }
}

/*
 * 사용자 인증
 */
int db_authenticate_user(const char *username, const char *password) {
    char query[512];
    MYSQL_RES *result;
    MYSQL_ROW row;
    int user_id = -1;

    // SQL Injection 방지를 위한 escape
    char escaped_username[128];
    char escaped_password[128];

    mysql_real_escape_string(db_connection, escaped_username,
                            username, strlen(username));
    mysql_real_escape_string(db_connection, escaped_password,
                            password, strlen(password));

    snprintf(query, sizeof(query),
             "SELECT user_id FROM users WHERE username='%s' AND password='%s'",
             escaped_username, escaped_password);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "SELECT failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    result = mysql_store_result(db_connection);

    if (result != NULL) {
        if ((row = mysql_fetch_row(result)) != NULL) {
            user_id = atoi(row[0]);
        }
        mysql_free_result(result);
    }

    return user_id;
}

/*
 * 사용자 인증 (is_admin 포함)
 */
int db_get_user_admin_status(const char *username, const char *password, int *is_admin) {
    char query[512];
    MYSQL_RES *result;
    MYSQL_ROW row;
    int user_id = -1;

    // SQL Injection 방지를 위한 escape
    char escaped_username[128];
    char escaped_password[128];

    mysql_real_escape_string(db_connection, escaped_username,
                            username, strlen(username));
    mysql_real_escape_string(db_connection, escaped_password,
                            password, strlen(password));

    snprintf(query, sizeof(query),
             "SELECT user_id, is_admin FROM users WHERE username='%s' AND password='%s'",
             escaped_username, escaped_password);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "SELECT failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    result = mysql_store_result(db_connection);

    if (result != NULL) {
        if ((row = mysql_fetch_row(result)) != NULL) {
            user_id = atoi(row[0]);
            *is_admin = (row[1] != NULL) ? atoi(row[1]) : 0;
        }
        mysql_free_result(result);
    }

    return user_id;
}

/*
 * 사용자 생성
 */
int db_create_user(const char *username, const char *password) {
    char query[512];
    char escaped_username[128];
    char escaped_password[128];

    mysql_real_escape_string(db_connection, escaped_username,
                            username, strlen(username));
    mysql_real_escape_string(db_connection, escaped_password,
                            password, strlen(password));

    snprintf(query, sizeof(query),
             "INSERT INTO users (username, password) VALUES ('%s', '%s')",
             escaped_username, escaped_password);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "INSERT failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    return mysql_insert_id(db_connection);
}

/*
 * 비디오 목록 조회
 */
int db_get_video_list(char *result, size_t max_size) {
    MYSQL_RES *query_result;
    MYSQL_ROW row;
    int offset = 0;

    if (mysql_query(db_connection,
        "SELECT video_id, title, description, thumbnail_path, file_path, duration FROM videos")) {
        fprintf(stderr, "SELECT failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    query_result = mysql_store_result(db_connection);

    if (query_result == NULL) {
        return -1;
    }

    // JSON 배열 시작
    offset += snprintf(result + offset, max_size - offset, "[");

    int first = 1;
    while ((row = mysql_fetch_row(query_result)) != NULL) {
        if (!first) {
            offset += snprintf(result + offset, max_size - offset, ",");
        }
        first = 0;

        offset += snprintf(result + offset, max_size - offset,
                          "{\"id\":%s,\"title\":\"%s\",\"description\":\"%s\",\"thumbnail_path\":\"%s\",\"file_path\":\"%s\",\"duration\":%s}",
                          row[0], row[1], row[2] ? row[2] : "", row[3] ? row[3] : "", row[4], row[5]);
    }

    offset += snprintf(result + offset, max_size - offset, "]");

    mysql_free_result(query_result);
    return 0;
}

/*
 * 비디오 정보 조회
 */
int db_get_video_info(int video_id, char *result, size_t max_size) {
    char query[512];
    MYSQL_RES *query_result;
    MYSQL_ROW row;

    snprintf(query, sizeof(query),
             "SELECT video_id, title, description, file_path, duration FROM videos WHERE video_id=%d",
             video_id);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "SELECT failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    query_result = mysql_store_result(db_connection);

    if (query_result == NULL) {
        return -1;
    }

    if ((row = mysql_fetch_row(query_result)) != NULL) {
        snprintf(result, max_size,
                "{\"id\":%s,\"title\":\"%s\",\"description\":\"%s\",\"file_path\":\"%s\",\"duration\":%s}",
                row[0], row[1], row[2] ? row[2] : "", row[3], row[4]);
        mysql_free_result(query_result);
        return 0;
    }

    mysql_free_result(query_result);
    return -1;
}

/*
 * 시청 이력 저장
 */
int db_save_watch_history(int user_id, int video_id, int position) {
    char query[512];

    snprintf(query, sizeof(query),
             "INSERT INTO watch_history (user_id, video_id, position, watch_date) "
             "VALUES (%d, %d, %d, NOW()) "
             "ON DUPLICATE KEY UPDATE position=%d, watch_date=NOW()",
             user_id, video_id, position, position);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "INSERT failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    return 0;
}

/*
 * 시청 위치 조회
 */
int db_get_watch_position(int user_id, int video_id) {
    char query[512];
    MYSQL_RES *result;
    MYSQL_ROW row;
    int position = 0;

    snprintf(query, sizeof(query),
             "SELECT position FROM watch_history "
             "WHERE user_id=%d AND video_id=%d",
             user_id, video_id);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "SELECT failed: %s\n", mysql_error(db_connection));
        return 0;
    }

    result = mysql_store_result(db_connection);

    if (result != NULL) {
        if ((row = mysql_fetch_row(result)) != NULL) {
            position = atoi(row[0]);
        }
        mysql_free_result(result);
    }

    return position;
}

/*
 * 사용자의 전체 시청 이력 조회 (JSON 배열로 반환)
 */
int db_get_user_watch_history(int user_id, char *result, size_t max_size) {
    char query[512];
    MYSQL_RES *query_result;
    MYSQL_ROW row;
    int offset = 0;

    snprintf(query, sizeof(query),
             "SELECT video_id, position, watch_date FROM watch_history "
             "WHERE user_id=%d ORDER BY watch_date DESC",
             user_id);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "SELECT failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    query_result = mysql_store_result(db_connection);

    if (query_result == NULL) {
        return -1;
    }

    // JSON 배열 시작
    offset += snprintf(result + offset, max_size - offset, "[");

    int first = 1;
    while ((row = mysql_fetch_row(query_result)) != NULL) {
        if (!first) {
            offset += snprintf(result + offset, max_size - offset, ",");
        }
        first = 0;

        offset += snprintf(result + offset, max_size - offset,
                          "{\"video_id\":%s,\"watch_position\":%s,\"watch_date\":\"%s\"}",
                          row[0], row[1], row[2] ? row[2] : "");
    }

    offset += snprintf(result + offset, max_size - offset, "]");

    mysql_free_result(query_result);
    return 0;
}

/*
 * 사용자 맞춤 추천 가져오기
 * 사용자가 아직 시청하지 않은 비디오를 추천
 */
int db_get_recommendations(int user_id, char *result, size_t max_size) {
    char query[512];
    MYSQL_RES *query_result;
    MYSQL_ROW row;
    int offset = 0;

    // 사용자가 시청하지 않은 비디오를 추천 (최대 5개)
    snprintf(query, sizeof(query),
             "SELECT v.video_id, v.title, v.description, v.thumbnail_path, v.duration "
             "FROM videos v "
             "WHERE v.video_id NOT IN ("
             "  SELECT DISTINCT video_id FROM watch_history WHERE user_id=%d"
             ") "
             "ORDER BY v.video_id DESC LIMIT 5",
             user_id);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "MySQL query error: %s\n", mysql_error(db_connection));
        return -1;
    }

    query_result = mysql_store_result(db_connection);
    if (query_result == NULL) {
        fprintf(stderr, "MySQL store result error: %s\n", mysql_error(db_connection));
        return -1;
    }

    // JSON 배열 시작
    offset += snprintf(result + offset, max_size - offset, "[");

    int first = 1;
    while ((row = mysql_fetch_row(query_result)) != NULL) {
        if (!first) {
            offset += snprintf(result + offset, max_size - offset, ",");
        }
        first = 0;

        // JSON 이스케이프 처리
        char escaped_title[512], escaped_desc[2048];
        mysql_real_escape_string(db_connection, escaped_title, row[1], strlen(row[1]));
        if (row[2]) {
            mysql_real_escape_string(db_connection, escaped_desc, row[2], strlen(row[2]));
        } else {
            escaped_desc[0] = '\0';
        }

        offset += snprintf(result + offset, max_size - offset,
                          "{\"id\":%s,\"title\":\"%s\",\"description\":\"%s\","
                          "\"thumbnail_path\":\"%s\",\"duration\":%s}",
                          row[0], escaped_title, escaped_desc,
                          row[3] ? row[3] : "", row[4]);
    }

    offset += snprintf(result + offset, max_size - offset, "]");

    mysql_free_result(query_result);
    return 0;
}

/*
 * 비디오 삭제 (파일 경로도 반환)
 */
int db_delete_video(int video_id, char *file_path, size_t path_size, char *thumb_path, size_t thumb_size) {
    char query[512];
    MYSQL_RES *query_result;
    MYSQL_ROW row;

    if (db_connection == NULL) {
        fprintf(stderr, "Database not connected\n");
        return -1;
    }

    // First, get the file paths before deleting
    snprintf(query, sizeof(query),
             "SELECT file_path, thumbnail_path FROM videos WHERE video_id = %d",
             video_id);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "SELECT query failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    query_result = mysql_store_result(db_connection);
    if (query_result == NULL) {
        fprintf(stderr, "mysql_store_result() failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    row = mysql_fetch_row(query_result);
    if (row == NULL) {
        mysql_free_result(query_result);
        fprintf(stderr, "Video not found: %d\n", video_id);
        return -1;
    }

    // Copy file paths
    if (row[0]) {
        snprintf(file_path, path_size, "../%s", row[0]);
    } else {
        file_path[0] = '\0';
    }

    if (row[1]) {
        snprintf(thumb_path, thumb_size, "../%s", row[1]);
    } else {
        thumb_path[0] = '\0';
    }

    mysql_free_result(query_result);

    // Delete from database
    snprintf(query, sizeof(query),
             "DELETE FROM videos WHERE video_id = %d",
             video_id);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "DELETE query failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    printf("Video deleted from database: ID=%d\n", video_id);
    return 0;
}

/*
 * 비디오 제목 변경
 */
int db_rename_video(int video_id, const char *new_title) {
    char query[1024];
    char escaped_title[512];

    if (db_connection == NULL) {
        fprintf(stderr, "Database not connected\n");
        return -1;
    }

    // Escape the new title to prevent SQL injection
    mysql_real_escape_string(db_connection, escaped_title, new_title, strlen(new_title));

    // Update the video title
    snprintf(query, sizeof(query),
             "UPDATE videos SET title = '%s' WHERE video_id = %d",
             escaped_title, video_id);

    if (mysql_query(db_connection, query)) {
        fprintf(stderr, "UPDATE query failed: %s\n", mysql_error(db_connection));
        return -1;
    }

    // Check if any row was affected
    if (mysql_affected_rows(db_connection) == 0) {
        fprintf(stderr, "Video not found: %d\n", video_id);
        return -1;
    }

    printf("Video title updated: ID=%d, New Title=%s\n", video_id, new_title);
    return 0;
}
