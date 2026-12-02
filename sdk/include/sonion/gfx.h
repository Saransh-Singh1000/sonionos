#ifndef SONION_GFX_H
#define SONION_GFX_H
#include "../gfx.h"
static inline void sonion_gfx_fill(uint32_t col)                                      { gfx_fill(col); }
static inline void sonion_gfx_rect(int x, int y, int w, int h, uint32_t col)          { gfx_fill_rect(x, y, w, h, col); }
static inline void sonion_gfx_outline(int x, int y, int w, int h, uint32_t col)       { gfx_rect(x, y, w, h, col); }
static inline void sonion_gfx_blend(int x, int y, uint32_t col, uint8_t alpha)        { gfx_blend_pixel(x, y, col, alpha); }
static inline void sonion_gfx_clear(uint32_t col)                                     { gfx_clear(col); }
#endif