#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "usyscall.h"
#include "coreutils.h"

extern int  zsh_entry(int argc, char **argv);
extern void execstring(char *s, int dont_change_job, int exiting);
extern void term_push_line(const char *s);

static uint64_t zsh_ctx[10];
static volatile int zsh_in_call = 0;
static int zsh_booted = 0;
static char zsh_line[112];
static int zsh_len = 0;

__attribute__((naked)) static int zsh_save(uint64_t *buf) {
    __asm__ volatile (
        "mov %%rbx, 0(%%rcx)\n\t"
        "mov %%rbp, 8(%%rcx)\n\t"
        "mov %%rdi, 16(%%rcx)\n\t"
        "mov %%rsi, 24(%%rcx)\n\t"
        "mov %%r12, 32(%%rcx)\n\t"
        "mov %%r13, 40(%%rcx)\n\t"
        "mov %%r14, 48(%%rcx)\n\t"
        "mov %%r15, 56(%%rcx)\n\t"
        "lea 8(%%rsp), %%rax\n\t"
        "mov %%rax, 64(%%rcx)\n\t"
        "mov (%%rsp), %%rax\n\t"
        "mov %%rax, 72(%%rcx)\n\t"
        "xor %%eax, %%eax\n\t"
        "ret\n\t"
        ::: "memory"
    );
}

__attribute__((naked, noreturn)) static void zsh_restore(uint64_t *buf, int val) {
    __asm__ volatile (
        "mov %%edx, %%eax\n\t"
        "test %%eax, %%eax\n\t"
        "jnz 1f\n\t"
        "inc %%eax\n\t"
        "1:\n\t"
        "mov 0(%%rcx), %%rbx\n\t"
        "mov 8(%%rcx), %%rbp\n\t"
        "mov 16(%%rcx), %%rdi\n\t"
        "mov 24(%%rcx), %%rsi\n\t"
        "mov 32(%%rcx), %%r12\n\t"
        "mov 40(%%rcx), %%r13\n\t"
        "mov 48(%%rcx), %%r14\n\t"
        "mov 56(%%rcx), %%r15\n\t"
        "mov 64(%%rcx), %%rsp\n\t"
        "jmp *72(%%rcx)\n\t"
        ::: "memory"
    );
}

void term_zsh_exit(int code) {
    if (zsh_in_call) {
        zsh_in_call = 0;
        zsh_restore(zsh_ctx, code ? code : 1);
    }
    sys_exit(code);
}

extern void term_clear_lines(void);
static int ansi_esc = 0, ansi_2j = 0;
void term_zsh_write(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (ansi_esc) {
            if (ansi_esc == 1) { ansi_esc = (c == '[') ? 2 : 0; ansi_2j = 0; continue; }
            if (c == '2') ansi_2j = 1;
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                if (c == 'J' && ansi_2j) { term_clear_lines(); zsh_len = 0; }
                ansi_esc = 0; ansi_2j = 0;
            }
            continue;
        }
        if (c == 0x1B) { ansi_esc = 1; continue; }
        if (c == '\r') continue;
        if (c == '\n') {
            zsh_line[zsh_len] = 0; term_push_line(zsh_line); zsh_len = 0;
        } else if (c >= 32 && c <= 126) {
            if (zsh_len + 1 >= 112) { zsh_line[zsh_len] = 0; term_push_line(zsh_line); zsh_len = 0; }
            zsh_line[zsh_len++] = (char)c;
        }
    }
}

void term_stdio_hook(const char *s, size_t n) {
    if (zsh_in_call) term_zsh_write(s, n);
    else sys_write(s, n);
}

size_t term_zsh_read(char *buf, size_t n) { (void)buf; (void)n; return 0; }

void term_run_in_zsh(const char *cmd) {
    if (!cmd || !*cmd) return;
    char cbuf[128];
    strncpy(cbuf, cmd, sizeof(cbuf) - 2);
    cbuf[sizeof(cbuf) - 2] = 0;
    strcat(cbuf, "\n");

    if (!zsh_booted) {
        char boot_cmd[8] = "true";
        char *av[4] = { (char *)"zsh", (char *)"-c", boot_cmd, 0 };
        if (zsh_save(zsh_ctx) == 0) {
            zsh_in_call = 1;
            zsh_entry(3, av);
        }
        zsh_in_call = 0;
        zsh_booted = 1;
        coreutils_register_zsh_builtins();
        zsh_len = 0;
    }

    if (zsh_save(zsh_ctx) == 0) {
        zsh_in_call = 1;
        execstring(cbuf, 1, 0);
    }
    zsh_in_call = 0;
    if (zsh_len > 0) {
        zsh_line[zsh_len] = 0;
        term_push_line(zsh_line);
        zsh_len = 0;
    }
}
