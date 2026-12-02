#ifndef SONION_SYS_H
#define SONION_SYS_H
#include "../usyscall.h"
static inline const volatile SonionSysInfo *sonion_sysinfo(void) { return (const volatile SonionSysInfo *)(uintptr_t)SYSINFO_PAGE_ADDR; }
static inline int64_t  sonion_uptime_ms(void) { return sys_clock(); }
static inline int64_t  sonion_time(void)      { return sys_time(); }
static inline uint16_t sonion_cpl(void)       { return get_current_cpl(); }
static inline void     sonion_reboot(void)    { sys_reboot(); }
static inline void     sonion_poweroff(void)  { sys_poweroff(); }
static inline int sonion_set_tz(int offset_sec, const char *name) { return sys_set_tz(offset_sec, name); }
static inline int sonion_get_tz(char *name_out, size_t max_len) { return sys_get_tz(name_out, max_len); }
#endif