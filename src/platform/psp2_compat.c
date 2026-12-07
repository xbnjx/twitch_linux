#define _GNU_SOURCE
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dlfcn.h>

/* Avoid requiring GLIBC_2.38 (__isoc23_strtoll) when built on newer distros */
long long __wrap___isoc23_strtoll(const char *nptr, char **endptr, int base) {
    static long long (*real_strtoll)(const char *, char **, int) = NULL;
    if (!real_strtoll) {
        real_strtoll = (long long (*)(const char *, char **, int))dlsym(RTLD_DEFAULT, "strtoll");
    }
    return real_strtoll(nptr, endptr, base);
}

typedef struct {
    pthread_t thread;
    SceKernelThreadEntry entry;
    void *arg_copy;
    SceSize arglen;
    int ret;
    int started;
} LinuxThread;

#define MAX_THREADS 64
static LinuxThread *s_threads[MAX_THREADS];
static pthread_mutex_t s_thread_lock = PTHREAD_MUTEX_INITIALIZER;

SceUInt64 sceKernelGetProcessTimeWide(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (SceUInt64)ts.tv_sec * 1000000ULL + (SceUInt64)(ts.tv_nsec / 1000ULL);
}

static void *thread_trampoline(void *arg) {
    LinuxThread *t = (LinuxThread *)arg;
    t->ret = t->entry(t->arglen, t->arg_copy);
    return NULL;
}

SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry,
                             int initPriority, int stackSize,
                             SceUInt32 attr, int cpuAffinityMask,
                             const void *option) {
    (void)name; (void)initPriority; (void)stackSize; (void)attr;
    (void)cpuAffinityMask; (void)option;
    LinuxThread *t = (LinuxThread *)calloc(1, sizeof(LinuxThread));
    if (!t) return -1;
    t->entry = entry;

    pthread_mutex_lock(&s_thread_lock);
    SceUID id = -1;
    for (int i = 1; i < MAX_THREADS; i++) {
        if (!s_threads[i]) {
            s_threads[i] = t;
            id = i;
            break;
        }
    }
    pthread_mutex_unlock(&s_thread_lock);
    if (id < 0) {
        free(t);
        return -1;
    }
    return id;
}

int sceKernelStartThread(SceUID thid, SceSize arglen, void *argp) {
    pthread_mutex_lock(&s_thread_lock);
    LinuxThread *t = (thid > 0 && thid < MAX_THREADS) ? s_threads[thid] : NULL;
    pthread_mutex_unlock(&s_thread_lock);
    if (!t) return -1;

    if (arglen > 0 && argp) {
        t->arg_copy = malloc(arglen);
        if (!t->arg_copy) return -1;
        memcpy(t->arg_copy, argp, arglen);
        t->arglen = arglen;
    } else {
        t->arg_copy = NULL;
        t->arglen = 0;
    }
    t->started = 1;
    if (pthread_create(&t->thread, NULL, thread_trampoline, t) != 0) {
        free(t->arg_copy);
        t->arg_copy = NULL;
        t->started = 0;
        return -1;
    }
    return 0;
}

int sceKernelWaitThreadEnd(SceUID thid, int *stat, SceUInt32 *timeout) {
    (void)timeout;
    pthread_mutex_lock(&s_thread_lock);
    LinuxThread *t = (thid > 0 && thid < MAX_THREADS) ? s_threads[thid] : NULL;
    pthread_mutex_unlock(&s_thread_lock);
    if (!t) return -1;
    if (t->started) {
        pthread_join(t->thread, NULL);
        t->started = 0;
    }
    if (stat) *stat = t->ret;
    return 0;
}

int sceKernelDeleteThread(SceUID thid) {
    pthread_mutex_lock(&s_thread_lock);
    LinuxThread *t = (thid > 0 && thid < MAX_THREADS) ? s_threads[thid] : NULL;
    if (t) s_threads[thid] = NULL;
    pthread_mutex_unlock(&s_thread_lock);
    if (!t) return -1;
    free(t->arg_copy);
    free(t);
    return 0;
}

const char *twitch_linux_data_dir(void) {
    static char dir[512] = {0};
    if (!dir[0]) {
        const char *home = getenv("HOME");
        if (!home || !home[0]) home = "/tmp";
        snprintf(dir, sizeof(dir), "%s/.config", home);
        mkdir(dir, 0700);
        snprintf(dir, sizeof(dir), "%s/.config/twitch-linux", home);
        mkdir(dir, 0700);
    }
    return dir;
}

const char *vt_config_path(const char *filename) {
    static char bufs[4][640];
    static int idx = 0;
    char *b = bufs[idx];
    idx = (idx + 1) & 3;
    snprintf(b, 640, "%s/%s", twitch_linux_data_dir(), filename);
    return b;
}

const char *vt_asset_path(const char *rel) {
    static char buf[512];
    const char *env_dir = getenv("TWITCH_ASSET_DIR");
    if (env_dir && env_dir[0]) {
        snprintf(buf, sizeof(buf), "%s/%s", env_dir, rel);
        if (access(buf, R_OK) == 0) return buf;
    }
    snprintf(buf, sizeof(buf), "assets/%s", rel);
    if (access(buf, R_OK) == 0) return buf;
    snprintf(buf, sizeof(buf), "/usr/share/twitch-linux/assets/%s", rel);
    if (access(buf, R_OK) == 0) return buf;
    snprintf(buf, sizeof(buf), "/usr/local/share/twitch-linux/assets/%s", rel);
    if (access(buf, R_OK) == 0) return buf;
    snprintf(buf, sizeof(buf), "assets/%s", rel);
    return buf;
}
