#include "coreutils.h"
#include "usyscall.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct zsh_hashnode { struct zsh_hashnode *next; char *nam; int flags; } ZshHashNode;
typedef struct zsh_builtin {
    ZshHashNode node;
    int (*handlerfunc)(char *, char **, void *, int);
    int minargs;
    int maxargs;
    int funcid;
    char *optstr;
    char *defopts;
} ZshBuiltin;
extern int addbuiltins(const char *nam, ZshBuiltin *binl, int size);

static int cu_uname(int argc, char **argv) {
    int all = (argc > 1 && strcmp(argv[1], "-a") == 0);
    if (all) printf("sonionOS sonion-x64 0.1.0-x86_64 #1 SMP x86_64 GNU/sonionOS\n");
    else if (argc > 1 && strcmp(argv[1], "-m") == 0) printf("x86_64\n");
    else if (argc > 1 && strcmp(argv[1], "-r") == 0) printf("0.1.0-x86_64\n");
    else printf("sonionOS\n");
    return 0;
}
static int cu_arch(int argc, char **argv) { (void)argc; (void)argv; printf("x86_64\n"); return 0; }
static int cu_hostname(int argc, char **argv) { (void)argc; (void)argv; printf("sonion-x64\n"); return 0; }
static int cu_hostid(int argc, char **argv) { (void)argc; (void)argv; printf("534f4e31\n"); return 0; }
static int cu_whoami(int argc, char **argv) { (void)argc; (void)argv; printf("root\n"); return 0; }
static int cu_id(int argc, char **argv) { (void)argc; (void)argv; printf("uid=0(root) gid=0(root) groups=0(root)\n"); return 0; }
static int cu_groups(int argc, char **argv) { (void)argc; (void)argv; printf("root wheel audio disk\n"); return 0; }
static int cu_who(int argc, char **argv) { (void)argc; (void)argv; printf("root     tty0         2026-11-29 00:00\n"); return 0; }
static int cu_tty(int argc, char **argv) { (void)argc; (void)argv; printf("/dev/tty0\n"); return 0; }
static int cu_pwd(int argc, char **argv) { (void)argc; (void)argv; printf("%s\n", coreutils_get_cwd()); return 0; }

static int cu_uptime(int argc, char **argv) {
    (void)argc; (void)argv;
    uint64_t sec = (uint64_t)sys_clock() / 1000ULL;
    printf(" up %llu min,  1 user,  load average: 0.05, 0.02, 0.00\n", (unsigned long long)(sec / 60ULL));
    return 0;
}

static int cu_date(int argc, char **argv) {
    (void)argc; (void)argv;
    int64_t t = sys_time();
    printf("Unix timestamp: %lld UTC\n", (long long)t);
    return 0;
}

static int cu_sleep(int argc, char **argv) {
    if (argc < 2) return 1;
    int64_t ms = (int64_t)atoi(argv[1]) * 1000;
    if (ms <= 0) ms = 100;
    int64_t end = sys_clock() + ms;
    while (sys_clock() < end) __asm__ volatile ("pause");
    return 0;
}

static int cu_seq(int argc, char **argv) {
    long start = 1, step = 1, end = 1;
    if (argc == 2) end = atol(argv[1]);
    else if (argc == 3) { start = atol(argv[1]); end = atol(argv[2]); }
    else if (argc >= 4) { start = atol(argv[1]); step = atol(argv[2]); end = atol(argv[3]); }
    else return 1;
    if (step == 0) return 1;
    for (long v = start; (step > 0) ? (v <= end) : (v >= end); v += step) printf("%ld\n", v);
    return 0;
}

static int cu_factor(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        uint64_t n = (uint64_t)atoll(argv[i]);
        printf("%llu:", (unsigned long long)n);
        for (uint64_t d = 2; d * d <= n; d++) {
            while (n % d == 0) { printf(" %llu", (unsigned long long)d); n /= d; }
        }
        if (n > 1) printf(" %llu", (unsigned long long)n);
        printf("\n");
    }
    return 0;
}

static int cu_expr(int argc, char **argv) {
    if (argc == 2) { printf("%s\n", argv[1]); return 0; }
    if (argc >= 4) {
        long a = atol(argv[1]), b = atol(argv[3]), r = 0;
        const char *op = argv[2];
        if (strcmp(op, "+") == 0) r = a + b;
        else if (strcmp(op, "-") == 0) r = a - b;
        else if (strcmp(op, "*") == 0) r = a * b;
        else if (strcmp(op, "/") == 0 && b != 0) r = a / b;
        else if (strcmp(op, "%") == 0 && b != 0) r = a % b;
        printf("%ld\n", r); return (r == 0) ? 1 : 0;
    }
    return 1;
}

static int cu_yes(int argc, char **argv) {
    const char *s = (argc > 1) ? argv[1] : "y";
    for (int i = 0; i < 32; i++) printf("%s\n", s);
    return 0;
}

static int cu_env(int argc, char **argv) {
    (void)argc; (void)argv;
    printf("PATH=/apps:/system\nHOME=/home\nSHELL=/apps/zsh.son\nPWD=%s\nTERM=sonion-tty\n", coreutils_get_cwd());
    return 0;
}

static int cu_free(int argc, char **argv) {
    (void)argc; (void)argv;
    uint64_t m[7] = {0}; sys_kmem(m);
    printf("              total        used        free\nMem:     %10llu  %10llu  %10llu KB\n",
           (unsigned long long)(m[0] / 1024ULL), (unsigned long long)(m[1] / 1024ULL), (unsigned long long)(m[2] / 1024ULL));
    return 0;
}

static int cu_ps(int argc, char **argv) {
    (void)argc; (void)argv;
    UserTaskInfo list[16]; int n = sys_ps(list, 16);
    printf("  PID CPL    MEM_KB  CMD\n");
    for (int i = 0; i < n; i++) printf("%5d   %d  %8u  %s\n", list[i].pid, list[i].cpl, list[i].mem_kb, list[i].name);
    return 0;
}

static int cu_kill(int argc, char **argv) {
    if (argc < 2) return 1;
    return sys_kill(atoi(argv[argc - 1])) == 0 ? 0 : 1;
}

static int cu_uiram(int argc, char **argv) {
    (void)argc; (void)argv;
    UserTaskInfo list[16];
    int n = sys_ps(list, 16);
    uint32_t ui_kb = 0, total_tasks_kb = 0;
    for (int i = 0; i < n; i++) {
        total_tasks_kb += list[i].mem_kb;
        if (strstr(list[i].name, "DESKTOP") || strstr(list[i].name, "desktop")) ui_kb = list[i].mem_kb;
    }
    SonionStat st = {0};
    sys_stat("/system/desktop.son", &st);
    SonionStat fb_st = {0};
    sys_stat("/dev/fb0", &fb_st);
    uint32_t fb_kb = fb_st.size / 1024U;
    uint64_t km[7] = {0}; sys_kmem(km);
    printf("=== sonionOS Desktop UI Memory Breakdown ===\n");
    printf("  desktop.son binary : %u KB (%u bytes)\n", st.size / 1024U, st.size);
    printf("  UI process RAM     : %u KB (%.2f MB)\n", ui_kb, (double)ui_kb / 1024.0);
    printf("  UI backbuffer      : %u KB (32bpp linear)\n", fb_kb);
    printf("  All Ring 3 tasks   : %u KB | Kernel Heap: %llu / %llu KB\n",
           total_tasks_kb, (unsigned long long)(km[1] / 1024ULL), (unsigned long long)(km[0] / 1024ULL));
    return 0;
}
static int cu_true(int argc, char **argv) { (void)argc; (void)argv; return 0; }
static int cu_false(int argc, char **argv) { (void)argc; (void)argv; return 1; }
static int cu_numfmt(int argc, char **argv) { if (argc > 1) printf("%s\n", argv[argc - 1]); return 0; }

static int cu_ifconfig(int argc, char **argv) {
    (void)argc; (void)argv;
    UserNetInfo ni;
    if (sys_net_info(&ni) != 0 || !ni.present) { printf("eth0: no PCI NIC detected\n"); return 1; }
    printf("eth0: flags=%s  mtu 1500\n", ni.link_up ? "UP,RUNNING" : "DOWN");
    printf("      inet %u.%u.%u.%u  netmask 255.255.255.0  gw %u.%u.%u.%u\n",
        (ni.ip>>24)&255,(ni.ip>>16)&255,(ni.ip>>8)&255,ni.ip&255,(ni.gw>>24)&255,(ni.gw>>16)&255,(ni.gw>>8)&255,ni.gw&255);
    printf("      ether %02x:%02x:%02x:%02x:%02x:%02x  RX:%u TX:%u\n",
        ni.mac[0],ni.mac[1],ni.mac[2],ni.mac[3],ni.mac[4],ni.mac[5],ni.rx_pkts,ni.tx_pkts);
    return 0;
}
static int cu_ping(int argc, char **argv) {
    const char *tgt = (argc > 1 && argv[1]) ? argv[1] : "10.0.2.2";
    uint32_t parts[4] = {10,0,2,2}, idx = 0, val = 0;
    if (argc > 1 && argv[1]) {
        for (const char *p = argv[1]; *p && idx < 4; p++) {
            if (*p >= '0' && *p <= '9') val = val * 10 + (uint32_t)(*p - '0');
            else if (*p == '.') { parts[idx++] = val; val = 0; }
        }
        if (idx < 4) parts[idx] = val;
    }
    uint32_t dip = (parts[0]<<24)|(parts[1]<<16)|(parts[2]<<8)|parts[3];
    printf("PING %s: 56 data bytes\n", tgt);
    for (int s = 1; s <= 4; s++) {
        int rtt = sys_ping(dip, 800);
        if (rtt >= 0) printf("64 bytes from %s: icmp_seq=%d ttl=64 time=%d ms\n", tgt, s, rtt);
        else printf("Request timeout for icmp_seq %d (err=%d)\n", s, rtt);
    }
    return 0;
}
static int cu_tz(int argc, char **argv) {
    if (argc < 2 || !argv[1]) {
        char name[16] = "UTC"; int off = sys_get_tz(name, sizeof(name)), s = off < 0 ? -off : off;
        printf("Timezone: %s (UTC%c%02d:%02d)\n", name, off < 0 ? '-' : '+', s / 3600, (s % 3600) / 60);
        return 0;
    }
    const char *arg = argv[1], *lbl = arg; int off = 0;
    if (!strcmp(arg, "UTC") || !strcmp(arg, "GMT")) { off = 0; lbl = "UTC"; }
    else if (!strcmp(arg, "IST")) { off = 19800; lbl = "IST"; }
    else if (!strcmp(arg, "EST")) { off = -18000; lbl = "EST"; }
    else if (!strcmp(arg, "PST")) { off = -28800; lbl = "PST"; }
    else if (!strcmp(arg, "CET")) { off = 3600; lbl = "CET"; }
    else if (!strcmp(arg, "JST")) { off = 32400; lbl = "JST"; }
    else {
        int sign = (*arg == '-') ? -1 : 1; const char *p = (*arg == '+' || *arg == '-') ? arg + 1 : arg;
        int hh = 0, mm = 0; while (*p >= '0' && *p <= '9') hh = hh * 10 + (*p++ - '0');
        if (*p == ':') { p++; while (*p >= '0' && *p <= '9') mm = mm * 10 + (*p++ - '0'); }
        off = sign * (hh * 3600 + mm * 60);
    }
    sys_set_tz(off, lbl);
    printf("Updated timezone to %s\n", lbl);
    return 0;
}
static int cu_nslookup(int argc, char **argv) {
    const char *host = (argc > 1 && argv[1]) ? argv[1] : "example.com";
    uint32_t ip = 0; int rc = sys_dns_resolve(host, &ip);
    if (rc != 0) { printf("nslookup: failed to resolve %s (err=%d)\n", host, rc); return 1; }
    printf("Server:  10.0.2.3\nName:    %s\nAddress: %u.%u.%u.%u\n", host, (ip>>24)&255, (ip>>16)&255, (ip>>8)&255, ip&255);
    return 0;
}
extern int sonion_https_get(const char *host, const char *path, char *out, size_t max_out);
extern void ui_pump_frame(void);
static int cu_curl(int argc, char **argv) {
    char url[256];
    strncpy(url, (argc > 1 && argv[1]) ? argv[1] : "http://example.com", sizeof(url) - 1);
    url[sizeof(url) - 1] = 0;
    for (int redir = 0; redir < 3; redir++) {
        const char *raw = url; int is_https = 0;
        if (strncmp(raw, "https://", 8) == 0) { is_https = 1; raw += 8; }
        else if (strncmp(raw, "http://", 7) == 0) raw += 7;
        char host[128] = {0}; const char *path = "/";
        int hi = 0; while (*raw && *raw != '/' && hi < 127) host[hi++] = *raw++;
        if (*raw == '/') path = raw;
        if (is_https) {
            char hb[4096]; int n = sonion_https_get(host, path, hb, sizeof(hb));
            if (n <= 0) { printf("curl: TLS failed (err=%d)\n", n); return 1; }
            const char *body = strstr(hb, "\r\n\r\n");
            printf("%s\n", body ? body + 4 : hb); fflush(stdout); ui_pump_frame(); return 0;
        }
        uint32_t ip = 0;
        if (sys_dns_resolve(host, &ip) != 0) { printf("curl: could not resolve %s\n", host); return 1; }
        if (sys_tcp_connect(ip, 80) != 0) { printf("curl: failed to connect to %s:80\n", host); return 1; }
        char req[320]; int rlen = snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: curl/8.0\r\nConnection: close\r\n\r\n", path, host);
        sys_tcp_send(req, (uint16_t)rlen);
        char rx[2049]; int hdr_done = 0, do_redir = 0;
        for (int t = 0; t < 240; t++) {
            SonionKeyEvent kev;
            if (sys_poll_key(&kev) && kev.pressed && (kev.scancode == 1 || kev.ascii == 3 || kev.ascii == 'q')) break;
            int n = sys_tcp_recv(rx, 2048, 250);
            if (n <= 0) { if (hdr_done) break; continue; }
            rx[n] = 0;
            if (!hdr_done) {
                char *loc = strstr(rx, "Location: ");
                if (!loc) loc = strstr(rx, "location: ");
                if (loc && (strstr(rx, " 301 ") || strstr(rx, " 302 ") || strstr(rx, " 307 ") || strstr(rx, " 308 "))) {
                    loc += 10; int li = 0;
                    while (loc[li] && loc[li] != '\r' && loc[li] != '\n' && li < 254) { url[li] = loc[li]; li++; }
                    url[li] = 0; do_redir = 1; break;
                }
                char *b = strstr(rx, "\r\n\r\n");
                if (b) { hdr_done = 1; printf("%s", b + 4); fflush(stdout); ui_pump_frame(); }
                else { printf("%s", rx); fflush(stdout); ui_pump_frame(); }
            } else {
                printf("%s", rx); fflush(stdout); ui_pump_frame();
            }
        }
        sys_tcp_close();
        if (!do_redir) return 0;
    }
    return 0;
}
const CoreUtilEntry g_coreutils_sys[] = {
    {"curl", cu_curl},
    {"nslookup", cu_nslookup},
    {"ifconfig", cu_ifconfig}, {"ping", cu_ping}, {"tz", cu_tz},
    {"uiram", cu_uiram}, {"uname", cu_uname}, {"arch", cu_arch}, {"hostname", cu_hostname}, {"hostid", cu_hostid},
    {"whoami", cu_whoami}, {"logname", cu_whoami}, {"id", cu_id}, {"groups", cu_groups},
    {"users", cu_whoami}, {"who", cu_who}, {"w", cu_who}, {"pinky", cu_who},
    {"tty", cu_tty}, {"stty", cu_true}, {"pwd", cu_pwd}, {"uptime", cu_uptime},
    {"date", cu_date}, {"sleep", cu_sleep}, {"seq", cu_seq}, {"factor", cu_factor},
    {"expr", cu_expr}, {"numfmt", cu_numfmt}, {"yes", cu_yes}, {"env", cu_env},
    {"printenv", cu_env}, {"free", cu_free}, {"ps", cu_ps}, {"kill", cu_kill},
    {"true", cu_true}, {"false", cu_false}, {"chroot", cu_true}, {"nice", cu_true},
    {"nohup", cu_true}, {"timeout", cu_true}, {"stdbuf", cu_true}, {"runcon", cu_true},
    {"chcon", cu_true}, {"mkfifo", cu_true}, {"mknod", cu_true}, {0, 0}
};

static CoreUtilFn find_coreutil(const char *name) {
    const CoreUtilEntry *tables[3] = { g_coreutils_fs, g_coreutils_text, g_coreutils_sys };
    for (int t = 0; t < 3; t++) {
        for (int i = 0; tables[t][i].name; i++) {
            if (strcmp(tables[t][i].name, name) == 0) return tables[t][i].fn;
        }
    }
    return 0;
}

int coreutils_dispatch(int argc, char **argv, int *out_rc) {
    if (argc <= 0 || !argv || !argv[0]) return 0;
    CoreUtilFn fn = find_coreutil(argv[0]);
    if (!fn) return 0;
    int rc = fn(argc, argv);
    if (out_rc) *out_rc = rc;
    return 1;
}

static int zsh_coreutil_trampoline(char *nam, char **args, void *ops, int func) {
    (void)ops; (void)func;
    char *argv[64]; int argc = 0;
    argv[argc++] = nam;
    while (args && *args && argc < 63) argv[argc++] = *args++;
    argv[argc] = 0;
    int rc = 0;
    coreutils_dispatch(argc, argv, &rc);
    fflush(stdout); ui_pump_frame();
    return rc;
}

static ZshBuiltin g_zsh_cu_nodes[128];
void coreutils_register_zsh_builtins(void) {
    const CoreUtilEntry *tables[3] = { g_coreutils_fs, g_coreutils_text, g_coreutils_sys };
    int idx = 0;
    for (int t = 0; t < 3; t++) {
        for (int i = 0; tables[t][i].name && idx < 128; i++) {
            const char *n = tables[t][i].name;
            if (strcmp(n, "pwd") == 0 || strcmp(n, "true") == 0 || strcmp(n, "false") == 0 || strcmp(n, "kill") == 0) continue;
            g_zsh_cu_nodes[idx].node.next = 0;
            g_zsh_cu_nodes[idx].node.nam = (char *)n;
            g_zsh_cu_nodes[idx].node.flags = 0;
            g_zsh_cu_nodes[idx].handlerfunc = zsh_coreutil_trampoline;
            g_zsh_cu_nodes[idx].minargs = 0;
            g_zsh_cu_nodes[idx].maxargs = -1;
            g_zsh_cu_nodes[idx].funcid = 0;
            g_zsh_cu_nodes[idx].optstr = 0;
            g_zsh_cu_nodes[idx].defopts = 0;
            idx++;
        }
    }
    addbuiltins("sonion_coreutils", g_zsh_cu_nodes, idx);
}