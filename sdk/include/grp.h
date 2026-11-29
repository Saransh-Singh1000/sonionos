#pragma once
#include <stdint.h>
struct group { char *gr_name, *gr_passwd; uint32_t gr_gid; char **gr_mem; };
static inline struct group *getgrgid(uint32_t gid) {
    (void)gid;
    static char *mem[2] = { "root", 0 };
    static struct group gr = { "root", "x", 0, mem };
    return &gr;
}
static inline struct group *getgrnam(const char *n) { (void)n; return getgrgid(0); }
static inline int getgroups(int size, uint32_t list[]) {
    if (size > 0 && list) list[0] = 0;
    return 1;
}
static inline char *cuserid(char *s) { (void)s; return "root"; }
