#ifndef SONION_POWER_H
#define SONION_POWER_H
#include "dev.h"
#include <string.h>
typedef struct { int present, percent, charging; } SonionPowerInfo;
static inline int sonion_power_query(SonionPowerInfo *out) {
    if (!out) return -1; memset(out, 0, sizeof(*out)); out->percent = 100;
    char b[96]; if (sonion_dev_read(SONION_DEV_POWER, b, sizeof(b)) <= 0) return -1;
    if (strstr(b, "present=1")) out->present = 1;
    const char *p = strstr(b, "percent="); if (!p) p = strstr(b, "pct=");
    if (p) { while (*p && (*p < '0' || *p > '9')) p++; int v = 0; while (*p >= '0' && *p <= '9') v = v*10 + (*p++ - '0'); out->percent = v; }
    if (strstr(b, "charging=1") || strstr(b, "Charging")) out->charging = 1;
    return 0;
}
#endif