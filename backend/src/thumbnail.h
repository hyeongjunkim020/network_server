/*
 * 썸네일 생성 함수
 * FFmpeg 기반 비디오 썸네일 생성
 * 크로스 플랫폼 버전 (Windows, macOS, Linux)
 */

#ifndef THUMBNAIL_H
#define THUMBNAIL_H

/**
 * ffprobe를 사용하여 비디오 길이를 안전하게 가져오기
 *
 * @param video_path 비디오 파일 경로
 * @return 재생 시간(초), 실패 시 -1
 */
int get_video_duration_safe(const char *video_path);

/**
 * 특정 시간 오프셋에서 비디오 썸네일 생성
 *
 * @param video_path 비디오 파일 경로
 * @param output_path 출력 썸네일 이미지 경로
 * @param time_offset 썸네일 캡처를 위한 시간 오프셋(초)
 * @return 성공 시 0, 실패 시 -1
 */
int generate_thumbnail_safe(const char *video_path, const char *output_path,
                           int time_offset);

/**
 * 자동 시간 선택을 사용한 썸네일 생성
 * 비디오 길이에 따라 적절한 시간 오프셋을 자동으로 선택
 *
 * @param video_path 비디오 파일 경로
 * @param thumbnail_dir 썸네일 저장 디렉토리
 * @return 성공 시 0, 실패 시 -1
 */
int generate_thumbnail_auto(const char *video_path, const char *thumbnail_dir);

/**
 * 디렉토리 내 모든 비디오에 대한 썸네일 일괄 생성
 *
 * @param video_dir 비디오 파일이 포함된 디렉토리
 * @param thumbnail_dir 썸네일 저장 디렉토리
 * @return 생성된 썸네일 개수, 실패 시 -1
 */
int generate_thumbnails_batch(const char *video_dir, const char *thumbnail_dir);

/* ========== Phase 5.6: 비동기 썸네일 생성 ========== */

/**
 * 썸네일 생성 작업 컨텍스트 (비동기용)
 */
typedef struct thumbnail_task_s {
    char *video_path;       // 동적 할당
    char *thumbnail_dir;    // 동적 할당
    int video_id;           // DB 업데이트용

    // 완료 콜백 (선택사항)
    void (*on_complete)(int video_id, int success, const char *thumbnail_path);
} thumbnail_task_t;

/**
 * 썸네일 작업 구조체 생성
 *
 * @param video_path 비디오 파일 경로
 * @param thumbnail_dir 썸네일 저장 디렉토리
 * @param video_id 데이터베이스 비디오 ID
 * @return 새로 생성된 작업 구조체, 실패 시 NULL
 */
thumbnail_task_t* thumbnail_task_create(const char *video_path, const char *thumbnail_dir, int video_id);

/**
 * 썸네일 작업 구조체 해제
 *
 * @param task 해제할 작업 구조체
 */
void thumbnail_task_destroy(thumbnail_task_t *task);

/**
 * 비동기 썸네일 생성 제출 (스레드 풀 사용)
 * 즉시 반환되며, 백그라운드에서 썸네일을 생성
 *
 * @param video_path 비디오 파일 경로
 * @param thumbnail_dir 썸네일 저장 디렉토리
 * @param video_id 데이터베이스 비디오 ID (완료 시 DB 업데이트용)
 * @return 성공 시 0, 실패 시 -1
 */
int submit_thumbnail_generation(const char *video_path, const char *thumbnail_dir, int video_id);

#endif // THUMBNAIL_H
