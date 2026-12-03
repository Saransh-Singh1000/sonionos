#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "term.h"
#include "coreutils.h"
#include "window.h"
#include "font.h"

#define TERM_LINES 64
#define TERM_COLS  112

static SonionWindow *term_win = 0;
static char lines[TERM_LINES][TERM_COLS];
static int  line_cnt = 0;
static char in_buf[TERM_COLS];
static int  in_len = 0;
static char cwd[256] = "/home";
static uint32_t frame_ticks = 0;

void term_clear_lines(void) { line_cnt = 0; }
void term_push_line(const char *s) {
    if (line_cnt >= TERM_LINES) {
        memmove(lines[0], lines[1], (TERM_LINES - 1) * TERM_COLS);
        line_cnt = TERM_LINES - 1;
    }
    strncpy(lines[line_cnt], s, TERM_COLS - 1);
    lines[line_cnt][TERM_COLS - 1] = 0;
    line_cnt++;
}

static void term_printf(const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    char *p = buf;
    while (*p) {
        char *nl = strchr(p, '\n');
        if (nl) { *nl = 0; term_push_line(p); p = nl + 1; }
        else { term_push_line(p); break; }
    }
}

void term_draw(void) {
    if (!term_win || !win_is_visible(term_win)) return;
    int cw = 0, ch = 0;
    win_client_size(term_win, &cw, &ch);
    if (cw <= 16 || ch <= 16) return;

    frame_ticks++;
    /* Sleek terminal session bar */
    win_fill_rect(term_win, 0, 0, cw, 22, 0x000D1322);
    win_fill_rect(term_win, 8, 3, 46, 16, 0x00172033);
    win_draw_bold_text(term_win, 18, 4, "zsh", 0x0038BDF8);
    win_draw_text(term_win, 64, 4, cwd, 0x0094A3B8);
    if (cw > 240) win_draw_text(term_win, cw - 122, 4, "JetBrains Mono", 0x00475569);
    win_fill_rect(term_win, 0, 22, cw, 1, 0x001E293B);

    int row_h = font_is_ready() ? 19 : 12;
    int top_pad = 28;
    int max_rows = (ch - top_pad - 6) / row_h;
    if (max_rows < 2) return;

    int show_history = max_rows - 1;
    int start = (line_cnt > show_history) ? (line_cnt - show_history) : 0;
    int y = top_pad;

    for (int i = start; i < line_cnt; i++) {
        if (strncmp(lines[i], "===", 3) == 0 || strncmp(lines[i], "[sonionOS]", 10) == 0)
            win_draw_bold_text(term_win, 10, y, lines[i], 0x00E2E8F0);
        else if (strncmp(lines[i], "sonion-zsh:", 11) == 0)
            win_draw_bold_text(term_win, 10, y, lines[i], 0x007DD3FC);
        else
            win_draw_text(term_win, 10, y, lines[i], 0x00CBD5E1);
        y += row_h;
    }

    /* Two-tone modern zsh prompt + solid blinking block cursor */
    char pfx[96];
    snprintf(pfx, sizeof(pfx), "> %s %% ", cwd);
    win_draw_bold_text(term_win, 10, y, ">", 0x0022C55E);
    char dir_part[96];
    snprintf(dir_part, sizeof(dir_part), " %s %% ", cwd);
    int w_arrow = font_is_ready() ? font_measure_role(FONT_ROLE_TERM_BOLD, ">") : 6;
    win_draw_bold_text(term_win, 10 + w_arrow, y, dir_part, 0x0038BDF8);
    int w_pfx = font_is_ready() ? font_measure_role(FONT_ROLE_TERM_BOLD, pfx) : (int)strlen(pfx) * 6;
    win_draw_text(term_win, 10 + w_pfx, y, in_buf, 0x00F8FAFC);

    if ((frame_ticks / 15) & 1) {
        int w_in = font_is_ready() ? font_measure_role(FONT_ROLE_TERM, in_buf) : (int)strlen(in_buf) * 6;
        win_fill_rect(term_win, 11 + w_pfx + w_in, y + 1, 8, 15, 0x0022C55E);
    }
}

static void term_resolve(const char *arg, char *out, size_t max_out) {
    char raw[512];
    if (!arg || !*arg) strncpy(raw, cwd, sizeof(raw) - 1);
    else if (arg[0] == '/') strncpy(raw, arg, sizeof(raw) - 1);
    else if (strcmp(cwd, "/") == 0) snprintf(raw, sizeof(raw), "/%s", arg);
    else snprintf(raw, sizeof(raw), "%s/%s", cwd, arg);
    raw[sizeof(raw) - 1] = 0;

    const char *segs[32];
    int depth = 0;
    char *p = raw;
    while (*p) {
        while (*p == '/') *p++ = 0;
        if (!*p) break;
        char *tok = p;
        while (*p && *p != '/') p++;
        if (*p) *p++ = 0;
        if (strcmp(tok, ".") == 0) continue;
        if (strcmp(tok, "..") == 0) { if (depth > 0) depth--; }
        else if (depth < 32) segs[depth++] = tok;
    }
    if (depth == 0) { strncpy(out, "/", max_out - 1); out[max_out - 1] = 0; return; }
    size_t pos = 0;
    for (int i = 0; i < depth && pos + 2 < max_out; i++) {
        out[pos++] = '/';
        size_t len = strlen(segs[i]);
        if (pos + len >= max_out) len = max_out - pos - 1;
        memcpy(out + pos, segs[i], len);
        pos += len;
    }
    out[pos] = 0;
}

void term_run_in_zsh(const char *cmd);

static void term_exec_cmd(const char *raw) {
    char cmd_buf[TERM_COLS];
    strncpy(cmd_buf, raw, sizeof(cmd_buf) - 1);
    cmd_buf[sizeof(cmd_buf) - 1] = 0;

    char *p = cmd_buf;
    while (*p == ' ') p++;
    if (!*p) return;
    char *sp = strchr(p, ' '), *arg = "";
    if (sp) { *sp = 0; arg = sp + 1; while (*arg == ' ') arg++; }

    if (strcmp(p, "zsh") == 0) {
        if (*arg) term_run_in_zsh(arg);
        else term_run_in_zsh("echo 'zsh 5.9.2 + 106 GNU Coreutils active inside sonionOS!'");
    } else if (strcmp(p, "help") == 0) {
        term_printf("Commands: help, clear, ls, cd <dir>, cat <file>, ps, kmem, cpl, audio, battery, echo, pwd, uptime, <app.son>, exit, reboot");
    } else if (strcmp(p, "clear") == 0) {
        line_cnt = 0;
    } else if (strcmp(p, "pwd") == 0) {
        term_printf("%s", cwd);
    } else if (strcmp(p, "uptime") == 0) {
        long long ms = (long long)sys_clock();
        term_printf("Uptime: %lld.%03lld sec", ms / 1000, ms % 1000);
    } else if (strcmp(p, "cpl") == 0) {
        term_printf("[USER] Ring 3 Windowed Terminal (CPL = %u)", get_current_cpl());
    } else if (strcmp(p, "audio") == 0) {
        FILE *f = fopen("/dev/snd/ctl", "rb");
        if (f) { char nm[96] = {0}; fread(nm, 1, sizeof(nm) - 1, f); fclose(f); term_printf("%s", nm); }
    } else if (strcmp(p, "battery") == 0) {
        FILE *f = fopen("/dev/power/ctl", "rb");
        if (f) { char nm[64] = {0}; fread(nm, 1, sizeof(nm) - 1, f); fclose(f); term_printf("%s", nm); }
    } else if (strcmp(p, "ps") == 0) {
        UserTaskInfo list[8];
        int n = sys_ps(list, 8);
        for (int i = 0; i < n; i++) term_printf("PID %d | CPL %d | %u KB | %s", list[i].pid, list[i].cpl, list[i].mem_kb, list[i].name);
    } else if (strcmp(p, "kmem") == 0) {
        uint64_t st[7] = {0};
        if (sys_kmem(st) == 0) term_printf("Heap: %llu KB used / %llu KB total (%llu KB free)", st[1]/1024ULL, st[0]/1024ULL, st[2]/1024ULL);
    } else if (strcmp(p, "cd") == 0) {
        char path[256];
        term_resolve(*arg ? arg : "/home", path, sizeof(path));
        int dd = sys_opendir(path);
        if (dd >= 0) { sys_closedir(dd); strncpy(cwd, path, sizeof(cwd) - 1); cwd[sizeof(cwd) - 1] = 0; coreutils_set_cwd(cwd); }
        else term_printf("cd: %s: No such directory", path);
    } else if (0 && (strcmp(p, "ls") == 0 || strcmp(p, "dir") == 0)) {
        char path[256];
        term_resolve(arg, path, sizeof(path));
        int dd = sys_opendir(path);
        if (dd < 0) { term_printf("ls: cannot open %s", path); return; }
        UserDirEntry ent;
        char row[TERM_COLS] = {0};
        while (sys_readdir(dd, &ent) > 0) {
            char item[64];
            snprintf(item, sizeof(item), ent.is_dir ? "[%s] " : "%s ", ent.name);
            if (strlen(row) + strlen(item) >= TERM_COLS - 2) { term_push_line(row); row[0] = 0; }
            strcat(row, item);
        }
        if (row[0]) term_push_line(row);
        sys_closedir(dd);
    } else if (0 && strcmp(p, "cat") == 0) {
        if (!*arg) { term_printf("Usage: cat <file>"); return; }
        char path[256];
        term_resolve(arg, path, sizeof(path));
        FILE *f = fopen(path, "rb");
        if (!f) { term_printf("cat: cannot open %s", path); return; }
        char buf[512];
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        buf[n] = 0;
        fclose(f);
        term_printf("%s", buf);
    } else if (strcmp(p, "reboot") == 0) {
        sys_reboot();
    } else if (strcmp(p, "poweroff") == 0 || strcmp(p, "shutdown") == 0) {
        sys_poweroff();
    } else {
        const char *prog = (strcmp(p, "exec") == 0 && *arg) ? arg : p;
        char path[256];
        term_resolve(prog, path, sizeof(path));
        FILE *chk = fopen(path, "rb");
        if (!chk && prog[0] != '/') { snprintf(path, sizeof(path), "/apps/%s.son", prog); chk = fopen(path, "rb"); }
        if (chk) {
            fclose(chk);
            FILE *hf = fopen("/cache/exec.txt", "wb");
            if (hf) { fwrite(path, 1, strlen(path), hf); fclose(hf); }
            sys_exit(42);
        } else term_run_in_zsh(raw);
    }
}

static void term_draw_window(SonionWindow *w) {
    (void)w;
    term_draw();
}

void term_init(void) {
    term_win = win_create("Terminal - sonionOS", 160, 52, 720, 460);
    if (term_win) win_set_draw_callback(term_win, term_draw_window);
    line_cnt = 0; in_len = 0; in_buf[0] = 0;
    term_printf("[sonionOS] Native Windowed Terminal Ready (CPL = %u)", get_current_cpl());
    term_printf("Type 'help' for commands, or click desktop icons for System/Files/Settings.");

}

void term_show(void) {
    if (term_win) win_set_visible(term_win, 1);
}

void term_on_key(const SonionKeyEvent *ev, int *out_exit) {
    if (!ev || !ev->pressed) return;
    if (ev->scancode == 0x01) { if (out_exit) *out_exit = 1; return; }
    if (!term_win || wm_focused_window() != term_win) return;
    if (ev->ascii == 12) { line_cnt = 0; return; }
    if (ev->ascii == 3) { term_printf("sonion-zsh:%s%% %s^C", cwd, in_buf); in_len = 0; in_buf[0] = 0; return; }

    if (ev->ascii == '\n' || ev->ascii == '\r') {
        term_printf("sonion-zsh:%s%% %s", cwd, in_buf);
        char exec_copy[TERM_COLS];
        strcpy(exec_copy, in_buf);
        in_len = 0; in_buf[0] = 0;
        if (strcmp(exec_copy, "exit") == 0) { if (out_exit) *out_exit = 1; return; }
        term_exec_cmd(exec_copy);
    } else if (ev->ascii == '\b' || ev->ascii == 127) {
        if (in_len > 0) in_buf[--in_len] = 0;
    } else if (ev->ascii >= 32 && ev->ascii <= 126 && in_len + 1 < TERM_COLS) {
        in_buf[in_len++] = ev->ascii;
        in_buf[in_len] = 0;
    }
}












