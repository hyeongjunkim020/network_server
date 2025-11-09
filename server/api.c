/*
 * API Handler Implementation
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "api.h"
#include "server.h"
#include "database.h"
#include "thumbnail.h"

/*
 * 간단한 JSON 파싱 (특정 키의 값 추출)
 */
int parse_json_string(const char *json, const char *key, char *value, size_t max_len) {
    char search[128];
    snprintf(search, sizeof(search), "\"%s\"", key);

    const char *key_pos = strstr(json, search);
    if (key_pos == NULL) return -1;

    const char *colon = strchr(key_pos, ':');
    if (colon == NULL) return -1;

    const char *value_start = colon + 1;
    while (*value_start == ' ' || *value_start == '\t') value_start++;

    if (*value_start == '"') {
        value_start++;
        const char *value_end = strchr(value_start, '"');
        if (value_end == NULL) return -1;

        size_t len = value_end - value_start;
        if (len >= max_len) len = max_len - 1;

        strncpy(value, value_start, len);
        value[len] = '\0';
        return 0;
    }

    return -1;
}

/*
 * API 요청 라우팅
 */
int handle_api_request(SOCKET client_socket, const char *path, const char *method, const char *body) {
    if (strcmp(path, "/api/login") == 0 && strcmp(method, "POST") == 0) {
        return handle_login(client_socket, body);
    }
    else if (strcmp(path, "/api/videos") == 0 && strcmp(method, "GET") == 0) {
        return handle_get_videos(client_socket);
    }
    else if (strncmp(path, "/api/video/", 11) == 0 && strcmp(method, "GET") == 0) {
        int video_id = atoi(path + 11);
        return handle_get_video(client_socket, video_id);
    }
    else if (strcmp(path, "/api/watch-history") == 0 && strcmp(method, "POST") == 0) {
        return handle_watch_history(client_socket, body);
    }
    else if (strncmp(path, "/api/watch-history/", 19) == 0 && strcmp(method, "GET") == 0) {
        int user_id = atoi(path + 19);
        return handle_get_watch_history(client_socket, user_id);
    }
    else if (strncmp(path, "/api/recommendations/", 21) == 0 && strcmp(method, "GET") == 0) {
        int user_id = atoi(path + 21);
        return handle_get_recommendations(client_socket, user_id);
    }
    else if (strcmp(path, "/api/files") == 0 && strcmp(method, "GET") == 0) {
        return handle_list_files(client_socket);
    }
    else if (strcmp(path, "/api/upload") == 0 && strcmp(method, "POST") == 0) {
        return handle_upload_video(client_socket, body);
    }
    else if (strncmp(path, "/api/video/", 11) == 0 && strcmp(method, "DELETE") == 0) {
        int video_id = atoi(path + 11);
        return handle_delete_video(client_socket, video_id);
    }
    else if (strncmp(path, "/api/video/", 11) == 0 && strcmp(method, "PUT") == 0) {
        // Check if it's a rename request
        const char *rename_path = strstr(path, "/rename");
        if (rename_path != NULL) {
            int video_id = atoi(path + 11);
            return handle_rename_video(client_socket, video_id, body);
        }
    }

    send_http_response(client_socket, 404, "application/json",
                     "{\"success\":false,\"message\":\"API not found\"}", 47);
    return -1;
}

/*
 * 로그인 처리
 */
int handle_login(SOCKET client_socket, const char *body) {
    char username[64], password[64];

    if (parse_json_string(body, "username", username, sizeof(username)) != 0 ||
        parse_json_string(body, "password", password, sizeof(password)) != 0) {
        send_http_response(client_socket, 400, "application/json",
                         "{\"success\":false,\"message\":\"Invalid request\"}", 47);
        return -1;
    }

    int is_admin = 0;
    int user_id = db_get_user_admin_status(username, password, &is_admin);

    if (user_id > 0) {
        char response[256];
        snprintf(response, sizeof(response),
                "{\"success\":true,\"userId\":%d,\"isAdmin\":%s,\"sessionId\":\"session_%d_%ld\"}",
                user_id, is_admin ? "true" : "false", user_id, (long)time(NULL));

        send_http_response(client_socket, 200, "application/json",
                         response, strlen(response));

        printf("Login successful: %s (user_id=%d, is_admin=%d)\n", username, user_id, is_admin);
        return 0;
    } else {
        send_http_response(client_socket, 401, "application/json",
                         "{\"success\":false,\"message\":\"Invalid credentials\"}", 55);
        printf("Login failed: %s\n", username);
        return -1;
    }
}

/*
 * 비디오 목록 조회
 */
int handle_get_videos(SOCKET client_socket) {
    char result[4096];

    if (db_get_video_list(result, sizeof(result)) == 0) {
        char response[5120];
        snprintf(response, sizeof(response),
                "{\"success\":true,\"videos\":%s}", result);

        send_http_response(client_socket, 200, "application/json",
                         response, strlen(response));
        return 0;
    } else {
        send_http_response(client_socket, 500, "application/json",
                         "{\"success\":false,\"message\":\"Database error\"}", 50);
        return -1;
    }
}

/*
 * 특정 비디오 정보 조회
 */
int handle_get_video(SOCKET client_socket, int video_id) {
    char video_info[512];

    if (db_get_video_info(video_id, video_info, sizeof(video_info)) == 0) {
        char response[1024];
        snprintf(response, sizeof(response),
                "{\"success\":true,\"video\":%s,\"watchPosition\":0}", video_info);

        send_http_response(client_socket, 200, "application/json",
                         response, strlen(response));
        return 0;
    } else {
        send_http_response(client_socket, 404, "application/json",
                         "{\"success\":false,\"message\":\"Video not found\"}", 51);
        return -1;
    }
}

/*
 * 시청 이력 저장
 */
int handle_watch_history(SOCKET client_socket, const char *body) {
    char user_id_str[32], video_id_str[32], position_str[32];

    if (parse_json_string(body, "userId", user_id_str, sizeof(user_id_str)) != 0 ||
        parse_json_string(body, "videoId", video_id_str, sizeof(video_id_str)) != 0 ||
        parse_json_string(body, "position", position_str, sizeof(position_str)) != 0) {
        send_http_response(client_socket, 400, "application/json",
                         "{\"success\":false}", 18);
        return -1;
    }

    int user_id = atoi(user_id_str);
    int video_id = atoi(video_id_str);
    int position = atoi(position_str);

    if (db_save_watch_history(user_id, video_id, position) == 0) {
        send_http_response(client_socket, 200, "application/json",
                         "{\"success\":true}", 17);
        printf("Watch history saved: user=%d, video=%d, pos=%d\n", user_id, video_id, position);
        return 0;
    } else {
        send_http_response(client_socket, 500, "application/json",
                         "{\"success\":false}", 18);
        return -1;
    }
}

/*
 * 사용자 시청 이력 조회
 */
int handle_get_watch_history(SOCKET client_socket, int user_id) {
    char result[4096];

    if (db_get_user_watch_history(user_id, result, sizeof(result)) == 0) {
        char response[5120];
        snprintf(response, sizeof(response),
                "{\"success\":true,\"history\":%s}", result);

        send_http_response(client_socket, 200, "application/json",
                         response, strlen(response));
        return 0;
    } else {
        send_http_response(client_socket, 500, "application/json",
                         "{\"success\":false,\"message\":\"Database error\"}", 50);
        return -1;
    }
}

/*
 * 사용자 맞춤 추천 조회
 * 시청 이력이 없는 비디오를 추천
 */
int handle_get_recommendations(SOCKET client_socket, int user_id) {
    char result[8192];

    if (db_get_recommendations(user_id, result, sizeof(result)) == 0) {
        char response[9216];
        snprintf(response, sizeof(response),
                "{\"success\":true,\"recommendations\":%s}", result);

        send_http_response(client_socket, 200, "application/json",
                         response, strlen(response));
        return 0;
    } else {
        send_http_response(client_socket, 500, "application/json",
                         "{\"success\":false,\"message\":\"Database error\"}", 50);
        return -1;
    }
}

/*
 * Video Upload Handler with Automatic Thumbnail Generation
 * JSON body: {"title":"Video Title","description":"Description","filePath":"path/to/video.mp4","duration":600}
 */
int handle_upload_video(SOCKET client_socket, const char *body) {
    char title[256], description[1024], file_path[512];
    char duration_str[32];

    // Parse JSON fields
    if (parse_json_string(body, "title", title, sizeof(title)) != 0 ||
        parse_json_string(body, "filePath", file_path, sizeof(file_path)) != 0 ||
        parse_json_string(body, "duration", duration_str, sizeof(duration_str)) != 0) {
        send_http_response(client_socket, 400, "application/json",
                         "{\"success\":false,\"message\":\"Missing required fields\"}", 57);
        return -1;
    }

    // Description is optional
    if (parse_json_string(body, "description", description, sizeof(description)) != 0) {
        description[0] = '\0';
    }

    int duration = atoi(duration_str);
    (void)duration; // Duration parsed for future use

    // Generate thumbnail path from video path
    char thumbnail_path[512];
    char *last_dot = strrchr(file_path, '.');
    char *last_slash = strrchr(file_path, '/');
    if (last_slash == NULL) last_slash = strrchr(file_path, '\\');

    // Create thumbnail path in thumbnails directory
    if (last_dot && last_slash) {
        int name_len = last_dot - last_slash - 1;
        snprintf(thumbnail_path, sizeof(thumbnail_path),
                "../public/thumbnails/%.*s.jpg", name_len, last_slash + 1);
    } else {
        snprintf(thumbnail_path, sizeof(thumbnail_path),
                "../public/thumbnails/video_%ld.jpg", (long)time(NULL));
    }

    // Generate thumbnail from video
    printf("Generating thumbnail: %s -> %s\n", file_path, thumbnail_path);
    if (generate_thumbnail(file_path, thumbnail_path) != 0) {
        fprintf(stderr, "Warning: Thumbnail generation failed, continuing without thumbnail\n");
        thumbnail_path[0] = '\0';  // Clear thumbnail path if generation failed
    }

    // TODO: Save to database with thumbnail_path
    // For now, just return success response with thumbnail info
    char response[512];
    snprintf(response, sizeof(response),
             "{\"success\":true,\"message\":\"Video uploaded\",\"thumbnailPath\":\"%s\"}",
             thumbnail_path[0] ? thumbnail_path : "none");

    send_http_response(client_socket, 200, "application/json", response, strlen(response));
    printf("Video uploaded: %s (thumbnail: %s)\n", title, thumbnail_path);
    return 0;
}

/*
 * 파일 리스팅 핸들러 (public 디렉토리)
 */
int handle_list_files(SOCKET client_socket) {
    WIN32_FIND_DATA find_data;
    HANDLE hFind;
    char search_path[512];
    char result[16384];
    int offset = 0;

    // public/videos 디렉토리의 동영상 파일 검색
    snprintf(search_path, sizeof(search_path), "../public/videos/*");

    offset += snprintf(result + offset, sizeof(result) - offset, "{\"success\":true,\"files\":[");

    hFind = FindFirstFile(search_path, &find_data);
    if (hFind != INVALID_HANDLE_VALUE) {
        int first = 1;
        do {
            // . 과 .. 디렉토리는 건너뛰기
            if (strcmp(find_data.cFileName, ".") == 0 || strcmp(find_data.cFileName, "..") == 0) {
                continue;
            }

            if (!first) {
                offset += snprintf(result + offset, sizeof(result) - offset, ",");
            }
            first = 0;

            const char *type = (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? "directory" : "file";
            long long file_size = ((long long)find_data.nFileSizeHigh << 32) | find_data.nFileSizeLow;

            offset += snprintf(result + offset, sizeof(result) - offset,
                "{\"name\":\"%s\",\"type\":\"%s\",\"size\":%lld}",
                find_data.cFileName, type, file_size);

        } while (FindNextFile(hFind, &find_data) != 0 && offset < sizeof(result) - 256);

        FindClose(hFind);
    }

    offset += snprintf(result + offset, sizeof(result) - offset, "],\"path\":\"public/videos\"}");

    send_http_response(client_socket, 200, "application/json", result, strlen(result));
    printf("File listing sent from public/videos\n");
    return 0;
}

/*
 * 비디오 삭제 처리 (Admin only)
 */
int handle_delete_video(SOCKET client_socket, int video_id) {
    char file_path[512];
    char thumb_path[512];
    char response[256];

    printf("Delete video request: ID=%d\n", video_id);

    // Delete from database and get file paths
    if (db_delete_video(video_id, file_path, sizeof(file_path), thumb_path, sizeof(thumb_path)) != 0) {
        snprintf(response, sizeof(response),
                 "{\"success\":false,\"message\":\"Video not found or delete failed\"}");
        send_http_response(client_socket, 404, "application/json", response, strlen(response));
        return -1;
    }

    // Delete video file
    if (file_path[0] != '\0') {
        if (remove(file_path) == 0) {
            printf("Deleted video file: %s\n", file_path);
        } else {
            printf("Warning: Could not delete video file: %s\n", file_path);
        }
    }

    // Delete thumbnail file
    if (thumb_path[0] != '\0') {
        if (remove(thumb_path) == 0) {
            printf("Deleted thumbnail file: %s\n", thumb_path);
        } else {
            printf("Warning: Could not delete thumbnail file: %s\n", thumb_path);
        }
    }

    snprintf(response, sizeof(response),
             "{\"success\":true,\"message\":\"Video deleted successfully\"}");
    send_http_response(client_socket, 200, "application/json", response, strlen(response));

    return 0;
}

/*
 * 비디오 이름 변경 처리 (Admin only)
 */
int handle_rename_video(SOCKET client_socket, int video_id, const char *body) {
    char new_title[256];
    char response[512];

    printf("Rename video request: ID=%d\n", video_id);

    // Parse new title from JSON body
    if (parse_json_string(body, "title", new_title, sizeof(new_title)) != 0) {
        snprintf(response, sizeof(response),
                 "{\"success\":false,\"message\":\"Invalid request: title is required\"}");
        send_http_response(client_socket, 400, "application/json", response, strlen(response));
        return -1;
    }

    // Update title in database
    if (db_rename_video(video_id, new_title) != 0) {
        snprintf(response, sizeof(response),
                 "{\"success\":false,\"message\":\"Video not found or rename failed\"}");
        send_http_response(client_socket, 404, "application/json", response, strlen(response));
        return -1;
    }

    snprintf(response, sizeof(response),
             "{\"success\":true,\"message\":\"Video renamed successfully\",\"new_title\":\"%s\"}",
             new_title);
    send_http_response(client_socket, 200, "application/json", response, strlen(response));

    return 0;
}
