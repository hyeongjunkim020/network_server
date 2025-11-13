#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include "platform/platform_network.h"
#include "platform/platform_thread.h"
#include <stdbool.h>

// 작업 큐를 위한 작업 구조체
typedef struct task_s {
    socket_t client_socket;
    void (*function)(void*);  // 실행할 함수
    void *argument;           // 함수 인자
    struct task_s *next;      // 큐의 다음 작업
} task_t;

// 스레드 풀 구조체
typedef struct thread_pool_s {
    // 워커 스레드
    platform_thread_t *threads;
    int thread_count;

    // 작업 큐
    task_t *queue_head;
    task_t *queue_tail;
    int queue_size;
    int max_queue_size;

    // 동기화
    platform_mutex_t queue_mutex;
    platform_cond_t queue_not_empty;
    platform_cond_t queue_not_full;

    // 풀 상태
    bool shutdown;
    bool immediate_shutdown;

    // 통계
    int tasks_completed;
    int tasks_rejected;
} thread_pool_t;

// 스레드 풀 관리 함수
thread_pool_t* thread_pool_create(int num_threads, int queue_size);
void thread_pool_destroy(thread_pool_t *pool, bool graceful);

// 작업 제출
int thread_pool_submit(thread_pool_t *pool, socket_t client_socket);
int thread_pool_submit_task(thread_pool_t *pool, void (*function)(void*), void *argument);

// 통계
int thread_pool_get_queue_size(thread_pool_t *pool);
int thread_pool_get_active_threads(thread_pool_t *pool);
void thread_pool_get_stats(thread_pool_t *pool, int *completed, int *rejected);

// 모든 작업 완료 대기
void thread_pool_wait(thread_pool_t *pool);

#endif // THREAD_POOL_H