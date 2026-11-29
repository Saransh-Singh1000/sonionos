#pragma once

#include <stdint.h>

typedef struct {
    uint8_t  revision;
    uint8_t  xsdt;
    uint8_t  valid;
    uint8_t  dsdt_valid;
    uint64_t rsdp_address;
    uint64_t root_table_address;
    uint32_t table_count;
    uint64_t fadt_address;
    uint64_t dsdt_address;
    uint32_t dsdt_length;
    uint8_t  x_dsdt_used;
} ACPIInfo;

int acpi_init(uint64_t rsdp_address);
int acpi_phys_range_valid(uint64_t addr, uint64_t len);
const ACPIInfo *acpi_get_info(void);
uint64_t acpi_find_table(const char signature[4]);
uint64_t acpi_find_table_nth(const char signature[4], uint32_t index);
const uint8_t *acpi_get_dsdt(uint32_t *out_length);