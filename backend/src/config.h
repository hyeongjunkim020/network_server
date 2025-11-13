/*
 * Server Configuration Constants
 * Cross-platform version (Windows, macOS, Linux)
 */

#ifndef CONFIG_H
#define CONFIG_H

// Server configuration
#define DEFAULT_PORT 8080
#define MAX_CLIENTS 100
#define BUFFER_SIZE 16384

// Paths
#define DEFAULT_DB_PATH "database.db"
#define DEFAULT_UPLOAD_DIR "../public/videos"
#define DEFAULT_THUMBNAIL_DIR "../public/thumbnails"

// Security
#define DEFAULT_JWT_EXPIRY 86400  // 24 hours in seconds
#define DEFAULT_SESSION_TIMEOUT 7200  // 2 hours in seconds
#define DEFAULT_BCRYPT_ROUNDS 12

// Rate limiting
#define DEFAULT_RATE_LIMIT_WINDOW 60  // seconds
#define DEFAULT_RATE_LIMIT_MAX 100    // requests per window

#endif // CONFIG_H
