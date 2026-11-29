#include "arch/vmm.h"
#include <string.h>

static uint64_t boot_cr3 = 0;
static uint8_t  pt_pool[128 * 4096] __attribute__((aligned(4096)));
static uint32_t pt_next = 0;

static uint64_t read_cr3(void) {
    uint64_t v; __asm__ volatile ("mov %%cr3, %0" : "=r"(v)); return v;
}

void vmm_switch_cr3(uint64_t cr3) {
    if (cr3 && read_cr3() != cr3) __asm__ volatile ("mov %0, %%cr3" : : "r"(cr3) : "memory");
}

void vmm_init(void) {
    boot_cr3 = read_cr3();
}

uint64_t vmm_kernel_cr3(void) {
    return boot_cr3 ? boot_cr3 : read_cr3();
}

static uint64_t *alloc_pt_page(void) {
    if (pt_next >= 128) return 0;
    uint64_t *pt = (uint64_t *)&pt_pool[pt_next * 4096];
    pt_next++;
    memset(pt, 0, 4096);
    return pt;
}

uint64_t vmm_create_user_cr3(uint64_t user_virt_base, uint64_t phys_base, uint64_t size_bytes) {
    uint64_t kcr3 = vmm_kernel_cr3();
    if (!kcr3) return 0;
    uint64_t *kpml4 = (uint64_t *)(uintptr_t)(kcr3 & ~0xFFFULL);
    uint64_t *pml4  = alloc_pt_page();
    if (!pml4) return kcr3;

    memcpy(pml4, kpml4, 4096);

    uint64_t *pdpt = alloc_pt_page();
    uint64_t *pd   = alloc_pt_page();
    if (!pdpt || !pd) return kcr3;

    uint64_t *kpdpt = (uint64_t *)(uintptr_t)(kpml4[0] & ~0xFFFULL);
    memcpy(pdpt, kpdpt, 4096);
    uint64_t *kpd = (uint64_t *)(uintptr_t)(kpdpt[0] & ~0xFFFULL);
    memcpy(pd, kpd, 4096);

    uint64_t pages = (size_bytes + 0x1FFFFFULL) / 0x200000ULL;
    for (uint64_t i = 0; i < pages; i++) {
        uint64_t vaddr = user_virt_base + i * 0x200000ULL;
        uint64_t paddr = phys_base + i * 0x200000ULL;
        uint64_t pdi   = (vaddr >> 21) & 0x1FFULL;
        if (vaddr < 0x40000000ULL) pd[pdi] = (paddr & ~0x1FFFFFULL) | 0x87ULL;
    }

    pdpt[0] = ((uint64_t)(uintptr_t)pd)   | 0x07ULL;
    pml4[0] = ((uint64_t)(uintptr_t)pdpt) | 0x07ULL;
    return (uint64_t)(uintptr_t)pml4;
}
