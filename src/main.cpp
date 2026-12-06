#include <iostream>
#include <thread>
#include <atomic>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>

#include "platform.h"
#include "shared.h"
#include "proclawn.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <signal.h>
#include <pthread.h>
#endif

static std::atomic<bool> stop(false);
static pl_process child[2];
static bool running[2] = {false, false};
static FILE *log_file = nullptr;

static void log_line(const char *fmt, ...) {
    char timebuf[64];
    get_timestamp_str(timebuf, sizeof(timebuf));
    fprintf(log_file, "[%s] ", timebuf);
    
    va_list args;
    va_start(args, fmt);
    vfprintf(log_file, fmt, args);
    va_end(args);
    
    fprintf(log_file, "\n");
    fflush(log_file);
}

static void timer_thread() {
    int64_t next_tick = mono_ms() + 300;
    int64_t next_log = mono_ms() + 1000;
    int64_t next_copy = mono_ms() + 3000;

    while (!stop) {
        int64_t now = mono_ms();
        int64_t left = next_tick - now;
        
        if (left > 0) {
            sleep_ms((int)left);
            continue;
        }
        next_tick += 300;

        shared_lock();
        SharedData *d = shared_data();
        d->counter += 1;

        if (d->leader_pid == my_pid()) {
            d->leader_beat = now;
        } else if (d->leader_pid == 0 || now - d->leader_beat > 1000) {
            d->leader_pid = my_pid();
            d->leader_beat = now;
            log_line("became the leader (pid %ld)", my_pid());
        }

        bool is_leader = (d->leader_pid == my_pid());

        if (is_leader && now >= next_log) {
            log_line("counter = %ld", d->counter);
            next_log += 1000;
        }

        if (is_leader && now >= next_copy) {
            char self[512];
            self_path(self, sizeof(self));
            
            for (int i = 0; i < 2; i++) {
                int code;
                if (running[i] && pl_poll(&child[i], &code) == 0) {
                    log_line("copy %d (pid %ld) is still running, not started", i + 1, child[i].pid);
                    continue;
                }
                const char *args[] = { self, i == 0 ? "--copy1" : "--copy2", NULL };
                running[i] = (pl_start(args, &child[i]) == 0);
            }
            next_copy += 3000;
        }
        
        for (int i = 0; i < 2; i++) {
            if (running[i]) {
                int code;
                if (pl_poll(&child[i], &code) == 1) {
                    running[i] = false;
                }
            }
        }
        shared_unlock();
    }
}

#ifndef _WIN32
static void on_sigint(int) { stop = true; }
#else
static BOOL WINAPI console_handler(DWORD type) {
    if (type == CTRL_C_EVENT) {
        stop = true;
        CloseHandle(GetStdHandle(STD_INPUT_HANDLE));
        return TRUE;
    }
    return FALSE;
}
#endif

int main(int argc, char **argv) {
    // --- РЕЖИМ КОПИИ 1 ---
    if (argc >= 2 && strcmp(argv[1], "--copy1") == 0) {
        log_file = fopen("lab3.log", "a");
        if (!log_file) return 1;
        
        shared_open("lab3");
        shared_lock();
        log_line("start (copy 1, pid %ld)", my_pid());
        shared_data()->counter += 10;
        log_line("exit (copy 1, pid %ld)", my_pid());
        shared_unlock();
        shared_close();
        fclose(log_file);
        return 0;
    }

    // --- РЕЖИМ КОПИИ 2 ---
    if (argc >= 2 && strcmp(argv[1], "--copy2") == 0) {
        log_file = fopen("lab3.log", "a");
        if (!log_file) return 1;

        shared_open("lab3");
        shared_lock();
        log_line("start (copy 2, pid %ld)", my_pid());
        shared_data()->counter *= 2;
        shared_unlock();
        
        sleep_ms(2000);
        
        shared_lock();
        shared_data()->counter /= 2;
        log_line("exit (copy 2, pid %ld)", my_pid());
        shared_unlock();
        shared_close();
        fclose(log_file);
        return 0;
    }

    // --- ОСНОВНОЙ РЕЖИМ ---
    log_file = fopen("lab3.log", "a");
    if (!log_file) {
        printf("Cannot open log file!\n");
        return 1;
    }

    if (!shared_open("lab3")) {
        printf("Cannot open shared memory!\n");
        return 1;
    }

    shared_lock();
    log_line("program started (pid %ld)", my_pid());
    shared_unlock();

    printf("Program started (PID: %ld).\n", my_pid());
    printf("Enter a number to set counter, or 'q' to quit.\n> ");

#ifndef _WIN32
    sigset_t set, old;
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    pthread_sigmask(SIG_BLOCK, &set, &old); 
    
    std::thread timer(timer_thread);
    
    pthread_sigmask(SIG_SETMASK, &old, NULL); 
    struct sigaction sa = {};
    sa.sa_handler = on_sigint;
    sigaction(SIGINT, &sa, NULL);
#else
    SetConsoleCtrlHandler(console_handler, TRUE);
    std::thread timer(timer_thread);
#endif

    char line[256];
    while (!stop && fgets(line, sizeof(line), stdin)) {
        if (line[0] == 'q' || line[0] == 'Q') {
            stop = true;
            break;
        }
        char *end;
        long val = strtol(line, &end, 10);
        if (end != line) {
            shared_lock();
            shared_data()->counter = val;
            log_line("counter set to %ld by user", val);
            shared_unlock();
            printf("Counter set to %ld\n> ", val);
        }
    }

    stop = true;
    if (timer.joinable()) {
        timer.join();
    }

    shared_lock();
    if (shared_data()->leader_pid == my_pid()) {
        shared_data()->leader_pid = 0; 
    }
    log_line("program exiting (pid %ld)", my_pid());
    shared_unlock();

    fclose(log_file);
    shared_close();

    return 0;
}