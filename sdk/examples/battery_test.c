#include <stdio.h>
#include "drivers/battery.h"

int main(void) {
    FILE *f = fopen("/dev/battery", "rb");
    if (!f) { printf("[/dev/battery] Failed to open\n"); return 1; }

    SonionBatteryInfo bi;
    size_t n = fread(&bi, 1, sizeof(bi), f);
    fclose(f);

    if (n != sizeof(bi)) { printf("[/dev/battery] Read error\n"); return 1; }
    if (!bi.present) {
        printf("[/dev/battery] Desktop / AC Power (No battery detected, 100%%)\n");
    } else {
        const char *st = (bi.charging == 1) ? "Charging" : ((bi.charging == 2) ? "Discharging" : "Full/Idle");
        printf("[/dev/battery] %u%% (%s) | %u / %u mAh | %u mW\n",
               bi.percent, st, bi.remaining_mah, bi.full_mah, bi.rate_mw);
    }
    return 0;
}
