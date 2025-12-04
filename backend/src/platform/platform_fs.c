#include "platform_fs.h"
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>

#ifndef _WIN32
#include <unistd.h>
#endif

int platform_get_absolute_path(const char *path, char *resolved, size_t size) {
    if (!path || !resolved || size == 0) return -1;

#ifdef _WIN32
    DWORD result = GetFullPathNameA(path, (DWORD)size, resolved, NULL);
    return (result > 0 && result < size) ? 0 : -1;
#else
    char *result = realpath(path, NULL);
    if (!result) {
        // realpath 실패 시 절대 경로가 아닐 수 있으므로
        // 현재 작업 디렉토리와 결합 시도
        if (path[0] == '/') {
            // 이미 절대 경로
            if (strlen(path) >= size) return -1;
            strncpy(resolved, path, size - 1);
            resolved[size - 1] = '\0';
            return 0;
        }
        return -1;
    }

    size_t len = strlen(result);
    if (len >= size) {
        free(result);
        return -1;
    }

    strcpy(resolved, result);
    free(result);
    return 0;
#endif
}

int platform_create_directory(const char *path) {
    if (!path) return -1;

#ifdef _WIN32
    if (CreateDirectoryA(path, NULL)) {
        return 0;
    }
    // ERROR_ALREADY_EXISTS 인 경우 성공으로 처리
    return (GetLastError() == ERROR_ALREADY_EXISTS) ? 0 : -1;
#else
    if (mkdir(path, 0755) == 0) {
        return 0;
    }
    // 이미 존재하는 경우 성공으로 처리
    return (errno == EEXIST) ? 0 : -1;
#endif
}

int platform_directory_exists(const char *path) {
    if (!path) return 0;

#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    return (attrs != INVALID_FILE_ATTRIBUTES &&
            (attrs & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
#else
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return S_ISDIR(st.st_mode) ? 1 : 0;
#endif
}

int platform_file_exists(const char *path) {
    if (!path) return 0;

#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    return (attrs != INVALID_FILE_ATTRIBUTES &&
            !(attrs & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
#else
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return S_ISREG(st.st_mode) ? 1 : 0;
#endif
}

long long platform_get_file_size(const char *path) {
    if (!path) return -1;

#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
        return -1;
    }
    LARGE_INTEGER size;
    size.LowPart = fad.nFileSizeLow;
    size.HighPart = fad.nFileSizeHigh;
    return (long long)size.QuadPart;
#else
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return (long long)st.st_size;
#endif
}

int platform_list_directory(const char *dir_path,
                           platform_file_callback_t callback,
                           void *user_data) {
    if (!dir_path || !callback) return -1;

#ifdef _WIN32
    char search_path[MAX_PATH];
    snprintf(search_path, sizeof(search_path), "%s\\*", dir_path);

    WIN32_FIND_DATAA ffd;
    HANDLE hFind = FindFirstFileA(search_path, &ffd);

    if (hFind == INVALID_HANDLE_VALUE) {
        return -1;
    }

    do {
        // "."와 ".." 건너뛰기
        if (strcmp(ffd.cFileName, ".") == 0 || strcmp(ffd.cFileName, "..") == 0) {
            continue;
        }

        // 콜백 호출
        if (callback(ffd.cFileName, user_data) != 0) {
            FindClose(hFind);
            return -1;
        }
    } while (FindNextFileA(hFind, &ffd) != 0);

    FindClose(hFind);
    return 0;
#else
    DIR *dir = opendir(dir_path);
    if (!dir) return -1;

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        // "."와 ".." 건너뛰기
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        // 콜백 호출
        if (callback(entry->d_name, user_data) != 0) {
            closedir(dir);
            return -1;
        }
    }

    closedir(dir);
    return 0;
#endif
}

int platform_delete_file(const char *path) {
    if (!path) return -1;

#ifdef _WIN32
    return DeleteFileA(path) ? 0 : -1;
#else
    return unlink(path) == 0 ? 0 : -1;
#endif
}

int platform_path_join(const char *path1, const char *path2,
                      char *result, size_t result_size) {
    if (!path1 || !path2 || !result || result_size == 0) return -1;

    size_t len1 = strlen(path1);
    size_t len2 = strlen(path2);

    // path1이 경로 구분자로 끝나는지 확인
    int has_separator = (len1 > 0 && path1[len1 - 1] == PATH_SEPARATOR);

    // 필요한 총 길이 계산
    size_t needed = len1 + (has_separator ? 0 : 1) + len2 + 1;
    if (needed > result_size) return -1;

    // 경로 결합
    strcpy(result, path1);
    if (!has_separator) {
        strcat(result, PATH_SEPARATOR_STR);
    }
    strcat(result, path2);

    return 0;
}

/*
 * 파일 복사 (Phase 5.3)
 */
int platform_copy_file(const char *src_path, const char *dest_path) {
    if (!src_path || !dest_path) return -1;

#ifdef _WIN32
    // Windows: CopyFileA 사용
    return CopyFileA(src_path, dest_path, FALSE) ? 0 : -1;
#else
    // POSIX: 버퍼를 통한 복사
    FILE *src = fopen(src_path, "rb");
    if (!src) {
        return -1;
    }

    FILE *dest = fopen(dest_path, "wb");
    if (!dest) {
        fclose(src);
        return -1;
    }

    char buffer[8192];
    size_t bytes;
    int success = 1;

    while ((bytes = fread(buffer, 1, sizeof(buffer), src)) > 0) {
        if (fwrite(buffer, 1, bytes, dest) != bytes) {
            success = 0;
            break;
        }
    }

    // 읽기 오류 확인
    if (ferror(src)) {
        success = 0;
    }

    fclose(src);
    fclose(dest);

    // 실패 시 대상 파일 삭제
    if (!success) {
        unlink(dest_path);
        return -1;
    }

    return 0;
#endif
}

/*
 * 파일 이동 (Phase 5.3)
 * 같은 파일시스템: rename, 다른 파일시스템: 복사 후 삭제
 */
int platform_move_file(const char *src_path, const char *dest_path) {
    if (!src_path || !dest_path) return -1;

#ifdef _WIN32
    // Windows: MoveFileEx 사용 (MOVEFILE_COPY_ALLOWED로 다른 드라이브 간 이동 지원)
    if (MoveFileExA(src_path, dest_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
        return 0;
    }
    return -1;
#else
    // POSIX: rename 시도 (같은 파일시스템에서만 작동)
    if (rename(src_path, dest_path) == 0) {
        return 0;
    }

    // EXDEV (다른 파일시스템): 복사 후 삭제
    if (errno == EXDEV) {
        if (platform_copy_file(src_path, dest_path) == 0) {
            if (unlink(src_path) == 0) {
                return 0;
            }
            // 원본 삭제 실패 시 대상도 삭제
            unlink(dest_path);
        }
    }

    return -1;
#endif
}
