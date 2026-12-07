#ifndef PSP2_TOUCH_H
#define PSP2_TOUCH_H

#include <psp2/types.h>

#define SCE_TOUCH_PORT_FRONT 0
#define SCE_TOUCH_PORT_BACK  1
#define SCE_TOUCH_MAX_REPORT 8

typedef struct {
    SceUInt8 id;
    SceUInt8 force;
    SceUInt16 x;
    SceUInt16 y;
    SceUInt8 info;
    SceUInt8 reserved[7];
} SceTouchReport;

#define SCE_TOUCH_REPORT_INFO_HIDE_UPPER_LAYER (1 << 0)

typedef struct {
    SceUInt64 timeStamp;
    SceUInt32 status;
    SceUInt32 reportNum;
    SceTouchReport report[SCE_TOUCH_MAX_REPORT];
} SceTouchData;

typedef struct {
    SceInt16 minAaX;
    SceInt16 minAaY;
    SceInt16 maxAaX;
    SceInt16 maxAaY;
    SceInt16 minDispX;
    SceInt16 minDispY;
    SceInt16 maxDispX;
    SceInt16 maxDispY;
    SceUInt8 minForce;
    SceUInt8 maxForce;
} SceTouchPanelInfo;

typedef int SceTouchSamplingState;
#define SCE_TOUCH_SAMPLING_STATE_STOP  0
#define SCE_TOUCH_SAMPLING_STATE_START 1

int sceTouchSetSamplingState(int port, int state);
static inline int sceTouchGetSamplingState(int port, SceTouchSamplingState *pState) {
    (void)port; if (pState) *pState = SCE_TOUCH_SAMPLING_STATE_START; return 0;
}
int sceTouchGetPanelInfo(int port, SceTouchPanelInfo *pPanelInfo);
int sceTouchPeek(int port, SceTouchData *pData, SceUInt32 nBufs);

#endif
