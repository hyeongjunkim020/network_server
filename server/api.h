/*
 * API Handler Header
 */

#ifndef API_H
#define API_H

#include <winsock2.h>

// API 핸들러 함수
int handle_api_request(SOCKET client_socket, const char *path, const char *method, const char *body);
int handle_login(SOCKET client_socket, const char *body);
int handle_get_videos(SOCKET client_socket);
int handle_get_video(SOCKET client_socket, int video_id);
int handle_watch_history(SOCKET client_socket, const char *body);
int handle_get_watch_history(SOCKET client_socket, int user_id);
int handle_get_recommendations(SOCKET client_socket, int user_id);
int handle_list_files(SOCKET client_socket);
int handle_upload_video(SOCKET client_socket, const char *body);
int handle_delete_video(SOCKET client_socket, int video_id);
int handle_rename_video(SOCKET client_socket, int video_id, const char *body);

// JSON 파싱 헬퍼
int parse_json_string(const char *json, const char *key, char *value, size_t max_len);

#endif // API_H
