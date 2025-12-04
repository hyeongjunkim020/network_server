#ifndef PLATFORM_FS_H
#define PLATFORM_FS_H

#include <stddef.h>
#include <string.h>

#ifdef _WIN32
    #include <windows.h>
    #include <direct.h>
    #define PATH_SEPARATOR '\\'
    #define PATH_SEPARATOR_STR "\\"
#else
    #include <sys/stat.h>
    #include <sys/types.h>
    #include <dirent.h>
    #include <stdlib.h>
    #include <limits.h>
    #include <strings.h>
    #define PATH_SEPARATOR '/'
    #define PATH_SEPARATOR_STR "/"
#endif

/**
 * 대소문자 무시 문자열 비교 (플랫폼 독립)
 *
 * @param s1 첫 번째 문자열
 * @param s2 두 번째 문자열
 * @return 0 동일, <0 s1<s2, >0 s1>s2
 */
static inline int platform_strcasecmp(const char *s1, const char *s2) {
#ifdef _WIN32
    return _stricmp(s1, s2);
#else
    return strcasecmp(s1, s2);
#endif
}

/**
 * 상대 경로를 절대 경로로 변환
 *
 * @param path 원본 경로
 * @param resolved 절대 경로를 저장할 버퍼
 * @param size 버퍼 크기
 * @return 0 성공, -1 실패
 */
int platform_get_absolute_path(const char *path, char *resolved, size_t size);

/**
 * 디렉토리 생성
 *
 * @param path 생성할 디렉토리 경로
 * @return 0 성공, -1 실패 (이미 존재하는 경우 0 반환)
 */
int platform_create_directory(const char *path);

/**
 * 디렉토리 존재 여부 확인
 *
 * @param path 확인할 디렉토리 경로
 * @return 1 존재, 0 존재하지 않음
 */
int platform_directory_exists(const char *path);

/**
 * 파일 존재 여부 확인
 *
 * @param path 확인할 파일 경로
 * @return 1 존재, 0 존재하지 않음
 */
int platform_file_exists(const char *path);

/**
 * 파일 크기 가져오기
 *
 * @param path 파일 경로
 * @return 파일 크기 (바이트), 실패 시 -1
 */
long long platform_get_file_size(const char *path);

/**
 * 디렉토리 내 파일 목록 콜백 타입
 *
 * @param filename 파일명
 * @param user_data 사용자 데이터
 * @return 0 계속, -1 중단
 */
typedef int (*platform_file_callback_t)(const char *filename, void *user_data);

/**
 * 디렉토리 내 파일 목록 순회
 *
 * @param dir_path 디렉토리 경로
 * @param callback 각 파일에 대해 호출될 콜백 함수
 * @param user_data 콜백에 전달할 사용자 데이터
 * @return 0 성공, -1 실패
 */
int platform_list_directory(const char *dir_path,
                           platform_file_callback_t callback,
                           void *user_data);

/**
 * 파일 삭제
 *
 * @param path 삭제할 파일 경로
 * @return 0 성공, -1 실패
 */
int platform_delete_file(const char *path);

/**
 * 경로 결합
 *
 * @param path1 첫 번째 경로
 * @param path2 두 번째 경로
 * @param result 결과를 저장할 버퍼
 * @param result_size 버퍼 크기
 * @return 0 성공, -1 실패
 */
int platform_path_join(const char *path1, const char *path2,
                      char *result, size_t result_size);

/**
 * 파일 이동 (Phase 5.3)
 * 같은 파일시스템: rename, 다른 파일시스템: 복사 후 삭제
 *
 * @param src_path 원본 파일 경로
 * @param dest_path 대상 파일 경로
 * @return 0 성공, -1 실패
 */
int platform_move_file(const char *src_path, const char *dest_path);

/**
 * 파일 복사 (Phase 5.3)
 *
 * @param src_path 원본 파일 경로
 * @param dest_path 대상 파일 경로
 * @return 0 성공, -1 실패
 */
int platform_copy_file(const char *src_path, const char *dest_path);

#endif // PLATFORM_FS_H
