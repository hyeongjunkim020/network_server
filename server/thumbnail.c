#include "thumbnail.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define popen _popen
#define pclose _pclose
#endif

// Get video duration in seconds using FFmpeg
static int get_video_duration(const char* video_path) {
    char command[2048];
    char buffer[512];
    int duration = -1;

    // FFmpeg command to get duration
    snprintf(command, sizeof(command),
            "ffprobe -v error -show_entries format=duration -of default=noprint_wrappers=1:nokey=1 \"%s\" 2>&1",
            video_path);

    FILE* pipe = popen(command, "r");
    if (pipe == NULL) {
        fprintf(stderr, "Error: Failed to execute FFprobe command\n");
        return -1;
    }

    // Read the duration from output
    if (fgets(buffer, sizeof(buffer), pipe) != NULL) {
        float duration_float = atof(buffer);
        duration = (int)duration_float;
    }

    pclose(pipe);
    return duration;
}

// Generate thumbnail from video file at 50% duration (middle of video)
int generate_thumbnail(const char* video_path, const char* thumbnail_path) {
    return generate_thumbnail_at_time(video_path, thumbnail_path, 0);
}

// Generate thumbnail at specific time (in seconds)
// If time_seconds is 0, extracts from 50% of video duration (middle of video)
int generate_thumbnail_at_time(const char* video_path, const char* thumbnail_path, int time_seconds) {
    char command[2048];
    int result;
    int extract_time;

    // Check if FFmpeg is available
    FILE* test = popen("ffmpeg -version 2>&1", "r");
    if (test == NULL) {
        fprintf(stderr, "Error: FFmpeg not found\n");
        return -1;
    }
    pclose(test);

    // Determine extraction time
    if (time_seconds > 0) {
        // Use specified time
        extract_time = time_seconds;
    } else {
        // Get video duration and extract from middle (50%)
        int duration = get_video_duration(video_path);
        if (duration > 0) {
            extract_time = duration / 2;  // Middle of video
            printf("Video duration: %d seconds, extracting thumbnail at %d seconds (50%%)\n",
                   duration, extract_time);
        } else {
            // Fallback: extract at 5 seconds if duration cannot be determined
            extract_time = 5;
            printf("Warning: Could not determine video duration, extracting at 5 seconds\n");
        }
    }

    // Build FFmpeg command to extract frame at calculated time
    snprintf(command, sizeof(command),
            "ffmpeg -y -ss %d -i \"%s\" -vframes 1 -q:v 2 \"%s\" 2>&1",
            extract_time, video_path, thumbnail_path);

    // Execute FFmpeg command
    FILE* pipe = popen(command, "r");
    if (pipe == NULL) {
        fprintf(stderr, "Error: Failed to execute FFmpeg command\n");
        return -1;
    }

    // Read output (for debugging, optional)
    char buffer[256];
    while (fgets(buffer, sizeof(buffer), pipe) != NULL) {
        // You can log this if needed
        // fprintf(stderr, "%s", buffer);
    }

    result = pclose(pipe);

    if (result != 0) {
        fprintf(stderr, "Error: FFmpeg command failed with code %d\n", result);
        return -1;
    }

    printf("Thumbnail generated successfully: %s\n", thumbnail_path);
    return 0;
}
