#ifndef SONION_SYS_STAT_H
#define SONION_SYS_STAT_H

#include <stdint.h>
#include "usyscall.h"

#define S_IFMT   0170000
#define S_IFDIR  0040000
#define S_IFREG  0100000
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)

struct stat {
    uint32_t st_mode;
    uint32_t st_size;
};

static inline int stat(const char *path, struct stat *buf) {
    if (!path || !buf) return -1;
    SonionStat st;
    if (sys_stat(path, &st) < 0) return -1;
    buf->st_size = st.size;
    buf->st_mode = st.is_dir ? (S_IFDIR | 0755) : (S_IFREG | 0644);
    return 0;
}

static inline int lstat(const char *path, struct stat *buf) { return stat(path, buf); }

#endif
