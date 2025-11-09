/*
 * Database Header (MySQL)
 */

#ifndef DATABASE_H
#define DATABASE_H

#include <mysql.h>

// 데이터베이스 연결
extern MYSQL *db_connection;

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

#endif // DATABASE_H
