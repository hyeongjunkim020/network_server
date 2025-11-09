/*
 * Configuration Header
 */

#ifndef CONFIG_H
#define CONFIG_H

#define DEFAULT_PORT 8080
#define VIDEO_DIR "../public/videos"
#define THUMBNAIL_DIR "../public/thumbnails"

// MySQL 설정
#define DB_HOST "localhost"
#define DB_USER "root"
#define DB_PASS ""
#define DB_NAME "ott_streaming"

// 설정 로드 함수
int load_config(const char *config_file);

#endif // CONFIG_H
