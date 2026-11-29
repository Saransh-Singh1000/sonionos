#include "drivers/battery.h"
#include "drivers/acpi.h"
#include <string.h>

#define ACPI_UNKNOWN_VALUE 0xFFFFFFFFU
#define MAX_PKG_ITEMS      24

static inline void outb(uint16_t p, uint8_t v) { __asm__ volatile ("outb %0, %1" : : "a"(v), "Nd"(p)); }
static inline uint8_t inb(uint16_t p)          { uint8_t v; __asm__ volatile ("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }

static uint16_t ec_data_port = 0x62;
static uint16_t ec_cmd_port  = 0x66;
static uint8_t  ec_available = 0;

static SonionBatteryDetails g_details;
static uint32_t aml_bst_state     = ACPI_UNKNOWN_VALUE;
static uint32_t aml_bst_rate      = ACPI_UNKNOWN_VALUE;
static uint32_t aml_bst_remaining = ACPI_UNKNOWN_VALUE;
static uint8_t  has_static_bst    = 0;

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
    outb(ec_cmd_port, 0x80);
    if (!ec_wait_ibf_clear()) return 0;
    outb(ec_data_port, reg);
    if (!ec_wait_obf_set()) return 0;
    *val = inb(ec_data_port);
    return 1;
}

static uint32_t aml_decode_pkg_len(const uint8_t *p, uint32_t max_len, uint32_t *hdr_bytes) {
    if (!p || max_len == 0) return 0;
    uint8_t lead = p[0];
    uint32_t follow = (uint32_t)(lead >> 6);
    if (follow > 3 || (1U + follow) > max_len) return 0;
    uint32_t len = (follow == 0) ? (uint32_t)(lead & 0x3FU) : (uint32_t)(lead & 0x0FU);
    for (uint32_t i = 0; i < follow; i++) len |= ((uint32_t)p[1U + i] << (4U + 8U * i));
    if (hdr_bytes) *hdr_bytes = 1U + follow;
    return len;
}

static int aml_parse_integer(const uint8_t *buf, uint32_t end, uint32_t *pos, uint64_t *out_val) {
    if (!buf || !pos || !out_val || *pos >= end) return 0;
    uint32_t i = *pos;
    uint8_t op = buf[i];
    if (op == 0x00) { *out_val = 0; *pos = i + 1; return 1; }
    if (op == 0x01) { *out_val = 1; *pos = i + 1; return 1; }
    if (op == 0xFF) { *out_val = 0xFFFFFFFFFFFFFFFFULL; *pos = i + 1; return 1; }
    if (op == 0x0A && i + 2 <= end) { *out_val = buf[i + 1]; *pos = i + 2; return 1; }
    if (op == 0x0B && i + 3 <= end) { *out_val = (uint64_t)buf[i + 1] | ((uint64_t)buf[i + 2] << 8); *pos = i + 3; return 1; }
    if (op == 0x0C && i + 5 <= end) {
        *out_val = (uint64_t)buf[i + 1] | ((uint64_t)buf[i + 2] << 8) | ((uint64_t)buf[i + 3] << 16) | ((uint64_t)buf[i + 4] << 24);
        *pos = i + 5; return 1;
    }
    if (op == 0x0E && i + 9 <= end) {
        uint64_t v = 0;
        for (unsigned b = 0; b < 8; b++) v |= ((uint64_t)buf[i + 1 + b] << (8 * b));
        *out_val = v; *pos = i + 9; return 1;
    }
    return 0;
}

static int aml_skip_item(const uint8_t *buf, uint32_t end, uint32_t *pos) {
    if (!buf || !pos || *pos >= end) return 0;
    uint32_t i = *pos;
    if (buf[i] == 0x0D) {
        i++;
        while (i < end && buf[i] != 0) i++;
        if (i >= end) return 0;
        *pos = i + 1; return 1;
    }
    if (buf[i] == 0x11) {
        uint32_t hdr = 0, plen = aml_decode_pkg_len(buf + i + 1, end - (i + 1), &hdr);
        if (plen == 0 || i + 1 + plen > end) return 0;
        *pos = i + 1 + plen; return 1;
    }
    return 0;
}

static int aml_parse_package(const uint8_t *buf, uint32_t end, uint32_t pkg_op_pos,
                             uint64_t items[MAX_PKG_ITEMS], uint8_t item_valid[MAX_PKG_ITEMS], uint32_t *out_count) {
    if (!buf || pkg_op_pos + 2 > end || buf[pkg_op_pos] != 0x12) return 0;
    uint32_t hdr = 0, plen = aml_decode_pkg_len(buf + pkg_op_pos + 1, end - (pkg_op_pos + 1), &hdr);
    if (plen <= hdr + 1 || pkg_op_pos + 1 + plen > end) return 0;
    uint32_t p = pkg_op_pos + 1 + hdr, pkg_end = pkg_op_pos + 1 + plen, count = 0;
    uint8_t num_elements = buf[p++];
    for (uint32_t idx = 0; idx < num_elements && p < pkg_end && idx < MAX_PKG_ITEMS; idx++) {
        uint64_t val = 0;
        if (aml_parse_integer(buf, pkg_end, &p, &val)) { items[idx] = val; item_valid[idx] = 1; count = idx + 1; }
        else if (aml_skip_item(buf, pkg_end, &p)) { items[idx] = 0; item_valid[idx] = 0; count = idx + 1; }
        else break;
    }
    if (out_count) *out_count = count;
    return count > 0;
}
static int aml_eval_method_region(const uint8_t *buf, uint32_t start, uint32_t end,
                                  int expect_package, uint64_t *out_int,
                                  uint64_t pkg_items[MAX_PKG_ITEMS], uint8_t pkg_valid[MAX_PKG_ITEMS], uint32_t *pkg_count) {
    if (!buf || start >= end) return 0;
    if (!expect_package) {
        uint32_t p = start; uint64_t v = 0;
        if (aml_parse_integer(buf, end, &p, &v)) { if (out_int) *out_int = v; return 1; }
    } else if (buf[start] == 0x12) {
        return aml_parse_package(buf, end, start, pkg_items, pkg_valid, pkg_count);
    }
    for (uint32_t i = start; i + 1 < end; i++) {
        if (buf[i] != 0xA4) continue;
        uint32_t p = i + 1;
        if (!expect_package) {
            uint64_t v = 0;
            if (aml_parse_integer(buf, end, &p, &v)) { if (out_int) *out_int = v; return 1; }
        } else if (p < end && buf[p] == 0x12) {
            if (aml_parse_package(buf, end, p, pkg_items, pkg_valid, pkg_count)) return 1;
        }
    }
    return 0;
}

static void aml_apply_bif_or_bix(int is_bix, const uint64_t items[MAX_PKG_ITEMS], const uint8_t valid[MAX_PKG_ITEMS], uint32_t count) {
    uint32_t idx_unit = is_bix ? 1U : 0U, idx_des = is_bix ? 2U : 1U, idx_full = is_bix ? 3U : 2U, idx_volt = is_bix ? 5U : 4U;
    if (count > idx_unit && valid[idx_unit]) g_details.power_unit_mwh = (items[idx_unit] == 0) ? 1U : 0U;
    if (count > idx_des && valid[idx_des] && items[idx_des] < ACPI_UNKNOWN_VALUE) g_details.design_capacity = (uint32_t)items[idx_des];
    if (count > idx_full && valid[idx_full] && items[idx_full] < ACPI_UNKNOWN_VALUE) g_details.last_full_capacity = (uint32_t)items[idx_full];
    if (count > idx_volt && valid[idx_volt] && items[idx_volt] > 0 && items[idx_volt] < ACPI_UNKNOWN_VALUE) g_details.design_voltage_mv = (uint32_t)items[idx_volt];
}

static void aml_scan_battery_scope(const uint8_t *aml, uint32_t scope_start, uint32_t scope_end) {
    uint64_t items[MAX_PKG_ITEMS]; uint8_t valid[MAX_PKG_ITEMS]; uint32_t count = 0;
    for (uint32_t i = scope_start; i + 6 <= scope_end; i++) {
        uint8_t op = aml[i];
        if (op != 0x08 && op != 0x14) continue;
        uint32_t name_off = 0, body_start = 0, body_end = scope_end;
        if (op == 0x08) {
            name_off = i + 1; body_start = i + 5;
            if (body_start >= scope_end) continue;
        } else {
            uint32_t hdr = 0, plen = aml_decode_pkg_len(aml + i + 1, scope_end - (i + 1), &hdr);
            if (plen <= hdr + 5 || i + 1 + plen > scope_end) continue;
            name_off = i + 1 + hdr; body_start = name_off + 5; body_end = i + 1 + plen;
            if (body_start > body_end) continue;
        }
        const char *tag = (const char *)(aml + name_off);
        if (tag[0] == '_' && tag[1] == 'S' && tag[2] == 'T' && tag[3] == 'A') {
            g_details.has_sta = 1;
            uint64_t sta = 0;
            if (aml_eval_method_region(aml, body_start, body_end, 0, &sta, 0, 0, 0)) g_details.sta_value = (uint32_t)sta;
        } else if (tag[0] == '_' && tag[1] == 'B' && tag[2] == 'I' && (tag[3] == 'F' || tag[3] == 'X')) {
            int is_bix = (tag[3] == 'X');
            if (is_bix) g_details.has_bix = 1; else g_details.has_bif = 1;
            memset(valid, 0, sizeof(valid));
            if (aml_eval_method_region(aml, body_start, body_end, 1, 0, items, valid, &count)) aml_apply_bif_or_bix(is_bix, items, valid, count);
        } else if (tag[0] == '_' && tag[1] == 'B' && tag[2] == 'S' && tag[3] == 'T') {
            g_details.has_bst = 1;
            memset(valid, 0, sizeof(valid));
            if (aml_eval_method_region(aml, body_start, body_end, 1, 0, items, valid, &count) && count >= 3) {
                if (valid[0] && items[0] < ACPI_UNKNOWN_VALUE) aml_bst_state = (uint32_t)items[0];
                if (valid[1] && items[1] < ACPI_UNKNOWN_VALUE) aml_bst_rate = (uint32_t)items[1];
                if (valid[2] && items[2] < ACPI_UNKNOWN_VALUE) aml_bst_remaining = (uint32_t)items[2];
                has_static_bst = 1;
            }
        }
    }
}

static void aml_inspect_table(const uint8_t *table, uint32_t len) {
    if (!table || len <= 36) return;
    for (uint32_t i = 36; i + 4 <= len; i++) {
        int is_hid = (table[i] == 0x41 && table[i + 1] == 0xD0 && table[i + 2] == 0x0C && table[i + 3] == 0x0A);
        if (!is_hid && i + 7 <= len && memcmp(table + i, "PNP0C0A", 7) == 0) is_hid = 1;
        if (!is_hid) continue;
        g_details.acpi_hid_found = 1;
        if (!g_details.has_sta) g_details.sta_value = 0x1F;
        uint32_t scope_start = 36, scope_end = len;
        for (uint32_t back = i; back > 36; back--) {
            if (table[back - 1] == 0x5B && table[back] == 0x82) {
                uint32_t hdr = 0, plen = aml_decode_pkg_len(table + back + 1, len - (back + 1), &hdr);
                if (plen > hdr + 4 && back + 1 + plen <= len && (back + 1 + plen) > i) {
                    scope_start = back + 1 + hdr + 4; scope_end = back + 1 + plen; break;
                }
            }
        }
        aml_scan_battery_scope(table, scope_start, scope_end);
        break;
    }
}

static uint32_t normalize_to_mah(uint32_t raw_cap) {
    if (raw_cap == 0 || raw_cap == ACPI_UNKNOWN_VALUE) return 0;
    if (g_details.power_unit_mwh && g_details.design_voltage_mv > 0)
        return (uint32_t)(((uint64_t)raw_cap * 1000ULL) / (uint64_t)g_details.design_voltage_mv);
    return raw_cap;
}

void battery_init(void) {
    ec_available = 0; has_static_bst = 0;
    aml_bst_state = aml_bst_rate = aml_bst_remaining = ACPI_UNKNOWN_VALUE;
    memset(&g_details, 0, sizeof(g_details));

    uint64_t ecdt = acpi_find_table("ECDT");
    if (ecdt && acpi_phys_range_valid(ecdt, 56)) {
        const uint8_t *p = (const uint8_t *)(uintptr_t)ecdt;
        uint32_t len = *(const uint32_t *)(p + 4);
        if (len >= 56 && acpi_phys_range_valid(ecdt, len)) {
            uint16_t ctrl = *(const uint16_t *)(p + 40), data = *(const uint16_t *)(p + 52);
            if (ctrl && data) { ec_cmd_port = ctrl; ec_data_port = data; }
        }
    }

    uint32_t dsdt_len = 0;
    const uint8_t *dsdt = acpi_get_dsdt(&dsdt_len);
    if (dsdt && dsdt_len > 36) aml_inspect_table(dsdt, dsdt_len);

    if (!g_details.acpi_hid_found) {
        for (uint32_t idx = 0; idx < 16; idx++) {
            uint64_t ssdt_addr = acpi_find_table_nth("SSDT", idx);
            if (!ssdt_addr) break;
            const uint8_t *ssdt = (const uint8_t *)(uintptr_t)ssdt_addr;
            aml_inspect_table(ssdt, *(const uint32_t *)(ssdt + 4));
            if (g_details.acpi_hid_found) break;
        }
    }
    if (inb(ec_cmd_port) != 0xFF && (ecdt || g_details.acpi_hid_found)) ec_available = 1;
}

void battery_get_details(SonionBatteryDetails *out) { if (out) *out = g_details; }

void battery_poll(SonionBatteryInfo *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->ac_online = 1; out->percent = 100;
    if (!ec_available && !g_details.acpi_hid_found) { out->present = 0; return; }

    uint8_t st = 0, rem_lo = 0, rem_hi = 0, full_lo = 0, full_hi = 0, rate_lo = 0, rate_hi = 0;
    if (ec_available && ec_read_reg(0x01, &st) && st != 0xFF && (st & 0x10)) {
        out->present = 1; out->ac_online = (st & 0x01) ? 1 : 0;
        out->charging = (st & 0x02) ? 1 : ((st & 0x04) ? 2 : 0);
        ec_read_reg(0x02, &rem_lo); ec_read_reg(0x03, &rem_hi);
        ec_read_reg(0x04, &full_lo); ec_read_reg(0x05, &full_hi);
        ec_read_reg(0x06, &rate_lo); ec_read_reg(0x07, &rate_hi);
        uint32_t rem = (uint32_t)rem_lo | ((uint32_t)rem_hi << 8);
        uint32_t full = (uint32_t)full_lo | ((uint32_t)full_hi << 8);
        if (full == 0) {
            uint32_t aml_full = normalize_to_mah(g_details.last_full_capacity ? g_details.last_full_capacity : g_details.design_capacity);
            full = aml_full ? aml_full : 5000U;
        }
        out->remaining_mah = rem; out->full_mah = full;
        out->rate_mw = (uint32_t)rate_lo | ((uint32_t)rate_hi << 8);
        uint32_t pct = (full > 0) ? ((rem * 100U) / full) : 100U;
        out->percent = (uint8_t)(pct > 100U ? 100U : pct);
        return;
    }

    if (g_details.acpi_hid_found && (g_details.sta_value & 0x10U)) {
        out->present = 1;
        uint32_t full = normalize_to_mah(g_details.last_full_capacity ? g_details.last_full_capacity : g_details.design_capacity);
        uint32_t rem = has_static_bst ? normalize_to_mah(aml_bst_remaining) : full;
        if (full == 0) full = rem ? rem : 5000U;
        if (rem > full) rem = full;
        out->full_mah = full; out->remaining_mah = rem;
        out->rate_mw = (has_static_bst && aml_bst_rate != ACPI_UNKNOWN_VALUE) ? aml_bst_rate : 0U;
        if (has_static_bst && aml_bst_state != ACPI_UNKNOWN_VALUE) {
            out->charging = (aml_bst_state & 0x02U) ? 1 : ((aml_bst_state & 0x01U) ? 2 : 0);
            out->ac_online = (aml_bst_state & 0x01U) ? 0 : 1;
        }
        uint32_t pct = (full > 0) ? ((rem * 100U) / full) : 100U;
        out->percent = (uint8_t)(pct > 100U ? 100U : pct);
        return;
    }
    out->present = 0; out->ac_online = 1; out->charging = 0; out->percent = 100;
}