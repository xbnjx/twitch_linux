#ifndef PSP2_SYSMODULE_H
#define PSP2_SYSMODULE_H

#define SCE_SYSMODULE_IME 0
static inline int sceSysmoduleLoadModule(int id) { (void)id; return 0; }
static inline int sceSysmoduleUnloadModule(int id) { (void)id; return 0; }

#endif
