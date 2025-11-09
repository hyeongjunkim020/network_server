/*
 * Secure Thumbnail Generation
 * Fixed command injection vulnerability using safe process execution
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "thumbnail.h"
#include "auth.h"
#include "config.h"

/*
 * Execute ffmpeg/ffprobe safely without shell injection
 */
static int execute_ffmpeg_safe(const char **args, char *output, size_t output_size) {
    SECURITY_ATTRIBUTES sa;
    HANDLE hReadPipe, hWritePipe;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD bytesRead;
    char cmdline[2048] = "";

    // Build command line from arguments
    for (int i = 0; args[i] != NULL; i++) {
        if (i > 0) strcat(cmdline, " ");
        strcat(cmdline, "\"");
        strcat(cmdline, args[i]);
        strcat(cmdline, "\"");
    }

    // Create pipe for output
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = NULL;

    if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
        return -1;
    }

    // Set up process
    ZeroMemory(&si, sizeof(STARTUPINFOA));
    si.cb = sizeof(STARTUPINFOA);
    si.hStdOutput = hWritePipe;
    si.hStdError = hWritePipe;
    si.dwFlags |= STARTF_USESTDHANDLES;

    ZeroMemory(&pi, sizeof(PROCESS_INFORMATION));

    // Create process (no shell)
    if (!CreateProcessA(
        NULL,           // Application name
        cmdline,        // Command line
        NULL,           // Process attributes
        NULL,           // Thread attributes
        TRUE,           // Inherit handles
        CREATE_NO_WINDOW, // No console window
        NULL,           // Environment
        NULL,           // Current directory
        &si,            // Startup info
        &pi             // Process info
    )) {
        CloseHandle(hReadPipe);
        CloseHandle(hWritePipe);
        return -1;
    }

    // Close write end in parent
    CloseHandle(hWritePipe);

    // Read output
    if (output && output_size > 0) {
        DWORD totalRead = 0;
        char buffer[256];

        while (ReadFile(hReadPipe, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0) {
            buffer[bytesRead] = '\0';
            if (totalRead + bytesRead < output_size) {
                strcat(output, buffer);
                totalRead += bytesRead;
            }
        }
    }

    // Wait for process to finish
    WaitForSingleObject(pi.hProcess, 10000); // 10 second timeout

    // Get exit code
    DWORD exitCode;
    GetExitCodeProcess(pi.hProcess, &exitCode);

    // Cleanup
    CloseHandle(hReadPipe);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    return (exitCode == 0) ? 0 : -1;
}

/*
 * Get video duration safely
 */
int get_video_duration_safe(const char *video_path) {
    char safe_path[512];
    char output[1024] = "";

    // Validate and sanitize path
    if (!video_path || !is_safe_command_arg(video_path)) {
        fprintf(stderr, "Invalid video path\n");
        return -1;
    }

    // Validate file exists
    if (GetFileAttributesA(video_path) == INVALID_FILE_ATTRIBUTES) {
        fprintf(stderr, "Video file not found: %s\n", video_path);
        return -1;
    }

    // Build ffprobe command arguments
    const char *args[] = {
        "ffprobe",
        "-v", "error",
        "-show_entries", "format=duration",
        "-of", "default=noprint_wrappers=1:nokey=1",
        video_path,
        NULL
    };

    // Execute ffprobe safely
    if (execute_ffmpeg_safe(args, output, sizeof(output)) != 0) {
        fprintf(stderr, "Failed to get video duration\n");
        return -1;
    }

    // Parse duration
    float duration = atof(output);
    return (int)duration;
}

/*
 * Generate thumbnail safely
 */
int generate_thumbnail_safe(const char *video_path, const char *output_path, int time_offset) {
    char safe_video_path[512];
    char safe_output_path[512];
    char time_str[32];

    // Validate inputs
    if (!video_path || !output_path) {
        return -1;
    }

    // Sanitize paths
    if (sanitize_filename(video_path, safe_video_path, sizeof(safe_video_path)) != 0 &&
        validate_path(video_path, safe_video_path, sizeof(safe_video_path)) != 0) {
        fprintf(stderr, "Invalid video path\n");
        return -1;
    }

    if (sanitize_filename(output_path, safe_output_path, sizeof(safe_output_path)) != 0 &&
        validate_path(output_path, safe_output_path, sizeof(safe_output_path)) != 0) {
        fprintf(stderr, "Invalid output path\n");
        return -1;
    }

    // Format time offset
    snprintf(time_str, sizeof(time_str), "%d", time_offset);

    // Build ffmpeg command arguments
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

    // Execute ffmpeg safely
    if (execute_ffmpeg_safe(args, NULL, 0) != 0) {
        fprintf(stderr, "Failed to generate thumbnail\n");
        return -1;
    }

    printf("Thumbnail generated: %s\n", output_path);
    return 0;
}

/*
 * Generate thumbnail with automatic time selection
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

    // Get video duration
    duration = get_video_duration_safe(video_path);
    if (duration <= 0) {
        fprintf(stderr, "Failed to get video duration\n");
        return -1;
    }

    // Calculate time offset (10% of duration or 10 seconds)
    time_offset = (duration > 100) ? 10 : (duration / 10);

    // Extract filename without path
    const char *base = strrchr(video_path, '\\');
    if (!base) base = strrchr(video_path, '/');
    if (!base) base = video_path;
    else base++;

    strncpy(filename, base, sizeof(filename) - 1);
    filename[sizeof(filename) - 1] = '\0';

    // Remove extension
    ext = strrchr(filename, '.');
    if (ext) *ext = '\0';

    // Build thumbnail path
    snprintf(thumbnail_path, sizeof(thumbnail_path),
             "%s\\%s.jpg", thumbnail_dir, filename);

    // Generate thumbnail
    return generate_thumbnail_safe(video_path, thumbnail_path, time_offset);
}

/*
 * Batch thumbnail generation with safety checks
 */
int generate_thumbnails_batch(const char *video_dir, const char *thumbnail_dir) {
    WIN32_FIND_DATAA findData;
    HANDLE hFind;
    char search_path[512];
    char video_path[512];
    int count = 0;

    // Validate directories
    if (!video_dir || !thumbnail_dir) {
        return -1;
    }

    // Check directories exist
    if (GetFileAttributesA(video_dir) == INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesA(thumbnail_dir) == INVALID_FILE_ATTRIBUTES) {
        fprintf(stderr, "Directory not found\n");
        return -1;
    }

    // Search for video files
    const char *extensions[] = {".mp4", ".avi", ".mkv", ".webm", ".mov", NULL};

    for (int i = 0; extensions[i] != NULL; i++) {
        snprintf(search_path, sizeof(search_path), "%s\\*%s", video_dir, extensions[i]);

        hFind = FindFirstFileA(search_path, &findData);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    // Build full video path
                    snprintf(video_path, sizeof(video_path), "%s\\%s", video_dir, findData.cFileName);

                    // Generate thumbnail
                    if (generate_thumbnail_auto(video_path, thumbnail_dir) == 0) {
                        count++;
                    }
                }
            } while (FindNextFileA(hFind, &findData));

            FindClose(hFind);
        }
    }

    printf("Generated %d thumbnails\n", count);
    return count;
}