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
#define DEFAULT_TEMP_UPLOAD_DIR "../data/.tmp"  // Phase 5.3: 임시 업로드 디렉토리

// Security
#define DEFAULT_JWT_EXPIRY 86400  // 24 hours in seconds
#define DEFAULT_SESSION_TIMEOUT 7200  // 2 hours in seconds
#define DEFAULT_BCRYPT_ROUNDS 12

// Logging defaults
#define DEFAULT_LOG_LEVEL 1  // LOG_LEVEL_INFO
#define DEFAULT_LOG_FILE "../logs/server.log"
#define DEFAULT_LOG_MAX_SIZE (10 * 1024 * 1024)  // 10MB
#define DEFAULT_LOG_BACKUP_COUNT 5

// QUIC/HTTP3 Configuration
#ifdef ENABLE_QUIC
#define DEFAULT_QUIC_PORT 8443
#define QUIC_MAX_STREAMS 100
#define QUIC_MAX_DATA 1048576           // 1MB max data per connection
#define QUIC_MAX_STREAM_DATA 262144     // 256KB max data per stream
#define QUIC_IDLE_TIMEOUT 30000         // 30 seconds in milliseconds
#define QUIC_MAX_UDP_PAYLOAD 1350       // Max UDP payload size
#define QUIC_INITIAL_RTT 333            // Initial RTT estimate in ms
#define QUIC_ACK_DELAY_EXPONENT 3
#define QUIC_MAX_ACK_DELAY 25           // ms
#define QUIC_ACTIVE_CONN_ID_LIMIT 2

// HTTP/3 Configuration
#define HTTP3_MAX_HEADER_LIST_SIZE 8192
#define HTTP3_QPACK_MAX_TABLE_CAPACITY 4096
#define HTTP3_QPACK_BLOCKED_STREAMS 100

// 0-RTT Configuration
#define QUIC_ENABLE_0RTT 1
#define QUIC_SESSION_TICKET_LIFETIME 86400  // 24 hours

// Congestion Control
#define QUIC_CC_ALGO_CUBIC 0
#define QUIC_CC_ALGO_BBR 1
#define DEFAULT_QUIC_CC_ALGO QUIC_CC_ALGO_BBR

// Connection Migration
#define QUIC_ENABLE_MIGRATION 1
#define QUIC_MAX_PATH_VALIDATION_TIMEOUT 10000  // 10 seconds

// Safety Limits (to prevent infinite loops and memory exhaustion)
#define QUIC_MAX_WRITE_LOOP_ITERATIONS 1000
#define QUIC_WRITE_MORE_WARNING_THRESHOLD 100
#define QUIC_MAX_RECV_BUFFER_SIZE (16 * 1024 * 1024)  // 16MB max receive buffer
#define QUIC_MAX_SEND_BUFFER_SIZE (16 * 1024 * 1024)  // 16MB max send buffer
#define QUIC_IDLE_CONNECTION_TIMEOUT_SEC 30           // 30 seconds idle timeout
#define QUIC_MAX_REQUEST_BODY_SIZE (2ULL * 1024 * 1024 * 1024) // 2GB max request body

// HTTP/3 Buffer Sizes (for heap allocation)
#define HTTP3_VIDEO_LIST_BUFFER 65536
#define HTTP3_FILE_TRANSFER_BUFFER 65536

// File Streaming Configuration (async chunked transfer)
#define QUIC_FILE_CHUNK_SIZE (256 * 1024)  /* 256KB chunk for file streaming */
#endif // ENABLE_QUIC

#endif // CONFIG_H
