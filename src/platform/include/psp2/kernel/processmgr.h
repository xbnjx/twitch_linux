#ifndef PSP2_KERNEL_PROCESSMGR_H
#define PSP2_KERNEL_PROCESSMGR_H

#include <stdlib.h>
#include <unistd.h>
#include <psp2/types.h>

static inline void sceKernelExitProcess(int res) {
    exit(res);
}

static inline int sceKernelDelayThread(SceUInt32 delay) {
    usleep(delay);
    return 0;
}

SceUInt64 sceKernelGetProcessTimeWide(void);

#define SCE_KERNEL_POWER_TICK_DEFAULT 0
static inline int sceKernelPowerTick(int type) { (void)type; return 0; }

#endif
