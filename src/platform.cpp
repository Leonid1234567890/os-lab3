#include "platform.h"
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#include <windows.h>

void get_timestamp_str(char *buf, size_t size) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    snprintf(buf, size, "%04u-%02u-%02u %02u:%02u:%02u.%03u",
             t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
}

int64_t mono_ms() { return GetTickCount64(); }
void sleep_ms(int ms) { Sleep(ms); }
long my_pid() { return GetCurrentProcessId(); }

void self_path(char *buf, size_t size) {
    GetModuleFileNameA(NULL, buf, (DWORD)size);
}

#else
#include <unistd.h>
#include <time.h>
#include <sys/time.h>

void get_timestamp_str(char *buf, size_t size) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm;
    localtime_r(&ts.tv_sec, &tm);
    char date[32];
    strftime(date, sizeof date, "%Y-%m-%d %H:%M:%S", &tm);
    snprintf(buf, size, "%s.%03ld", date, ts.tv_nsec / 1000000);
}

int64_t mono_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

long my_pid() { return getpid(); }

void self_path(char *buf, size_t size) {
    ssize_t len = readlink("/proc/self/exe", buf, size - 1);
    if (len != -1) buf[len] = '\0';
}
#endif