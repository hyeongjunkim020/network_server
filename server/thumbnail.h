#ifndef THUMBNAIL_H
#define THUMBNAIL_H

// Generate thumbnail from video file
// Returns 0 on success, -1 on failure
int generate_thumbnail(const char* video_path, const char* thumbnail_path);

// Generate thumbnail at specific time (in seconds)
int generate_thumbnail_at_time(const char* video_path, const char* thumbnail_path, int time_seconds);

#endif // THUMBNAIL_H
