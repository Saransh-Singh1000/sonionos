#ifndef SONION_WINDOW_H
#define SONION_WINDOW_H
#include <stdint.h>
#include "bootinfo.h"
typedef struct SonionWindow SonionWindow;
typedef void (*WinDrawCallback)(SonionWindow *w);
void win_set_draw_callback(SonionWindow *w, WinDrawCallback callback);
SonionWindow *win_create(const char *title, int x, int y, int w, int h);
void win_destroy(SonionWindow *w);
void win_set_visible(SonionWindow *w, int visible);
int  win_is_visible(const SonionWindow *w);
void win_focus(SonionWindow *w);
void win_clear(SonionWindow *w, uint32_t col);
void win_fill_rect(SonionWindow *w, int rx, int ry, int rw, int rh, uint32_t col);
void win_draw_text(SonionWindow *w, int rx, int ry, const char *str, uint32_t col);
void win_client_size(const SonionWindow *w, int *out_w, int *out_h);
void win_set_title(SonionWindow *w, const char *title);
void win_blit_xrgb_2x(SonionWindow *w, const uint32_t *src, int src_w, int src_h);
void wm_update_and_draw(uint32_t *backbuf, int sw, int sh, const InputState *in);
void wm_draw_screen_text(int x, int y, const char *s, uint32_t col);
SonionWindow *wm_focused_window(void);
void win_draw_bold_text(SonionWindow *w, int x, int y, const char *text, uint32_t col);
void win_draw_heading(SonionWindow *w, int x, int y, const char *text, uint32_t col);
#endif
