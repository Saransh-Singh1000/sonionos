#ifndef SONION_ZSH_COMPAT_H
#define SONION_ZSH_COMPAT_H
#include "pwd.h"
#include "grp.h"
#define HAVE_SETUID 1
#define HAVE_SETEUID 1
#define HAVE_SETGID 1
#define HAVE_SETEGID 1

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "usyscall.h"
#include "unistd.h"
#include "termios.h"
#include "sys/stat.h"

#define TIOCGWINSZ 0x5413
#define SIGINT  2
#define SIGQUIT 3
#define SIGKILL 9
#define SIGTERM 15
#define SIGCHLD 17
#define SIGTSTP 20
#define SIGWINCH 28
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2
#define O_CREAT  0100
#define O_TRUNC  01000
#define O_NOCTTY 0400
int open(const char *path, int flags, ...);
int close(int fd);
long read(int fd, void *buf, size_t n);
long write(int fd, const void *buf, size_t n);
int dup(int oldfd);
int unlink(const char *path);
void _exit(int code);
FILE *fdopen(int fd, const char *mode);

struct winsize { unsigned short ws_row, ws_col, ws_xpixel, ws_ypixel; };
static inline int ioctl(int fd, unsigned long req, void *arg) {
    (void)fd;
    if (req == TIOCGWINSZ && arg) {
        struct winsize *ws = (struct winsize *)arg;
        ws->ws_row = 40; ws->ws_col = 112; ws->ws_xpixel = 672; ws->ws_ypixel = 440;
        return 0;
    }
    return -1;
}

static inline int kill(int pid, int sig) { (void)sig; return sys_kill(pid); }
static inline int waitpid(int pid, int *st, int opt) { (void)pid; (void)opt; if (st) *st = 0; return pid; }
static inline int getpid(void) { return 2; }
static inline int getppid(void) { return 1; }
static inline uint32_t getuid(void) { return 0; }
static inline uint32_t geteuid(void) { return 0; }


typedef uint64_t dev_t;
typedef uint64_t ino_t;
typedef int64_t  off_t;
typedef int64_t  ssize_t;
typedef int      pid_t;
typedef uint32_t uid_t;
typedef uint32_t gid_t;
typedef uint32_t mode_t;

struct timeval  { long tv_sec; long tv_usec; };

static inline int setuid(uid_t u) { (void)u; return 0; }
static inline int seteuid(uid_t u) { (void)u; return 0; }
static inline int setgid(gid_t g) { (void)g; return 0; }
static inline int setegid(gid_t g) { (void)g; return 0; }
static inline gid_t getgid(void) { return 0; }
static inline gid_t getegid(void) { return 0; }


struct tms { long tms_utime, tms_stime, tms_cutime, tms_cstime; };
long times(struct tms *t);
uint32_t umask(uint32_t m);


struct utsname { char sysname[65], nodename[65], release[65], version[65], machine[65]; };
int uname(struct utsname *u);




#define SIGHUP   1
#define SIGPIPE  13
#define SIGALRM  14
#define SIGUSR1  10
#define SIGUSR2  12
#define SIGCONT  18
#define SIGSTOP  19
#define SIGTTIN  21
#define SIGTTOU  22

#define O_EXCL     0200
#define O_APPEND   02000
#define O_NONBLOCK 04000
#define O_NDELAY   O_NONBLOCK

int fileno(FILE *f);
int link(const char *oldpath, const char *newpath);
off_t lseek(int fd, off_t offset, int whence);


#define SIGHUP   1
#define SIGPIPE  13
#define SIGALRM  14
#define SIGUSR1  10
#define SIGUSR2  12
#define SIGCONT  18
#define SIGSTOP  19
#define SIGTTIN  21
#define SIGTTOU  22

#define O_EXCL     0200
#define O_APPEND   02000
#define O_NONBLOCK 04000
#define O_NDELAY   O_NONBLOCK

int fileno(FILE *f);
int link(const char *oldpath, const char *newpath);
off_t lseek(int fd, off_t offset, int whence);

pid_t getpgrp(void);
int   setpgrp(pid_t pid, pid_t pgid);
int   setpgid(pid_t pid, pid_t pgid);

#define F_DUPFD    0
#define F_GETFD    1
#define F_SETFD    2
#define F_GETFL    3
#define F_SETFL    4
#define F_GETLK    5
#define F_SETLK    6
#define F_SETLKW   7
#define FD_CLOEXEC 1
#define F_RDLCK    0
#define F_WRLCK    1
#define F_UNLCK    2

struct flock { short l_type, l_whence; off_t l_start, l_len; pid_t l_pid; };
int fcntl(int fd, int cmd, ...);

char *ttyname(int fd);

#define NSIG        32
#define SIG_BLOCK   0
#define SIG_UNBLOCK 1
#define SIG_SETMASK 2
#define SA_RESTART  0x10000000

typedef uint64_t sigset_t;
struct sigaction {
    void (*sa_handler)(int);
    sigset_t sa_mask;
    int sa_flags;
};

static inline int sigemptyset(sigset_t *s) { if (s) *s = 0; return 0; }
static inline int sigfillset(sigset_t *s)  { if (s) *s = ~0ULL; return 0; }
static inline int sigaddset(sigset_t *s, int sig) { if (s && sig > 0 && sig < 64) *s |= (1ULL << sig); return 0; }
static inline int sigdelset(sigset_t *s, int sig) { if (s && sig > 0 && sig < 64) *s &= ~(1ULL << sig); return 0; }
static inline int sigismember(const sigset_t *s, int sig) { return (s && sig > 0 && sig < 64) ? (int)((*s >> sig) & 1ULL) : 0; }
static inline int sigsuspend(const sigset_t *m) { (void)m; return -1; }

int sigaction(int sig, const struct sigaction *act, struct sigaction *oact);
int sigprocmask(int how, const sigset_t *set, sigset_t *oset);



#define TIOCGPGRP  0x540F
#define TIOCSPGRP  0x5410
#define MB_CUR_MAX 1

static inline unsigned int sleep(unsigned int s) {
    uint64_t end = sys_clock() + (uint64_t)s * 1000ULL; while (sys_clock() < end) {}
    return 0;
}


#define TCGETS  0x5401
#define TCSETS  0x5402
#define TCSETSW 0x5403
#define TCSETSF 0x5404

extern void *cur_term;
int setupterm(const char *term, int filedes, int *errret);
int del_curterm(void *oterm);
char *mktemp(char *tmpl);
static inline int isascii(int c) { return ((unsigned int)c) < 128U; }


#define INLCR  0000100
#define IGNCR  0000200
#define ICRNL  0000400
#define IXON   0002000
#define IXOFF  0010000
#define OPOST  0000001
#define ONLCR  0000004

#ifndef EWOULDBLOCK
#define EWOULDBLOCK 11
#endif

static inline unsigned int alarm(unsigned int s) { (void)s; return 0; }

#endif
