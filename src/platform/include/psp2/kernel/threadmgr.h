#ifndef PSP2_KERNEL_THREADMGR_H
#define PSP2_KERNEL_THREADMGR_H

#include <psp2/types.h>
#include <psp2/kernel/processmgr.h>

typedef int (*SceKernelThreadEntry)(SceSize args, void *argp);

SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry,
                             int initPriority, int stackSize,
                             SceUInt32 attr, int cpuAffinityMask,
                             const void *option);
int sceKernelStartThread(SceUID thid, SceSize arglen, void *argp);
int sceKernelWaitThreadEnd(SceUID thid, int *stat, SceUInt32 *timeout);
int sceKernelDeleteThread(SceUID thid);
static inline SceUID sceKernelGetThreadId(void) { return 0; }
static inline int sceKernelChangeThreadPriority(SceUID thid, int priority) { (void)thid; (void)priority; return 0; }

#endif
