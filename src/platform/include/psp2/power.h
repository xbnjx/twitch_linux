#ifndef PSP2_POWER_H
#define PSP2_POWER_H
static inline int scePowerGetBatteryLifePercent(void) { return 100; }
static inline int scePowerIsBatteryCharging(void) { return 0; }
static inline int scePowerIsPowerOnline(void) { return 1; }
#endif
