#ifndef SONION_BATTERY_H
#define SONION_BATTERY_H

#include <stdint.h>

typedef struct {
    uint8_t  present;       /* 1 = laptop battery detected, 0 = desktop / AC only */
    uint8_t  ac_online;     /* 1 = plugged into wall power */
    uint8_t  charging;      /* 1 = actively charging, 2 = discharging, 0 = idle/full */
    uint8_t  percent;       /* 0..100 */
    uint32_t remaining_mah; /* current remaining capacity in mAh */
    uint32_t full_mah;      /* full charge capacity in mAh */
    uint32_t rate_mw;       /* charge/discharge rate in mW */
} SonionBatteryInfo;

void battery_init(void);
void battery_poll(SonionBatteryInfo *out);

#endif
