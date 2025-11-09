/*
 * Database Header (SQLite3)
 * MySQL에서 SQLite3로 변환된 데이터베이스 헤더
 */

#ifndef DATABASE_H
#define DATABASE_H

#include <sqlite3.h>

// 데이터베이스 연결
extern sqlite3 *db_connection;

// 데이터베이스 함수
int init_database();
void cleanup_database();

// 사용자 관련
int db_authenticate_user(const char *username, const char *password);
int db_get_user_admin_status(const char *username, const char *password, int *is_admin);
int db_create_user(const char *username, const char *password);

// 비디오 관련
int db_get_video_list(char *result, size_t max_size);
int db_get_video_info(int video_id, char *result, size_t max_size);
int db_delete_video(int video_id, char *file_path, size_t path_size, char *thumb_path, size_t thumb_size);
int db_rename_video(int video_id, const char *new_title);

// 시청 이력 관련
int db_save_watch_history(int user_id, int video_id, int position);
int db_get_watch_position(int user_id, int video_id);
int db_get_user_watch_history(int user_id, char *result, size_t max_size);

// 추천 관련
int db_get_recommendations(int user_id, char *result, size_t max_size);

// 세션 관련
typedef struct session_s session_t;  // Forward declaration
int db_save_session(const session_t *session);
int db_load_session(const char *session_id, session_t *session);
int db_delete_session(const char *session_id);
int db_cleanup_expired_sessions(void);

// 사용자 보안 관련
int db_update_user_password_hash(int user_id, const char *password_hash);
int db_get_user_by_id(int user_id, char *username, size_t username_size, char *password_hash, size_t hash_size, int *is_admin);
int db_get_user_by_username(const char *username, int *user_id, char *password_hash, size_t hash_size, int *is_admin);

#endif // DATABASE_H
