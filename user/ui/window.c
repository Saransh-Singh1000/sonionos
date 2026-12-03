#include "window.h"
#include "gfx.h"
#include "img.h"
#include "font.h"
#include <string.h>
#define MAX_WINDOWS 8
#define ANIM_NONE 0
#define ANIM_OPEN 1
#define ANIM_CLOSE 2
#define ANIM_MIN 3
#define ANIM_UNMIN 4
#define ANIM_MORPH 5
#define ANIM_LEN 8
struct SonionWindow {
    int used, visible, minimized, maximized, x, y, w, h, sx, sy, sw, sh;
    uint8_t anim_kind, anim_step; int16_t ax0, ay0, aw0, ah0;
    uint32_t bg_col; WinDrawCallback draw_cb; char title[48];
};
static struct SonionWindow wins[MAX_WINDOWS];
static WinDrawCallback draw_callbacks[MAX_WINDOWS];
static int z_order[MAX_WINDOWS], z_count = 0, drag_idx = -1, drag_ox = 0, drag_oy = 0, prev_btn = 0, wm_sw = 0, wm_sh = 0;
static uint32_t *wm_fb = 0;
static Image btn_svg[4];
static int btn_svg_init_done = 0;
static int win_index(const SonionWindow *w) { if (!w) return -1; int i = (int)(w - wins); return (i >= 0 && i < MAX_WINDOWS && wins[i].used) ? i : -1; }
static int pt_in(int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && y >= ry && x < rx + rw && y < ry + rh; }
static void start_anim(struct SonionWindow *w, uint8_t k, int x0, int y0, int w0, int h0) { w->anim_kind = k; w->anim_step = 1; w->ax0 = (int16_t)x0; w->ay0 = (int16_t)y0; w->aw0 = (int16_t)w0; w->ah0 = (int16_t)h0; }
static void raw_text(int x, int y, const char *s, uint32_t col, int cx, int cy, int cw, int ch) { if (wm_fb && s && font_is_ready()) font_draw_role(wm_fb, wm_sw, wm_sh, x, y - 3, FONT_ROLE_TERM, s, col, cx, cy, cw, ch); }
void win_focus(SonionWindow *w) { int idx = win_index(w), p = -1; if (idx < 0) return; for (int i = 0; i < z_count; i++) if (z_order[i] == idx) { p = i; break; } if (p >= 0) { for (int i = p; i + 1 < z_count; i++) z_order[i] = z_order[i + 1]; z_order[z_count - 1] = idx; } }
SonionWindow *win_create(const char *title, int x, int y, int w, int h) {
    for (int i = 0; i < MAX_WINDOWS; i++) if (!wins[i].used) {
        memset(&wins[i], 0, sizeof(wins[i])); wins[i].used = wins[i].visible = 1;
        wins[i].x = x; wins[i].y = y; wins[i].w = w; wins[i].h = h; wins[i].bg_col = 0x000B1120;
        if (title) strncpy(wins[i].title, title, 47);
        start_anim(&wins[i], ANIM_OPEN, x + w / 16, y + h / 16, (w * 7) / 8, (h * 7) / 8);
        z_order[z_count++] = i; return &wins[i];
    }
    return 0;
}
void win_destroy(SonionWindow *w) { int idx = win_index(w), out = 0; if (idx < 0) return; wins[idx].used = 0; for (int i = 0; i < z_count; i++) if (z_order[i] != idx) z_order[out++] = z_order[i]; z_count = out; }
void win_set_visible(SonionWindow *w, int v) {
    int i = win_index(w); if (i < 0) return; struct SonionWindow *sw = &wins[i];
    if (v) { int wm = sw->minimized, wh = !sw->visible; sw->visible = 1; sw->minimized = 0; win_focus(w);
        if (wm) start_anim(sw, ANIM_UNMIN, sw->x + sw->w / 6, (wm_sh > 80 ? wm_sh - 56 : sw->y + 120), (sw->w * 2) / 3, (sw->h * 2) / 3);
        else if (wh) start_anim(sw, ANIM_OPEN, sw->x + sw->w / 16, sw->y + sw->h / 16, (sw->w * 7) / 8, (sw->h * 7) / 8);
    } else if (sw->visible && sw->anim_kind != ANIM_CLOSE) start_anim(sw, ANIM_CLOSE, sw->x, sw->y, sw->w, sw->h);
}
int win_is_visible(const SonionWindow *w) { int i = win_index(w); return (i >= 0 && wins[i].visible && !wins[i].minimized && wins[i].anim_kind == ANIM_NONE); }
void win_client_size(const SonionWindow *w, int *ow, int *oh) { int i = win_index(w); if (ow) *ow = i >= 0 ? wins[i].w - 16 : 0; if (oh) *oh = i >= 0 ? wins[i].h - 42 : 0; }
void win_clear(SonionWindow *w, uint32_t col) { int i = win_index(w); if (i >= 0) { wins[i].bg_col = col; if (win_is_visible(w)) gfx_fill_rect(wins[i].x + 8, wins[i].y + 34, wins[i].w - 16, wins[i].h - 42, col); } }
void win_fill_rect(SonionWindow *w, int rx, int ry, int rw, int rh, uint32_t col) { if (!win_is_visible(w)) return; int cx = w->x + 8, cy = w->y + 34, cw = w->w - 16, ch = w->h - 42, x0 = cx + rx, y0 = cy + ry, x1 = x0 + rw, y1 = y0 + rh; if (x0 < cx) x0 = cx; if (y0 < cy) y0 = cy; if (x1 > cx + cw) x1 = cx + cw; if (y1 > cy + ch) y1 = cy + ch; if (x1 > x0 && y1 > y0) gfx_fill_rect(x0, y0, x1 - x0, y1 - y0, col); }
void win_draw_text(SonionWindow *w, int rx, int ry, const char *s, uint32_t col) { if (win_is_visible(w) && s) raw_text(w->x + 8 + rx, w->y + 34 + ry, s, col, w->x + 8, w->y + 34, w->w - 16, w->h - 42); }
void win_draw_bold_text(SonionWindow *w, int x, int y, const char *t, uint32_t col) { if (win_is_visible(w) && t && font_is_ready()) font_draw_role(wm_fb, wm_sw, wm_sh, w->x + 8 + x, w->y + 34 + y, FONT_ROLE_TERM_BOLD, t, col, w->x + 8, w->y + 34, w->w - 16, w->h - 42); }
void win_draw_heading(SonionWindow *w, int x, int y, const char *t, uint32_t col) { if (win_is_visible(w) && t && font_is_ready()) font_draw_role(wm_fb, wm_sw, wm_sh, w->x + 8 + x, w->y + 34 + y, FONT_ROLE_HEADING, t, col, w->x + 8, w->y + 34, w->w - 16, w->h - 42); }
void win_set_draw_callback(SonionWindow *w, WinDrawCallback cb) { int i = win_index(w); if (i >= 0) wins[i].draw_cb = cb; }
void wm_draw_screen_text(int x, int y, const char *s, uint32_t col) { if (s && wm_fb) raw_text(x, y, s, col, 0, 0, wm_sw, wm_sh); }
void win_set_title(SonionWindow *w, const char *t) { int i = win_index(w); if (i >= 0 && t) { strncpy(wins[i].title, t, 47); wins[i].title[47] = 0; } }
SonionWindow *wm_focused_window(void) { for (int i = z_count - 1; i >= 0; i--) { int idx = z_order[i]; if (wins[idx].used && wins[idx].visible && !wins[idx].minimized) return &wins[idx]; } return 0; }
void win_blit_xrgb_2x(SonionWindow *w, const uint32_t *src, int src_w, int src_h) {
    if (!win_is_visible(w) || !src || !wm_fb) return;
    int cx = w->x + 8, cy = w->y + 34, cw = w->w - 16, ch = w->h - 42, max_sx = cw / 2;
    if (max_sx > src_w) max_sx = src_w; if (cx + max_sx * 2 > wm_sw) max_sx = (wm_sw - cx) / 2; if (cx < 0 || max_sx <= 0) return;
    for (int sy = 0; sy < src_h; sy++) {
        int py0 = cy + sy * 2; if (py0 >= cy + ch || py0 + 1 >= wm_sh) break; if (py0 < cy || py0 < 0) continue;
        const uint32_t *srow = src + sy * src_w; uint64_t *d0 = (uint64_t *)(wm_fb + py0 * wm_sw + cx);
        for (int sx = 0; sx < max_sx; sx++) { uint64_t c = (uint64_t)srow[sx]; d0[sx] = c | (c << 32); }
        memcpy(wm_fb + (py0 + 1) * wm_sw + cx, wm_fb + py0 * wm_sw + cx, (size_t)max_sx * 8);
    }
}
static int rrect_inset(int dy, int h, int r) {
    if (r <= 0) return 0;
    int cy = (dy < r) ? (r - dy) : ((dy >= h - r) ? (dy - (h - r - 1)) : 0);
    if (cy <= 0) return 0;
    if (cy >= r) return r;
    int x = r;
    while (x > 0 && (x * x + cy * cy) > r * r) x--;
    return r - x;
}
static void draw_rrect_alpha(int x, int y, int w, int h, int r, uint32_t col, uint8_t a) {
    for (int dy = 0; dy < h; dy++) {
        int ins = rrect_inset(dy, h, r), rw = w - ins * 2; if (rw <= 0) continue;
        if (a == 255) gfx_fill_rect(x + ins, y + dy, rw, 1, col);
        else for (int dx = 0; dx < rw; dx++) gfx_blend_pixel(x + ins + dx, y + dy, col, a);
    }
}
static void draw_rrect_outline(int x, int y, int w, int h, int r, uint32_t col) {
    for (int dy = 0; dy < h; dy++) {
        int ins = rrect_inset(dy, h, r), rw = w - ins * 2; if (rw <= 0) continue;
        if (dy == 0 || dy == h - 1) { gfx_fill_rect(x + ins, y + dy, rw, 1, col); continue; }
        int p = rrect_inset(dy - 1, h, r), n = rrect_inset(dy + 1, h, r);
        int m = (p > n) ? p : n;
        int span = (m > ins) ? (m - ins) : 1;
        if (span * 2 >= rw) gfx_fill_rect(x + ins, y + dy, rw, 1, col);
        else { gfx_fill_rect(x + ins, y + dy, span, 1, col); gfx_fill_rect(x + w - ins - span, y + dy, span, 1, col); }
    }
}
static void tint_white(Image *im) { if (!im || !im->pixels) return; int n = im->width * im->height; for (int i = 0; i < n; i++) { uint32_t a = im->pixels[i] & 0xFF000000U; if (a) im->pixels[i] = a | 0x00F8FAFCU; } }
static void draw_win_svg_btns(int wx, int wy, int ww, int maxd, int mx, int my) {
    if (!btn_svg_init_done) {
        btn_svg_init_done = 1;
        img_load_svg("/system/icons/minimize.svg", 14, 14, &btn_svg[0]); tint_white(&btn_svg[0]);
        img_load_svg("/system/icons/maximize.svg", 14, 14, &btn_svg[1]); tint_white(&btn_svg[1]);
        img_load_svg("/system/icons/close.svg",    14, 14, &btn_svg[2]); tint_white(&btn_svg[2]);
        img_load_svg("/system/icons/restore.svg",  14, 14, &btn_svg[3]); tint_white(&btn_svg[3]);
    }
    int bx[3] = { wx + ww - 80, wx + ww - 54, wx + ww - 28 }; uint32_t hc[3] = { 0x00334155, 0x00334155, 0x00E11D48 };
    for (int b = 0; b < 3; b++) {
        int hov = pt_in(mx, my, bx[b], wy + 6, 22, 22);
        draw_rrect_alpha(bx[b], wy + 6, 22, 22, 6, hov ? hc[b] : 0x00334155, hov ? 245 : 130);
        const Image *ic = (b == 1 && maxd && btn_svg[3].pixels) ? &btn_svg[3] : &btn_svg[b];
        if (ic->pixels) img_blit(wm_fb, wm_sw, wm_sh, ic, bx[b] + 4, wy + 10, 14, 14);
    }
}
void wm_update_and_draw(uint32_t *backbuf, int sw, int sh, const InputState *in) {
    wm_fb = backbuf; wm_sw = sw; wm_sh = sh; if (!in) return;
    int mx = in->mouse_x, my = in->mouse_y, btn = in->left_click ? 1 : 0, clk = btn && !prev_btn;
    if (clk) {
        drag_idx = -1;
        for (int i = z_count - 1; i >= 0; i--) {
            int idx = z_order[i]; struct SonionWindow *w = &wins[idx];
            if (!w->used || !w->visible || w->minimized || !pt_in(mx, my, w->x, w->y, w->w, w->h)) continue;
            win_focus(w);
            if (pt_in(mx, my, w->x + w->w - 28, w->y + 6, 22, 22)) { start_anim(w, ANIM_CLOSE, w->x, w->y, w->w, w->h); break; }
            if (pt_in(mx, my, w->x + w->w - 54, w->y + 6, 22, 22)) {
                int ox = w->x, oy = w->y, ow = w->w, oh = w->h;
                if (!w->maximized) { w->sx=w->x; w->sy=w->y; w->sw=w->w; w->sh=w->h; w->x=12; w->y=12; w->w=sw-24; w->h=sh-90; w->maximized=1; }
                else { w->x=w->sx; w->y=w->sy; w->w=w->sw; w->h=w->sh; w->maximized=0; }
                start_anim(w, ANIM_MORPH, ox, oy, ow, oh); break;
            }
            if (pt_in(mx, my, w->x + w->w - 80, w->y + 6, 22, 22)) { start_anim(w, ANIM_MIN, w->x, w->y, w->w, w->h); break; }
            if (pt_in(mx, my, w->x, w->y, w->w, 34) && !w->maximized) { drag_idx = idx; drag_ox = mx - w->x; drag_oy = my - w->y; }
            break;
        }
    }
    if (btn && drag_idx >= 0 && wins[drag_idx].used) {
        struct SonionWindow *w = &wins[drag_idx]; w->x = mx - drag_ox; w->y = my - drag_oy;
        if (w->x < 0) w->x = 0; if (w->y < 6) w->y = 6; if (w->x > sw - w->w) w->x = sw - w->w; if (w->y > sh - w->h) w->y = sh - w->h;
    } else if (!btn) drag_idx = -1;
    prev_btn = btn;
    SonionWindow *foc = wm_focused_window();
    for (int i = 0; i < z_count; i++) {
        struct SonionWindow *w = &wins[z_order[i]]; if (!w->used || !w->visible || w->minimized) continue;
        int rx = w->x, ry = w->y, rw = w->w, rh = w->h; uint8_t alpha = 248;
        if (w->anim_kind != ANIM_NONE) {
            int t = (int)w->anim_step, inv = ANIM_LEN - t, ease = 256 - (inv * inv * inv * 256) / (ANIM_LEN * ANIM_LEN * ANIM_LEN);
            int tx = rx, ty = ry, tw = rw, th = rh;
            if (w->anim_kind == ANIM_CLOSE) { tx = rx + rw / 16; ty = ry + rh / 16; tw = (rw * 7) / 8; th = (rh * 7) / 8; alpha = (uint8_t)(248 - (248 * ease) / 256); }
            else if (w->anim_kind == ANIM_MIN) { tx = rx + rw / 6; ty = sh - 56; tw = (rw * 2) / 3; th = (rh * 2) / 3; alpha = (uint8_t)(248 - (248 * ease) / 256); }
            else if (w->anim_kind == ANIM_OPEN || w->anim_kind == ANIM_UNMIN) alpha = (uint8_t)((248 * ease) / 256);
            rx = w->ax0 + ((tx - w->ax0) * ease) / 256; ry = w->ay0 + ((ty - w->ay0) * ease) / 256;
            rw = w->aw0 + ((tw - w->aw0) * ease) / 256; rh = w->ah0 + ((th - w->ah0) * ease) / 256;
            if (++w->anim_step > ANIM_LEN) {
                uint8_t dk = w->anim_kind; w->anim_kind = ANIM_NONE; w->anim_step = 0;
                if (dk == ANIM_CLOSE) { w->visible = 0; continue; }
                if (dk == ANIM_MIN)   { w->minimized = 1; continue; }
                rx = w->x; ry = w->y; rw = w->w; rh = w->h; alpha = 248;
            }
        }
        int is_foc = (w == foc), rad = w->maximized ? 4 : 10;
        uint8_t tb_a = (uint8_t)((alpha * 165) / 255);
        if (alpha > 180) draw_rrect_alpha(rx - 2, ry + 2, rw + 4, rh + 5, rad + 1, 0x00020617, is_foc ? 110 : 60);
        if (rh > 42 && rw > 24) {
            draw_rrect_alpha(rx + 1, ry + 1, rw - 2, 34, rad, is_foc ? 0x001E293B : 0x000F172A, tb_a);
            draw_rrect_alpha(rx + 2, ry + 1, rw - 4, 2, rad, 0x00E2E8F0, (uint8_t)((alpha * 55) / 255));
            draw_rrect_alpha(rx + 1, ry + 33, rw - 2, rh - 34, rad, is_foc ? 0x000B1120 : 0x00090E1A, alpha);
            gfx_fill_rect(rx + 2, ry + 33, rw - 4, 1, is_foc ? 0x00334155 : 0x001E293B);
            draw_rrect_outline(rx, ry, rw, rh, rad, is_foc ? 0x00475569 : 0x00263244);
            if (alpha > 140 && font_is_ready()) font_draw_role(wm_fb, wm_sw, wm_sh, rx + 14, ry + 10, FONT_ROLE_TITLE, w->title, is_foc ? 0x00F8FAFC : 0x0094A3B8, rx + 10, ry + 4, rw - 96, 26);
            if (alpha > 140) draw_win_svg_btns(rx, ry, rw, w->maximized, mx, my);
            draw_rrect_alpha(rx + 2, ry + 34, rw - 4, rh - 36, rad > 2 ? rad - 2 : 0, w->bg_col, alpha);
            if (w->draw_cb && win_is_visible(w)) w->draw_cb(w);
        }
    }
}
