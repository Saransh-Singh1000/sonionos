#ifndef SONION_PROC_H
#define SONION_PROC_H
#include "../usyscall.h"
static inline void sonion_exit(int code)                 { sys_exit(code); }
static inline int  sonion_exec(const char *path)         { return sys_exec(path); }
static inline int  sonion_spawn(const char *path)        { return sys_spawn_bg(path); }
static inline int  sonion_kill(int pid)                  { return sys_kill(pid); }
static inline int  sonion_ps(UserTaskInfo *out, int max) { return sys_ps(out, max); }
static inline int  sonion_pipe(int fds[2])               { return sys_pipe(fds); }
static inline int  sonion_dup2(int oldfd, int newfd)     { return sys_dup2(oldfd, newfd); }
#endif