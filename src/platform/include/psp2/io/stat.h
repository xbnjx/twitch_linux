#ifndef PSP2_IO_STAT_H
#define PSP2_IO_STAT_H

#include <sys/stat.h>
#include <sys/types.h>
#include <psp2/types.h>

static inline int sceIoMkdir(const char *dir, SceMode mode) {
    return mkdir(dir, (mode_t)mode);
}

#endif
