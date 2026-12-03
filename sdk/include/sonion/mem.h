#ifndef SONION_MEM_H
#define SONION_MEM_H
#include "../usyscall.h"
typedef struct { uint64_t total_kb, used_kb, free_kb; } SonionMemStats;
static inline int sonion_kmem(SonionMemStats *out) {
    uint64_t raw[7] = {0}; int rc = sys_kmem(raw);
    if (out) { out->total_kb = raw[0] / 1024ULL; out->used_kb = raw[1] / 1024ULL; out->free_kb = (raw[0] - raw[1]) / 1024ULL; }
    return rc;
}
void sonion_ui_mem(size_t *used_bytes, size_t *free_bytes, size_t *total_bytes);
static inline void *sonion_mmap(void *hint, size_t len, int prot) { return sys_mmap(hint, len, prot); }
static inline int sonion_munmap(void *addr, size_t len) { return sys_munmap(addr, len); }
#endif