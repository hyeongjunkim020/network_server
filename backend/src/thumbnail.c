/*
 * 보안 썸네일 생성
 * 안전한 프로세스 실행을 통한 명령어 인젝션 취약점 수정
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <strings.h> // strcasecmp용
#endif
#include "platform/platform_process.h"
#include "platform/platform_fs.h"
#include "thumbnail.h"
#include "auth.h"
#include "config.h"

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_THUMBNAIL
#include "logger.h"

#ifdef _WIN32
#define strcasecmp _stricmp
#endif

/*
 * 셸 인젝션 없이 ffmpeg/ffprobe를 안전하게 실행
 */
static int execute_ffmpeg_safe(const char **args, char *output, size_t output_size) {
    if (output && output_size > 0) {
        output[0] = '\0';
    }

    // 플랫폼 독립적인 프로세스 실행 사용
    int exit_code = platform_execute_command(args, output, output_size);
    return (exit_code == 0) ? 0 : -1;
}

/*
 * 비디오 길이를 안전하게 가져오기
 */
int get_video_duration_safe(const char *video_path) {
    char safe_path[512];
    char output[1024] = "";

    // 경로 검증 및 정제
    if (!video_path || !is_safe_command_arg(video_path)) {
        log_error("잘못된 비디오 경로");
        return -1;
    }

    // 파일 존재 여부 검증
    if (!platform_file_exists(video_path)) {
        log_error("비디오 파일을 찾을 수 없음: %s", video_path);
        return -1;
    }

    // ffprobe 명령어 인자 구성
    const char *args[] = {
        "ffprobe",
        "-v", "error",
        "-show_entries", "format=duration",
        "-of", "default=noprint_wrappers=1:nokey=1",
        video_path,
        NULL
    };

    // ffprobe를 안전하게 실행
    if (execute_ffmpeg_safe(args, output, sizeof(output)) != 0) {
        log_error("비디오 길이 가져오기 실패");
        return -1;
    }

    // 길이 파싱
    float duration = atof(output);
    return (int)duration;
}

/*
 * 썸네일을 안전하게 생성
 */
int generate_thumbnail_safe(const char *video_path, const char *output_path, int time_offset) {
    char safe_video_path[512];
    char safe_output_path[512];
    char time_str[32];

    // 입력값 검증
    if (!video_path || !output_path) {
        return -1;
    }

    // 경로 정제
    if (sanitize_filename(video_path, safe_video_path, sizeof(safe_video_path)) != 0 &&
        validate_path(video_path, safe_video_path, sizeof(safe_video_path)) != 0) {
        log_error("잘못된 비디오 경로");
        return -1;
    }

    if (sanitize_filename(output_path, safe_output_path, sizeof(safe_output_path)) != 0 &&
        validate_path(output_path, safe_output_path, sizeof(safe_output_path)) != 0) {
        log_error("잘못된 출력 경로");
        return -1;
    }

    // 시간 오프셋 포맷팅
    snprintf(time_str, sizeof(time_str), "%d", time_offset);

    // ffmpeg 명령어 인자 구성
    const char *args[] = {
        "ffmpeg",
        "-i", video_path,
        "-ss", time_str,
        "-vframes", "1",
        "-vf", "scale=320:-1",
        "-y",
        output_path,
        NULL
    };

    // ffmpeg를 안전하게 실행
    if (execute_ffmpeg_safe(args, NULL, 0) != 0) {
        log_error("썸네일 생성 실패");
        return -1;
    }

    log_info("썸네일 생성됨: %s", output_path);
    return 0;
}

/*
 * 자동 시간 선택으로 썸네일 생성
 */
int generate_thumbnail_auto(const char *video_path, const char *thumbnail_dir) {
    char thumbnail_path[512];
    char filename[256];
    char *ext;
    int duration;
    int time_offset;

    if (!video_path || !thumbnail_dir) {
        return -1;
    }

    // 비디오 길이 가져오기
    duration = get_video_duration_safe(video_path);
    if (duration <= 0) {
        log_error("비디오 길이 가져오기 실패");
        return -1;
    }

    // 시간 오프셋 계산 (길이의 10% 또는 10초)
    time_offset = (duration > 100) ? 10 : (duration / 10);

    // 경로 없이 파일명 추출
    const char *base = strrchr(video_path, '\\');
    if (!base) base = strrchr(video_path, '/');
    if (!base) base = video_path;
    else base++;

    strncpy(filename, base, sizeof(filename) - 1);
    filename[sizeof(filename) - 1] = '\0';

    // 확장자 제거
    ext = strrchr(filename, '.');
    if (ext) *ext = '\0';

    // 썸네일 경로 구성
    platform_path_join(thumbnail_dir, filename, thumbnail_path, sizeof(thumbnail_path));
    strcat(thumbnail_path, ".jpg");

    // 썸네일 생성
    return generate_thumbnail_safe(video_path, thumbnail_path, time_offset);
}

/*
 * 비디오 파일 처리를 위한 콜백
 */
typedef struct {
    const char *video_dir;
    const char *thumbnail_dir;
    int *count;
} thumbnail_batch_context_t;

static int process_video_file(const char *filename, void *user_data) {
    thumbnail_batch_context_t *ctx = (thumbnail_batch_context_t *)user_data;
    char video_path[512];
    const char *ext;

    // 비디오 확장자 확인
    const char *extensions[] = {".mp4", ".avi", ".mkv", ".webm", ".mov", NULL};
    int is_video = 0;

    ext = strrchr(filename, '.');
    if (ext) {
        for (int i = 0; extensions[i] != NULL; i++) {
            if (strcasecmp(ext, extensions[i]) == 0) {
                is_video = 1;
                break;
            }
        }
    }

    if (!is_video) return 0; // 반복 계속

    // 전체 비디오 경로 구성
    if (platform_path_join(ctx->video_dir, filename, video_path, sizeof(video_path)) != 0) {
        return 0;
    }

    // 썸네일 생성
    if (generate_thumbnail_auto(video_path, ctx->thumbnail_dir) == 0) {
        (*ctx->count)++;
    }

    return 0; // 반복 계속
}

/*
 * 안전성 검사를 포함한 일괄 썸네일 생성
 */
int generate_thumbnails_batch(const char *video_dir, const char *thumbnail_dir) {
    int count = 0;
    thumbnail_batch_context_t ctx;

    // 디렉토리 검증
    if (!video_dir || !thumbnail_dir) {
        return -1;
    }

    // 디렉토리 존재 확인
    if (!platform_directory_exists(video_dir) ||
        !platform_directory_exists(thumbnail_dir)) {
        log_error("디렉토리를 찾을 수 없음");
        return -1;
    }

    // 콜백을 위한 컨텍스트 설정
    ctx.video_dir = video_dir;
    ctx.thumbnail_dir = thumbnail_dir;
    ctx.count = &count;

    // 디렉토리의 모든 파일 나열 및 처리
    platform_list_directory(video_dir, process_video_file, &ctx);

    log_info("썸네일 %d개 생성됨", count);
    return count;
}

/* ========== Phase 5.6: 비동기 썸네일 생성 구현 ========== */

#include "thread_pool.h"
#include "server.h"
#include "database.h"

/*
 * 썸네일 작업 구조체 생성
 */
thumbnail_task_t* thumbnail_task_create(const char *video_path, const char *thumbnail_dir, int video_id) {
    if (!video_path || !thumbnail_dir) {
        return NULL;
    }

    thumbnail_task_t *task = calloc(1, sizeof(thumbnail_task_t));
    if (!task) {
        return NULL;
    }

    task->video_path = strdup(video_path);
    task->thumbnail_dir = strdup(thumbnail_dir);
    task->video_id = video_id;
    task->on_complete = NULL;

    if (!task->video_path || !task->thumbnail_dir) {
        thumbnail_task_destroy(task);
        return NULL;
    }

    return task;
}

/*
 * 썸네일 작업 구조체 해제
 */
void thumbnail_task_destroy(thumbnail_task_t *task) {
    if (!task) return;

    if (task->video_path) free(task->video_path);
    if (task->thumbnail_dir) free(task->thumbnail_dir);
    free(task);
}

/*
 * 비동기 워커 함수 (스레드 풀에서 실행됨)
 */
static void async_thumbnail_worker(void *arg) {
    thumbnail_task_t *task = (thumbnail_task_t *)arg;
    if (!task) return;

    log_info("비동기 썸네일 생성 시작: video_id=%d, path=%s",
             task->video_id, task->video_path);

    // 기존 동기 함수 호출 (코드 재사용)
    int result = generate_thumbnail_auto(task->video_path, task->thumbnail_dir);

    // 썸네일 경로 생성 (generate_thumbnail_auto와 동일한 로직)
    char thumbnail_path[512] = "";
    if (result == 0) {
        // 파일명에서 확장자 제거
        const char *base = strrchr(task->video_path, '/');
        if (!base) base = strrchr(task->video_path, '\\');
        if (!base) base = task->video_path;
        else base++;

        char filename[256];
        strncpy(filename, base, sizeof(filename) - 1);
        filename[sizeof(filename) - 1] = '\0';

        char *ext = strrchr(filename, '.');
        if (ext) *ext = '\0';

        // DB 저장용 상대 경로 (public/thumbnails/xxx.jpg)
        snprintf(thumbnail_path, sizeof(thumbnail_path), "public/thumbnails/%s.jpg", filename);

        log_info("썸네일 생성 완료: video_id=%d, thumbnail=%s", task->video_id, thumbnail_path);

        // DB 업데이트: thumbnail_path 설정
        extern int db_update_video_thumbnail(int video_id, const char *thumbnail_path);
        if (db_update_video_thumbnail(task->video_id, thumbnail_path) == 0) {
            log_info("썸네일 DB 업데이트 완료: video_id=%d", task->video_id);
        } else {
            log_error("썸네일 DB 업데이트 실패: video_id=%d", task->video_id);
        }
    } else {
        log_error("썸네일 생성 실패: video_id=%d", task->video_id);
    }

    // 콜백 호출 (설정된 경우)
    if (task->on_complete) {
        task->on_complete(task->video_id, result == 0, thumbnail_path);
    }

    // 메모리 해제
    thumbnail_task_destroy(task);
}

/*
 * 비동기 썸네일 생성 제출 (스레드 풀 사용)
 */
int submit_thumbnail_generation(const char *video_path, const char *thumbnail_dir, int video_id) {
    thumbnail_task_t *task = thumbnail_task_create(video_path, thumbnail_dir, video_id);
    if (!task) {
        log_error("썸네일 작업 구조체 생성 실패");
        return -1;
    }

    // 서버 스레드 풀 가져오기
    extern thread_pool_t* get_server_thread_pool(void);
    thread_pool_t *pool = get_server_thread_pool();
    if (!pool) {
        log_error("썸네일 스레드 풀을 사용할 수 없음");
        thumbnail_task_destroy(task);
        return -1;
    }

    // 스레드 풀에 제출
    int result = thread_pool_submit_task(pool, async_thumbnail_worker, task);

    if (result != 0) {
        log_error("썸네일 스레드 풀 제출 실패");
        thumbnail_task_destroy(task);
        return -1;
    }

    log_info("비동기 썸네일 작업 제출 완료: video_id=%d", video_id);
    return 0;
}