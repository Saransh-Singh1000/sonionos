#include "desktop.h"
#include "gfx.h"
#include "wallpaper.h"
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
    return (d_info->height > 100) ? (int)d_info->height - 76 : 0;
}

static void open_sys_window(void) {
    if (!sys_win) { sys_win = win_create("System Monitor", 96, 84, 430, 230); if (sys_win) win_set_draw_callback(sys_win, desktop_draw_window); }
    else win_set_visible(sys_win, 1);
}

static void open_files_window(void) {
    if (!files_win) { files_win = win_create("Files - /user", 140, 118, 450, 260); if (files_win) win_set_draw_callback(files_win, desktop_draw_window); }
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

    /* Top panel */
    gfx_fill_rect(0, 0, w, 34, 0x00101829);
    gfx_fill_rect(0, 33, w, 1, 0x0038BDF8);
    gfx_fill_rect((int)w - 72, 13, 7, 7, 0x0022C55E);
    gfx_fill_rect((int)w - 58, 15, 35, 3, 0x00516B87);

    /* Desktop icons: 0=Computer, 1=Files, 2=Settings */
    for (int i = 0; i < 3; i++) {
        int x = 28, y = 64 + i * 100;
        int hovered = inside(mouse_x, mouse_y, x - 6, y - 6, 60, 60);
        if (selected_icon == i || hovered) {
            gfx_fill_rect(x - 6, y - 6, 60, 60, 0x00304765);
            gfx_rect(x - 6, y - 6, 60, 60, 0x0038BDF8);
        }
        icons_draw(i, x, y, 48, 48);
    }

    /* Dock: [0]=Terminal, [1]=System, [2]=Files, [3]=Settings, [4]=Exit GUI */
    int dw = (w > 440) ? 400 : (int)w - 32;
    if (dw < 0) dw = 0;
    int dx = ((int)w - dw) / 2, dy = dock_y();
    gfx_fill_rect(dx, dy, dw, 56, 0x00182235);
    gfx_rect(dx, dy, dw, 56, 0x00475B78);

    const uint32_t colors[5] = { 0x0038BDF8, 0x0022C55E, 0x00F59E0B, 0x00A78BFA, 0x00EF4444 };
    for (int i = 0; i < 5; i++) {
        int x = dx + 14 + i * 72;
        int y = dy + 8;
        if (x + 40 >= dx + dw) break;
        if (dock_icon_loaded[i]) {
            gfx_draw_image(dock_icons[i].pixels,
                dock_icons[i].width, dock_icons[i].height,
                x, y, 40, 40);
        } else {
            gfx_fill_rect(x, y, 40, 40, colors[i]);
            gfx_rect(x, y, 40, 40, 0x00E2E8F0);
        }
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
    if (img_load("/sys/icons/terminal.png", &terminal_icon))
        terminal_icon_loaded = 1;
    if (img_load("/sys/icons/terminal.png", &dock_icons[0]))
        dock_icon_loaded[0] = 1;
    if (img_load("/sys/icons/system-monitor.png", &dock_icons[1]))
        dock_icon_loaded[1] = 1;
    if (img_load("/sys/icons/files.png", &dock_icons[2]))
        dock_icon_loaded[2] = 1;
    if (img_load("/sys/icons/settings.png", &dock_icons[3]))
        dock_icon_loaded[3] = 1;
    if (img_load("/sys/icons/exit-gui.png", &dock_icons[4]))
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
            if (inside(mouse_x, mouse_y, 22, 58 + i * 100, 60, 60)) {
                selected_icon = i;
                if (i == 0) open_sys_window();
                else if (i == 1) open_files_window();
                else if (i == 2) open_set_window();
            }
        }

        /* Dock tiles */
        int dw = ((int)d_info->width > 440) ? 400 : (int)d_info->width - 32;
        int dx = ((int)d_info->width - dw) / 2, dy = dock_y();
        for (int i = 0; i < 5; i++) {
            int x = dx + 14 + i * 72;
            if (inside(mouse_x, mouse_y, x, dy + 8, 40, 40)) {
                if (i == 0) term_show();
                else if (i == 1) open_sys_window();
                else if (i == 2) open_files_window();
                else if (i == 3) open_set_window();
                else if (i == 4) sys_exit(0);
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
        win_draw_text(sys_win, 8, 24, line, 0x00CBD5E1);

        FILE *fa = fopen("/dev/snd/ctl", "rb");
        if (fa) { char b[80]={0}; fread(b,1,79,fa); fclose(fa); win_draw_text(sys_win, 8, 40, b, 0x0022C55E); }
        FILE *fb = fopen("/dev/power/ctl", "rb");
        if (fb) { char b[80]={0}; fread(b,1,79,fb); fclose(fb); win_draw_text(sys_win, 8, 56, b, 0x00F59E0B); }
    }

    if (w == files_win) {
        win_draw_text(files_win, 8, 8, "Directory: /user", 0x0038BDF8);
        int dd = sys_opendir("/user");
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
