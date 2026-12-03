#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../usyscall.h"

#define UHEAP_FALLBACK_BASE 0x04000000ULL
#define UHEAP_FALLBACK_SIZE (32ULL * 1024ULL * 1024ULL)
#define MMAP_CHUNK_SIZE     (4ULL * 1024ULL * 1024ULL)

typedef struct BlockHdr {
    size_t size;
    int    free;
    struct BlockHdr *next;
} BlockHdr;

static BlockHdr *uheap_head = 0;
static int fallback_used = 0;

static BlockHdr *grow_heap(size_t min_bytes) {
    size_t req = (min_bytes + sizeof(BlockHdr) + MMAP_CHUNK_SIZE - 1) & ~(size_t)(MMAP_CHUNK_SIZE - 1);
    void *mem = sys_mmap(0, req, 3);
    if (!mem && !fallback_used) {
        fallback_used = 1;
        mem = (void *)(uintptr_t)UHEAP_FALLBACK_BASE;
        req = (size_t)UHEAP_FALLBACK_SIZE;
    }
    if (!mem) return 0;
    BlockHdr *blk = (BlockHdr *)mem;
    blk->size = req - sizeof(BlockHdr);
    blk->free = 1;
    blk->next = 0;
    if (!uheap_head) { uheap_head = blk; return blk; }
    BlockHdr *tail = uheap_head;
    while (tail->next) tail = tail->next;
    tail->next = blk;
    return blk;
}

void *malloc(size_t size) {
    if (size == 0) size = 16;
    size = (size + 15ULL) & ~15ULL;
    if (!uheap_head && !grow_heap(size)) return 0;
    for (int attempt = 0; attempt < 2; attempt++) {
        BlockHdr *cur = uheap_head;
        while (cur) {
            if (cur->free && cur->size >= size) {
                if (cur->size >= size + sizeof(BlockHdr) + 32) {
                    BlockHdr *split = (BlockHdr *)((uint8_t *)(cur + 1) + size);
                    split->size = cur->size - size - sizeof(BlockHdr);
                    split->free = 1;
                    split->next = cur->next;
                    cur->size = size;
                    cur->next = split;
                }
                cur->free = 0;
                return (void *)(cur + 1);
            }
            cur = cur->next;
        }
        if (!grow_heap(size)) break;
    }
    return 0;
}

void free(void *ptr) {
    if (!ptr) return;
    BlockHdr *blk = ((BlockHdr *)ptr) - 1;
    blk->free = 1;
    BlockHdr *cur = uheap_head;
    while (cur && cur->next) {
        if (cur->free && cur->next->free && (uint8_t *)(cur + 1) + cur->size == (uint8_t *)cur->next) {
            cur->size += sizeof(BlockHdr) + cur->next->size;
            cur->next = cur->next->next;
        } else cur = cur->next;
    }
}

void *calloc(size_t nmemb, size_t size) {
    size_t tot = nmemb * size;
    void *p = malloc(tot);
    if (p) memset(p, 0, tot);
    return p;
}

void *realloc(void *ptr, size_t size) {
    if (!ptr) return malloc(size);
    if (size == 0) { free(ptr); return 0; }
    BlockHdr *blk = ((BlockHdr *)ptr) - 1;
    if (blk->size >= size) return ptr;
    void *np = malloc(size);
    if (!np) return 0;
    memcpy(np, ptr, blk->size);
    free(ptr);
    return np;
}

void sonion_ui_mem(size_t *used_out, size_t *free_out, size_t *total_out) {
    size_t used = 0, avail = 0;
    BlockHdr *cur = uheap_head;
    while (cur) {
        if (cur->free) avail += cur->size;
        else used += cur->size;
        cur = cur->next;
    }
    if (used_out) *used_out = used;
    if (free_out) *free_out = avail;
    if (total_out) *total_out = used + avail;
}