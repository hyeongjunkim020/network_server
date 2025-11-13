#ifndef PLATFORM_PROCESS_H
#define PLATFORM_PROCESS_H

#include <stddef.h>

/**
 * 외부 명령 실행 결과
 */
typedef struct platform_process_result_s {
    int exit_code;           // 프로세스 종료 코드
    char *output;            // 표준 출력 (동적 할당)
    size_t output_size;      // 출력 크기
    char *error;             // 표준 에러 (동적 할당)
    size_t error_size;       // 에러 크기
} platform_process_result_t;

/**
 * 외부 명령 실행 (간단한 버전 - 표준 출력만)
 *
 * @param argv 명령어 배열 (NULL로 종료)
 * @param output 출력을 저장할 버퍼
 * @param output_size 버퍼 크기
 * @return 프로세스 종료 코드, 실패 시 -1
 */
int platform_execute_command(const char **argv, char *output, size_t output_size);

/**
 * 외부 명령 실행 (고급 버전 - stdout, stderr 분리)
 *
 * @param argv 명령어 배열 (NULL로 종료)
 * @param result 실행 결과를 저장할 구조체 포인터
 * @return 0 성공, -1 실패
 *
 * 주의: result->output과 result->error는 동적 할당되므로
 *       사용 후 platform_process_result_free()로 해제 필요
 */
int platform_execute_command_ex(const char **argv, platform_process_result_t *result);

/**
 * 프로세스 실행 결과 메모리 해제
 *
 * @param result 해제할 결과 구조체 포인터
 */
void platform_process_result_free(platform_process_result_t *result);

/**
 * 명령어 문자열 실행 (셸을 통해)
 *
 * @param command 실행할 명령어 문자열
 * @param output 출력을 저장할 버퍼
 * @param output_size 버퍼 크기
 * @return 프로세스 종료 코드, 실패 시 -1
 */
int platform_execute_shell(const char *command, char *output, size_t output_size);

#endif // PLATFORM_PROCESS_H
