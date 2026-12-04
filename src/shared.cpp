#include "shared.h"
#include <cstring>
#include <cstdio>

#ifdef _WIN32
#include <windows.h>

static HANDLE hMutex = NULL;
static HANDLE hMapping = NULL;
static SharedData *pData = NULL;

bool shared_open(const char *name) {
    char mutex_name[256], shm_name[256];
    snprintf(mutex_name, sizeof(mutex_name), "Local\\%s_mutex", name);
    snprintf(shm_name, sizeof(shm_name), "Local\\%s_shm", name);

    hMutex = CreateMutexA(NULL, FALSE, mutex_name);
    if (!hMutex) return false;

    shared_lock();

    hMapping = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(SharedData), shm_name);
    if (!hMapping) { shared_unlock(); return false; }

    pData = (SharedData *)MapViewOfFile(hMapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedData));
    if (!pData) { shared_unlock(); return false; }

    if (pData->magic != MAGIC) {
        memset(pData, 0, sizeof(SharedData));
        pData->magic = MAGIC;
    }
    pData->attached++;

    shared_unlock();
    return true;
}

void shared_close() {
    if (!pData) return;
    shared_lock();
    pData->attached--;
    shared_unlock();

    if (pData) UnmapViewOfFile(pData);
    if (hMapping) CloseHandle(hMapping);
    if (hMutex) CloseHandle(hMutex);
    pData = NULL;
}

void shared_lock() { WaitForSingleObject(hMutex, INFINITE); }
void shared_unlock() { ReleaseMutex(hMutex); }
SharedData *shared_data() { return pData; }

#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <semaphore.h>

static sem_t *sem = NULL;
static SharedData *pData = NULL;

bool shared_open(const char *name) {
    char sem_name[256], shm_name[256];
    snprintf(sem_name, sizeof(sem_name), "/%s_sem", name);
    snprintf(shm_name, sizeof(shm_name), "/%s_shm", name);

    sem = sem_open(sem_name, O_CREAT, 0600, 1);
    if (sem == SEM_FAILED) return false;

    shared_lock();

    int fd = shm_open(shm_name, O_CREAT | O_RDWR, 0600);
    if (fd == -1) { shared_unlock(); return false; }

    if (ftruncate(fd, sizeof(SharedData)) == -1) {
        close(fd); shared_unlock(); return false;
    }

    pData = (SharedData *)mmap(NULL, sizeof(SharedData), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);

    if (pData == MAP_FAILED) { shared_unlock(); return false; }

    if (pData->magic != MAGIC) {
        memset(pData, 0, sizeof(SharedData));
        pData->magic = MAGIC;
    }
    pData->attached++;

    shared_unlock();
    return true;
}

void shared_close() {
    if (!pData) return;
    shared_lock();
    pData->attached--;
    if (pData->attached == 0) {
        shm_unlink("/lab3_shm"); // Удаляем имя
    }
    shared_unlock();

    if (pData) munmap(pData, sizeof(SharedData));
    if (sem) sem_close(sem);
    pData = NULL;
}

void shared_lock() { sem_wait(sem); }
void shared_unlock() { sem_post(sem); }
SharedData *shared_data() { return pData; }
#endif