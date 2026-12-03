#ifndef SONION_VMM_H
#define SONION_VMM_H

#include <stdint.h>

void     vmm_init(void);
uint64_t vmm_kernel_cr3(void);
uint64_t vmm_create_user_cr3(uint64_t user_virt_base, uint64_t phys_base, uint64_t size_bytes);
void     vmm_switch_cr3(uint64_t cr3);

uint64_t vmm_mmap(uint64_t hint_vaddr, uint64_t size_bytes);
int      vmm_munmap(uint64_t vaddr, uint64_t size_bytes);
#endif
