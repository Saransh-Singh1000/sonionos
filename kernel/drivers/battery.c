#include "drivers/battery.h"
#include "drivers/acpi.h"
#include <string.h>

static inline void outb(uint16_t p, uint8_t v) { __asm__ volatile ("outb %0, %1" : : "a"(v), "Nd"(p)); }
static inline uint8_t inb(uint16_t p)          { uint8_t v; __asm__ volatile ("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }

static uint16_t ec_data_port = 0x62;
static uint16_t ec_cmd_port  = 0x66;
static uint8_t  ec_available = 0;
static uint8_t  acpi_bat_aml = 0;

static int ec_wait_ibf_clear(void) {
    for (int i = 0; i < 20000; i++) {
        uint8_t st = inb(ec_cmd_port);
        if (st == 0xFF) return 0;
        if (!(st & 0x02)) return 1;
    }
    return 0;
}

static int ec_wait_obf_set(void) {
    for (int i = 0; i < 20000; i++) {
        uint8_t st = inb(ec_cmd_port);
        if (st == 0xFF) return 0;
        if (st & 0x01) return 1;
    }
    return 0;
}

static int ec_read_reg(uint8_t reg, uint8_t *val) {
    if (!ec_available || !val) return 0;
    if (!ec_wait_ibf_clear()) return 0;
    outb(ec_cmd_port, 0x80); /* RD_EC */
    if (!ec_wait_ibf_clear()) return 0;
    outb(ec_data_port, reg);
    if (!ec_wait_obf_set()) return 0;
    *val = inb(ec_data_port);
    return 1;
}

static int dsdt_has_battery_hid(const uint8_t *dsdt, uint32_t len) {
    if (!dsdt || len < 44) return 0;
    /* EISA ID for PNP0C0A (Control Method Battery) = 0x41D00C0A (bytes: 41 D0 0C 0A) */
    for (uint32_t i = 36; i + 4 <= len; i++) {
        if (dsdt[i] == 0x41 && dsdt[i + 1] == 0xD0 &&
            dsdt[i + 2] == 0x0C && dsdt[i + 3] == 0x0A) {
            return 1;
        }
    }
    return 0;
}

void battery_init(void) {
    ec_available = 0;
    acpi_bat_aml = 0;

    uint64_t ecdt = acpi_find_table("ECDT");
    if (ecdt) {
        const uint8_t *p = (const uint8_t *)(uintptr_t)ecdt;
        uint32_t len = *(const uint32_t *)(p + 4);
        if (len >= 56) {
            uint16_t ctrl = *(const uint16_t *)(p + 40);
            uint16_t data = *(const uint16_t *)(p + 52);
            if (ctrl && data) { ec_cmd_port = ctrl; ec_data_port = data; }
        }
    }

    uint64_t fadt = acpi_find_table("FACP");
    if (fadt) {
        const uint8_t *p = (const uint8_t *)(uintptr_t)fadt;
        uint32_t len = *(const uint32_t *)(p + 4);
        uint64_t dsdt_addr = (len >= 148) ? *(const uint64_t *)(p + 140) : 0;
        if (!dsdt_addr && len >= 44) dsdt_addr = *(const uint32_t *)(p + 40);
        if (dsdt_addr) {
            const uint8_t *dsdt = (const uint8_t *)(uintptr_t)dsdt_addr;
            uint32_t dlen = *(const uint32_t *)(dsdt + 4);
            if (dlen >= 36 && dlen <= 2 * 1024 * 1024) {
                acpi_bat_aml = (uint8_t)dsdt_has_battery_hid(dsdt, dlen);
            }
        }
    }

    uint8_t st = inb(ec_cmd_port);
    if (st != 0xFF && (ecdt || acpi_bat_aml)) {
        ec_available = 1;
    }
}

void battery_poll(SonionBatteryInfo *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->ac_online = 1;
    out->percent   = 100;

    if (!ec_available && !acpi_bat_aml) {
        out->present = 0;
        return;
    }

    /* Read standard ACPI EC battery status/capacity registers when present */
    uint8_t st = 0, rem_lo = 0, rem_hi = 0, full_lo = 0, full_hi = 0, rate_lo = 0, rate_hi = 0;
    if (ec_read_reg(0x01, &st) && st != 0xFF && (st & 0x10)) {
        out->present   = 1;
        out->ac_online = (st & 0x01) ? 1 : 0;
        out->charging  = (st & 0x02) ? 1 : ((st & 0x04) ? 2 : 0);

        ec_read_reg(0x02, &rem_lo);  ec_read_reg(0x03, &rem_hi);
        ec_read_reg(0x04, &full_lo); ec_read_reg(0x05, &full_hi);
        ec_read_reg(0x06, &rate_lo); ec_read_reg(0x07, &rate_hi);

        uint32_t rem  = (uint32_t)rem_lo  | ((uint32_t)rem_hi  << 8);
        uint32_t full = (uint32_t)full_lo | ((uint32_t)full_hi << 8);
        uint32_t rate = (uint32_t)rate_lo | ((uint32_t)rate_hi << 8);

        out->remaining_mah = rem;
        out->full_mah      = full ? full : 5000;
        out->rate_mw       = rate;
        uint32_t pct = (full > 0) ? ((rem * 100U) / full) : 100U;
        out->percent = (uint8_t)(pct > 100U ? 100U : pct);
    } else {
        out->present   = 0;
        out->ac_online = 1;
        out->charging  = 0;
        out->percent   = 100;
    }
}
