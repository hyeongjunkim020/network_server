/*
 * Centralized Logging System Implementation
 * Cross-platform version (Windows, macOS, Linux)
 */

#include "logger.h"
#include "platform/platform_thread.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define localtime_r(t, tm) localtime_s(tm, t)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#else
#include <sys/time.h>
#include <unistd.h>
#endif

/* ============================================
 * Global Logger State
 * ============================================ */
static struct {
    logger_config_t config;
    FILE *log_file;
    platform_mutex_t mutex;
    bool initialized;
    size_t current_file_size;
} g_logger = {0};

/* ============================================
 * String Constants
 * ============================================ */

/* Level strings */
static const char* level_strings[] = {
    "DEBUG", "INFO", "WARN", "ERROR", "FATAL", "NONE"
};

/* Category strings */
static const char* category_strings[] = {
    "GENERAL",
    "SERVER",
    "AUTH",
    "DATABASE",
    "DB_POOL",
    "QUIC",
    "HTTP/3",
    "THUMBNAIL",
    "UPLOAD",
    "API",
    "SCAN",
    "SESSION",
    "CONFIG",
    "ADMIN"
};

/* ANSI color codes for console output */
static const char* level_colors[] = {
    "\033[36m",   /* DEBUG - Cyan */
    "\033[32m",   /* INFO - Green */
    "\033[33m",   /* WARN - Yellow */
    "\033[31m",   /* ERROR - Red */
    "\033[35m",   /* FATAL - Magenta */
    ""            /* NONE */
};
static const char* color_reset = "\033[0m";

/* ============================================
 * Helper Functions
 * ============================================ */

/**
 * Format timestamp with optional milliseconds
 */
static void format_timestamp(char *buf, size_t size, bool include_ms) {
#ifdef _WIN32
    SYSTEMTIME st;
    GetLocalTime(&st);
    if (include_ms) {
        snprintf(buf, size, "%04d-%02d-%02d %02d:%02d:%02d.%03d",
                 st.wYear, st.wMonth, st.wDay,
                 st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    } else {
        snprintf(buf, size, "%04d-%02d-%02d %02d:%02d:%02d",
                 st.wYear, st.wMonth, st.wDay,
                 st.wHour, st.wMinute, st.wSecond);
    }
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct tm tm;
    localtime_r(&tv.tv_sec, &tm);
    if (include_ms) {
        snprintf(buf, size, "%04d-%02d-%02d %02d:%02d:%02d.%03d",
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                 tm.tm_hour, tm.tm_min, tm.tm_sec, (int)(tv.tv_usec / 1000));
    } else {
        snprintf(buf, size, "%04d-%02d-%02d %02d:%02d:%02d",
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                 tm.tm_hour, tm.tm_min, tm.tm_sec);
    }
#endif
}

/**
 * Extract filename from full path
 */
static const char* basename_from_path(const char *filepath) {
    if (!filepath) return "unknown";

    const char *ptr = strrchr(filepath, '/');
    if (!ptr) ptr = strrchr(filepath, '\\');
    return ptr ? ptr + 1 : filepath;
}

/**
 * Get file size
 */
static size_t get_file_size(FILE *fp) {
    if (!fp) return 0;

    long current = ftell(fp);
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, current, SEEK_SET);

    return (size > 0) ? (size_t)size : 0;
}

/**
 * Rotate log file
 */
static void rotate_log_file(void) {
    if (!g_logger.log_file) return;

    fclose(g_logger.log_file);
    g_logger.log_file = NULL;

    char old_path[512], new_path[512];

    /* Shift backup files: .5 -> delete, .4 -> .5, ..., .1 -> .2 */
    for (int i = g_logger.config.backup_count; i >= 1; i--) {
        snprintf(old_path, sizeof(old_path), "%s.%d",
                 g_logger.config.log_file_path, i);
        if (i == g_logger.config.backup_count) {
            remove(old_path);
        } else {
            snprintf(new_path, sizeof(new_path), "%s.%d",
                     g_logger.config.log_file_path, i + 1);
            rename(old_path, new_path);
        }
    }

    /* Current file -> .1 */
    snprintf(new_path, sizeof(new_path), "%s.1",
             g_logger.config.log_file_path);
    rename(g_logger.config.log_file_path, new_path);

    /* Open new file */
    g_logger.log_file = fopen(g_logger.config.log_file_path, "a");
    g_logger.current_file_size = 0;
}

/**
 * Check if terminal supports colors
 */
static bool terminal_supports_color(void) {
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == INVALID_HANDLE_VALUE) return false;

    DWORD dwMode = 0;
    if (!GetConsoleMode(hOut, &dwMode)) return false;

    /* Try to enable virtual terminal processing */
    dwMode |= 0x0004;  /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */
    SetConsoleMode(hOut, dwMode);
    return true;
#else
    /* Check if stderr is a terminal */
    return isatty(fileno(stderr));
#endif
}

/* ============================================
 * Public API Implementation
 * ============================================ */

int logger_init(const logger_config_t *config) {
    if (g_logger.initialized) {
        return 0;  /* Already initialized */
    }

    /* Apply configuration */
    if (config) {
        memcpy(&g_logger.config, config, sizeof(logger_config_t));
    } else {
        /* Use default configuration */
        g_logger.config = logger_default_config();
    }

    /* Initialize mutex */
    if (platform_mutex_init(&g_logger.mutex) != 0) {
        fprintf(stderr, "[LOGGER] Failed to initialize mutex\n");
        return -1;
    }

    /* Check color support */
    if (g_logger.config.use_color && !terminal_supports_color()) {
        g_logger.config.use_color = false;
    }

    /* Open log file if enabled */
    if (g_logger.config.enable_file && g_logger.config.log_file_path[0]) {
        g_logger.log_file = fopen(g_logger.config.log_file_path, "a");
        if (!g_logger.log_file) {
            fprintf(stderr, "[LOGGER] Failed to open log file: %s\n",
                    g_logger.config.log_file_path);
            g_logger.config.enable_file = false;
        } else {
            g_logger.current_file_size = get_file_size(g_logger.log_file);
        }
    }

    g_logger.initialized = true;
    return 0;
}

void logger_cleanup(void) {
    if (!g_logger.initialized) return;

    platform_mutex_lock(&g_logger.mutex);
    {
        if (g_logger.log_file) {
            fflush(g_logger.log_file);
            fclose(g_logger.log_file);
            g_logger.log_file = NULL;
        }
    }
    platform_mutex_unlock(&g_logger.mutex);

    platform_mutex_destroy(&g_logger.mutex);
    g_logger.initialized = false;
}

int logger_set_level(log_level_t level) {
    if (level < LOG_LEVEL_DEBUG || level > LOG_LEVEL_NONE) {
        return -1;
    }
    g_logger.config.min_level = level;
    return 0;
}

log_level_t logger_get_level(void) {
    return g_logger.config.min_level;
}

log_level_t logger_parse_level(const char *str) {
    if (!str) return LOG_LEVEL_INFO;

#ifdef _WIN32
#define strcasecmp _stricmp
#endif

    if (strcasecmp(str, "debug") == 0) return LOG_LEVEL_DEBUG;
    if (strcasecmp(str, "info") == 0) return LOG_LEVEL_INFO;
    if (strcasecmp(str, "warn") == 0 || strcasecmp(str, "warning") == 0) return LOG_LEVEL_WARN;
    if (strcasecmp(str, "error") == 0) return LOG_LEVEL_ERROR;
    if (strcasecmp(str, "fatal") == 0) return LOG_LEVEL_FATAL;
    if (strcasecmp(str, "none") == 0 || strcasecmp(str, "off") == 0) return LOG_LEVEL_NONE;

    return LOG_LEVEL_INFO;  /* Default */
}

const char* logger_level_name(log_level_t level) {
    if (level >= LOG_LEVEL_DEBUG && level <= LOG_LEVEL_NONE) {
        return level_strings[level];
    }
    return "UNKNOWN";
}

const char* logger_category_name(log_category_t cat) {
    if (cat >= LOG_CAT_GENERAL && cat < LOG_CAT_MAX) {
        return category_strings[cat];
    }
    return "UNKNOWN";
}

void logger_log(log_level_t level, log_category_t cat,
                const char *file, int line, const char *func,
                const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    logger_log_v(level, cat, file, line, func, fmt, args);
    va_end(args);
}

void logger_log_v(log_level_t level, log_category_t cat,
                  const char *file, int line, const char *func,
                  const char *fmt, va_list args) {
    /* Level filtering */
    if (level < g_logger.config.min_level) {
        return;
    }

    /* Pre-initialization fallback */
    if (!g_logger.initialized) {
        vfprintf(stderr, fmt, args);
        fprintf(stderr, "\n");
        return;
    }

    /* Build message components */
    char timestamp[32] = "";
    char thread_str[24] = "";
    char location[128] = "";
    char message[4096];
    char full_line[8192];

    /* Timestamp */
    if (g_logger.config.include_timestamp) {
        format_timestamp(timestamp, sizeof(timestamp),
                        g_logger.config.include_milliseconds);
    }

    /* Thread ID */
    if (g_logger.config.include_thread_id) {
        snprintf(thread_str, sizeof(thread_str), "[T:%lu]",
                 (unsigned long)platform_thread_get_current_id());
    }

    /* Source location */
    if (g_logger.config.include_source_location && file) {
        snprintf(location, sizeof(location), " (%s:%d)",
                 basename_from_path(file), line);
    }
    (void)func;  /* Reserved for future use */

    /* Format message */
    vsnprintf(message, sizeof(message), fmt, args);

    /* Get level/category strings */
    const char *lvl_str = logger_level_name(level);
    const char *cat_str = logger_category_name(cat);

    platform_mutex_lock(&g_logger.mutex);
    {
        /* Console output (with optional colors) */
        if (g_logger.config.enable_console) {
            const char *color = "";
            const char *reset = "";

            if (g_logger.config.use_color && level < LOG_LEVEL_NONE) {
                color = level_colors[level];
                reset = color_reset;
            }

            if (g_logger.config.include_category) {
                fprintf(stderr, "%s%s %s%s[%s][%s]%s %s%s\n",
                        color,
                        timestamp,
                        thread_str,
                        "",  /* no color for brackets */
                        lvl_str, cat_str,
                        reset,
                        message,
                        location);
            } else {
                fprintf(stderr, "%s%s %s[%s]%s %s%s\n",
                        color,
                        timestamp,
                        thread_str,
                        lvl_str,
                        reset,
                        message,
                        location);
            }
            fflush(stderr);
        }

        /* File output (no colors) */
        if (g_logger.config.enable_file && g_logger.log_file) {
            int len;
            if (g_logger.config.include_category) {
                len = snprintf(full_line, sizeof(full_line),
                              "%s %s[%s][%s] %s%s\n",
                              timestamp,
                              thread_str,
                              lvl_str, cat_str,
                              message, location);
            } else {
                len = snprintf(full_line, sizeof(full_line),
                              "%s %s[%s] %s%s\n",
                              timestamp,
                              thread_str,
                              lvl_str,
                              message, location);
            }

            if (len > 0) {
                fwrite(full_line, 1, (size_t)len, g_logger.log_file);

                /* Flush on WARN or higher */
                if (level >= LOG_LEVEL_WARN) {
                    fflush(g_logger.log_file);
                }

                g_logger.current_file_size += (size_t)len;

                /* Check rotation */
                if (g_logger.config.max_file_size > 0 &&
                    g_logger.current_file_size >= g_logger.config.max_file_size) {
                    rotate_log_file();
                }
            }
        }
    }
    platform_mutex_unlock(&g_logger.mutex);
}
