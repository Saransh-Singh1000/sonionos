#ifndef SONION_FS_H
#define SONION_FS_H
#include "../usyscall.h"
static inline int     sonion_open(const char *p, const char *m)     { return sys_open(p, m); }
static inline int64_t sonion_read(int fd, void *buf, size_t n)      { return sys_read(fd, buf, n); }
static inline int64_t sonion_write(int fd, const void *b, size_t n) { return sys_fwrite(fd, b, n); }
static inline int     sonion_seek(int fd, int64_t off, int w)       { return sys_seek(fd, off, w); }
static inline int64_t sonion_tell(int fd)                           { return sys_tell(fd); }
static inline void    sonion_close(int fd)                          { sys_close(fd); }
static inline int     sonion_stat(const char *p, SonionStat *st)    { return sys_stat(p, st); }
static inline int     sonion_mkdir(const char *p)                   { return sys_mkdir(p); }
static inline int     sonion_remove(const char *p)                  { return sys_remove(p); }
static inline int     sonion_opendir(const char *p)                 { return sys_opendir(p); }
static inline int     sonion_readdir(int dd, UserDirEntry *e)       { return sys_readdir(dd, e); }
static inline void    sonion_closedir(int dd)                       { sys_closedir(dd); }
static inline void    sonion_disk_info(uint64_t out[4])             { sys_disk_info(out); }
#endif