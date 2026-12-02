#ifndef SONION_IMG_API_H
#define SONION_IMG_API_H
#include "../img.h"
static inline int  sonion_img_load(const char *path, Image *out)                          { return img_load(path, out); }
static inline int  sonion_svg_load(const char *path, int w, int h, Image *out)            { return img_load_svg(path, w, h, out); }
static inline void sonion_img_blit(uint32_t *fb, int fw, int fh, const Image *im, int x, int y, int w, int h) { img_blit(fb, fw, fh, im, x, y, w, h); }
static inline void sonion_img_free(Image *im)                                             { img_free(im); }
#endif