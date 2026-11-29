#ifndef SONION_SYS_STAT_H
#define SONION_SYS_STAT_H

#include <stdint.h>
#include "usyscall.h"

#define S_IFMT   0170000
#define S_IFDIR  0040000
#define S_IFREG  0100000
#define S_IFLNK  0120000
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)

struct stat {
    uint64_t st_dev;
    uint64_t st_ino;
    uint32_t st_mode;
    uint32_t st_nlink;
    uint32_t st_uid;
    uint32_t st_gid;
    uint64_t st_rdev;
    int64_t  st_size;
    int64_t  st_atime;
    int64_t  st_mtime;
    int64_t  st_ctime;
};

static inline int stat(const char *path, struct stat *buf) {
    if (!path || !buf) return -1;
    SonionStat st;
    if (sys_stat(path, &st) < 0) return -1;
    buf->st_dev = 1; buf->st_ino = (uint64_t)(uintptr_t)path;
    buf->st_size = (int64_t)st.size;
    buf->st_mode = st.is_dir ? (S_IFDIR | 0755) : (S_IFREG | 0644);
    buf->st_nlink = 1; buf->st_uid = 0; buf->st_gid = 0; buf->st_rdev = 0;
    buf->st_atime = buf->st_mtime = buf->st_ctime = 0;
    return 0;
}

static inline int lstat(const char *path, struct stat *buf) { return stat(path, buf); }
static inline int fstat(int fd, struct stat *buf) {
    (void)fd; if (!buf) return -1;
    buf->st_dev = 1; buf->st_ino = 1; buf->st_mode = S_IFREG | 0644; buf->st_size = 0;
    return 0;
}

#endif
