#ifndef PSP2_CTRL_H
#define PSP2_CTRL_H

#include <psp2/types.h>

#define SCE_CTRL_SELECT   (1 << 0)
#define SCE_CTRL_L3       (1 << 1)
#define SCE_CTRL_R3       (1 << 2)
#define SCE_CTRL_START    (1 << 3)
#define SCE_CTRL_UP       (1 << 4)
#define SCE_CTRL_RIGHT    (1 << 5)
#define SCE_CTRL_DOWN     (1 << 6)
#define SCE_CTRL_LEFT     (1 << 7)
#define SCE_CTRL_LTRIGGER (1 << 8)
#define SCE_CTRL_RTRIGGER (1 << 9)
#define SCE_CTRL_L1       (1 << 8)
#define SCE_CTRL_R1       (1 << 9)
#define SCE_CTRL_TRIANGLE (1 << 12)
#define SCE_CTRL_CIRCLE   (1 << 13)
#define SCE_CTRL_CROSS    (1 << 14)
#define SCE_CTRL_SQUARE   (1 << 15)

typedef struct {
    SceUInt64 timeStamp;
    SceUInt32 buttons;
    SceUInt8 lx;
    SceUInt8 ly;
    SceUInt8 rx;
    SceUInt8 ry;
    SceUInt8 up;
    SceUInt8 right;
    SceUInt8 down;
    SceUInt8 left;
    SceUInt8 l2;
    SceUInt8 r2;
    SceUInt8 l1;
    SceUInt8 r1;
    SceUInt8 triangle;
    SceUInt8 circle;
    SceUInt8 cross;
    SceUInt8 square;
    SceUInt8 reserved[4];
} SceCtrlData;

#define SCE_CTRL_MODE_ANALOG 1
static inline int sceCtrlSetSamplingMode(int mode) { (void)mode; return 0; }
int sceCtrlPeekBufferPositive(int port, SceCtrlData *pad_data, int count);

#endif
