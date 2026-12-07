#ifndef PSP2_RTC_H
#define PSP2_RTC_H

#include <time.h>
#include <psp2/types.h>

typedef struct {
    SceUInt16 year;
    SceUInt16 month;
    SceUInt16 day;
    SceUInt16 hour;
    SceUInt16 minute;
    SceUInt16 second;
    SceUInt32 microsecond;
} SceDateTime;

static inline int sceRtcGetCurrentClockLocalTime(SceDateTime *time) {
    if (!time) return -1;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm_info;
    localtime_r(&ts.tv_sec, &tm_info);
    time->year = (SceUInt16)(tm_info.tm_year + 1900);
    time->month = (SceUInt16)(tm_info.tm_mon + 1);
    time->day = (SceUInt16)tm_info.tm_mday;
    time->hour = (SceUInt16)tm_info.tm_hour;
    time->minute = (SceUInt16)tm_info.tm_min;
    time->second = (SceUInt16)tm_info.tm_sec;
    time->microsecond = (SceUInt32)(ts.tv_nsec / 1000);
    return 0;
}

#endif
