#include "window.h"
#include "gfx.h"
#include <string.h>
#define MAX_WINDOWS 8
struct SonionWindow { int used, visible, minimized, maximized, x, y, w, h, sx, sy, sw, sh; uint32_t bg_col; char title[48]; };
static struct SonionWindow wins[MAX_WINDOWS];
static WinDrawCallback draw_callbacks[MAX_WINDOWS];
static int z_order[MAX_WINDOWS], z_count = 0, drag_idx = -1, drag_ox = 0, drag_oy = 0, prev_btn = 0, wm_sw = 0, wm_sh = 0;
static uint32_t *wm_fb = 0;
static const uint8_t wfont[95][5] = {
    {0,0,0,0,0},{0,0,95,0,0},{0,7,0,7,0},{20,127,20,127,20},{36,42,127,42,18},{35,19,8,100,98},{54,73,85,34,80},{0,5,3,0,0},
    {0,28,34,65,0},{0,65,34,28,0},{20,8,62,8,20},{8,8,62,8,8},{0,80,48,0,0},{8,8,8,8,8},{0,96,96,0,0},{32,16,8,4,2},
    {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},{24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
    {54,73,73,73,54},{6,73,73,41,30},{0,54,54,0,0},{0,86,54,0,0},{8,20,34,65,0},{20,20,20,20,20},{0,65,34,20,8},{2,1,81,9,6},
    {50,73,121,65,62},{126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},
    {127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
    {127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},{63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},
    {99,20,8,20,99},{7,8,112,8,7},{97,81,73,69,67},{0,127,65,65,0},{2,4,8,16,32},{0,65,65,127,0},{4,2,1,2,4},{64,64,64,64,64},
    {0,1,2,4,0},{32,84,84,84,120},{127,72,68,68,56},{56,68,68,68,32},{56,68,68,72,127},{56,84,84,84,24},{8,126,9,1,2},{8,84,84,84,60},
    {127,8,4,4,120},{0,68,125,64,0},{32,64,68,61,0},{127,16,40,68,0},{0,65,127,64,0},{124,4,24,4,120},{124,8,4,4,120},{56,68,68,68,56},
    {124,20,20,20,8},{8,20,20,24,124},{124,8,4,4,8},{72,84,84,84,32},{4,63,68,64,32},{60,64,64,32,124},{28,32,64,32,28},{60,64,48,64,60},
    {68,40,16,40,68},{12,80,80,80,60},{68,100,84,76,68},{0,8,54,65,0},{0,0,127,0,0},{0,65,54,8,0},{8,8,42,28,8}
};
static void raw_text(int x, int y, const char *s, uint32_t col, int cx, int cy, int cw, int ch) {
    if (!wm_fb || !s) return;
    while (*s) {
        char c = *s++; if (c < 32 || c > 126) c = '?';
        const uint8_t *g = wfont[(int)c - 32];
        for (int ci = 0; ci < 5; ci++) for (int ri = 0; ri < 7; ri++)
            if (g[ci] & (1U << ri)) {
                int px = x + ci, py = y + ri;
                if (px >= cx && px < cx + cw && py >= cy && py < cy + ch && px >= 0 && px < wm_sw && py >= 0 && py < wm_sh)
                    wm_fb[py * wm_sw + px] = col;
            }
        x += 6;
    }
}
static int win_index(const SonionWindow *w) { if (!w) return -1; int i = (int)(w - wins); return (i >= 0 && i < MAX_WINDOWS && wins[i].used) ? i : -1; }
void win_set_draw_callback(SonionWindow *w, WinDrawCallback callback) {
    int idx = win_index(w);
    if (idx >= 0) draw_callbacks[idx] = callback;
}
void win_focus(SonionWindow *w) {
    int idx = win_index(w), pos = -1; if (idx < 0) return;
    for (int i = 0; i < z_count; i++) if (z_order[i] == idx) { pos = i; break; }
    if (pos >= 0) { for (int i = pos; i + 1 < z_count; i++) z_order[i] = z_order[i + 1]; z_order[z_count - 1] = idx; }
}
SonionWindow *win_create(const char *title, int x, int y, int w, int h) {
    for (int i = 0; i < MAX_WINDOWS; i++) if (!wins[i].used) {
        memset(&wins[i], 0, sizeof(wins[i])); wins[i].used = wins[i].visible = 1;
        wins[i].x = x; wins[i].y = y; wins[i].w = w; wins[i].h = h; wins[i].bg_col = 0x00090D16;
        if (title) strncpy(wins[i].title, title, 47); z_order[z_count++] = i; return &wins[i];
    }
    return 0;
}
void win_destroy(SonionWindow *w) {
    int idx = win_index(w), out = 0; if (idx < 0) return; wins[idx].used = 0;
    for (int i = 0; i < z_count; i++) if (z_order[i] != idx) z_order[out++] = z_order[i]; z_count = out;
}
void win_set_visible(SonionWindow *w, int v) { int i = win_index(w); if (i >= 0) { wins[i].visible = v ? 1 : 0; if (v) { wins[i].minimized = 0; win_focus(w); } } }
int win_is_visible(const SonionWindow *w) { int i = win_index(w); return (i >= 0 && wins[i].visible && !wins[i].minimized); }
void win_client_size(const SonionWindow *w, int *ow, int *oh) { int i = win_index(w); if (ow) *ow = i >= 0 ? wins[i].w - 16 : 0; if (oh) *oh = i >= 0 ? wins[i].h - 42 : 0; }
void win_clear(SonionWindow *w, uint32_t col) { int i = win_index(w); if (i >= 0) { wins[i].bg_col = col; if (win_is_visible(w)) gfx_fill_rect(wins[i].x + 8, wins[i].y + 34, wins[i].w - 16, wins[i].h - 42, col); } }
void win_fill_rect(SonionWindow *w, int rx, int ry, int rw, int rh, uint32_t col) {
    if (!win_is_visible(w)) return;
    int cx = w->x + 8, cy = w->y + 34, cw = w->w - 16, ch = w->h - 42, x0 = cx + rx, y0 = cy + ry, x1 = x0 + rw, y1 = y0 + rh;
    if (x0 < cx) x0 = cx; if (y0 < cy) y0 = cy; if (x1 > cx + cw) x1 = cx + cw; if (y1 > cy + ch) y1 = cy + ch;
    if (x1 > x0 && y1 > y0) gfx_fill_rect(x0, y0, x1 - x0, y1 - y0, col);
}
void win_draw_text(SonionWindow *w, int rx, int ry, const char *s, uint32_t col) { if (win_is_visible(w) && s) raw_text(w->x + 8 + rx, w->y + 34 + ry, s, col, w->x + 8, w->y + 34, w->w - 16, w->h - 42); }
SonionWindow *wm_focused_window(void) { for (int i = z_count - 1; i >= 0; i--) { int idx = z_order[i]; if (wins[idx].used && wins[idx].visible && !wins[idx].minimized) return &wins[idx]; } return 0; }
static int pt_in(int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && y >= ry && x < rx + rw && y < ry + rh; }
void wm_update_and_draw(uint32_t *backbuf, int sw, int sh, const InputState *in) {
    wm_fb = backbuf; wm_sw = sw; wm_sh = sh; if (!in) return;
    int mx = in->mouse_x, my = in->mouse_y, btn = in->left_click ? 1 : 0, clk = btn && !prev_btn;
    if (clk) {
        drag_idx = -1;
        for (int i = z_count - 1; i >= 0; i--) {
            int idx = z_order[i]; struct SonionWindow *w = &wins[idx];
            if (!w->used || !w->visible || w->minimized || !pt_in(mx, my, w->x, w->y, w->w, w->h)) continue;
            win_focus(w);
            if (pt_in(mx, my, w->x + w->w - 26, w->y + 8, 14, 14)) { w->visible = 0; break; }
            if (pt_in(mx, my, w->x + w->w - 44, w->y + 8, 14, 14)) {
                if (!w->maximized) { w->sx=w->x; w->sy=w->y; w->sw=w->w; w->sh=w->h; w->x=8; w->y=40; w->w=sw-16; w->h=sh-124; w->maximized=1; }
                else { w->x=w->sx; w->y=w->sy; w->w=w->sw; w->h=w->sh; w->maximized=0; }
                break;
            }
            if (pt_in(mx, my, w->x + w->w - 62, w->y + 8, 14, 14)) { w->minimized = 1; break; }
            if (pt_in(mx, my, w->x, w->y, w->w, 30) && !w->maximized) { drag_idx = idx; drag_ox = mx - w->x; drag_oy = my - w->y; }
            break;
        }
    }
    if (btn && drag_idx >= 0 && wins[drag_idx].used) {
        struct SonionWindow *w = &wins[drag_idx]; w->x = mx - drag_ox; w->y = my - drag_oy;
        if (w->x < 0) w->x = 0; if (w->y < 34) w->y = 34; if (w->x > sw - w->w) w->x = sw - w->w; if (w->y > sh - w->h) w->y = sh - w->h;
    } else if (!btn) drag_idx = -1;
    prev_btn = btn;
    SonionWindow *foc = wm_focused_window();
    for (int i = 0; i < z_count; i++) {
        struct SonionWindow *w = &wins[z_order[i]]; if (!w->used || !w->visible || w->minimized) continue;
        int is_foc = (w == foc);
        gfx_fill_rect(w->x + 5, w->y + 5, w->w, w->h, 0x00000000); gfx_fill_rect(w->x, w->y, w->w, w->h, 0x002B3D55);
        gfx_rect(w->x, w->y, w->w, w->h, is_foc ? 0x0038BDF8 : 0x00475B78);
        gfx_fill_rect(w->x + 1, w->y + 1, w->w - 2, 29, is_foc ? 0x0018273D : 0x00101829);
        gfx_fill_rect(w->x + 1, w->y + 29, w->w - 2, 1, 0x0038BDF8);
        raw_text(w->x + 12, w->y + 11, w->title, 0x00F8FAFC, w->x + 8, w->y + 4, w->w - 80, 22);
        gfx_fill_rect(w->x + w->w - 60, w->y + 10, 10, 10, 0x00F59E0B);
        gfx_fill_rect(w->x + w->w - 42, w->y + 10, 10, 10, 0x0022C55E);
        gfx_fill_rect(w->x + w->w - 24, w->y + 10, 10, 10, 0x00EF4444);
        gfx_fill_rect(w->x + 8, w->y + 34, w->w - 16, w->h - 42, w->bg_col);
        int idx = z_order[i];
        if (draw_callbacks[idx]) draw_callbacks[idx]((SonionWindow *)w);
    }
}

void wm_draw_screen_text(int x, int y, const char *s, uint32_t col) {
    raw_text(x, y, s, col, 0, 0, wm_sw, wm_sh);
}
