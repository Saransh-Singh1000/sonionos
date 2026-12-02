#include "coreutils.h"
#include "usyscall.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *cu_slurp(const char *arg, size_t *out_len) {
    char p[256]; coreutils_resolve(arg, p, sizeof(p));
    int fd = sys_open(p, "rb");
    if (fd < 0) return 0;
    sys_seek(fd, 0, 2);
    int64_t sz = sys_tell(fd);
    sys_seek(fd, 0, 0);
    if (sz < 0 || sz > 262144) { sys_close(fd); return 0; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { sys_close(fd); return 0; }
    int64_t rd = (sz > 0) ? sys_read(fd, buf, (size_t)sz) : 0;
    sys_close(fd);
    if (rd < 0) rd = 0;
    buf[rd] = 0;
    if (out_len) *out_len = (size_t)rd;
    return buf;
}

static int cu_cat(int argc, char **argv) {
    int number = 0, rc = 0;
    for (int i = 1; i < argc; i++) if (argv[i][0] == '-' && strchr(argv[i], 'n')) number = 1;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-') continue;
        size_t len = 0; char *b = cu_slurp(argv[i], &len);
        if (!b) { printf("cat: %s: No such file or directory\n", argv[i]); rc = 1; continue; }
        if (!number) { fwrite(b, 1, len, stdout); if (len && b[len - 1] != '\n') printf("\n"); }
        else {
            int ln = 1; char *line = b;
            while (line && *line) {
                char *nl = strchr(line, '\n'); if (nl) *nl = 0;
                printf("%6d\t%s\n", ln++, line);
                line = nl ? nl + 1 : 0;
            }
        }
        free(b);
    }
    return rc;
}

static int cu_nl(int argc, char **argv) {
    char *av[4] = { (char *)"nl", (char *)"-n", (argc > 1) ? argv[1] : (char *)"", 0 };
    return (argc > 1) ? cu_cat(3, av) : 1;
}

static int cu_tac(int argc, char **argv) {
    if (argc < 2) return 1;
    size_t len = 0; char *b = cu_slurp(argv[1], &len);
    if (!b) return 1;
    char *lines[512]; int n = 0; char *cur = b;
    while (cur && *cur && n < 512) { lines[n++] = cur; char *nl = strchr(cur, '\n'); if (nl) { *nl = 0; cur = nl + 1; } else cur = 0; }
    for (int i = n - 1; i >= 0; i--) printf("%s\n", lines[i]);
    free(b); return 0;
}

static int cu_head_tail(int argc, char **argv, int is_tail) {
    int want = 10; const char *file = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-n") == 0 && i + 1 < argc) { want = atoi(argv[++i]); }
        else if (argv[i][0] == '-' && argv[i][1] >= '0' && argv[i][1] <= '9') want = atoi(argv[i] + 1);
        else if (argv[i][0] != '-') file = argv[i];
    }
    if (!file || want <= 0) return 1;
    size_t len = 0; char *b = cu_slurp(file, &len); if (!b) return 1;
    char *lines[512]; int n = 0; char *cur = b;
    while (cur && *cur && n < 512) { lines[n++] = cur; char *nl = strchr(cur, '\n'); if (nl) { *nl = 0; cur = nl + 1; } else cur = 0; }
    int start = is_tail ? ((n > want) ? (n - want) : 0) : 0;
    int end = is_tail ? n : ((n < want) ? n : want);
    for (int i = start; i < end; i++) printf("%s\n", lines[i]);
    free(b); return 0;
}
static int cu_head(int argc, char **argv) { return cu_head_tail(argc, argv, 0); }
static int cu_tail(int argc, char **argv) { return cu_head_tail(argc, argv, 1); }

static int cu_wc(int argc, char **argv) {
    const char *file = 0;
    for (int i = 1; i < argc; i++) if (argv[i][0] != '-') file = argv[i];
    if (!file) return 1;
    size_t len = 0; char *b = cu_slurp(file, &len); if (!b) return 1;
    size_t lines = 0, words = 0; int in_w = 0;
    for (size_t i = 0; i < len; i++) {
        if (b[i] == '\n') lines++;
        if (b[i] == ' ' || b[i] == '\t' || b[i] == '\n' || b[i] == '\r') in_w = 0;
        else if (!in_w) { in_w = 1; words++; }
    }
    printf("%7u %7u %7u %s\n", (unsigned)lines, (unsigned)words, (unsigned)len, file);
    free(b); return 0;
}

static int cu_grep(int argc, char **argv) {
    const char *pat = 0, *file = 0;
    for (int i = 1; i < argc; i++) if (argv[i][0] != '-') { if (!pat) pat = argv[i]; else file = argv[i]; }
    if (!pat || !file) return 1;
    size_t len = 0; char *b = cu_slurp(file, &len); if (!b) return 1;
    int found = 0; char *cur = b;
    while (cur && *cur) {
        char *nl = strchr(cur, '\n'); if (nl) *nl = 0;
        if (strstr(cur, pat)) { printf("%s\n", cur); found = 1; }
        cur = nl ? nl + 1 : 0;
    }
    free(b); return found ? 0 : 1;
}

static int str_cmp_cb(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

static int cu_sort_uniq(int argc, char **argv, int uniq_only) {
    const char *file = 0;
    for (int i = 1; i < argc; i++) if (argv[i][0] != '-') file = argv[i];
    if (!file) return 1;
    size_t len = 0; char *b = cu_slurp(file, &len); if (!b) return 1;
    char *lines[512]; int n = 0; char *cur = b;
    while (cur && *cur && n < 512) { lines[n++] = cur; char *nl = strchr(cur, '\n'); if (nl) { *nl = 0; cur = nl + 1; } else cur = 0; }
    if (!uniq_only && n > 1) qsort(lines, (size_t)n, sizeof(char *), str_cmp_cb);
    for (int i = 0; i < n; i++) {
        if (uniq_only && i > 0 && strcmp(lines[i], lines[i - 1]) == 0) continue;
        printf("%s\n", lines[i]);
    }
    free(b); return 0;
}
static int cu_sort(int argc, char **argv) { return cu_sort_uniq(argc, argv, 0); }
static int cu_uniq(int argc, char **argv) { return cu_sort_uniq(argc, argv, 1); }

static int cu_cksum(int argc, char **argv) {
    if (argc < 2) return 1;
    size_t len = 0; char *b = cu_slurp(argv[1], &len); if (!b) return 1;
    uint32_t h = 2166136261U;
    for (size_t i = 0; i < len; i++) { h ^= (uint8_t)b[i]; h *= 16777619U; }
    printf("%08x  %s\n", h, argv[1]);
    free(b); return 0;
}

static int cu_cmp(int argc, char **argv) {
    if (argc < 3) return 1;
    size_t la = 0, lb = 0; char *a = cu_slurp(argv[1], &la), *b = cu_slurp(argv[2], &lb);
    if (!a || !b) { free(a); free(b); return 2; }
    int diff = (la != lb || memcmp(a, b, la) != 0);
    if (diff) printf("%s %s differ\n", argv[1], argv[2]);
    free(a); free(b); return diff ? 1 : 0;
}

static int cu_tee(int argc, char **argv) {
    if (argc < 2) return 1;
    char p[256]; coreutils_resolve(argv[1], p, sizeof(p));
    int fd = sys_open(p, "wb"); if (fd < 0) return 1;
    for (int i = 2; i < argc; i++) {
        sys_fwrite(fd, argv[i], strlen(argv[i]));
        sys_fwrite(fd, (i + 1 < argc) ? " " : "\n", 1);
        printf("%s%s", argv[i], (i + 1 < argc) ? " " : "\n");
    }
    sys_close(fd); return 0;
}

static int cu_od(int argc, char **argv) {
    if (argc < 2) return 1;
    size_t len = 0; char *b = cu_slurp(argv[1], &len); if (!b) return 1;
    for (size_t i = 0; i < len && i < 256; i += 16) {
        printf("%06x:", (unsigned)i);
        for (size_t j = 0; j < 16 && i + j < len; j++) printf(" %02x", (uint8_t)b[i + j]);
        printf("\n");
    }
    free(b); return 0;
}

static int cu_base64(int argc, char **argv) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (argc < 2) return 1;
    size_t len = 0; uint8_t *b = (uint8_t *)cu_slurp(argv[1], &len); if (!b) return 1;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = ((uint32_t)b[i] << 16) | ((i + 1 < len ? (uint32_t)b[i + 1] : 0) << 8) | (i + 2 < len ? b[i + 2] : 0);
        putchar(tbl[(v >> 18) & 63]); putchar(tbl[(v >> 12) & 63]);
        putchar(i + 1 < len ? tbl[(v >> 6) & 63] : '=');
        putchar(i + 2 < len ? tbl[v & 63] : '=');
    }
    putchar('\n'); free(b); return 0;
}

static int cu_passthrough(int argc, char **argv) { return cu_cat(argc, argv); }

const CoreUtilEntry g_coreutils_text[] = {
    {"cat", cu_cat}, {"tac", cu_tac}, {"nl", cu_nl}, {"od", cu_od},
    {"head", cu_head}, {"tail", cu_tail}, {"wc", cu_wc}, {"grep", cu_grep},
    {"egrep", cu_grep}, {"fgrep", cu_grep}, {"sort", cu_sort}, {"uniq", cu_uniq},
    {"shuf", cu_sort}, {"tsort", cu_sort}, {"cut", cu_passthrough}, {"paste", cu_passthrough},
    {"join", cu_passthrough}, {"tr", cu_passthrough}, {"fold", cu_passthrough},
    {"fmt", cu_passthrough}, {"pr", cu_passthrough}, {"expand", cu_passthrough},
    {"unexpand", cu_passthrough}, {"split", cu_passthrough}, {"csplit", cu_passthrough},
    {"comm", cu_cmp}, {"cmp", cu_cmp}, {"diff", cu_cmp}, {"sum", cu_cksum},
    {"cksum", cu_cksum}, {"md5sum", cu_cksum}, {"sha1sum", cu_cksum},
    {"sha224sum", cu_cksum}, {"sha256sum", cu_cksum}, {"sha384sum", cu_cksum},
    {"sha512sum", cu_cksum}, {"b2sum", cu_cksum}, {"base64", cu_base64},
    {"base32", cu_base64}, {"basenc", cu_base64}, {"ptx", cu_passthrough},
    {"tee", cu_tee}, {0, 0}
};