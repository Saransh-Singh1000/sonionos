#include "coreutils.h"
#include "usyscall.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char g_cwd[256] = "/home";

void coreutils_set_cwd(const char *cwd) {
    if (!cwd || !*cwd) return;
    strncpy(g_cwd, cwd, sizeof(g_cwd) - 1);
    g_cwd[sizeof(g_cwd) - 1] = 0;
}
const char *coreutils_get_cwd(void) { return g_cwd; }

void coreutils_resolve(const char *in, char *out, size_t max_out) {
    char tmp[512];
    if (!in || !*in) { strncpy(out, g_cwd, max_out - 1); out[max_out - 1] = 0; return; }
    if (in[0] == '/') snprintf(tmp, sizeof(tmp), "%s", in);
    else if (strcmp(g_cwd, "/") == 0) snprintf(tmp, sizeof(tmp), "/%s", in);
    else snprintf(tmp, sizeof(tmp), "%s/%s", g_cwd, in);

    char *segs[32]; int depth = 0;
    char *tok = strtok(tmp, "/");
    while (tok) {
        if (strcmp(tok, "..") == 0) { if (depth > 0) depth--; }
        else if (strcmp(tok, ".") != 0 && *tok) { if (depth < 32) segs[depth++] = tok; }
        tok = strtok(NULL, "/");
    }
    if (depth == 0) { strncpy(out, "/", max_out - 1); out[max_out - 1] = 0; return; }
    size_t pos = 0;
    for (int i = 0; i < depth && pos + 2 < max_out; i++) {
        out[pos++] = '/';
        size_t l = strlen(segs[i]);
        if (pos + l >= max_out) l = max_out - pos - 1;
        memcpy(out + pos, segs[i], l); pos += l;
    }
    out[pos] = 0;
}

static int cu_copy_file(const char *src_p, const char *dst_p) {
    int sfd = sys_open(src_p, "rb");
    if (sfd < 0) return -1;
    int dfd = sys_open(dst_p, "wb");
    if (dfd < 0) { sys_close(sfd); return -1; }
    char buf[2048];
    for (;;) {
        int64_t n = sys_read(sfd, buf, sizeof(buf));
        if (n <= 0) break;
        if (sys_fwrite(dfd, buf, (size_t)n) < 0) { sys_close(sfd); sys_close(dfd); return -1; }
    }
    sys_close(sfd); sys_close(dfd);
    return 0;
}

static int cu_ls(int argc, char **argv) {
    int long_fmt = 0, show_all = 0; const char *target = g_cwd;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-') {
            if (strchr(argv[i], 'l')) long_fmt = 1;
            if (strchr(argv[i], 'a') || strchr(argv[i], 'A')) show_all = 1;
        } else target = argv[i];
    }
    char path[256]; coreutils_resolve(target, path, sizeof(path));
    int dd = sys_opendir(path);
    if (dd < 0) { printf("ls: cannot access '%s': No such file or directory\n", target); return 1; }
    UserDirEntry ent;
    while (sys_readdir(dd, &ent) > 0) {
        if (!show_all && ent.name[0] == '.') continue;
        if (long_fmt) printf("%c %10u  %s%s\n", ent.is_dir ? 'd' : '-', ent.size, ent.name, ent.is_dir ? "/" : "");
        else printf("%s%s  ", ent.name, ent.is_dir ? "/" : "");
    }
    if (!long_fmt) printf("\n");
    sys_closedir(dd);
    return 0;
}

static int cu_cp(int argc, char **argv) {
    const char *s = 0, *d = 0;
    for (int i = 1; i < argc; i++) if (argv[i][0] != '-') { if (!s) s = argv[i]; else d = argv[i]; }
    if (!s || !d) { printf("cp: missing file operand\n"); return 1; }
    char sp[256], dp[256]; coreutils_resolve(s, sp, sizeof(sp)); coreutils_resolve(d, dp, sizeof(dp));
    if (cu_copy_file(sp, dp) < 0) { printf("cp: cannot copy '%s' to '%s'\n", s, d); return 1; }
    return 0;
}

static int cu_mv(int argc, char **argv) {
    const char *s = 0, *d = 0;
    for (int i = 1; i < argc; i++) if (argv[i][0] != '-') { if (!s) s = argv[i]; else d = argv[i]; }
    if (!s || !d) { printf("mv: missing file operand\n"); return 1; }
    char sp[256], dp[256]; coreutils_resolve(s, sp, sizeof(sp)); coreutils_resolve(d, dp, sizeof(dp));
    if (cu_copy_file(sp, dp) < 0) { printf("mv: cannot move '%s'\n", s); return 1; }
    sys_remove(sp);
    return 0;
}

static int cu_rm(int argc, char **argv) {
    int force = 0, rc = 0;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-') { if (strchr(argv[i], 'f')) force = 1; continue; }
        char p[256]; coreutils_resolve(argv[i], p, sizeof(p));
        if (sys_remove(p) < 0 && !force) { printf("rm: cannot remove '%s'\n", argv[i]); rc = 1; }
    }
    return rc;
}

static int cu_mkdir(int argc, char **argv) {
    int rc = 0;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-') continue;
        char p[256]; coreutils_resolve(argv[i], p, sizeof(p));
        if (sys_mkdir(p) < 0) { printf("mkdir: cannot create directory '%s'\n", argv[i]); rc = 1; }
    }
    return rc;
}

static int cu_touch(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-') continue;
        char p[256]; coreutils_resolve(argv[i], p, sizeof(p));
        int fd = sys_open(p, "rb");
        if (fd >= 0) { sys_close(fd); continue; }
        fd = sys_open(p, "wb");
        if (fd < 0) { printf("touch: cannot touch '%s'\n", argv[i]); return 1; }
        sys_close(fd);
    }
    return 0;
}

static int cu_stat(int argc, char **argv) {
    if (argc < 2) { printf("stat: missing operand\n"); return 1; }
    char p[256]; coreutils_resolve(argv[1], p, sizeof(p));
    SonionStat st;
    if (sys_stat(p, &st) < 0) { printf("stat: cannot stat '%s'\n", argv[1]); return 1; }
    printf("  File: %s\n  Size: %u\tType: %s\n", p, st.size, st.is_dir ? "directory" : "regular file");
    return 0;
}

static int cu_df(int argc, char **argv) {
    (void)argc; (void)argv;
    uint64_t info[4] = {0}; sys_disk_info(info);
    uint64_t total_kb = info[0] / 1024ULL, free_kb = info[1] / 1024ULL;
    uint64_t used_kb = (total_kb >= free_kb) ? (total_kb - free_kb) : 0;
    printf("Filesystem      1K-blocks      Used Available Mounted on\n");
    printf("fat32-root     %10llu %9llu %9llu /\n", (unsigned long long)total_kb, (unsigned long long)used_kb, (unsigned long long)free_kb);
    return 0;
}

static int cu_du(int argc, char **argv) {
    const char *t = (argc > 1 && argv[1][0] != '-') ? argv[1] : g_cwd;
    char p[256]; coreutils_resolve(t, p, sizeof(p));
    int dd = sys_opendir(p); if (dd < 0) return 1;
    UserDirEntry e; uint64_t sum = 0;
    while (sys_readdir(dd, &e) > 0) sum += e.size;
    sys_closedir(dd);
    printf("%llu\t%s\n", (unsigned long long)((sum + 1023ULL) / 1024ULL), t);
    return 0;
}

static int cu_basename(int argc, char **argv) {
    if (argc < 2) return 1;
    const char *s = argv[1], *sl = strrchr(s, '/');
    printf("%s\n", sl ? sl + 1 : s); return 0;
}

static int cu_dirname(int argc, char **argv) {
    if (argc < 2) return 1;
    char b[256]; strncpy(b, argv[1], 255); b[255] = 0;
    char *sl = strrchr(b, '/');
    if (!sl) printf(".\n"); else if (sl == b) printf("/\n"); else { *sl = 0; printf("%s\n", b); }
    return 0;
}

static int cu_realpath(int argc, char **argv) {
    if (argc < 2) return 1;
    char p[256]; coreutils_resolve(argv[1], p, sizeof(p));
    printf("%s\n", p); return 0;
}

static int cu_mktemp(int argc, char **argv) {
    (void)argc; (void)argv;
    char p[64]; snprintf(p, sizeof(p), "/cache/tmp_%u.dat", (unsigned)(sys_clock() & 0xFFFFF));
    int fd = sys_open(p, "wb"); if (fd >= 0) sys_close(fd);
    printf("%s\n", p); return 0;
}

static int cu_truncate(int argc, char **argv) {
    const char *f = 0;
    for (int i = 1; i < argc; i++) if (argv[i][0] != '-') f = argv[i];
    if (!f) return 1;
    char p[256]; coreutils_resolve(f, p, sizeof(p));
    int fd = sys_open(p, "wb"); if (fd < 0) return 1; sys_close(fd); return 0;
}

static int cu_noop_ok(int argc, char **argv) { (void)argc; (void)argv; return 0; }
static int cu_unsupported_link(int argc, char **argv) { (void)argc; printf("%s: symlinks not supported on FAT32\n", argv[0]); return 1; }

static void cu_tree_rec(const char *dir, int depth) {
    if (depth > 4) return;
    int dd = sys_opendir(dir); if (dd < 0) return;
    UserDirEntry e;
    while (sys_readdir(dd, &e) > 0) {
        if (e.name[0] == '.') continue;
        for (int d = 0; d < depth; d++) printf("|  ");
        if (e.is_dir) {
            printf("|-- [DIR] %s\n", e.name);
            char sub[256];
            if (strcmp(dir, "/") == 0) snprintf(sub, sizeof(sub), "/%s", e.name);
            else snprintf(sub, sizeof(sub), "%s/%s", dir, e.name);
            cu_tree_rec(sub, depth + 1);
        } else printf("|-- %s (%u B)\n", e.name, e.size);
    }
    sys_closedir(dd);
}
static int cu_tree(int argc, char **argv) {
    const char *t = (argc > 1 && argv[1][0] != '-') ? argv[1] : g_cwd;
    char p[256]; coreutils_resolve(t, p, sizeof(p));
    printf("%s\n", p); cu_tree_rec(p, 0); return 0;
}

const CoreUtilEntry g_coreutils_fs[] = {
    {"ls", cu_ls}, {"tree", cu_tree}, {"dir", cu_ls}, {"vdir", cu_ls}, {"cp", cu_cp}, {"mv", cu_mv},
    {"rm", cu_rm}, {"unlink", cu_rm}, {"rmdir", cu_rm}, {"mkdir", cu_mkdir},
    {"touch", cu_touch}, {"install", cu_cp}, {"stat", cu_stat}, {"df", cu_df},
    {"du", cu_du}, {"basename", cu_basename}, {"dirname", cu_dirname},
    {"realpath", cu_realpath}, {"readlink", cu_realpath}, {"mktemp", cu_mktemp},
    {"truncate", cu_truncate}, {"shred", cu_rm}, {"dd", cu_cp}, {"sync", cu_noop_ok},
    {"chmod", cu_noop_ok}, {"chown", cu_noop_ok}, {"chgrp", cu_noop_ok},
    {"pathchk", cu_noop_ok}, {"ln", cu_unsupported_link}, {"link", cu_unsupported_link},
    {0, 0}
};