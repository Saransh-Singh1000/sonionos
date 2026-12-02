#ifndef SONION_FONT_H
#define SONION_FONT_H
#include <stdint.h>

enum {
    FONT_ROLE_TERM      = 0, /* Inter-Regular.ttf (14 px) */
    FONT_ROLE_TITLE     = 1, /* Inter-Medium.ttf (14 px) */
    FONT_ROLE_TERM_BOLD = 2, /* Inter-SemiBold.ttf (14 px) */
    FONT_ROLE_HEADING   = 3  /* InterDisplay-SemiBold.ttf (20 px) */
};

int  font_init(void);
int  font_load(const char *name, const char *path);
int  font_select(const char *name);
int  font_select_role(int role);
int  font_is_ready(void);
int  font_measure_width(int px_size, const char *text);
int  font_measure_role(int role, const char *text);
void font_draw_text(uint32_t *fb, int fb_w, int fb_h, int x, int y, int px_size,
                    const char *text, uint32_t color, int cx, int cy, int cw, int ch);
void font_draw_role(uint32_t *fb, int fb_w, int fb_h, int x, int y, int role,
                    const char *text, uint32_t color, int cx, int cy, int cw, int ch);
#endif