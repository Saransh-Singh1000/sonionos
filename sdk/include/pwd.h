#pragma once
#include <stdint.h>
struct passwd { char *pw_name, *pw_passwd; uint32_t pw_uid, pw_gid; char *pw_gecos, *pw_dir, *pw_shell; };
static inline struct passwd *getpwuid(uint32_t uid) {
    (void)uid;
    static struct passwd pw = { "root", "x", 0, 0, "root", "/USER", "/USER/ZSH.SON" };
    return &pw;
}
static inline struct passwd *getpwnam(const char *n) { (void)n; return getpwuid(0); }
static inline void setpwent(void) {}
static inline void endpwent(void) {}
static inline struct passwd *getpwent(void) { return 0; }
