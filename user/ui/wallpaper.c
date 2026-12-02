#include "wallpaper.h"
#include "img.h"
#include "gfx.h"
#include <stdio.h>
static Image wp_img;
static int wp_loaded = 0;
char g_wp_diag[64] = "wp: init";

int wallpaper_load(const char *path) {
    wallpaper_unload();
    const char *p = path ? path : "/system/wallpaper.png";
    FILE *f = fopen(p, "rb");
    if (!f) { snprintf(g_wp_diag, sizeof(g_wp_diag), "wp: fopen fail (%s)", p); return -1; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fclose(f);
    if (img_load(p, &wp_img)) {
        wp_loaded = 1;
        snprintf(g_wp_diag, sizeof(g_wp_diag), "wp: OK %dx%d (%ld B)", wp_img.width, wp_img.height, sz);
        return 0;
    }
    extern char g_img_err[]; snprintf(g_wp_diag, sizeof(g_wp_diag), "wp: %s (sz=%ld)", g_img_err, sz);
    return -1;
}
void wallpaper_draw(int sw, int sh) {
    if (wp_loaded && wp_img.pixels) gfx_draw_image(wp_img.pixels, wp_img.width, wp_img.height, 0, 0, sw, sh);
    else gfx_fill(0x001E293B);
}
void wallpaper_unload(void) { if (wp_loaded) { img_free(&wp_img); wp_loaded = 0; } }