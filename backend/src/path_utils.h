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

#endif // PATH_UTILS_H
