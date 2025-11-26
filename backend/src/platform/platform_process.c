#include "platform_process.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    #include <windows.h>
#else
    #include <sys/types.h>
    #include <sys/wait.h>
    #include <unistd.h>
    #include <fcntl.h>
#endif

#define MAX_OUTPUT_SIZE (1024 * 1024) // 1MB

int platform_execute_command(const char **argv, char *output, size_t output_size) {
    if (!argv || !argv[0]) return -1;

    // output이 NULL이면 출력 무시 모드로 동작
    int capture_output = (output != NULL && output_size > 0);
    if (capture_output) {
        output[0] = '\0';
    }

#ifdef _WIN32
    // Windows: CreateProcess 사용
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = NULL;

    HANDLE hReadPipe, hWritePipe;
    if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
        return -1;
    }

    // 자식 프로세스가 쓰기 핸들을 상속하도록 설정
    SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);

    // 명령줄 문자열 생성
    char cmdline[4096] = {0};
    size_t pos = 0;
    for (int i = 0; argv[i] != NULL; i++) {
        if (i > 0) {
            cmdline[pos++] = ' ';
        }
        // 공백이 있으면 따옴표로 감싸기
        int has_space = strchr(argv[i], ' ') != NULL;
        if (has_space) cmdline[pos++] = '"';

        size_t len = strlen(argv[i]);
        if (pos + len + 3 >= sizeof(cmdline)) break;
        strcpy(cmdline + pos, argv[i]);
        pos += len;

        if (has_space) cmdline[pos++] = '"';
    }
    cmdline[pos] = '\0';

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.hStdOutput = hWritePipe;
    si.hStdError = hWritePipe;
    si.dwFlags |= STARTF_USESTDHANDLES;
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessA(NULL, cmdline, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(hReadPipe);
        CloseHandle(hWritePipe);
        return -1;
    }

    CloseHandle(hWritePipe);

    // 출력 읽기
    DWORD bytesRead;
    size_t totalRead = 0;
    while (totalRead < output_size - 1) {
        if (!ReadFile(hReadPipe, output + totalRead,
                     (DWORD)(output_size - 1 - totalRead), &bytesRead, NULL)) {
            break;
        }
        if (bytesRead == 0) break;
        totalRead += bytesRead;
    }
    output[totalRead] = '\0';

    // 프로세스 종료 대기
    WaitForSingleObject(pi.hProcess, INFINITE);

    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(hReadPipe);

    return (int)exitCode;

#else
    // POSIX: fork + exec 사용
    int pipefd[2] = {-1, -1};

    // 출력 캡처가 필요한 경우에만 파이프 생성
    if (capture_output) {
        if (pipe(pipefd) == -1) {
            return -1;
        }
    }

    pid_t pid = fork();
    if (pid == -1) {
        if (capture_output) {
            close(pipefd[0]);
            close(pipefd[1]);
        }
        return -1;
    }

    if (pid == 0) {
        // 자식 프로세스
        if (capture_output) {
            close(pipefd[0]); // 읽기 끝 닫기
            // stdout, stderr를 파이프로 리다이렉트
            dup2(pipefd[1], STDOUT_FILENO);
            dup2(pipefd[1], STDERR_FILENO);
            close(pipefd[1]);
        }

        // 프로그램 실행
        execvp(argv[0], (char *const *)argv);

        // execvp 실패 시
        exit(127);
    }

    // 부모 프로세스
    if (capture_output) {
        close(pipefd[1]); // 쓰기 끝 닫기

        // 출력 읽기
        ssize_t bytesRead;
        size_t totalRead = 0;
        while (totalRead < output_size - 1) {
            bytesRead = read(pipefd[0], output + totalRead, output_size - 1 - totalRead);
            if (bytesRead <= 0) break;
            totalRead += bytesRead;
        }
        output[totalRead] = '\0';

        close(pipefd[0]);
    }

    // 자식 프로세스 종료 대기
    int status;
    waitpid(pid, &status, 0);

    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }

    return -1;
#endif
}

int platform_execute_command_ex(const char **argv, platform_process_result_t *result) {
    if (!argv || !argv[0] || !result) return -1;

    memset(result, 0, sizeof(platform_process_result_t));

#ifdef _WIN32
    // Windows 구현 (표준 에러 분리)
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = NULL;

    HANDLE hReadOut, hWriteOut, hReadErr, hWriteErr;
    if (!CreatePipe(&hReadOut, &hWriteOut, &sa, 0) ||
        !CreatePipe(&hReadErr, &hWriteErr, &sa, 0)) {
        return -1;
    }

    SetHandleInformation(hReadOut, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(hReadErr, HANDLE_FLAG_INHERIT, 0);

    // 명령줄 생성 (위와 동일)
    char cmdline[4096] = {0};
    size_t pos = 0;
    for (int i = 0; argv[i] != NULL; i++) {
        if (i > 0) cmdline[pos++] = ' ';
        int has_space = strchr(argv[i], ' ') != NULL;
        if (has_space) cmdline[pos++] = '"';
        size_t len = strlen(argv[i]);
        if (pos + len + 3 >= sizeof(cmdline)) break;
        strcpy(cmdline + pos, argv[i]);
        pos += len;
        if (has_space) cmdline[pos++] = '"';
    }

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.hStdOutput = hWriteOut;
    si.hStdError = hWriteErr;
    si.dwFlags |= STARTF_USESTDHANDLES;
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessA(NULL, cmdline, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(hReadOut);
        CloseHandle(hWriteOut);
        CloseHandle(hReadErr);
        CloseHandle(hWriteErr);
        return -1;
    }

    CloseHandle(hWriteOut);
    CloseHandle(hWriteErr);

    // 동적 버퍼 할당
    result->output = (char*)malloc(MAX_OUTPUT_SIZE);
    result->error = (char*)malloc(MAX_OUTPUT_SIZE);
    if (!result->output || !result->error) {
        platform_process_result_free(result);
        CloseHandle(hReadOut);
        CloseHandle(hReadErr);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return -1;
    }

    // 출력 읽기
    DWORD bytesRead;
    result->output_size = 0;
    while (result->output_size < MAX_OUTPUT_SIZE - 1) {
        if (!ReadFile(hReadOut, result->output + result->output_size,
                     (DWORD)(MAX_OUTPUT_SIZE - 1 - result->output_size), &bytesRead, NULL)) {
            break;
        }
        if (bytesRead == 0) break;
        result->output_size += bytesRead;
    }
    result->output[result->output_size] = '\0';

    // 에러 읽기
    result->error_size = 0;
    while (result->error_size < MAX_OUTPUT_SIZE - 1) {
        if (!ReadFile(hReadErr, result->error + result->error_size,
                     (DWORD)(MAX_OUTPUT_SIZE - 1 - result->error_size), &bytesRead, NULL)) {
            break;
        }
        if (bytesRead == 0) break;
        result->error_size += bytesRead;
    }
    result->error[result->error_size] = '\0';

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    result->exit_code = (int)exitCode;

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(hReadOut);
    CloseHandle(hReadErr);

    return 0;

#else
    // POSIX 구현
    int pipefd_out[2], pipefd_err[2];
    if (pipe(pipefd_out) == -1 || pipe(pipefd_err) == -1) {
        return -1;
    }

    pid_t pid = fork();
    if (pid == -1) {
        close(pipefd_out[0]); close(pipefd_out[1]);
        close(pipefd_err[0]); close(pipefd_err[1]);
        return -1;
    }

    if (pid == 0) {
        // 자식 프로세스
        close(pipefd_out[0]);
        close(pipefd_err[0]);

        dup2(pipefd_out[1], STDOUT_FILENO);
        dup2(pipefd_err[1], STDERR_FILENO);
        close(pipefd_out[1]);
        close(pipefd_err[1]);

        execvp(argv[0], (char *const *)argv);
        exit(127);
    }

    // 부모 프로세스
    close(pipefd_out[1]);
    close(pipefd_err[1]);

    // 동적 버퍼 할당
    result->output = (char*)malloc(MAX_OUTPUT_SIZE);
    result->error = (char*)malloc(MAX_OUTPUT_SIZE);
    if (!result->output || !result->error) {
        platform_process_result_free(result);
        close(pipefd_out[0]);
        close(pipefd_err[0]);
        return -1;
    }

    // 출력 읽기
    ssize_t bytesRead;
    result->output_size = 0;
    while (result->output_size < MAX_OUTPUT_SIZE - 1) {
        bytesRead = read(pipefd_out[0], result->output + result->output_size,
                        MAX_OUTPUT_SIZE - 1 - result->output_size);
        if (bytesRead <= 0) break;
        result->output_size += bytesRead;
    }
    result->output[result->output_size] = '\0';

    // 에러 읽기
    result->error_size = 0;
    while (result->error_size < MAX_OUTPUT_SIZE - 1) {
        bytesRead = read(pipefd_err[0], result->error + result->error_size,
                        MAX_OUTPUT_SIZE - 1 - result->error_size);
        if (bytesRead <= 0) break;
        result->error_size += bytesRead;
    }
    result->error[result->error_size] = '\0';

    close(pipefd_out[0]);
    close(pipefd_err[0]);

    // 자식 프로세스 종료 대기
    int status;
    waitpid(pid, &status, 0);

    if (WIFEXITED(status)) {
        result->exit_code = WEXITSTATUS(status);
    } else {
        result->exit_code = -1;
    }

    return 0;
#endif
}

void platform_process_result_free(platform_process_result_t *result) {
    if (!result) return;

    if (result->output) {
        free(result->output);
        result->output = NULL;
    }

    if (result->error) {
        free(result->error);
        result->error = NULL;
    }

    result->output_size = 0;
    result->error_size = 0;
    result->exit_code = 0;
}

int platform_execute_shell(const char *command, char *output, size_t output_size) {
    if (!command || !output || output_size == 0) return -1;

#ifdef _WIN32
    const char *argv[] = {"cmd.exe", "/C", command, NULL};
#else
    const char *argv[] = {"/bin/sh", "-c", command, NULL};
#endif

    return platform_execute_command(argv, output, output_size);
}
