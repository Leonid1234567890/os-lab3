#include "proclawn.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>

static char* build_cmdline(const char *const argv[]) {
    size_t total_len = 0;
    for (int i = 0; argv[i]; i++) total_len += strlen(argv[i]) + 3;
    char *cmd = malloc(total_len + 1);
    cmd[0] = '\0';
    for (int i = 0; argv[i]; i++) {
        if (i > 0) strcat(cmd, " ");
        int has_space = strchr(argv[i], ' ') != NULL;
        if (has_space) strcat(cmd, "\"");
        strcat(cmd, argv[i]);
        if (has_space) strcat(cmd, "\"");
    }
    return cmd;
}

int pl_start(const char *const argv[], pl_process *proc) {
    char *cmd = build_cmdline(argv); 
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    BOOL success = CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    free(cmd); 
    if (!success) return -1;
    CloseHandle(pi.hThread); 
    proc->handle = (intptr_t)pi.hProcess;
    proc->pid = (long)pi.dwProcessId;
    return 0;
}

int pl_wait(pl_process *proc, int *exit_code) {
    HANDLE h = (HANDLE)proc->handle;
    WaitForSingleObject(h, INFINITE);
    DWORD code;
    GetExitCodeProcess(h, &code);
    CloseHandle(h); 
    if (exit_code) *exit_code = (int)code;
    return 0;
}

int pl_poll(pl_process *proc, int *exit_code) {
    HANDLE h = (HANDLE)proc->handle;
    DWORD wait_res = WaitForSingleObject(h, 0); 
    if (wait_res == WAIT_TIMEOUT) return 0;     
    if (wait_res == WAIT_OBJECT_0) {
        DWORD code;
        GetExitCodeProcess(h, &code);
        CloseHandle(h);
        if (exit_code) *exit_code = (int)code;
        return 1; 
    }
    return -1; 
}

#else
#include <unistd.h>
#include <sys/wait.h>
#include <spawn.h>
#include <errno.h>

extern char **environ; 

int pl_start(const char *const argv[], pl_process *proc) {
    pid_t pid;
    int err = posix_spawnp(&pid, argv[0], NULL, NULL, (char *const *)argv, environ);
    if (err != 0) return -1; 
    proc->pid = (long)pid;
    return 0;
}

int pl_wait(pl_process *proc, int *exit_code) {
    int status;
    pid_t res;
    do { res = waitpid((pid_t)proc->pid, &status, 0); } while (res == -1 && errno == EINTR); 
    if (res == -1) return -1;
    if (WIFEXITED(status)) { if (exit_code) *exit_code = WEXITSTATUS(status); }
    else if (WIFSIGNALED(status)) { if (exit_code) *exit_code = 128 + WTERMSIG(status); }
    return 0;
}

int pl_poll(pl_process *proc, int *exit_code) {
    int status;
    pid_t res = waitpid((pid_t)proc->pid, &status, WNOHANG); 
    if (res == -1) return -1;
    if (res == 0) return 0; 
    if (WIFEXITED(status)) { if (exit_code) *exit_code = WEXITSTATUS(status); }
    else if (WIFSIGNALED(status)) { if (exit_code) *exit_code = 128 + WTERMSIG(status); }
    return 1; 
}
#endif