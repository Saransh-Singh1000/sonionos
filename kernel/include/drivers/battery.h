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

typedef struct {
    uint8_t  acpi_hid_found;     /* 1 = PNP0C0A battery device found in DSDT/SSDT */
    uint8_t  has_sta;            /* 1 = _STA object/method discovered */
    uint8_t  has_bif;            /* 1 = _BIF object/method discovered */
    uint8_t  has_bix;            /* 1 = _BIX object/method discovered */
    uint8_t  has_bst;            /* 1 = _BST object/method discovered */
    uint8_t  power_unit_mwh;     /* 1 = ACPI reports mWh (unit=0), 0 = reports mAh (unit=1) */
    uint32_t sta_value;          /* evaluated _STA bitmask */
    uint32_t design_capacity;    /* raw design capacity (mAh or mWh) */
    uint32_t last_full_capacity; /* raw last full charge capacity */
    uint32_t design_voltage_mv;  /* nominal design voltage in mV */
} SonionBatteryDetails;

void battery_init(void);
void battery_poll(SonionBatteryInfo *out);
void battery_get_details(SonionBatteryDetails *out);

#endif