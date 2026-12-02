#ifndef SONION_WIN_H
#define SONION_WIN_H
#include "../window.h"
static inline SonionWindow *sonion_win_create(const char *t, int x, int y, int w, int h) { return win_create(t, x, y, w, h); }
static inline void          sonion_win_destroy(SonionWindow *w)                         { win_destroy(w); }
static inline void          sonion_win_show(SonionWindow *w, int visible)               { win_set_visible(w, visible); }
static inline int           sonion_win_visible(const SonionWindow *w)                   { return win_is_visible(w); }
static inline void          sonion_win_focus(SonionWindow *w)                           { win_focus(w); }
static inline SonionWindow *sonion_win_focused(void)                                    { return wm_focused_window(); }
static inline void          sonion_win_title(SonionWindow *w, const char *t)            { win_set_title(w, t); }
static inline void          sonion_win_client_size(const SonionWindow *w, int *ow, int *oh) { win_client_size(w, ow, oh); }
static inline void          sonion_win_clear(SonionWindow *w, uint32_t col)             { win_clear(w, col); }
static inline void          sonion_win_rect(SonionWindow *w, int x, int y, int rw, int rh, uint32_t col) { win_fill_rect(w, x, y, rw, rh, col); }
static inline void          sonion_win_text(SonionWindow *w, int x, int y, const char *s, uint32_t col)  { win_draw_text(w, x, y, s, col); }
static inline void          sonion_win_bold(SonionWindow *w, int x, int y, const char *s, uint32_t col)  { win_draw_bold_text(w, x, y, s, col); }
static inline void          sonion_win_heading(SonionWindow *w, int x, int y, const char *s, uint32_t col) { win_draw_heading(w, x, y, s, col); }
static inline void          sonion_win_blit_2x(SonionWindow *w, const uint32_t *src, int sw, int sh)     { win_blit_xrgb_2x(w, src, sw, sh); }
#endif