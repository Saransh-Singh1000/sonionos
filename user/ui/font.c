#include "font.h"
#include "usyscall.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define MAX_FONTS 4
#define GLYPH_CACHE_SZ 128

typedef struct { char name[32]; uint8_t *buf; size_t len; FT_Face face; int used; } ManagedFont;
typedef struct { int valid, font_idx, px_size; uint32_t cp; int w, h, left, top, adv; uint8_t *alpha; } CachedGlyph;

static FT_Library ft_lib = 0;
static ManagedFont fonts[MAX_FONTS];
static int active_font = -1, cur_px = 0;
static CachedGlyph cache[GLYPH_CACHE_SZ];

static int has_font_ext(const char *n) {
    size_t l = strlen(n);
    if (l < 4) return 0;
    const char *e = n + l - 4;
    return (!strcmp(e,".ttf") || !strcmp(e,".TTF") || !strcmp(e,".otf") || !strcmp(e,".OTF"));
}

int font_load(const char *name, const char *path) {
    if (!ft_lib && FT_Init_FreeType(&ft_lib) != 0) return -1;
    SonionStat st = {0};
    if (sys_stat(path, &st) != 0 || st.size == 0) return -1;
    int fd = sys_open(path, "rb"); if (fd < 0) return -1;
    uint8_t *buf = (uint8_t *)malloc((size_t)st.size);
    if (!buf) { sys_close(fd); return -1; }
    size_t tot = 0;
    while (tot < (size_t)st.size) {
        size_t w = (size_t)st.size - tot; if (w > 32768) w = 32768;
        long r = sys_read(fd, buf + tot, w); if (r <= 0) break;
        tot += (size_t)r;
    }
    sys_close(fd);
    FT_Face face = 0;
    if (FT_New_Memory_Face(ft_lib, buf, (FT_Long)tot, 0, &face) != 0) { free(buf); return -1; }
    for (int i = 0; i < MAX_FONTS; i++) {
        if (!fonts[i].used) {
            memset(&fonts[i], 0, sizeof(fonts[i]));
            fonts[i].used = 1; fonts[i].buf = buf; fonts[i].len = tot; fonts[i].face = face;
            strncpy(fonts[i].name, name, 31);
            if (active_font < 0) { active_font = i; cur_px = 0; }
            return i;
        }
    }
    FT_Done_Face(face); free(buf); return -1;
}

int font_select(const char *name) {
    for (int i = 0; i < MAX_FONTS; i++) if (fonts[i].used && strcmp(fonts[i].name, name) == 0) {
        active_font = i; cur_px = 0; return 0;
    }
    return -1;
}

static int role_idx[4] = { -1, -1, -1, -1 };
static const int role_px[4] = { 14, 14, 14, 20 };

int font_select_role(int role) {
    if (role < 0 || role >= 4 || role_idx[role] < 0) return -1;
    active_font = role_idx[role];
    cur_px = 0;
    return 0;
}

int font_init(void) {
    if (!ft_lib && FT_Init_FreeType(&ft_lib) != 0) return -1;
    role_idx[FONT_ROLE_TERM]      = font_load("JetBrainsMono-Regular", "/system/fonts/JetBrainsMono-Regular.ttf");
    role_idx[FONT_ROLE_TITLE]     = font_load("Inter-Medium",          "/system/fonts/Inter-Medium.ttf");
    role_idx[FONT_ROLE_TERM_BOLD] = font_load("JetBrainsMono-SemiBold","/system/fonts/JetBrainsMono-SemiBold.ttf");
    role_idx[FONT_ROLE_HEADING]   = font_load("InterDisplay-SemiBold", "/system/fonts/InterDisplay-SemiBold.ttf");
    for (int i = 0; i < 4; i++) if (role_idx[i] < 0) role_idx[i] = active_font;
    return (active_font >= 0) ? 0 : -1;
}

int font_is_ready(void) { return (active_font >= 0 && fonts[active_font].used) ? 1 : 0; }

static CachedGlyph *get_glyph(int px_size, uint32_t cp) {
    if (!font_is_ready()) return 0;
    uint32_t h = (cp * 2654435761U ^ (uint32_t)px_size * 97U ^ (uint32_t)active_font) & (GLYPH_CACHE_SZ - 1);
    CachedGlyph *cg = &cache[h];
    if (cg->valid && cg->font_idx == active_font && cg->px_size == px_size && cg->cp == cp) return cg;
    FT_Face face = fonts[active_font].face;
    if (cur_px != px_size) { FT_Set_Pixel_Sizes(face, 0, (FT_UInt)px_size); cur_px = px_size; }
    if (FT_Load_Char(face, cp, FT_LOAD_RENDER) != 0) return 0;
    FT_GlyphSlot g = face->glyph;
    if (cg->alpha) { free(cg->alpha); cg->alpha = 0; }
    size_t sz = (size_t)g->bitmap.width * (size_t)g->bitmap.rows;
    if (sz > 0) {
        cg->alpha = (uint8_t *)malloc(sz);
        if (!cg->alpha) { cg->valid = 0; return 0; }
        for (unsigned r = 0; r < g->bitmap.rows; r++)
            memcpy(cg->alpha + r * g->bitmap.width, g->bitmap.buffer + r * g->bitmap.pitch, g->bitmap.width);
    }
    cg->valid = 1; cg->font_idx = active_font; cg->px_size = px_size; cg->cp = cp;
    cg->w = (int)g->bitmap.width; cg->h = (int)g->bitmap.rows;
    cg->left = g->bitmap_left; cg->top = g->bitmap_top; cg->adv = (int)(g->advance.x >> 6);
    return cg;
}

int font_measure_width(int px_size, const char *text) {
    if (!text) return 0;
    int w = 0;
    while (*text) {
        CachedGlyph *cg = get_glyph(px_size, (uint8_t)*text++);
        w += cg ? cg->adv : (px_size / 2);
    }
    return w;
}

void font_draw_text(uint32_t *fb, int fb_w, int fb_h, int x, int y, int px_size,
                    const char *text, uint32_t color, int cx, int cy, int cw, int ch) {
    if (!fb || !text || !font_is_ready()) return;
    int baseline = y + (px_size * 4) / 5;
    int pen_x = x;
    while (*text) {
        uint8_t c = (uint8_t)*text++;
        CachedGlyph *cg = get_glyph(px_size, c);
        if (!cg) { pen_x += px_size / 2; continue; }
        int gx0 = pen_x + cg->left, gy0 = baseline - cg->top;
        for (int row = 0; row < cg->h; row++) {
            int py = gy0 + row;
            if (py < cy || py >= cy + ch || py < 0 || py >= fb_h) continue;
            for (int col = 0; col < cg->w; col++) {
                int px = gx0 + col;
                if (px < cx || px >= cx + cw || px < 0 || px >= fb_w) continue;
                uint8_t a = cg->alpha[row * cg->w + col];
                if (!a) continue;
                if (a == 255) { fb[py * fb_w + px] = color & 0x00FFFFFFU; continue; }
                uint32_t dp = fb[py * fb_w + px], ia = 255U - a;
                uint32_t r = (((color >> 16) & 0xFF) * a + ((dp >> 16) & 0xFF) * ia) >> 8;
                uint32_t g = (((color >> 8)  & 0xFF) * a + ((dp >> 8)  & 0xFF) * ia) >> 8;
                uint32_t b = (( color        & 0xFF) * a + ( dp        & 0xFF) * ia) >> 8;
                fb[py * fb_w + px] = (r << 16) | (g << 8) | b;
            }
        }
        pen_x += cg->adv;
    }
}
int font_measure_role(int role, const char *text) {
    if (role >= 0 && role < 4) font_select_role(role);
    return font_measure_width((role >= 0 && role < 4) ? role_px[role] : 14, text);
}

void font_draw_role(uint32_t *fb, int fb_w, int fb_h, int x, int y, int role,
                    const char *text, uint32_t color, int cx, int cy, int cw, int ch) {
    if (role >= 0 && role < 4) font_select_role(role);
    font_draw_text(fb, fb_w, fb_h, x, y, (role >= 0 && role < 4) ? role_px[role] : 14, text, color, cx, cy, cw, ch);
}