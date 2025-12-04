/*
 * Centralized Logging System
 * Cross-platform version (Windows, macOS, Linux)
 *
 * Features:
 * - Log level filtering (DEBUG, INFO, WARN, ERROR, FATAL)
 * - Category-based organization
 * - Thread-safe file/console output
 * - File rotation support
 * - Conditional compilation for DEBUG builds
 */

#ifndef LOGGER_H
#define LOGGER_H

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stddef.h>

/* ============================================
 * Log Level Definitions
 * ============================================ */
typedef enum {
    LOG_LEVEL_DEBUG = 0,   /* Development debugging info */
    LOG_LEVEL_INFO  = 1,   /* General informational messages */
    LOG_LEVEL_WARN  = 2,   /* Warnings (recoverable) */
    LOG_LEVEL_ERROR = 3,   /* Errors (function failure) */
    LOG_LEVEL_FATAL = 4,   /* Fatal errors (server must stop) */
    LOG_LEVEL_NONE  = 5    /* Disable all logging */
} log_level_t;

/* ============================================
 * Log Category Definitions (Module Identification)
 * ============================================ */
typedef enum {
    LOG_CAT_GENERAL = 0,   /* General/uncategorized */
    LOG_CAT_SERVER,        /* Server core */
    LOG_CAT_AUTH,          /* Authentication/Security */
    LOG_CAT_DATABASE,      /* Database operations */
    LOG_CAT_DB_POOL,       /* Database connection pool */
    LOG_CAT_QUIC,          /* QUIC protocol */
    LOG_CAT_HTTP3,         /* HTTP/3 handler */
    LOG_CAT_THUMBNAIL,     /* Thumbnail processing */
    LOG_CAT_UPLOAD,        /* Upload/multipart */
    LOG_CAT_API,           /* API handlers */
    LOG_CAT_SCAN,          /* Video scanning */
    LOG_CAT_SESSION,       /* Session management */
    LOG_CAT_CONFIG,        /* Configuration */
    LOG_CAT_ADMIN,         /* Admin operations */
    LOG_CAT_MAX
} log_category_t;

/* ============================================
 * Logger Configuration Structure
 * ============================================ */
typedef struct {
    log_level_t min_level;         /* Minimum output level */
    bool enable_console;           /* Output to stdout/stderr */
    bool enable_file;              /* Output to file */
    char log_file_path[256];       /* Log file path */
    size_t max_file_size;          /* Max file size in bytes */
    int backup_count;              /* Number of backup files */
    bool include_timestamp;        /* Include timestamp */
    bool include_thread_id;        /* Include thread ID */
    bool include_category;         /* Include category name */
    bool include_source_location;  /* Include file:line */
    bool include_milliseconds;     /* Include milliseconds in timestamp */
    bool use_color;                /* Use ANSI colors in console */
} logger_config_t;

/* ============================================
 * Initialization and Cleanup
 * ============================================ */

/**
 * Initialize the logging system
 *
 * @param config Logger configuration (NULL for defaults)
 * @return 0 on success, -1 on failure
 */
int logger_init(const logger_config_t *config);

/**
 * Cleanup the logging system
 */
void logger_cleanup(void);

/**
 * Set runtime log level
 *
 * @param level New minimum log level
 * @return 0 on success, -1 on invalid level
 */
int logger_set_level(log_level_t level);

/**
 * Get current log level
 *
 * @return Current minimum log level
 */
log_level_t logger_get_level(void);

/**
 * Parse log level from string
 *
 * @param str Level string (debug, info, warn, error, fatal, none)
 * @return Corresponding log_level_t, or LOG_LEVEL_INFO if unknown
 */
log_level_t logger_parse_level(const char *str);

/**
 * Get log level name string
 *
 * @param level Log level
 * @return String representation of the level
 */
const char* logger_level_name(log_level_t level);

/**
 * Get category name string
 *
 * @param cat Log category
 * @return String representation of the category
 */
const char* logger_category_name(log_category_t cat);

/* ============================================
 * Core Logging Functions (Internal)
 * ============================================ */

/**
 * Core log function with full parameters
 *
 * @param level Log level
 * @param cat Log category
 * @param file Source file name
 * @param line Source line number
 * @param func Function name
 * @param fmt Format string
 * @param ... Format arguments
 */
void logger_log(log_level_t level, log_category_t cat,
                const char *file, int line, const char *func,
                const char *fmt, ...);

/**
 * Core log function with va_list
 */
void logger_log_v(log_level_t level, log_category_t cat,
                  const char *file, int line, const char *func,
                  const char *fmt, va_list args);

/* ============================================
 * Convenience Macros (with file/line auto-inclusion)
 * ============================================ */

#define LOG_DEBUG(cat, fmt, ...) \
    logger_log(LOG_LEVEL_DEBUG, (cat), __FILE__, __LINE__, __func__, (fmt), ##__VA_ARGS__)

#define LOG_INFO(cat, fmt, ...) \
    logger_log(LOG_LEVEL_INFO, (cat), __FILE__, __LINE__, __func__, (fmt), ##__VA_ARGS__)

#define LOG_WARN(cat, fmt, ...) \
    logger_log(LOG_LEVEL_WARN, (cat), __FILE__, __LINE__, __func__, (fmt), ##__VA_ARGS__)

#define LOG_ERROR(cat, fmt, ...) \
    logger_log(LOG_LEVEL_ERROR, (cat), __FILE__, __LINE__, __func__, (fmt), ##__VA_ARGS__)

#define LOG_FATAL(cat, fmt, ...) \
    logger_log(LOG_LEVEL_FATAL, (cat), __FILE__, __LINE__, __func__, (fmt), ##__VA_ARGS__)

/* ============================================
 * Default Category Macros
 * Define LOG_CAT_DEFAULT before including logger.h
 * in each source file for simplified logging
 * ============================================ */

#ifndef LOG_CAT_DEFAULT
#define LOG_CAT_DEFAULT LOG_CAT_GENERAL
#endif

/* Simplified macros using default category */
#define log_debug(fmt, ...) LOG_DEBUG(LOG_CAT_DEFAULT, fmt, ##__VA_ARGS__)
#define log_info(fmt, ...)  LOG_INFO(LOG_CAT_DEFAULT, fmt, ##__VA_ARGS__)
#define log_warn(fmt, ...)  LOG_WARN(LOG_CAT_DEFAULT, fmt, ##__VA_ARGS__)
#define log_error(fmt, ...) LOG_ERROR(LOG_CAT_DEFAULT, fmt, ##__VA_ARGS__)
#define log_fatal(fmt, ...) LOG_FATAL(LOG_CAT_DEFAULT, fmt, ##__VA_ARGS__)

/* ============================================
 * Conditional Compilation (DEBUG-only logging)
 * ============================================ */

#ifdef DEBUG
#define LOG_DEBUG_ONLY(cat, fmt, ...) LOG_DEBUG(cat, fmt, ##__VA_ARGS__)
#define log_debug_only(fmt, ...) log_debug(fmt, ##__VA_ARGS__)
#else
#define LOG_DEBUG_ONLY(cat, fmt, ...) ((void)0)
#define log_debug_only(fmt, ...) ((void)0)
#endif

/* ============================================
 * Default Configuration Helper
 * ============================================ */

/**
 * Get default logger configuration
 * Uses DEBUG/Release appropriate settings
 *
 * @return Default configuration structure
 */
static inline logger_config_t logger_default_config(void) {
    logger_config_t cfg = {0};

    cfg.min_level = LOG_LEVEL_INFO;
    cfg.enable_console = true;
    cfg.enable_file = false;
    cfg.max_file_size = 10 * 1024 * 1024;  /* 10MB */
    cfg.backup_count = 5;
    cfg.include_timestamp = true;

#ifdef DEBUG
    /* Debug build: detailed format */
    cfg.include_thread_id = true;
    cfg.include_category = true;
    cfg.include_source_location = true;
    cfg.include_milliseconds = true;
    cfg.use_color = true;
#else
    /* Release build: simple format */
    cfg.include_thread_id = false;
    cfg.include_category = false;
    cfg.include_source_location = false;
    cfg.include_milliseconds = false;
    cfg.use_color = false;
#endif

    return cfg;
}

#endif /* LOGGER_H */
