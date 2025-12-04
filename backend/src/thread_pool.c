#include "thread_pool.h"
#include "server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 로거 카테고리 기본값 설정 */
#define LOG_CAT_DEFAULT LOG_CAT_SERVER
#include "logger.h"

// 워커 스레드 함수
static void* thread_pool_worker(void *arg) {
    thread_pool_t *pool = (thread_pool_t*)arg;

    while (1) {
        platform_mutex_lock(&pool->queue_mutex);

        // 작업 또는 종료 신호 대기
        while (pool->queue_size == 0 && !pool->shutdown) {
            platform_cond_wait(&pool->queue_not_empty, &pool->queue_mutex);
        }

        // 종료 확인
        if (pool->shutdown) {
            if (pool->immediate_shutdown || pool->queue_size == 0) {
                platform_mutex_unlock(&pool->queue_mutex);
                break;
            }
        }

        // 큐에서 작업 가져오기
        task_t *task = pool->queue_head;
        if (task == NULL) {
            platform_mutex_unlock(&pool->queue_mutex);
            continue;
        }

        pool->queue_head = task->next;
        if (pool->queue_head == NULL) {
            pool->queue_tail = NULL;
        }
        pool->queue_size--;

        // 큐가 가득 차지 않았음을 알림
        platform_cond_signal(&pool->queue_not_full);
        platform_mutex_unlock(&pool->queue_mutex);

        // 작업 실행
        if (task->function) {
            task->function(task->argument);
        } else {
            // 기본값: 클라이언트 연결 처리
            handle_client_secure((void*)(intptr_t)task->client_socket);
        }

        // 통계 업데이트
        platform_mutex_lock(&pool->queue_mutex);
        pool->tasks_completed++;
        platform_mutex_unlock(&pool->queue_mutex);

        // 작업 메모리 해제
        free(task);
    }

    return NULL;
}

// 새 스레드 풀 생성
thread_pool_t* thread_pool_create(int num_threads, int queue_size) {
    if (num_threads <= 0 || queue_size <= 0) {
        return NULL;
    }

    thread_pool_t *pool = (thread_pool_t*)calloc(1, sizeof(thread_pool_t));
    if (pool == NULL) {
        return NULL;
    }

    // 풀 구조체 초기화
    pool->thread_count = num_threads;
    pool->max_queue_size = queue_size;
    pool->queue_size = 0;
    pool->queue_head = NULL;
    pool->queue_tail = NULL;
    pool->shutdown = false;
    pool->immediate_shutdown = false;
    pool->tasks_completed = 0;
    pool->tasks_rejected = 0;

    // 동기화 원시 타입 초기화
    if (platform_mutex_init(&pool->queue_mutex) != 0) {
        free(pool);
        return NULL;
    }

    if (platform_cond_init(&pool->queue_not_empty) != 0) {
        platform_mutex_destroy(&pool->queue_mutex);
        free(pool);
        return NULL;
    }

    if (platform_cond_init(&pool->queue_not_full) != 0) {
        platform_mutex_destroy(&pool->queue_mutex);
        platform_cond_destroy(&pool->queue_not_empty);
        free(pool);
        return NULL;
    }

    // 스레드 배열 할당
    pool->threads = (platform_thread_t*)calloc(num_threads, sizeof(platform_thread_t));
    if (pool->threads == NULL) {
        platform_mutex_destroy(&pool->queue_mutex);
        platform_cond_destroy(&pool->queue_not_empty);
        platform_cond_destroy(&pool->queue_not_full);
        free(pool);
        return NULL;
    }

    // 워커 스레드 생성
    for (int i = 0; i < num_threads; i++) {
        if (platform_thread_create(&pool->threads[i], thread_pool_worker, pool) != 0) {
            // 스레드 생성 실패, 정리 작업 수행
            pool->shutdown = true;

            // 생성된 스레드들을 깨움
            platform_cond_broadcast(&pool->queue_not_empty);

            // 생성된 스레드들이 종료될 때까지 대기
            for (int j = 0; j < i; j++) {
                platform_thread_join(&pool->threads[j]);
            }

            // 정리 작업
            free(pool->threads);
            platform_mutex_destroy(&pool->queue_mutex);
            platform_cond_destroy(&pool->queue_not_empty);
            platform_cond_destroy(&pool->queue_not_full);
            free(pool);
            return NULL;
        }
    }

    log_info("스레드 풀 생성됨: %d개 스레드, 큐 크기 %d", num_threads, queue_size);
    return pool;
}

// 클라이언트 소켓을 스레드 풀에 제출
int thread_pool_submit(thread_pool_t *pool, socket_t client_socket) {
    if (pool == NULL || pool->shutdown) {
        return -1;
    }

    // 작업 생성
    task_t *task = (task_t*)malloc(sizeof(task_t));
    if (task == NULL) {
        return -1;
    }

    task->client_socket = client_socket;
    task->function = NULL;  // 기본 핸들러 사용
    task->argument = (void*)(intptr_t)client_socket;
    task->next = NULL;

    platform_mutex_lock(&pool->queue_mutex);

    // 큐가 가득 찼는지 확인
    if (pool->queue_size >= pool->max_queue_size) {
        pool->tasks_rejected++;
        platform_mutex_unlock(&pool->queue_mutex);
        free(task);
        return -1;  // 큐가 가득 참
    }

    // 큐에 작업 추가
    if (pool->queue_tail == NULL) {
        pool->queue_head = task;
        pool->queue_tail = task;
    } else {
        pool->queue_tail->next = task;
        pool->queue_tail = task;
    }
    pool->queue_size++;

    // 워커 스레드에 신호 전송
    platform_cond_signal(&pool->queue_not_empty);
    platform_mutex_unlock(&pool->queue_mutex);

    return 0;
}

// 커스텀 작업을 스레드 풀에 제출
int thread_pool_submit_task(thread_pool_t *pool, void (*function)(void*), void *argument) {
    if (pool == NULL || pool->shutdown || function == NULL) {
        return -1;
    }

    // 작업 생성
    task_t *task = (task_t*)malloc(sizeof(task_t));
    if (task == NULL) {
        return -1;
    }

    task->client_socket = -1;
    task->function = function;
    task->argument = argument;
    task->next = NULL;

    platform_mutex_lock(&pool->queue_mutex);

    // 큐가 가득 찼는지 확인
    if (pool->queue_size >= pool->max_queue_size) {
        pool->tasks_rejected++;
        platform_mutex_unlock(&pool->queue_mutex);
        free(task);
        return -1;  // 큐가 가득 참
    }

    // 큐에 작업 추가
    if (pool->queue_tail == NULL) {
        pool->queue_head = task;
        pool->queue_tail = task;
    } else {
        pool->queue_tail->next = task;
        pool->queue_tail = task;
    }
    pool->queue_size++;

    // 워커 스레드에 신호 전송
    platform_cond_signal(&pool->queue_not_empty);
    platform_mutex_unlock(&pool->queue_mutex);

    return 0;
}

// 스레드 풀 종료
void thread_pool_destroy(thread_pool_t *pool, bool graceful) {
    if (pool == NULL) {
        return;
    }

    platform_mutex_lock(&pool->queue_mutex);
    pool->shutdown = true;
    pool->immediate_shutdown = !graceful;
    platform_mutex_unlock(&pool->queue_mutex);

    // 모든 스레드 깨우기
    platform_cond_broadcast(&pool->queue_not_empty);
    platform_cond_broadcast(&pool->queue_not_full);

    // 모든 스레드 종료 대기
    for (int i = 0; i < pool->thread_count; i++) {
        platform_thread_join(&pool->threads[i]);
    }

    // 남은 작업 해제
    task_t *task = pool->queue_head;
    while (task != NULL) {
        task_t *next = task->next;
        free(task);
        task = next;
    }

    // 정리 작업
    free(pool->threads);
    platform_mutex_destroy(&pool->queue_mutex);
    platform_cond_destroy(&pool->queue_not_empty);
    platform_cond_destroy(&pool->queue_not_full);

    log_info("스레드 풀 종료됨. 완료된 작업: %d, 거부된 작업: %d",
             pool->tasks_completed, pool->tasks_rejected);

    free(pool);
}

// 현재 큐 크기 가져오기
int thread_pool_get_queue_size(thread_pool_t *pool) {
    if (pool == NULL) {
        return -1;
    }

    platform_mutex_lock(&pool->queue_mutex);
    int size = pool->queue_size;
    platform_mutex_unlock(&pool->queue_mutex);

    return size;
}

// 통계 가져오기
void thread_pool_get_stats(thread_pool_t *pool, int *completed, int *rejected) {
    if (pool == NULL) {
        return;
    }

    platform_mutex_lock(&pool->queue_mutex);
    if (completed) *completed = pool->tasks_completed;
    if (rejected) *rejected = pool->tasks_rejected;
    platform_mutex_unlock(&pool->queue_mutex);
}

// 모든 작업 완료 대기
void thread_pool_wait(thread_pool_t *pool) {
    if (pool == NULL) {
        return;
    }

    platform_mutex_lock(&pool->queue_mutex);
    while (pool->queue_size > 0) {
        platform_cond_wait(&pool->queue_not_full, &pool->queue_mutex);
    }
    platform_mutex_unlock(&pool->queue_mutex);
}