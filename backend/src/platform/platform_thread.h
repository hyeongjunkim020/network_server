#ifndef PLATFORM_THREAD_H
#define PLATFORM_THREAD_H

#ifdef _WIN32
    #include <windows.h>
#else
    #include <pthread.h>
    #include <unistd.h>
#endif

// ============================================================================
// 뮤텍스 (Mutex) 추상화
// ============================================================================

typedef struct platform_mutex_s {
#ifdef _WIN32
    CRITICAL_SECTION cs;
#else
    pthread_mutex_t mutex;
#endif
} platform_mutex_t;

/**
 * 뮤텍스 초기화
 *
 * @param mtx 뮤텍스 포인터
 * @return 0 성공, -1 실패
 */
int platform_mutex_init(platform_mutex_t *mtx);

/**
 * 뮤텍스 잠금
 *
 * @param mtx 뮤텍스 포인터
 */
void platform_mutex_lock(platform_mutex_t *mtx);

/**
 * 뮤텍스 해제
 *
 * @param mtx 뮤텍스 포인터
 */
void platform_mutex_unlock(platform_mutex_t *mtx);

/**
 * 뮤텍스 파괴
 *
 * @param mtx 뮤텍스 포인터
 */
void platform_mutex_destroy(platform_mutex_t *mtx);

// ============================================================================
// 스레드 (Thread) 추상화
// ============================================================================

typedef struct platform_thread_s {
#ifdef _WIN32
    HANDLE handle;
    DWORD thread_id;
#else
    pthread_t thread;
#endif
} platform_thread_t;

/**
 * 스레드 시작 함수 타입
 * Windows: DWORD WINAPI func(LPVOID param)
 * POSIX: void* func(void* param)
 */
#ifdef _WIN32
    typedef DWORD (WINAPI *platform_thread_func_t)(void *);
    #define PLATFORM_THREAD_RETURN DWORD
    #define PLATFORM_THREAD_CALL WINAPI
    #define PLATFORM_THREAD_RETURN_VALUE 0
#else
    typedef void* (*platform_thread_func_t)(void *);
    #define PLATFORM_THREAD_RETURN void*
    #define PLATFORM_THREAD_CALL
    #define PLATFORM_THREAD_RETURN_VALUE NULL
#endif

/**
 * 스레드 생성
 *
 * @param thread 스레드 구조체 포인터
 * @param start_routine 스레드 함수
 * @param arg 스레드 함수 인자
 * @return 0 성공, -1 실패
 */
int platform_thread_create(platform_thread_t *thread,
                          platform_thread_func_t start_routine,
                          void *arg);

/**
 * 스레드 종료 대기 (join)
 *
 * @param thread 스레드 구조체 포인터
 * @return 0 성공, -1 실패
 */
int platform_thread_join(platform_thread_t *thread);

/**
 * 스레드 분리 (detach)
 *
 * @param thread 스레드 구조체 포인터
 * @return 0 성공, -1 실패
 */
int platform_thread_detach(platform_thread_t *thread);

/**
 * 현재 스레드 ID 가져오기
 *
 * @return 스레드 ID
 */
unsigned long platform_thread_get_current_id(void);

/**
 * 밀리초 단위 슬립
 *
 * @param milliseconds 대기 시간 (밀리초)
 */
void platform_sleep_ms(int milliseconds);

/**
 * 초 단위 슬립
 *
 * @param seconds 대기 시간 (초)
 */
void platform_sleep_s(int seconds);

// ============================================================================
// 조건 변수 (Condition Variable) 추상화
// ============================================================================

typedef struct platform_cond_s {
#ifdef _WIN32
    CONDITION_VARIABLE cv;
#else
    pthread_cond_t cond;
#endif
} platform_cond_t;

/**
 * 조건 변수 초기화
 *
 * @param cond 조건 변수 포인터
 * @return 0 성공, -1 실패
 */
int platform_cond_init(platform_cond_t *cond);

/**
 * 조건 변수 대기
 *
 * @param cond 조건 변수 포인터
 * @param mtx 뮤텍스 포인터
 * @return 0 성공, -1 실패
 */
int platform_cond_wait(platform_cond_t *cond, platform_mutex_t *mtx);

/**
 * 조건 변수 신호 보내기 (하나의 스레드 깨우기)
 *
 * @param cond 조건 변수 포인터
 * @return 0 성공, -1 실패
 */
int platform_cond_signal(platform_cond_t *cond);

/**
 * 조건 변수 브로드캐스트 (모든 스레드 깨우기)
 *
 * @param cond 조건 변수 포인터
 * @return 0 성공, -1 실패
 */
int platform_cond_broadcast(platform_cond_t *cond);

/**
 * 조건 변수 파괴
 *
 * @param cond 조건 변수 포인터
 */
void platform_cond_destroy(platform_cond_t *cond);

#endif // PLATFORM_THREAD_H
