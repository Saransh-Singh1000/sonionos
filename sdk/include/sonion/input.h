#ifndef SONION_INPUT_H
#define SONION_INPUT_H
#include "../usyscall.h"
#include "../bootinfo.h"
static inline int sonion_poll_key(SonionKeyEvent *ev) { return sys_poll_key(ev); }
#endif