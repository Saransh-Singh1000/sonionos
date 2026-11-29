#pragma once
#include <stdint.h>
#include <string.h>
#include "usyscall.h"
struct dirent { char d_name[128]; uint8_t d_type; };
typedef struct { int dd; struct dirent ent; } DIR;
static inline DIR *opendir(const char *p) { int d = sys_opendir(p); if (d < 0) return 0; static DIR dir; dir.dd = d; return &dir; }
static inline struct dirent *readdir(DIR *d) {
    if (!d) return 0; UserDirEntry e;
    if (sys_readdir(d->dd, &e) <= 0) return 0;
    strncpy(d->ent.d_name, e.name, 127); d->ent.d_name[127] = 0; d->ent.d_type = e.is_dir ? 4 : 8;
    return &d->ent;
}
static inline int closedir(DIR *d) { if (!d) return -1; sys_closedir(d->dd); return 0; }
