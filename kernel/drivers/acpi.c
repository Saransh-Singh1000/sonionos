#include <stdint.h>
#include <stddef.h>
#include "drivers/acpi.h"

#define RSDP_SIGNATURE    "RSD PTR "
#define MAX_ACPI_TABLES   256
#define MAX_TABLE_BYTES   (4U * 1024U * 1024U)
#define IDENTITY_LIMIT_4G 0x100000000ULL

typedef struct __attribute__((packed)) {
    char     signature[8];
    uint8_t  checksum;
    char     oem_id[6];
    uint8_t  revision;
    uint32_t rsdt_address;
} RSDP1;

typedef struct __attribute__((packed)) {
    RSDP1    first;
    uint32_t length;
    uint64_t xsdt_address;
    uint8_t  extended_checksum;
    uint8_t  reserved[3];
} RSDP2;

typedef struct __attribute__((packed)) {
    char     signature[4];
    uint32_t length;
    uint8_t  revision;
    uint8_t  checksum;
    char     oem_id[6];
    char     oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} ACPISDTHeader;

static ACPIInfo info;

int acpi_phys_range_valid(uint64_t addr, uint64_t len) {
    if (addr == 0 || len == 0)
        return 0;
    if (addr >= IDENTITY_LIMIT_4G)
        return 0;
    if (len > (IDENTITY_LIMIT_4G - addr))
        return 0;
    return 1;
}

static uint8_t acpi_checksum(const void *data, uint32_t length) {
    const uint8_t *p = (const uint8_t *)data;
    uint8_t sum = 0;
    for (uint32_t i = 0; i < length; i++)
        sum = (uint8_t)(sum + p[i]);
    return sum;
}

static uint32_t read_u32(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint64_t read_u64(const uint8_t *p) {
    return (uint64_t)read_u32(p) |
           ((uint64_t)read_u32(p + 4) << 32);
}

static int signature_is(const char actual[4], const char expected[4]) {
    for (unsigned i = 0; i < 4; i++)
        if (actual[i] != expected[i])
            return 0;
    return 1;
}

static int validate_sdt(uint64_t address, const char expected_sig[4], uint32_t *out_len) {
    if (!acpi_phys_range_valid(address, sizeof(ACPISDTHeader)))
        return 0;

    const ACPISDTHeader *h = (const ACPISDTHeader *)(uintptr_t)address;
    if (h->length < sizeof(ACPISDTHeader) || h->length > MAX_TABLE_BYTES)
        return 0;

    if (!acpi_phys_range_valid(address, h->length))
        return 0;

    if (expected_sig && !signature_is(h->signature, expected_sig))
        return 0;

    if (acpi_checksum(h, h->length) != 0)
        return 0;

    if (out_len)
        *out_len = h->length;
    return 1;
}

static void acpi_parse_fadt_and_dsdt(void) {
    uint64_t fadt_addr = acpi_find_table("FACP");
    uint32_t fadt_len = 0;
    if (!fadt_addr || !validate_sdt(fadt_addr, "FACP", &fadt_len))
        return;

    info.fadt_address = fadt_addr;
    const uint8_t *fadt = (const uint8_t *)(uintptr_t)fadt_addr;

    /* FADT legacy 32-bit DSDT is at offset 40; ACPI 2.0+ 64-bit X_DSDT is at offset 140 */
    uint32_t legacy_dsdt = (fadt_len >= 44)  ? read_u32(fadt + 40)  : 0;
    uint64_t ext_dsdt    = (fadt_len >= 148) ? read_u64(fadt + 140) : 0;

    uint64_t chosen_dsdt = 0;
    uint8_t used_x_dsdt = 0;
    uint32_t dsdt_len = 0;

    if (ext_dsdt && validate_sdt(ext_dsdt, "DSDT", &dsdt_len)) {
        chosen_dsdt = ext_dsdt;
        used_x_dsdt = 1;
    } else if (legacy_dsdt && validate_sdt((uint64_t)legacy_dsdt, "DSDT", &dsdt_len)) {
        chosen_dsdt = (uint64_t)legacy_dsdt;
        used_x_dsdt = 0;
    }

    if (chosen_dsdt) {
        info.dsdt_address = chosen_dsdt;
        info.dsdt_length  = dsdt_len;
        info.x_dsdt_used  = used_x_dsdt;
        info.dsdt_valid   = 1;
    }
}

int acpi_init(uint64_t address) {
    info = (ACPIInfo){0};

    if (!acpi_phys_range_valid(address, sizeof(RSDP1)))
        return -1;

    const RSDP1 *r1 = (const RSDP1 *)(uintptr_t)address;
    for (unsigned i = 0; i < 8; i++)
        if (r1->signature[i] != RSDP_SIGNATURE[i])
            return -1;

    if (acpi_checksum(r1, sizeof(RSDP1)) != 0)
        return -1;

    info.rsdp_address = address;
    info.revision     = r1->revision;

    uint64_t root = (uint64_t)r1->rsdt_address;
    uint8_t use_xsdt = 0;

    if (r1->revision >= 2) {
        if (!acpi_phys_range_valid(address, sizeof(RSDP2)))
            return -1;

        const RSDP2 *r2 = (const RSDP2 *)r1;
        if (r2->length < sizeof(RSDP2) || r2->length > 4096)
            return -1;
        if (!acpi_phys_range_valid(address, r2->length))
            return -1;
        if (acpi_checksum(r2, r2->length) != 0)
            return -1;

        if (r2->xsdt_address && validate_sdt(r2->xsdt_address, "XSDT", 0)) {
            root = r2->xsdt_address;
            use_xsdt = 1;
        }
    }

    uint32_t root_len = 0;
    if (!validate_sdt(root, use_xsdt ? "XSDT" : "RSDT", &root_len))
        return -1;

    uint32_t payload = root_len - (uint32_t)sizeof(ACPISDTHeader);
    uint32_t stride  = use_xsdt ? 8U : 4U;
    if ((payload % stride) != 0)
        return -1;

    uint32_t count = payload / stride;
    if (count > MAX_ACPI_TABLES)
        return -1;

    info.root_table_address = root;
    info.table_count        = count;
    info.xsdt               = use_xsdt;
    info.valid              = 1;

    acpi_parse_fadt_and_dsdt();
    return 0;
}

const ACPIInfo *acpi_get_info(void) {
    return info.valid ? &info : 0;
}

uint64_t acpi_find_table_nth(const char signature[4], uint32_t index) {
    if (!info.valid || !signature)
        return 0;

    const ACPISDTHeader *root = (const ACPISDTHeader *)(uintptr_t)info.root_table_address;
    const uint8_t *entries = (const uint8_t *)root + sizeof(*root);
    uint32_t seen = 0;

    for (uint32_t i = 0; i < info.table_count; i++) {
        uint64_t addr = info.xsdt
            ? read_u64(entries + (size_t)i * 8)
            : (uint64_t)read_u32(entries + (size_t)i * 4);

        if (!validate_sdt(addr, signature, 0))
            continue;

        if (seen == index)
            return addr;
        seen++;
    }

    return 0;
}

uint64_t acpi_find_table(const char signature[4]) {
    return acpi_find_table_nth(signature, 0);
}

const uint8_t *acpi_get_dsdt(uint32_t *out_length) {
    if (!info.valid || !info.dsdt_valid || !info.dsdt_address)
        return 0;
    if (!acpi_phys_range_valid(info.dsdt_address, info.dsdt_length))
        return 0;
    if (out_length)
        *out_length = info.dsdt_length;
    return (const uint8_t *)(uintptr_t)info.dsdt_address;
}