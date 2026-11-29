#ifndef SONION_UNISTD_H
#define SONION_UNISTD_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "usyscall.h"
#include "sys/stat.h"

#define F_OK 0
#define R_OK 4
#define W_OK 2
#define X_OK 1

static char u_cwd[256] = "/USER";

static inline int pipe(int fds[2]) { return sys_pipe(fds); }
static inline int dup2(int oldfd, int newfd) { return sys_dup2(oldfd, newfd); }
static inline int access(const char *path, int mode) { (void)mode; struct stat st; return stat(path, &st); }
static inline char *getcwd(char *buf, size_t size) {
    if (!buf || size == 0) return 0;
    strncpy(buf, u_cwd, size - 1); buf[size - 1] = 0; return buf;
}
static inline int chdir(const char *path) {
    if (!path) return -1;
    int dd = sys_opendir(path);
    if (dd < 0) return -1;
    sys_closedir(dd);
    strncpy(u_cwd, path, sizeof(u_cwd) - 1); u_cwd[sizeof(u_cwd) - 1] = 0;
    return 0;
}
static inline int isatty(int fd) { return (fd == 0 || fd == 1 || fd == 2 || fd == 108) ? 1 : 0; }

#endif
