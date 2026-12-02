#include <string.h>
#include <stdint.h>
#include <img.h>
#include "gfx.h"
#include "drivers/battery.h"
#include "usyscall.h"
#include "drivers/ui_drivers.h"
#include "desktop.h"
#include "wallpaper.h"
#include "icons.h"
#include "window.h"
#include "term.h"

int main(void) {
    UiFramebuffer fb;
    if (!ui_fb_open(&fb)) return 1;

    wallpaper_load("/sys/wallpaper.rgb");
    icons_init();

    BootInfo info;
info.framebuffer = fb.backbuf;
info.width       = fb.width;
info.height      = fb.height;
info.pitch       = fb.width;
desktop_init(&info, fb.backbuf);
Image battery_icon = {0};
int battery_icon_loaded = img_load("/sys/icons/battery.png", &battery_icon);
SonionBatteryInfo battery_info = {0};
int battery_valid = 0;
int64_t battery_last_poll = -1000;
term_init();
while (1) {
int should_exit = 0;
SonionKeyEvent ev;
while (ui_kbd_poll(&ev)) {
term_on_key(&ev, &should_exit);
if (should_exit) {
if (battery_icon_loaded) img_free(&battery_icon);
ui_fb_close(&fb);
sys_clear();
return 0;
}
}
UiMouseState ms;
ui_mouse_poll(&ms);
InputState in;
memset(&in, 0, sizeof(in));
in.mouse_x    = ms.x;
in.mouse_y    = ms.y;
in.mouse_btns = ms.buttons;
in.left_click = (ms.buttons & 1) ? 1 : 0;
in.scroll_z   = ms.scroll_dz;
desktop_update(&in);
wm_update_and_draw(fb.backbuf, (int)fb.width, (int)fb.height, &in);
desktop_draw_apps();
desktop_draw_cursor();
int64_t battery_now = sys_clock();
if (!battery_valid || battery_now - battery_last_poll >= 1000) {
 int64_t got = syscall3(SYS_READ, 107, (uint64_t)(uintptr_t)&battery_info, sizeof(battery_info));
 battery_valid = got == (int64_t)sizeof(battery_info);
 battery_last_poll = battery_now;
}
if (battery_valid && battery_info.present) {
 int ix = (int)fb.width - 66;
 if (battery_icon_loaded) gfx_draw_image(battery_icon.pixels, battery_icon.width, battery_icon.height, ix, 7, 20, 20);
 else { gfx_rect(ix, 9, 19, 15, 0xFFE2E8F0); gfx_fill_rect(ix+19, 13, 3, 7, 0xFFE2E8F0); }
 unsigned int p = battery_info.percent > 100 ? 100 : battery_info.percent;
 char t[5]; int n;
 if (p == 100) { t[0]="1"[0]; t[1]="0"[0]; t[2]="0"[0]; n=3; }
 else if (p >= 10) { t[0]="0123456789"[p/10]; t[1]="0123456789"[p%10]; n=2; }
 else { t[0]="0123456789"[p]; n=1; }
 t[n]="%"[0]; t[n+1]=0;
 wm_draw_screen_text((int)fb.width-8-(n+1)*6, 13, t, battery_info.charging ? 0xFF38BDF8 : 0xFFE2E8F0);
}
ui_fb_present(&fb);
}
}
