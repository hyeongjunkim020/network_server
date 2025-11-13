/*
 * Path normalization helpers shared between API/database modules.
 * Ensures resources served over HTTP use the `public/...` prefix while
 * resolving actual filesystem paths via configured base directories.
 */

#ifndef PATH_UTILS_H
#define PATH_UTILS_H

#include <stddef.h>
#include <string.h>
#include <stdbool.h>
#include <stdio.h>
#include <ctype.h>
#include "platform/platform_fs.h"

/*
 * Normalize a stored path so that responses always use the `public/...` form.
 * If the input is relative (e.g., "videos/foo.mp4"), the fallback_prefix
 * should include the desired base such as "public/videos".
 */
static inline void normalize_public_path(const char *input,
                                         char *output,
                                         size_t size,
                                         const char *fallback_prefix) {
    if (!output || size == 0) return;
    output[0] = '\0';

    if (!input || !*input) return;

    const char *cursor = input;
    while (*cursor == ' ' || *cursor == '\t') cursor++;

    if (strncmp(cursor, "../public/", 10) == 0) {
        cursor += 3; // skip "../"
    } else if (strncmp(cursor, "./public/", 9) == 0) {
        cursor += 2; // skip "./"
    } else if (strncmp(cursor, "/public/", 8) == 0) {
        cursor += 1; // remove leading slash
    }

    if (strncmp(cursor, "public/", 7) == 0) {
        strncpy(output, cursor, size - 1);
        output[size - 1] = '\0';
        return;
    }

    // Remove leftover leading separators
    while (*cursor == '/' || *cursor == '\\') cursor++;

    if (fallback_prefix && *fallback_prefix) {
        size_t prefix_len = strlen(fallback_prefix);
        bool has_slash = prefix_len > 0 && fallback_prefix[prefix_len - 1] == '/';

        if (has_slash) {
            snprintf(output, size, "%s%s", fallback_prefix, cursor);
        } else {
            snprintf(output, size, "%s/%s", fallback_prefix, cursor);
        }
    } else {
        strncpy(output, cursor, size - 1);
        output[size - 1] = '\0';
    }
}

/*
 * Resolve a normalized `public/...` path to an absolute filesystem location
 * using the provided base directory (e.g., upload_dir or thumbnail_dir).
 * Returns 0 on success, -1 on failure.
 */
static inline int resolve_public_storage_path(const char *public_path,
                                              const char *expected_prefix,
                                              const char *base_dir,
                                              char *resolved,
                                              size_t resolved_size) {
    if (!public_path || !expected_prefix || !base_dir || !resolved) {
        return -1;
    }

    char normalized[512];
    normalize_public_path(public_path, normalized, sizeof(normalized), expected_prefix);

    // Ensure expected prefix also uses public/... form
    char prefixed[256];
    if (strncmp(expected_prefix, "public/", 7) == 0) {
        strncpy(prefixed, expected_prefix, sizeof(prefixed) - 1);
        prefixed[sizeof(prefixed) - 1] = '\0';
    } else {
        snprintf(prefixed, sizeof(prefixed), "public/%s", expected_prefix);
    }

    size_t prefix_len = strlen(prefixed);
    if (strncmp(normalized, prefixed, prefix_len) != 0) {
        return -1;
    }

    const char *relative = normalized + prefix_len;
    while (*relative == '/' || *relative == '\\') relative++;

    return platform_path_join(base_dir, relative, resolved, resolved_size);
}

/*
 * 간단한 슬러그 변환 (ASCII 영문/숫자만 유지)
 */
static inline void slugify_text(const char *input, char *output, size_t size) {
    if (!input || !output || size == 0) return;

    size_t out = 0;
    bool last_dash = false;

    for (const unsigned char *p = (const unsigned char*)input; *p && out < size - 1; ++p) {
        unsigned char c = *p;
        if (c < 128 && (isalnum(c) || c == '-' || c == '_')) {
            char lowered = (char)((c < 128 && isupper(c)) ? tolower(c) : c);
            output[out++] = lowered;
            last_dash = false;
        } else if (c == ' ' || c == '.' || c == '+' || c == '=') {
            if (!last_dash && out > 0) {
                output[out++] = '-';
                last_dash = true;
            }
        } else {
            // skip non-ASCII or other punctuation
            last_dash = false;
        }

        if (out >= size - 1) break;
    }

    while (out > 0 && output[out - 1] == '-') out--;
    output[out] = '\0';
}

/*
 * 확장자를 안전하게 정규화 (영문/숫자만 허용)
 */
static inline void sanitize_extension(const char *ext, char *output, size_t size) {
    if (!output || size == 0) return;

    output[0] = '\0';
    if (!ext || !*ext) return;

    size_t out = 0;
    if (*ext == '.') ext++; // skip leading dot

    if (size < 2) return;
    output[out++] = '.';

    for (const unsigned char *p = (const unsigned char*)ext; *p && out < size - 1; ++p) {
        unsigned char c = *p;
        if (c < 128 && isalnum(c)) {
            output[out++] = (char)tolower(c);
        }
    }

    if (out == 1) {
        output[0] = '\0'; // no valid chars
    } else {
        output[out] = '\0';
    }
}

/*
 * 파일명을 슬러그 기반으로 안전하게 변환
 */
static inline void build_safe_filename(const char *original,
                                       char *output,
                                       size_t size,
                                       const char *fallback) {
    if (!output || size == 0) return;
    output[0] = '\0';

    if (!original || !*original) original = fallback ? fallback : "video";

    char base[256];
    char ext[32];
    const char *dot = strrchr(original, '.');

    if (dot && dot != original) {
        size_t base_len = (size_t)(dot - original);
        if (base_len >= sizeof(base)) base_len = sizeof(base) - 1;
        strncpy(base, original, base_len);
        base[base_len] = '\0';
        sanitize_extension(dot, ext, sizeof(ext));
    } else {
        strncpy(base, original, sizeof(base) - 1);
        base[sizeof(base) - 1] = '\0';
        ext[0] = '\0';
    }

    char slug[256];
    slugify_text(base, slug, sizeof(slug));
    if (!slug[0]) {
        strncpy(slug, fallback ? fallback : "video", sizeof(slug) - 1);
        slug[sizeof(slug) - 1] = '\0';
    }

    if (ext[0]) {
        snprintf(output, size, "%s%s", slug, ext);
    } else {
        snprintf(output, size, "%s", slug);
    }
}

/*
 * 동일 디렉토리 내에서 파일명이 고유하도록 보장
 */
static inline void ensure_unique_filename(const char *dir,
                                          char *filename,
                                          size_t filename_size) {
    if (!dir || !filename || !*filename) return;

    char candidate[512];
    char base[256];
    char ext[64];
    const char *dot = strrchr(filename, '.');
    if (dot && dot != filename) {
        size_t base_len = (size_t)(dot - filename);
        if (base_len >= sizeof(base)) base_len = sizeof(base) - 1;
        strncpy(base, filename, base_len);
        base[base_len] = '\0';
        strncpy(ext, dot, sizeof(ext) - 1);
        ext[sizeof(ext) - 1] = '\0';
    } else {
        strncpy(base, filename, sizeof(base) - 1);
        base[sizeof(base) - 1] = '\0';
        ext[0] = '\0';
    }

    int counter = 0;
    while (counter < 10000) {
        char name[256];
        if (counter == 0) {
            snprintf(name, sizeof(name), "%s%s", base, ext);
        } else {
            snprintf(name, sizeof(name), "%s-%d%s", base, counter, ext);
        }

        if (platform_path_join(dir, name, candidate, sizeof(candidate)) != 0) {
            break;
        }
        if (!platform_file_exists(candidate)) {
            strncpy(filename, name, filename_size - 1);
            filename[filename_size - 1] = '\0';
            break;
        }
        counter++;
    }
}

#endif // PATH_UTILS_H
