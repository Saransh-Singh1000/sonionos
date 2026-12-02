#ifndef SONION_FONT_API_H
#define SONION_FONT_API_H
#include "../../user/ui/font.h"
static inline int  sonion_font_load(const char *name, const char *path)    { return font_load(name, path); }
static inline int  sonion_font_select(const char *name)                    { return font_select(name); }
static inline int  sonion_font_role(int role)                              { return font_select_role(role); }
static inline int  sonion_font_ready(void)                                 { return font_is_ready(); }
static inline int  sonion_font_measure(int px, const char *s)              { return font_measure_width(px, s); }
static inline int  sonion_font_measure_role(int role, const char *s)       { return font_measure_role(role, s); }
static inline void sonion_font_draw(uint32_t *fb, int fw, int fh, int x, int y, int px, const char *s, uint32_t col, int cx, int cy, int cw, int ch) { font_draw_text(fb, fw, fh, x, y, px, s, col, cx, cy, cw, ch); }
static inline void sonion_font_draw_role(uint32_t *fb, int fw, int fh, int x, int y, int role, const char *s, uint32_t col, int cx, int cy, int cw, int ch) { font_draw_role(fb, fw, fh, x, y, role, s, col, cx, cy, cw, ch); }
#endif