#ifndef SONION_TERMIOS_H
#define SONION_TERMIOS_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define ICANON  0x0002U
#define ECHO    0x0008U
#define ISIG    0x0001U
#define TCSANOW 0
#define VINTR 0
#define VQUIT 1
#define VERASE 2
#define VKILL 3
#define VEOF 4
#define VTIME 5
#define VMIN 6
#define VSTART 8
#define VSTOP 9
#define VSUSP 10
#define NCCS 16

typedef uint32_t tcflag_t;
typedef uint8_t  cc_t;

struct termios {
    tcflag_t c_iflag;
    tcflag_t c_oflag;
    tcflag_t c_cflag;
    tcflag_t c_lflag;
    cc_t     c_cc[16];
};

static inline int tcgetattr(int fd, struct termios *t) {
    (void)fd;
    if (!t) return -1;
    memset(t, 0, sizeof(*t));
    FILE *f = fopen("/dev/tty0.ctl", "rb");
    if (!f) return -1;
    char buf[64] = {0};
    fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    if (strstr(buf, "icanon=1")) t->c_lflag |= ICANON;
    if (strstr(buf, "echo=1"))   t->c_lflag |= ECHO;
    return 0;
}

static inline int tcsetattr(int fd, int opt, const struct termios *t) {
    (void)fd; (void)opt;
    if (!t) return -1;
    FILE *f = fopen("/dev/tty0.ctl", "wb");
    if (!f) return -1;
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "icanon=%d echo=%d",
             (t->c_lflag & ICANON) ? 1 : 0,
             (t->c_lflag & ECHO)   ? 1 : 0);
    fwrite(cmd, 1, strlen(cmd), f);
    fclose(f);
    return 0;
}

#endif
