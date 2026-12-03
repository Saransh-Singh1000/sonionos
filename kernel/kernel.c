#include "arch/vmm.h"
#include "drivers/battery.h"
#include "drivers/audio.h"
#include "drivers/net.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "bootinfo.h"
#include "drivers/acpi.h"
#include "pat.h"
#include "arch/gdt.h"
#include "arch/paging.h"
#include "arch/syscall.h"
#include "panic.h"
#include "console.h"

#include "splash.h"
#include "kbd_events.h"
#include "sched.h"
#include "blockdev.h"
#include "fs/fat32.h"

static BootInfo *g_info = 0;
static uint32_t * const backbuf = (uint32_t *)0x00400000ULL;

static void swap_buffers(void) {
    if (!g_info || !g_info->framebuffer) return;
    uint32_t h = g_info->height, w = g_info->width, pitch = g_info->pitch;
    for (uint32_t y = 0; y < h; y++) {
        memcpy(&g_info->framebuffer[y * pitch], &backbuf[y * pitch], w * sizeof(uint32_t));
    }
}

uint64_t kernel_dev_fb_write(uint64_t offset, const void *buf, uint64_t len) {
    if (!g_info || !buf || len == 0) return 0;
    uint64_t max_bytes = (uint64_t)g_info->width * g_info->height * 4ULL;
    if (offset >= max_bytes) return 0;
    if (offset + len > max_bytes) len = max_bytes - offset;
    memcpy(((uint8_t *)backbuf) + offset, buf, (size_t)len);
    swap_buffers();
    return len;
}
extern void rtc_set_timezone(int offset_sec, const char *name);
void kernel_main(BootInfo *info) {
        /* SMBIOS_TZ: scan 0xF0000..0xFFFFF for "TZ=<sec>:<NAME>" passed by host */
    for (uintptr_t p = 0xF0000; p < 0xFFFF0; p++) {
        const char *s = (const char *)p;
        if (s[0] == 'T' && s[1] == 'Z' && s[2] == '=' && (s[3] == '+' || s[3] == '-' || (s[3] >= '0' && s[3] <= '9'))) {
            int sign = 1, off = 0, i = 3;
            if (s[i] == '-') { sign = -1; i++; } else if (s[i] == '+') i++;
            while (s[i] >= '0' && s[i] <= '9') off = off * 10 + (s[i++] - '0');
            if (s[i] == ':') {
                char zn[12] = {0}; int j = 0; i++;
                while (s[i] > 32 && s[i] < 127 && j < 11) zn[j++] = s[i++];
                rtc_set_timezone(sign * off, zn);
                break;
            }
        }
    }
    if (info && info->tz_valid) { int off = info->tz_offset_sec; const char *zn = (off == 19800) ? "IST" : (off == 0 ? "UTC" : (off == -18000 ? "EST" : (off == -28800 ? "PST" : (off == 32400 ? "JST" : "LOC")))); rtc_set_timezone(off, zn); }
    g_info = info;
    gdt_init();
    panic_init(info);
    /* Read ACPI tables before replacing the boot page tables. */
    if (info && info->acpi_rsdp) {
        (void)acpi_init(info->acpi_rsdp);
    }
    battery_init();
    vmm_init();
    paging_init(info);
    syscall_init(info);
    enable_write_combining((uintptr_t)info->framebuffer, (uint64_t)info->pitch * info->height * 4);

    audio_init();
    net_init();
    boot_splash_show(info, backbuf);
    
    sched_init();
    console_init(info, backbuf, 2);
    console_set_flush(swap_buffers);
    block_init(info);
    int fs_ok = fat32_init();
    if (fs_ok) {
    }
    console_set_color(0x0000FF00, 0x00090D16);
    console_puts(fs_ok ? "[FS] Mount successful" : "[FS] Mount FAILED");
    console_flush_now();

    console_set_color(0x0038BDF8, 0x00090D16);
    console_puts("[KERNEL] Ring 0 Ready -> Launching /system/init.bin in Ring 3...");
    console_flush_now();

    int rc = ring3_exec("/system/init.bin");
    console_set_color(0x00EF4444, 0x00090D16);
    console_puts("[KERNEL] init.bin exited or missing! Halting.");
    console_flush_now();
    (void)rc;
    while (1) info->sleep_ms(100);
}













