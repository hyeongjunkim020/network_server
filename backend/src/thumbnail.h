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

#endif // THUMBNAIL_H
