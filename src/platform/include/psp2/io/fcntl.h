#ifndef PSP2_IO_FCNTL_H
#define PSP2_IO_FCNTL_H

#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <psp2/types.h>

#define SCE_O_RDONLY O_RDONLY
#define SCE_O_WRONLY O_WRONLY
#define SCE_O_RDWR   O_RDWR
#define SCE_O_CREAT  O_CREAT
#define SCE_O_TRUNC  O_TRUNC
#define SCE_O_APPEND O_APPEND
#define SCE_SEEK_SET SEEK_SET
#define SCE_SEEK_END SEEK_END
typedef off_t SceOff;

static inline SceOff sceIoLseek(SceUID fd, SceOff offset, int whence) {
    return lseek(fd, offset, whence);
}

static inline SceUID sceIoOpen(const char *file, int flags, SceMode mode) {
    return (SceUID)open(file, flags, (mode_t)mode);
}

static inline int sceIoRead(SceUID fd, void *data, SceSize size) {
    return (int)read(fd, data, size);
}

static inline int sceIoWrite(SceUID fd, const void *data, SceSize size) {
    return (int)write(fd, data, size);
}

static inline int sceIoClose(SceUID fd) {
    return close(fd);
}

static inline int sceIoRemove(const char *file) {
    return unlink(file);
}

static inline int sceIoRename(const char *oldname, const char *newname) {
    return rename(oldname, newname);
}

#endif
