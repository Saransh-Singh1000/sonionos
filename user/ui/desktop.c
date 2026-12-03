#include "desktop.h"
#include "gfx.h"
#include "wallpaper.h"
#include "font.h"
#include "img.h"
#include "icons.h"
#include "window.h"
#include "term.h"
#include "usyscall.h"
#include <stdio.h>
#include <string.h>
#include <img.h>

static BootInfo *d_info;
static int mouse_x, mouse_y, previous_click;
static int selected_icon = -1;
static int switcher_cx = -58, switcher_alpha = 105;

static Image tray_svg[4];
static int tray_svg_done = 0;
static int clock_12h = 0, tray_clk_x0 = 0, tray_clk_x1 = 0;
static int tb_rrect_ins(int dy, int h, int r) {
    int cy = (dy < r) ? (r - dy) : ((dy >= h - r) ? (dy - (h - r - 1)) : 0);
    if (cy <= 0) return 0; if (cy >= r) return r;
    int x = r; while (x > 0 && (x * x + cy * cy) > r * r) x--;
    return r - x;
}
static void tb_rrect(int x, int y, int w, int h, int r, uint32_t col, uint8_t a, uint32_t rim) {
    for (int dy = 0; dy < h; dy++) {
        int ins = tb_rrect_ins(dy, h, r), rw = w - ins * 2; if (rw <= 0) continue;
        for (int dx = 0; dx < rw; dx++) gfx_blend_pixel(x + ins + dx, y + dy, col, a);
        if (rim) {
            if (dy == 0 || dy == h - 1) gfx_fill_rect(x + ins, y + dy, rw, 1, rim);
            else {
                int p = tb_rrect_ins(dy - 1, h, r), n = tb_rrect_ins(dy + 1, h, r);
                int m = (p > n) ? p : n, sp = (m > ins) ? (m - ins) : 1;
                if (sp * 2 >= rw) gfx_fill_rect(x + ins, y + dy, rw, 1, rim);
                else { gfx_fill_rect(x + ins, y + dy, sp, 1, rim); gfx_fill_rect(x + w - ins - sp, y + dy, sp, 1, rim); }
            }
        }
    }
}
static void tint_tray_white(Image *im) {
    if (!im || !im->pixels) return;
    int n = im->width * im->height;
    for (int i = 0; i < n; i++) { uint32_t a = im->pixels[i] & 0xFF000000U; if (a) im->pixels[i] = a | 0x00FFFFFFU; }
}
static SonionWindow *sys_win = 0;
static SonionWindow *files_win = 0;
static SonionWindow *set_win = 0;
static void desktop_draw_window(SonionWindow *w);
static Image terminal_icon;
static int terminal_icon_loaded = 0;

static Image dock_icons[5];
static int dock_icon_loaded[5] = {0};

static unsigned int terminal_anim_phase = 0;

static uint32_t terminal_mix(uint32_t a, uint32_t b, int t) {
    int r = (((a >> 16) & 255) * (64-t) + ((b >> 16) & 255) * t) / 64;
    int g = (((a >> 8) & 255) * (64-t) + ((b >> 8) & 255) * t) / 64;
    int bl = ((a & 255) * (64-t) + (b & 255) * t) / 64;
    return (r << 16) | (g << 8) | bl;
}

static void draw_glow_outline(int x, int y, int w, int h, int radius,
                              uint32_t color, uint8_t alpha) {
    for (int i = 0; i < w + radius * 2; i++) {
        gfx_blend_pixel(x-radius+i, y-radius, color, alpha);
        gfx_blend_pixel(x-radius+i, y+h+radius-1, color, alpha);
    }
    for (int i = 0; i < h + radius * 2; i++) {
        gfx_blend_pixel(x-radius, y-radius+i, color, alpha);
        gfx_blend_pixel(x+w+radius-1, y-radius+i, color, alpha);
    }
}

static void draw_terminal_tile(int x, int y, int hovered) {
    int phase = terminal_anim_phase % 192;
    uint32_t violet = 0x008B5CF6;
    uint32_t electric = 0x00A855F7;
    uint32_t magenta = 0x00D946EF;
    uint32_t glow;

    if (phase < 64) glow = terminal_mix(violet, electric, phase);
    else if (phase < 128) glow = terminal_mix(electric, magenta, phase-64);
    else glow = terminal_mix(magenta, violet, phase-128);

    for (int r = 4; r >= 1; r--) {
        int alpha = hovered ? 48-r*6 : 25-r*3;
        draw_glow_outline(x, y, 40, 40, r, glow, (uint8_t)alpha);
    }

    gfx_fill_rect(x, y, 40, 40, 0x00150927);
    gfx_rect(x, y, 40, 40, 0x00512A83);
    gfx_fill_rect(x+2, y+2, 36, 36, 0x00281745);
    gfx_rect(x+2, y+2, 36, 36, glow);
    gfx_fill_rect(x+5, y+5, 30, 30, 0x00BBA3FF);
    gfx_rect(x+4, y+4, 32, 32, 0x006B35B5);

    if (terminal_icon_loaded) {
        gfx_draw_image(terminal_icon.pixels, terminal_icon.width,
                       terminal_icon.height, x+5, y+5, 30, 30);
    } else {
        gfx_fill_rect(x+10, y+12, 20, 16, 0x000D0920);
        gfx_fill_rect(x+13, y+16, 6, 2, 0x00FFFFFF);
        gfx_fill_rect(x+18, y+19, 2, 5, 0x00FFFFFF);
        gfx_fill_rect(x+18, y+23, 7, 2, 0x00FFFFFF);
    }
}


static int inside(int x, int y, int rx, int ry, int rw, int rh) {
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

static int dock_y(void) {
    return (d_info->height > 80) ? (int)d_info->height - 66 : 0;
}

static void open_sys_window(void) {
    if (!sys_win) { sys_win = win_create("System Monitor", 96, 84, 430, 230); if (sys_win) win_set_draw_callback(sys_win, desktop_draw_window); }
    else win_set_visible(sys_win, 1);
}

static void open_files_window(void) {
    if (!files_win) files_win = win_create("Files - /home", 140, 118, 450, 260);
    else win_set_visible(files_win, 1);
}

static void open_set_window(void) {
    if (!set_win) { set_win = win_create("Settings & Devices", 184, 152, 440, 230); if (set_win) win_set_draw_callback(set_win, desktop_draw_window); }
    else win_set_visible(set_win, 1);
}

static void draw_open_apps(void) {
    if (!d_info) return;
    int cy = (int)d_info->height / 2, radius = 88;
    int near = mouse_x < 88 && mouse_y >= cy - radius - 30 && mouse_y <= cy + radius + 30;
    int target_x = near ? -18 : -58;
    if (switcher_cx < target_x) { switcher_cx += 5; if (switcher_cx > target_x) switcher_cx = target_x; }
    else if (switcher_cx > target_x) { switcher_cx -= 5; if (switcher_cx < target_x) switcher_cx = target_x; }

    int target_alpha = near ? 238 : 105;
    if (switcher_alpha < target_alpha) { switcher_alpha += 12; if (switcher_alpha > target_alpha) switcher_alpha = target_alpha; }
    else if (switcher_alpha > target_alpha) { switcher_alpha -= 12; if (switcher_alpha < target_alpha) switcher_alpha = target_alpha; }

    int cx = switcher_cx;
    uint8_t alpha = (uint8_t)switcher_alpha;
    uint32_t accent = near ? 0x0038BDF8 : 0x002D83A9;

    for (int y = cy - radius; y <= cy + radius; y++) {
        int oy = y - cy, remaining = radius * radius - oy * oy;
        if (remaining < 0 || y < 0 || y >= (int)d_info->height) continue;
        int span = 0;
        while ((span + 1) * (span + 1) <= remaining) span++;
        for (int x = 0; x <= span + cx; x++) if (x >= 0) gfx_blend_pixel(x, y, 0x0018273D, alpha);
        int edge = cx + span, inner = cx + span - 7;
        if (edge >= 0 && edge < (int)d_info->width) gfx_blend_pixel(edge, y, accent, alpha);
        if (inner >= 0 && inner < (int)d_info->width) gfx_blend_pixel(inner, y, 0x0022D3EE, alpha);
    }

    draw_terminal_tile(cx + 30, cy - 20, near);
}

static void draw_scene(void) {
    uint32_t w = d_info->width, h = d_info->height;
    gfx_fill(0x000B1220);
    wallpaper_draw((int)w, (int)h);

    /* Desktop icons: 0=Computer, 1=Files, 2=Settings */
    for (int i = 0; i < 3; i++) {
        int x = 28, y = 28 + i * 96;
        int hovered = inside(mouse_x, mouse_y, x - 6, y - 6, 60, 60);
        if (selected_icon == i || hovered) {
            for (int py = 0; py < 60; py++) for (int px = 0; px < 60; px++)
                gfx_blend_pixel(x - 6 + px, y - 6 + py, 0x001E293B, 175);
            gfx_rect(x - 6, y - 6, 60, 60, 0x00475569);
        }
        icons_draw(i, x, y, 48, 48);
    }

    /* Sleek rounded frosted-glass bottom taskbar */
    int tb_x = 14, tb_w = (int)w - 28, tb_y = dock_y(), tb_h = 52;
    if (tb_w > 80) {
        tb_rrect(tb_x, tb_y + 2, tb_w, tb_h, 12, 0x00020617, 90, 0);
        tb_rrect(tb_x, tb_y, tb_w, tb_h, 12, 0x000F172A, 175, 0x00334155);
        gfx_fill_rect(tb_x + 12, tb_y + 1, tb_w - 24, 1, 0x00475569);

        /* Left brand badge + active Terminal pill */
        tb_rrect(tb_x + 10, tb_y + 9, 98, 34, 8, 0x001E293B, 160, 0x00334155);
        gfx_fill_rect(tb_x + 21, tb_y + 23, 6, 6, 0x0038BDF8);
        if (font_is_ready()) font_draw_role((uint32_t *)d_info->framebuffer, (int)w, (int)h, tb_x + 33, tb_y + 19, FONT_ROLE_TITLE, "sonionOS", 0x00F8FAFC, tb_x, tb_y, tb_w, tb_h);

        int t_hov = inside(mouse_x, mouse_y, tb_x + 116, tb_y + 9, 92, 34);
        tb_rrect(tb_x + 116, tb_y + 9, 92, 34, 8, t_hov ? 0x00334155 : 0x001E293B, t_hov ? 200 : 120, t_hov ? 0x0064748B : 0x00263244);
        if (font_is_ready()) font_draw_role((uint32_t *)d_info->framebuffer, (int)w, (int)h, tb_x + 132, tb_y + 19, FONT_ROLE_TITLE, "Terminal", 0x00E2E8F0, tb_x, tb_y, tb_w, tb_h);
        gfx_fill_rect(tb_x + 150, tb_y + 39, 24, 2, 0x0038BDF8);

        if (!tray_svg_done) {
            tray_svg_done = 1;
            img_load_svg("/system/icons/wificonnected.svg", 18, 18, &tray_svg[0]); tint_tray_white(&tray_svg[0]);
            img_load_svg("/system/icons/battery.svg",       20, 20, &tray_svg[1]); tint_tray_white(&tray_svg[1]);
            img_load_svg("/system/icons/clock.svg",         18, 18, &tray_svg[2]); tint_tray_white(&tray_svg[2]);
            img_load_svg("/system/icons/wifidisconnected.svg", 18, 18, &tray_svg[3]); tint_tray_white(&tray_svg[3]);
        }
        static int bat_present = 0, bat_pct = 100, bat_chg = 0, bat_poll = 0;
        if ((bat_poll++ % 45) == 0) {
            int pfd = sys_open("/dev/power/ctl", "rb");
            if (pfd >= 0) {
                char pb[96] = {0};
                long pn = sys_read(pfd, pb, 95);
                sys_close(pfd);
                if (pn > 0) {
                    if (strstr(pb, "present=1")) bat_present = 1;
                    else if (strstr(pb, "present=0") || strstr(pb, "No battery") || strstr(pb, "no battery")) bat_present = 0;
                    const char *pp = strstr(pb, "percent=");
                    if (!pp) pp = strstr(pb, "pct=");
                    if (pp) {
                        while (*pp && (*pp < '0' || *pp > '9')) pp++;
                        int v = 0; while (*pp >= '0' && *pp <= '9') v = v * 10 + (*pp++ - '0');
                        if (v >= 0 && v <= 100) bat_pct = v;
                    }
                    bat_chg = (strstr(pb, "charging=1") || strstr(pb, "Charging")) ? 1 : 0;
                }
            }
        }
        uint32_t *fb = (uint32_t *)d_info->framebuffer;
        char clk_txt[20];
        char tz_lbl[16] = "UTC"; int tz_off = sys_get_tz(tz_lbl, sizeof(tz_lbl));
        if (tz_off == 0) tz_off = 19800;
        int64_t sec = sys_time() + (int64_t)tz_off; if (sec < 0) sec = 0;
        int hh = (int)((sec / 3600LL) % 24LL), mm = (int)((sec / 60LL) % 60LL);
        if (clock_12h) {
            int h12 = hh % 12; if (h12 == 0) h12 = 12;
            snprintf(clk_txt, sizeof(clk_txt), "%02d:%02d %s %s", h12, mm, (hh >= 12) ? "PM" : "AM", tz_lbl);
        } else {
            snprintf(clk_txt, sizeof(clk_txt), "%02d:%02d %s", hh, mm, tz_lbl);
        }
        int cw_txt = font_is_ready() ? font_measure_role(FONT_ROLE_TITLE, clk_txt) : (clock_12h ? 58 : 36);
        int cap_w = cw_txt + (bat_present ? 132 : 76);
        int cap_x = tb_x + tb_w - cap_w - 10;
        int clk_hov = inside(mouse_x, mouse_y, cap_x + cap_w - cw_txt - 36, tb_y + 9, cw_txt + 36, 34);
        tb_rrect(cap_x, tb_y + 9, cap_w, 34, 8, clk_hov ? 0x00334155 : 0x001E293B, clk_hov ? 195 : 155, clk_hov ? 0x0064748B : 0x00334155);
        int rx = tb_x + tb_w - 22;
        tray_clk_x1 = tb_x + tb_w - 10;
        if (font_is_ready()) {
            rx -= cw_txt;
            font_draw_role(fb, (int)w, (int)h, rx, tb_y + 19, FONT_ROLE_TITLE, clk_txt, 0x00FFFFFF, tb_x, tb_y, tb_w, tb_h);
            rx -= 7;
        }
        tray_clk_x0 = rx - 22;
        if (tray_svg[2].pixels) { rx -= 18; img_blit(fb, (int)w, (int)h, &tray_svg[2], rx, tb_y + 17, 18, 18); rx -= 12; }
        if (bat_present && tray_svg[1].pixels) {
            char bp_txt[8]; snprintf(bp_txt, sizeof(bp_txt), "%d%%", bat_pct);
            int bw_txt = font_is_ready() ? font_measure_role(FONT_ROLE_TITLE, bp_txt) : 24;
            rx -= bw_txt;
            if (font_is_ready()) font_draw_role(fb, (int)w, (int)h, rx, tb_y + 19, FONT_ROLE_TITLE, bp_txt, 0x00CBD5E1, tb_x, tb_y, tb_w, tb_h);
            rx -= 24;
            int bx = rx, by = tb_y + 16;
            int fill_w = (12 * bat_pct + 50) / 100;
            if (bat_chg) { int anim_w = 2 + ((bat_poll / 8) % 11); if (anim_w > fill_w) fill_w = anim_w; }
            uint32_t bcol = bat_chg ? 0x0022C55E : (bat_pct > 30 ? 0x0022C55E : (bat_pct > 15 ? 0x00F59E0B : 0x00EF4444));
            if (fill_w > 0) gfx_fill_rect(bx + 3, by + 7, fill_w, 6, bcol);
            img_blit(fb, (int)w, (int)h, &tray_svg[1], bx, by, 20, 20);
            rx -= 14;
        }
        static int net_up = 0, net_poll_cnt = 0; if ((net_poll_cnt++ % 60) == 0) { UserNetInfo ni; net_up = (sys_net_info(&ni) == 0 && ni.link_up) ? 1 : 0; } const Image *wic = (net_up && tray_svg[0].pixels) ? &tray_svg[0] : (tray_svg[3].pixels ? &tray_svg[3] : &tray_svg[0]); if (wic->pixels) { rx -= 18; img_blit(fb, (int)w, (int)h, wic, rx, tb_y + 17, 18, 18); }
    }
    draw_open_apps();
    terminal_anim_phase = (terminal_anim_phase + 1) % 192;
}

void desktop_console_bounds(int *x, int *y, int *w, int *h) {
    if (x) *x = 0;
    if (y) *y = 0;
    if (w) *w = 0;
    if (h) *h = 0;
}

int desktop_console_visible(void) {
    return 0;
}

void desktop_refresh(void) {
    if (d_info) draw_scene();
}

void desktop_init(BootInfo *info, uint32_t *backbuf) {
    if (!info || !backbuf || !info->width || !info->height) return;
    d_info = info;
    gfx_init(info, backbuf);
    if (img_load_svg("/system/icons/activity.svg", 30, 30, &terminal_icon))
        terminal_icon_loaded = 1;
    if (img_load_svg("/system/icons/activity.svg", 32, 32, &dock_icons[1]))
        dock_icon_loaded[1] = 1;
    if (img_load_svg("/system/icons/filemanager.svg", 32, 32, &dock_icons[2]))
        dock_icon_loaded[2] = 1;
    if (img_load_svg("/system/icons/settings.svg", 32, 32, &dock_icons[3]))
        dock_icon_loaded[3] = 1;
    if (img_load_svg("/system/icons/close.svg", 32, 32, &dock_icons[4]))
        dock_icon_loaded[4] = 1;
    mouse_x = (int)info->width / 2;
    mouse_y = (int)info->height / 2;
    draw_scene();
}

void desktop_update(const InputState *input) {
    if (!d_info || !input) return;
    mouse_x = input->mouse_x;
    mouse_y = input->mouse_y;
    int pressed = input->left_click ? 1 : 0;

    if (pressed && !previous_click) {
        /* Left switcher tile -> reopen/focus Terminal */
        int cy = (int)d_info->height / 2;
        if (inside(mouse_x, mouse_y, switcher_cx + 30, cy - 20, 40, 40)) term_show();

        /* Desktop icons */
        for (int i = 0; i < 3; i++) {
            if (tray_clk_x1 > tray_clk_x0 && inside(mouse_x, mouse_y, tray_clk_x0, dock_y() + 9, tray_clk_x1 - tray_clk_x0, 34)) clock_12h = !clock_12h; if (inside(mouse_x, mouse_y, 130, dock_y() + 9, 92, 34)) term_show(); if (inside(mouse_x, mouse_y, 22, 22 + i * 96, 60, 60)) {
                selected_icon = i;
                if (i == 0) open_sys_window();
                else if (i == 1) open_files_window();
                else if (i == 2) open_set_window();
            }
        }


    }
    previous_click = pressed;
    draw_scene();
}

static void desktop_draw_window(SonionWindow *w) {

    if (w == sys_win) {
        char line[96];
        uint64_t km[7] = {0};
        sys_kmem(km);
        snprintf(line, sizeof(line), "CPU Mode: Ring %u (x86_64 Long Mode)", get_current_cpl());
        win_draw_text(sys_win, 8, 8, line, 0x0038BDF8);
        snprintf(line, sizeof(line), "Kernel Heap: %llu KB used / %llu KB total", km[1]/1024ULL, km[0]/1024ULL);
        extern void sonion_ui_mem(size_t *, size_t *, size_t *); size_t uu=0, uf=0, ut=0; sonion_ui_mem(&uu, &uf, &ut);
        char uline[96]; snprintf(uline, sizeof(uline), "UI Heap: %llu KB used / %llu KB total", (unsigned long long)(uu/1024), (unsigned long long)(ut/1024));
        win_draw_text(sys_win, 8, 72, uline, 0x00A78BFA);
        win_draw_text(sys_win, 8, 24, line, 0x00CBD5E1);

        FILE *fa = fopen("/dev/snd/ctl", "rb");
        if (fa) { char b[80]={0}; fread(b,1,79,fa); fclose(fa); win_draw_text(sys_win, 8, 40, b, 0x0022C55E); }
        FILE *fb = fopen("/dev/power/ctl", "rb");
        if (fb) { char b[80]={0}; fread(b,1,79,fb); fclose(fb); win_draw_text(sys_win, 8, 56, b, 0x00F59E0B); }
    }

    if (files_win && win_is_visible(files_win)) {
        win_draw_text(files_win, 8, 8, "Directory: /home", 0x0038BDF8);
        int dd = sys_opendir("/home");
        if (dd >= 0) {
            UserDirEntry ent;
            int y = 26;
            while (sys_readdir(dd, &ent) > 0 && y < 190) {
                char row[80];
                snprintf(row, sizeof(row), ent.is_dir ? "[DIR]  %s" : "[FILE] %s (%u B)", ent.name, ent.size);
                win_draw_text(files_win, 8, y, row, ent.is_dir ? 0x00F59E0B : 0x00CBD5E1);
                y += 14;
            }
            sys_closedir(dd);
        }
    }

    if (w == set_win) {
        win_draw_text(set_win, 8, 8, "Active Hardware & Control Devices (/dev/*):", 0x0038BDF8);
        const char *ctls[4] = { "/dev/video/ctl", "/dev/input/ctl", "/dev/tty0.ctl", "/dev/power/ctl" };
        for (int i = 0; i < 4; i++) {
            FILE *f = fopen(ctls[i], "rb");
            if (f) {
                char b[80] = {0}; fread(b, 1, 79, f); fclose(f);
                win_draw_text(set_win, 8, 26 + i * 16, b, 0x00CBD5E1);
            }
        }
    }
}

void desktop_draw_cursor(void) {
    if (!d_info) return;
    static const uint8_t cur[12][8] = {
        {1,0,0,0,0,0,0,0},{1,1,0,0,0,0,0,0},{1,2,1,0,0,0,0,0},{1,2,2,1,0,0,0,0},
        {1,2,2,2,1,0,0,0},{1,2,2,2,2,1,0,0},{1,2,2,2,2,2,1,0},{1,2,2,2,1,1,1,1},
        {1,2,1,2,1,0,0,0},{1,1,0,1,2,1,0,0},{1,0,0,1,2,1,0,0},{0,0,0,0,1,1,0,0}
    };
    for (int y = 0; y < 12; y++) {
        for (int x = 0; x < 8; x++) {
            uint8_t v = cur[y][x];
            if (v) gfx_fill_rect(mouse_x + x, mouse_y + y, 1, 1, v == 1 ? 0x00000000 : 0x00FFFFFF);
        }
    }
}
