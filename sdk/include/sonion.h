#ifndef SONION_API_H
#define SONION_API_H

#include <stdint.h>
#include <stddef.h>
#include "usyscall.h"
#include "gfx.h"
#include "window.h"
#include "font.h"
#include "img.h"
#include "desktop.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Direct System & Process API */
static inline int      sonion_sys_spawn(const char *path) { return sys_spawn(path); }
static inline int      sonion_sys_wait(int pid) { return sys_wait(pid); }
static inline void     sonion_sys_exit(int code) { sys_exit(code); }
static inline void     sonion_sys_sleep_ms(uint32_t ms) { sys_sleep(ms); }
static inline uint64_t sonion_sys_uptime_sec(void) { return (uint64_t)sys_time(); }
static inline int      sonion_sys_reboot(void) { return sys_reboot(); }
static inline int      sonion_sys_shutdown(void) { return sys_shutdown(); }

/* Direct Filesystem API */
static inline int      sonion_fs_open(const char *p, int f) { return sys_open(p, f); }
static inline long     sonion_fs_read(int fd, void *b, size_t n) { return sys_read(fd, b, n); }
static inline long     sonion_fs_write(int fd, const void *b, size_t n) { return sys_write(fd, b, n); }
static inline int      sonion_fs_close(int fd) { return sys_close(fd); }
static inline int      sonion_fs_unlink(const char *p) { return sys_unlink(p); }

/* Direct Graphics, Window, Font & Image API */
#define sonion_gfx_clear      gfx_clear
#define sonion_gfx_rect       gfx_fill_rect
#define sonion_gfx_blend_px   gfx_blend_pixel

#define sonion_win_create     win_create
#define sonion_win_destroy    win_destroy
#define sonion_win_show       win_set_visible
#define sonion_win_focus      win_focus
#define sonion_win_title      win_set_title
#define sonion_win_text       win_draw_text
#define sonion_win_bold       win_draw_bold_text
#define sonion_win_heading    win_draw_heading
#define sonion_win_rect       win_fill_rect

#define sonion_font_ready     font_is_ready
#define sonion_font_draw      font_draw_role
#define sonion_font_measure   font_measure_role

#define sonion_img_load       img_load
#define sonion_img_svg        img_load_svg
#define sonion_img_blit       img_blit
#define sonion_img_free       img_free

#ifdef __cplusplus
}
#endif
#endif