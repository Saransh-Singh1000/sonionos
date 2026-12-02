#ifndef SONION_DEV_H
#define SONION_DEV_H
#include "fs.h"
#define SONION_DEV_VIDEO "/dev/video/ctl"
#define SONION_DEV_INPUT "/dev/input/ctl"
#define SONION_DEV_TTY   "/dev/tty0.ctl"
#define SONION_DEV_POWER "/dev/power/ctl"
#define SONION_DEV_AUDIO "/dev/snd/ctl"
static inline int sonion_dev_read(const char *dev_path, char *buf, size_t max_len) {
    if (!buf || max_len == 0) return -1;
    int fd = sonion_open(dev_path, "rb"); if (fd < 0) return -1;
    int64_t n = sonion_read(fd, buf, max_len - 1); sonion_close(fd);
    buf[n > 0 ? n : 0] = 0; return (int)n;
}
#endif