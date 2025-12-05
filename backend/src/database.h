/*
 * 데이터베이스 헤더 (SQLite3)
 * MySQL에서 SQLite3로 변환된 데이터베이스 헤더
 */

#ifndef DATABASE_H
#define DATABASE_H

#include <sqlite3.h>
#include "db_pool.h"

// 데이터베이스 함수
int init_database();
void cleanup_database();

// DB 풀 접근 함수 (api.c 등에서 사용)
db_pool_t* db_get_pool(void);

// JSON 이스케이프 함수 (JSON Injection 방지)
void json_escape_string(const char *src, char *dest, size_t dest_size);

// 사용자 관련
int db_authenticate_user(const char *username, const char *password);
int db_get_user_admin_status(const char *username, const char *password, int *is_admin);
int db_create_user(const char *username, const char *password);

// 비디오 관련
int db_get_video_list(char *result, size_t max_size);
int db_get_video_info(int video_id, char *result, size_t max_size);
int db_get_video_file_path(int video_id, char *path, size_t path_size);  // QUIC 호환 스트리밍용
int db_delete_video(int video_id, char *file_path, size_t path_size, char *thumb_path, size_t thumb_size);
int db_rename_video(int video_id, const char *new_title);

// 시청 이력 관련
int db_save_watch_history(int user_id, int video_id, double position);
int db_get_watch_position(int user_id, int video_id);
int db_get_user_watch_history(int user_id, char *result, size_t max_size);

// 추천 관련
int db_get_recommendations(int user_id, char *result, size_t max_size);

// 세션 관련
typedef struct session_s session_t;  // 전방 선언
int db_save_session(const session_t *session);
int db_load_session(const char *session_id, session_t *session);
int db_delete_session(const char *session_id);
int db_cleanup_expired_sessions(void);

// 사용자 보안 관련
int db_update_user_password_hash(int user_id, const char *password_hash);
int db_get_user_by_id(int user_id, char *username, size_t username_size, char *password_hash, size_t hash_size, int *is_admin);
int db_get_user_by_username(const char *username, int *user_id, char *password_hash, size_t hash_size, int *is_admin);

// 관리자 - 사용자 관리 함수
int db_get_all_users(char *result, size_t max_size);
int db_add_user(const char *username, const char *password, const char *email, int is_admin);
int db_delete_user(int user_id);
int db_update_user_admin_status(int user_id, int is_admin);
int db_update_user_password(int user_id, const char *new_password);
int db_count_admin_users();
int db_get_user_email(int user_id, char *email, size_t email_size);

// 관리자 - 영상 관리 함수
int db_add_video(const char *title, const char *file_path, const char *thumbnail_path, double duration, size_t file_size);
int db_remove_video(int video_id); // DB에서만 제거
int db_video_exists_by_path(const char *file_path); // 중복 확인
int db_update_video_paths(int video_id, const char *file_path, const char *thumbnail_path);
int db_update_video_thumbnail(int video_id, const char *thumbnail_path); // Phase 5.6: 썸네일 경로 업데이트
int db_get_all_videos_detailed(char *result, size_t max_size); // 관리자용 상세 목록
int scan_and_register_videos(const char *video_dir, const char *thumbnail_dir); // 폴더 스캔 및 등록

// 관리자 - 통계 함수
int db_get_system_stats(char *result, size_t max_size);

#endif // DATABASE_H
