/*
 * 멀티파트 폼 데이터 파서
 * multipart/form-data를 사용한 파일 업로드 처리
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include "platform/platform_network.h"
#include "platform/platform_fs.h"
#include "auth.h"
#include "api.h"
#include "database.h"
#include "path_utils.h"
#include "path_utils.h"

typedef struct {
    char *name;
    char *filename;
    char *content_type;
    unsigned char *data;
    size_t data_len;
} multipart_field_t;

typedef struct {
    multipart_field_t *fields;
    int field_count;
    int field_capacity;
} multipart_form_t;

/*
 * Content-Type 헤더에서 boundary 추출
 */
static int extract_boundary(const char *content_type, char *boundary, size_t boundary_size) {
    const char *boundary_str = strstr(content_type, "boundary=");
    if (!boundary_str) return -1;

    boundary_str += 9; // "boundary=" 건너뛰기

    // 따옴표가 있으면 건너뛰기
    if (*boundary_str == '"') {
        boundary_str++;
        const char *end = strchr(boundary_str, '"');
        if (end) {
            size_t len = end - boundary_str;
            if (len >= boundary_size) len = boundary_size - 1;
            strncpy(boundary, boundary_str, len);
            boundary[len] = '\0';
        } else {
            strncpy(boundary, boundary_str, boundary_size - 1);
            boundary[boundary_size - 1] = '\0';
        }
    } else {
        // 공백 또는 끝까지 복사
        size_t i = 0;
        while (boundary_str[i] && boundary_str[i] != ' ' && boundary_str[i] != '\r' &&
               boundary_str[i] != '\n' && i < boundary_size - 1) {
            boundary[i] = boundary_str[i];
            i++;
        }
        boundary[i] = '\0';
    }

    return 0;
}

/*
 * 멀티파트 헤더 파싱
 */
static int parse_multipart_headers(const char *headers, multipart_field_t *field) {
    // Content-Disposition 파싱
    const char *disp = strstr(headers, "Content-Disposition:");
    if (!disp) return -1;

    // 필드 이름 추출
    const char *name_str = strstr(disp, "name=\"");
    if (name_str) {
        name_str += 6;
        const char *name_end = strchr(name_str, '"');
        if (name_end) {
            size_t len = name_end - name_str;
            field->name = (char*)malloc(len + 1);
            strncpy(field->name, name_str, len);
            field->name[len] = '\0';
        }
    }

    // 파일명이 있으면 추출
    const char *filename_str = strstr(disp, "filename=\"");
    if (filename_str) {
        filename_str += 10;
        const char *filename_end = strchr(filename_str, '"');
        if (filename_end) {
            size_t len = filename_end - filename_str;
            field->filename = (char*)malloc(len + 1);
            strncpy(field->filename, filename_str, len);
            field->filename[len] = '\0';

            // 파일명 정제
            char safe_filename[256];
            if (sanitize_filename(field->filename, safe_filename, sizeof(safe_filename)) == 0) {
                free(field->filename);
                field->filename = strdup(safe_filename);
            }
        }
    }

    // Content-Type이 있으면 추출
    const char *type_str = strstr(headers, "Content-Type:");
    if (type_str) {
        type_str += 14;
        while (*type_str == ' ') type_str++;

        const char *type_end = strstr(type_str, "\r\n");
        if (type_end) {
            size_t len = type_end - type_str;
            field->content_type = (char*)malloc(len + 1);
            strncpy(field->content_type, type_str, len);
            field->content_type[len] = '\0';
        }
    }

    return 0;
}

/*
 * multipart/form-data 파싱
 */
multipart_form_t* parse_multipart(const char *content_type, const char *body, size_t body_len) {
    char boundary[256];
    char delimiter[260];
    char end_delimiter[260];

    // boundary 추출
    if (extract_boundary(content_type, boundary, sizeof(boundary)) != 0) {
        return NULL;
    }

    // boundary 구분자 생성
    snprintf(delimiter, sizeof(delimiter), "--%s\r\n", boundary);
    snprintf(end_delimiter, sizeof(end_delimiter), "--%s--", boundary);

    // 폼 초기화
    multipart_form_t *form = (multipart_form_t*)calloc(1, sizeof(multipart_form_t));
    form->field_capacity = 10;
    form->fields = (multipart_field_t*)calloc(form->field_capacity, sizeof(multipart_field_t));

    // 필드 파싱
    const char *pos = body;
    const char *end = body + body_len;

    while (pos < end) {
        // 다음 boundary 찾기
        const char *boundary_start = strstr(pos, delimiter);
        if (!boundary_start) break;

        pos = boundary_start + strlen(delimiter);

        // 종료 boundary 확인
        if (strncmp(pos - strlen(delimiter), end_delimiter, strlen(end_delimiter)) == 0) {
            break;
        }

        // 헤더 끝 찾기
        const char *headers_end = strstr(pos, "\r\n\r\n");
        if (!headers_end) break;

        // 헤더 파싱
        char headers[1024];
        size_t headers_len = headers_end - pos;
        if (headers_len >= sizeof(headers)) headers_len = sizeof(headers) - 1;
        strncpy(headers, pos, headers_len);
        headers[headers_len] = '\0';

        // 새 필드 생성
        if (form->field_count >= form->field_capacity) {
            form->field_capacity *= 2;
            form->fields = (multipart_field_t*)realloc(form->fields,
                form->field_capacity * sizeof(multipart_field_t));
        }

        multipart_field_t *field = &form->fields[form->field_count];
        memset(field, 0, sizeof(multipart_field_t));

        // 필드 헤더 파싱
        if (parse_multipart_headers(headers, field) != 0) {
            pos = headers_end + 4;
            continue;
        }

        // 필드 데이터 추출
        const char *data_start = headers_end + 4;
        const char *next_boundary = strstr(data_start, delimiter);

        if (!next_boundary) {
            // 종료 boundary 확인
            next_boundary = strstr(data_start, end_delimiter);
        }

        if (next_boundary) {
            // boundary 앞의 \r\n 제거
            size_t data_len = next_boundary - data_start;
            if (data_len >= 2 && data_start[data_len - 2] == '\r' && data_start[data_len - 1] == '\n') {
                data_len -= 2;
            }

            field->data = (unsigned char*)malloc(data_len);
            memcpy(field->data, data_start, data_len);
            field->data_len = data_len;

            form->field_count++;
            pos = next_boundary;
        } else {
            break;
        }
    }

    return form;
}

/*
 * 이름으로 필드 가져오기
 */
multipart_field_t* get_multipart_field(multipart_form_t *form, const char *name) {
    if (!form || !name) return NULL;

    for (int i = 0; i < form->field_count; i++) {
        if (form->fields[i].name && strcmp(form->fields[i].name, name) == 0) {
            return &form->fields[i];
        }
    }

    return NULL;
}

/*
 * 업로드된 파일 저장
 */
int save_uploaded_file(multipart_field_t *field, const char *upload_dir, char *saved_path, size_t path_size) {
    if (!field || !field->data || !field->filename) {
        return -1;
    }

    // 고유한 파일명 생성
    char filename[256];
    time_t now = time(NULL);
    char safe_component[256];
    build_safe_filename(field->filename, safe_component, sizeof(safe_component), "video");
    snprintf(filename, sizeof(filename), "%ld_%s", now, safe_component);
    ensure_unique_filename(upload_dir, filename, sizeof(filename));

    // 전체 경로 생성 (플랫폼 독립적 경로 구분자 사용)
    char full_path[512];
    if (platform_path_join(upload_dir, filename, full_path, sizeof(full_path)) != 0) {
        return -1;
    }

    // 경로 검증
    char safe_path[512];
    if (validate_path(full_path, safe_path, sizeof(safe_path)) != 0) {
        return -1;
    }

    // 파일 저장
    FILE *file = fopen(safe_path, "wb");
    if (!file) {
        return -1;
    }

    size_t written = fwrite(field->data, 1, field->data_len, file);
    fclose(file);

    if (written != field->data_len) {
        // 부분 파일 삭제
        remove(safe_path);
        return -1;
    }

    // 저장된 경로 반환
    if (saved_path) {
        strncpy(saved_path, filename, path_size - 1);
        saved_path[path_size - 1] = '\0';
    }

    return 0;
}

/*
 * 멀티파트 폼 메모리 해제
 */
void free_multipart_form(multipart_form_t *form) {
    if (!form) return;

    for (int i = 0; i < form->field_count; i++) {
        multipart_field_t *field = &form->fields[i];
        if (field->name) free(field->name);
        if (field->filename) free(field->filename);
        if (field->content_type) free(field->content_type);
        if (field->data) free(field->data);
    }

    free(form->fields);
    free(form);
}

/*
 * 인증과 함께 멀티파트 업로드 처리
 */
int handle_upload_multipart(socket_t client_socket, const char *content_type, const char *body,
                           size_t body_len, const char *full_request) {
    session_t session;
    char response[1024];

    // 요청 인증
    extern int authenticate_request(const char*, session_t*);
    if (authenticate_request(full_request, &session) != 0) {
        const char *error = "{\"success\":false,\"message\":\"인증 필요\"}";
        extern int send_json_response(socket_t, int, const char*, size_t);
        send_json_response(client_socket, 401, error, strlen(error));
        return -1;
    }

    // 멀티파트 데이터 파싱
    multipart_form_t *form = parse_multipart(content_type, body, body_len);
    if (!form) {
        const char *error = "{\"success\":false,\"message\":\"잘못된 멀티파트 데이터\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        return -1;
    }

    // 비디오 파일 필드 가져오기
    multipart_field_t *video_field = get_multipart_field(form, "video");
    if (!video_field || !video_field->filename) {
        const char *error = "{\"success\":false,\"message\":\"비디오 파일이 제공되지 않음\"}";
        send_json_response(client_socket, 400, error, strlen(error));
        free_multipart_form(form);
        return -1;
    }

    // 제목 필드 가져오기 (선택 사항, 제공되지 않으면 파일명 사용)
    multipart_field_t *title_field = get_multipart_field(form, "title");
    char title[256];
    if (title_field && title_field->data) {
        strncpy(title, (char*)title_field->data, sizeof(title) - 1);
        title[sizeof(title) - 1] = '\0';
    } else {
        // 확장자를 제외한 파일명을 제목으로 사용
        strncpy(title, video_field->filename, sizeof(title) - 1);
        title[sizeof(title) - 1] = '\0';
        char *ext = strrchr(title, '.');
        if (ext) *ext = '\0';
    }

    // 비디오 파일 저장
    char saved_filename[256];
    extern server_config_t g_config;
    if (save_uploaded_file(video_field, g_config.upload_dir, saved_filename, sizeof(saved_filename)) != 0) {
        const char *error = "{\"success\":false,\"message\":\"비디오 저장 실패\"}";
        send_json_response(client_socket, 500, error, strlen(error));
        free_multipart_form(form);
        return -1;
    }

    // 썸네일 생성
    char video_path[512];
    if (platform_path_join(g_config.upload_dir, saved_filename, video_path, sizeof(video_path)) != 0) {
        const char *error = "{\"success\":false,\"message\":\"비디오 경로 생성 실패\"}";
        send_json_response(client_socket, 500, error, strlen(error));
        free_multipart_form(form);
        return -1;
    }

    extern int generate_thumbnail_auto(const char*, const char*);
    char thumbnail_path[256] = "";
    if (generate_thumbnail_auto(video_path, g_config.thumbnail_dir) == 0) {
        char base_name[256];
        strncpy(base_name, saved_filename, sizeof(base_name) - 1);
        base_name[sizeof(base_name) - 1] = '\0';
        char *dot = strrchr(base_name, '.');
        if (dot) *dot = '\0';
        snprintf(thumbnail_path, sizeof(thumbnail_path), "public/thumbnails/%s.jpg", base_name);
    }

    // 비디오 길이 가져오기
    extern int get_video_duration_safe(const char*);
    int duration = get_video_duration_safe(video_path);

    // 데이터베이스에 저장
    char file_path[256];
    snprintf(file_path, sizeof(file_path), "public/videos/%s", saved_filename);

    // 데이터베이스에 비디오 추가
    struct stat file_stat;
    size_t file_size = 0;
    if (stat(video_path, &file_stat) == 0) {
        file_size = file_stat.st_size;
    }

    int video_id = db_add_video(title, file_path, thumbnail_path, (double)duration, file_size);
    if (video_id > 0) {
        snprintf(response, sizeof(response),
            "{\"success\":true,\"message\":\"비디오가 성공적으로 업로드되었습니다\","
            "\"video_id\":%d,\"filename\":\"%s\",\"title\":\"%s\",\"thumbnail\":\"%s\",\"duration\":%d}",
            video_id, saved_filename, title, thumbnail_path, duration);
        send_json_response(client_socket, 200, response, strlen(response));
    } else {
        snprintf(response, sizeof(response),
            "{\"success\":false,\"message\":\"비디오 DB 등록 실패\"}");
        send_json_response(client_socket, 500, response, strlen(response));
    }

    free_multipart_form(form);
    return 0;
}
