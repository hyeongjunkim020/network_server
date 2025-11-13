#include "platform_thread.h"
#include <stdio.h>

// ============================================================================
// 뮤텍스 구현
// ============================================================================

int platform_mutex_init(platform_mutex_t *mtx) {
    if (!mtx) return -1;

#ifdef _WIN32
    InitializeCriticalSection(&mtx->cs);
    return 0;
#else
    return pthread_mutex_init(&mtx->mutex, NULL) == 0 ? 0 : -1;
#endif
}

void platform_mutex_lock(platform_mutex_t *mtx) {
    if (!mtx) return;

#ifdef _WIN32
    EnterCriticalSection(&mtx->cs);
#else
    pthread_mutex_lock(&mtx->mutex);
#endif
}

void platform_mutex_unlock(platform_mutex_t *mtx) {
    if (!mtx) return;

#ifdef _WIN32
    LeaveCriticalSection(&mtx->cs);
#else
    pthread_mutex_unlock(&mtx->mutex);
#endif
}

void platform_mutex_destroy(platform_mutex_t *mtx) {
    if (!mtx) return;

#ifdef _WIN32
    DeleteCriticalSection(&mtx->cs);
#else
    pthread_mutex_destroy(&mtx->mutex);
#endif
}

// ============================================================================
// 스레드 구현
// ============================================================================

int platform_thread_create(platform_thread_t *thread,
                          platform_thread_func_t start_routine,
                          void *arg) {
    if (!thread || !start_routine) return -1;

#ifdef _WIN32
    thread->handle = CreateThread(
        NULL,                           // 보안 속성
        0,                              // 스택 크기 (기본값)
        (LPTHREAD_START_ROUTINE)start_routine,
        arg,                            // 인자
        0,                              // 생성 플래그
        &thread->thread_id              // 스레드 ID
    );

    return thread->handle != NULL ? 0 : -1;
#else
    return pthread_create(&thread->thread, NULL, start_routine, arg) == 0 ? 0 : -1;
#endif
}

int platform_thread_join(platform_thread_t *thread) {
    if (!thread) return -1;

#ifdef _WIN32
    if (thread->handle == NULL) return -1;
    DWORD result = WaitForSingleObject(thread->handle, INFINITE);
    CloseHandle(thread->handle);
    thread->handle = NULL;
    return result == WAIT_OBJECT_0 ? 0 : -1;
#else
    return pthread_join(thread->thread, NULL) == 0 ? 0 : -1;
#endif
}

int platform_thread_detach(platform_thread_t *thread) {
    if (!thread) return -1;

#ifdef _WIN32
    if (thread->handle == NULL) return -1;
    CloseHandle(thread->handle);
    thread->handle = NULL;
    return 0;
#else
    return pthread_detach(thread->thread) == 0 ? 0 : -1;
#endif
}

unsigned long platform_thread_get_current_id(void) {
#ifdef _WIN32
    return (unsigned long)GetCurrentThreadId();
#else
    return (unsigned long)pthread_self();
#endif
}

void platform_sleep_ms(int milliseconds) {
    if (milliseconds <= 0) return;

#ifdef _WIN32
    Sleep(milliseconds);
#else
    usleep(milliseconds * 1000);
#endif
}

void platform_sleep_s(int seconds) {
    if (seconds <= 0) return;

#ifdef _WIN32
    Sleep(seconds * 1000);
#else
    sleep(seconds);
#endif
}

// ============================================================================
// 조건 변수 구현
// ============================================================================

int platform_cond_init(platform_cond_t *cond) {
    if (!cond) return -1;

#ifdef _WIN32
    InitializeConditionVariable(&cond->cv);
    return 0;
#else
    return pthread_cond_init(&cond->cond, NULL) == 0 ? 0 : -1;
#endif
}

int platform_cond_wait(platform_cond_t *cond, platform_mutex_t *mtx) {
    if (!cond || !mtx) return -1;

#ifdef _WIN32
    return SleepConditionVariableCS(&cond->cv, &mtx->cs, INFINITE) ? 0 : -1;
#else
    return pthread_cond_wait(&cond->cond, &mtx->mutex) == 0 ? 0 : -1;
#endif
}

int platform_cond_signal(platform_cond_t *cond) {
    if (!cond) return -1;

#ifdef _WIN32
    WakeConditionVariable(&cond->cv);
    return 0;
#else
    return pthread_cond_signal(&cond->cond) == 0 ? 0 : -1;
#endif
}

int platform_cond_broadcast(platform_cond_t *cond) {
    if (!cond) return -1;

#ifdef _WIN32
    WakeAllConditionVariable(&cond->cv);
    return 0;
#else
    return pthread_cond_broadcast(&cond->cond) == 0 ? 0 : -1;
#endif
}

void platform_cond_destroy(platform_cond_t *cond) {
    if (!cond) return;

#ifdef _WIN32
    // Windows CONDITION_VARIABLE은 명시적 해제가 필요 없음
#else
    pthread_cond_destroy(&cond->cond);
#endif
}
