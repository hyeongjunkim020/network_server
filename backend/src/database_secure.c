/*
 * Database Secure Session Functions
 * Additional security functions for session and user management
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include "database.h"
#include "auth.h"

// External database connection
extern sqlite3 *db_connection;

// External mutex
#ifdef _WIN32
#include <windows.h>
extern CRITICAL_SECTION db_mutex;
#else
#include <pthread.h>
extern pthread_mutex_t db_mutex;
#endif

/*
 * Save session to database
 */
int db_save_session(const session_t *session) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!session || !db_connection) return -1;

    const char *sql = "INSERT OR REPLACE INTO sessions (session_id, user_id, created_at, expires_at) "
                      "VALUES (?, ?, ?, ?)";

#ifdef _WIN32
    EnterCriticalSection(&db_mutex);
#else
    pthread_mutex_lock(&db_mutex);
#endif

    if (sqlite3_prepare_v2(db_connection, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db_connection));
        goto cleanup;
    }

    sqlite3_bind_text(stmt, 1, session->session_id, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, session->user_id);
    sqlite3_bind_int64(stmt, 3, session->created_at);
    sqlite3_bind_int64(stmt, 4, session->expires_at);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
        printf("Session saved: %s for user %d\n", session->session_id, session->user_id);
    } else {
        fprintf(stderr, "Failed to save session: %s\n", sqlite3_errmsg(db_connection));
    }

    sqlite3_finalize(stmt);

cleanup:
#ifdef _WIN32
    LeaveCriticalSection(&db_mutex);
#else
    pthread_mutex_unlock(&db_mutex);
#endif

    return ret;
}

/*
 * Load session from database
 */
int db_load_session(const char *session_id, session_t *session) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!session_id || !session || !db_connection) return -1;

    const char *sql = "SELECT session_id, user_id, created_at, expires_at "
                      "FROM sessions WHERE session_id = ?";

#ifdef _WIN32
    EnterCriticalSection(&db_mutex);
#else
    pthread_mutex_lock(&db_mutex);
#endif

    if (sqlite3_prepare_v2(db_connection, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db_connection));
        goto cleanup;
    }

    sqlite3_bind_text(stmt, 1, session_id, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        strncpy(session->session_id, (const char *)sqlite3_column_text(stmt, 0), 64);
        session->session_id[64] = '\0';
        session->user_id = sqlite3_column_int(stmt, 1);
        session->created_at = sqlite3_column_int64(stmt, 2);
        session->expires_at = sqlite3_column_int64(stmt, 3);

        // Get user admin status
        sqlite3_stmt *user_stmt;
        const char *user_sql = "SELECT is_admin FROM users WHERE user_id = ?";
        if (sqlite3_prepare_v2(db_connection, user_sql, -1, &user_stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(user_stmt, 1, session->user_id);
            if (sqlite3_step(user_stmt) == SQLITE_ROW) {
                session->is_admin = sqlite3_column_int(user_stmt, 0);
            }
            sqlite3_finalize(user_stmt);
        }

        ret = 0;
    }

    sqlite3_finalize(stmt);

cleanup:
#ifdef _WIN32
    LeaveCriticalSection(&db_mutex);
#else
    pthread_mutex_unlock(&db_mutex);
#endif

    return ret;
}

/*
 * Delete session from database
 */
int db_delete_session(const char *session_id) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!session_id || !db_connection) return -1;

    const char *sql = "DELETE FROM sessions WHERE session_id = ?";

#ifdef _WIN32
    EnterCriticalSection(&db_mutex);
#else
    pthread_mutex_lock(&db_mutex);
#endif

    if (sqlite3_prepare_v2(db_connection, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db_connection));
        goto cleanup;
    }

    sqlite3_bind_text(stmt, 1, session_id, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
    }

    sqlite3_finalize(stmt);

cleanup:
#ifdef _WIN32
    LeaveCriticalSection(&db_mutex);
#else
    pthread_mutex_unlock(&db_mutex);
#endif

    return ret;
}

/*
 * Cleanup expired sessions
 */
int db_cleanup_expired_sessions(void) {
    char *err_msg = NULL;
    int ret = -1;

    if (!db_connection) return -1;

    const char *sql = "DELETE FROM sessions WHERE expires_at < datetime('now')";

#ifdef _WIN32
    EnterCriticalSection(&db_mutex);
#else
    pthread_mutex_lock(&db_mutex);
#endif

    if (sqlite3_exec(db_connection, sql, NULL, NULL, &err_msg) == SQLITE_OK) {
        ret = 0;
        printf("Expired sessions cleaned up\n");
    } else {
        fprintf(stderr, "Failed to cleanup sessions: %s\n", err_msg);
        sqlite3_free(err_msg);
    }

#ifdef _WIN32
    LeaveCriticalSection(&db_mutex);
#else
    pthread_mutex_unlock(&db_mutex);
#endif

    return ret;
}

/*
 * Get user by username with password hash
 */
int db_get_user_by_username(const char *username, int *user_id, char *password_hash, size_t hash_size, int *is_admin) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!username || !db_connection) return -1;

    const char *sql = "SELECT user_id, password, is_admin FROM users WHERE username = ?";

#ifdef _WIN32
    EnterCriticalSection(&db_mutex);
#else
    pthread_mutex_lock(&db_mutex);
#endif

    if (sqlite3_prepare_v2(db_connection, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db_connection));
        goto cleanup;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        if (user_id) *user_id = sqlite3_column_int(stmt, 0);
        if (password_hash) {
            const char *hash = (const char *)sqlite3_column_text(stmt, 1);
            if (hash) {
                strncpy(password_hash, hash, hash_size - 1);
                password_hash[hash_size - 1] = '\0';
            }
        }
        if (is_admin) *is_admin = sqlite3_column_int(stmt, 2);
        ret = 0;
    }

    sqlite3_finalize(stmt);

cleanup:
#ifdef _WIN32
    LeaveCriticalSection(&db_mutex);
#else
    pthread_mutex_unlock(&db_mutex);
#endif

    return ret;
}

/*
 * Update user password hash
 */
int db_update_user_password_hash(int user_id, const char *password_hash) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!password_hash || !db_connection) return -1;

    const char *sql = "UPDATE users SET password = ? WHERE user_id = ?";

#ifdef _WIN32
    EnterCriticalSection(&db_mutex);
#else
    pthread_mutex_lock(&db_mutex);
#endif

    if (sqlite3_prepare_v2(db_connection, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db_connection));
        goto cleanup;
    }

    sqlite3_bind_text(stmt, 1, password_hash, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, user_id);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        ret = 0;
        printf("Password hash updated for user %d\n", user_id);
    }

    sqlite3_finalize(stmt);

cleanup:
#ifdef _WIN32
    LeaveCriticalSection(&db_mutex);
#else
    pthread_mutex_unlock(&db_mutex);
#endif

    return ret;
}

/*
 * Get user by ID
 */
int db_get_user_by_id(int user_id, char *username, size_t username_size, char *password_hash, size_t hash_size, int *is_admin) {
    sqlite3_stmt *stmt;
    int ret = -1;

    if (!db_connection) return -1;

    const char *sql = "SELECT username, password, is_admin FROM users WHERE user_id = ?";

#ifdef _WIN32
    EnterCriticalSection(&db_mutex);
#else
    pthread_mutex_lock(&db_mutex);
#endif

    if (sqlite3_prepare_v2(db_connection, sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db_connection));
        goto cleanup;
    }

    sqlite3_bind_int(stmt, 1, user_id);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        if (username) {
            const char *name = (const char *)sqlite3_column_text(stmt, 0);
            if (name) {
                strncpy(username, name, username_size - 1);
                username[username_size - 1] = '\0';
            }
        }
        if (password_hash) {
            const char *hash = (const char *)sqlite3_column_text(stmt, 1);
            if (hash) {
                strncpy(password_hash, hash, hash_size - 1);
                password_hash[hash_size - 1] = '\0';
            }
        }
        if (is_admin) *is_admin = sqlite3_column_int(stmt, 2);
        ret = 0;
    }

    sqlite3_finalize(stmt);

cleanup:
#ifdef _WIN32
    LeaveCriticalSection(&db_mutex);
#else
    pthread_mutex_unlock(&db_mutex);
#endif

    return ret;
}