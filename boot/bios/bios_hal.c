#include "kbd_events.h"
#include <stdint.h>
#include "bootinfo.h"

typedef struct __attribute__((packed)) {
    uint16_t attributes;
    uint8_t  window_a, window_b;
    uint16_t granularity, window_size, segment_a, segment_b;
    uint32_t win_func_ptr;
    uint16_t pitch;
    uint16_t width;
    uint16_t height;
    uint8_t  w_char, y_char, planes, bpp, banks, memory_model, bank_size, image_pages, reserved0;
    uint8_t  red_mask, red_pos, green_mask, green_pos, blue_mask, blue_pos, rsvd_mask, rsvd_pos, direct_color;
    uint32_t framebuffer;
} VesaModeInfo;

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint64_t rdtsc(void) {
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static const char scancode_ascii[128] = {
    0,  27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p',0x5B,0x5D,'\r',
    0,  'a','s','d','f','g','h','j','k','l',';','\'',0x60, 0,
    '\\','z','x','c','v','b','n','m',',','.','/', 0, '*', 0, ' '
};

static uint64_t tsc_ticks_per_ms = 2000000;

static void calibrate_tsc(void) {
    uint8_t gate = inb(0x61) & 0xFC;
    outb(0x61, gate);
    outb(0x43, 0xB0);
    outb(0x42, 0x9C);
    outb(0x42, 0x2E);
    outb(0x61, gate | 1);

    uint64_t t0 = rdtsc();
    uint32_t guard = 0;
    while (!(inb(0x61) & 0x20) && ++guard < 10000000);
    uint64_t t1 = rdtsc();

    if (guard < 10000000 && t1 > t0) tsc_ticks_per_ms = (t1 - t0) / 10;
}

static int32_t ps2_mx = 400, ps2_my = 300;
static int32_t ps2_screen_w = 800, ps2_screen_h = 600;
static uint8_t ps2_e0 = 0;
static uint8_t ps2_mbtn = 0, ps2_mcycle = 0, ps2_pkt_len = 3;
static int8_t  ps2_mz = 0;
static uint8_t ps2_mpkt[4];

static void ps2_wait_write(void) {
    for (int i = 0; i < 100000; i++) if (!(inb(0x64) & 2)) return;
}
static void ps2_wait_read(void) {
    for (int i = 0; i < 100000; i++) if (inb(0x64) & 1) return;
}
static void ps2_mouse_init(void) {
    ps2_wait_write(); outb(0x64, 0xA8);
    ps2_wait_write(); outb(0x64, 0x20);
    ps2_wait_read();  uint8_t st = (inb(0x60) | 2) & ~0x20;
    ps2_wait_write(); outb(0x64, 0x60);
    ps2_wait_write(); outb(0x60, st);
    ps2_wait_write(); outb(0x64, 0xD4);
    ps2_wait_write(); outb(0x60, 0xF6);
    ps2_wait_read();  (void)inb(0x60);
    /* IntelliMouse scroll-wheel magic rate sequence: 200, 100, 80 */
    uint8_t rates[3] = { 200, 100, 80 };
    for (int r = 0; r < 3; r++) {
        ps2_wait_write(); outb(0x64, 0xD4); ps2_wait_write(); outb(0x60, 0xF3); ps2_wait_read(); (void)inb(0x60);
        ps2_wait_write(); outb(0x64, 0xD4); ps2_wait_write(); outb(0x60, rates[r]); ps2_wait_read(); (void)inb(0x60);
    }
    ps2_wait_write(); outb(0x64, 0xD4); ps2_wait_write(); outb(0x60, 0xF2); ps2_wait_read(); (void)inb(0x60);
    ps2_wait_read();
    ps2_pkt_len = (inb(0x60) == 3) ? 4 : 3;
    ps2_wait_write(); outb(0x64, 0xD4);
    ps2_wait_write(); outb(0x60, 0xF4);
    ps2_wait_read();  (void)inb(0x60);
}
void bios_poll_input(InputState *state) {
    state->key_char = 0;
    state->scan_code = 0;
    state->scroll_z = 0;
    ps2_mz = 0;
    while (inb(0x64) & 1) {
        uint8_t status = inb(0x64);
        uint8_t data   = inb(0x60);
        if (status & 0x20) {
            if (ps2_mcycle == 0 && !(data & 0x08)) continue;
            ps2_mpkt[ps2_mcycle++] = data;
            if (ps2_mcycle == ps2_pkt_len) {
                ps2_mcycle = 0;
                ps2_mbtn = ps2_mpkt[0] & 0x07;
                int32_t dx = (int32_t)ps2_mpkt[1] - ((ps2_mpkt[0] & 0x10) ? 256 : 0);
                int32_t dy = (int32_t)ps2_mpkt[2] - ((ps2_mpkt[0] & 0x20) ? 256 : 0);
                ps2_mx += dx; ps2_my -= dy;
                if (ps2_mx < 0) ps2_mx = 0; if (ps2_mx >= ps2_screen_w) ps2_mx = ps2_screen_w - 1;
                if (ps2_my < 0) ps2_my = 0; if (ps2_my >= ps2_screen_h) ps2_my = ps2_screen_h - 1;
                if (ps2_pkt_len == 4) { int8_t dz = (int8_t)(ps2_mpkt[3] & 0x0F); if (dz & 0x08) dz |= (int8_t)0xF0; ps2_mz += dz; }
            }
        } else if (!(data & 0x80)) {
            if (data == 0x01) state->scan_code = 0x17;
            else if (data < 128) state->key_char = scancode_ascii[data];
        }
    }
    state->mouse_x = ps2_mx;
    state->mouse_y = ps2_my;
    state->left_click = (ps2_mbtn & 1) ? 1 : 0;
    state->mouse_btns = ps2_mbtn & 0x07;
    state->scroll_z = ps2_mz;
}

void bios_sleep_ms(uint32_t ms) {
    uint64_t target = rdtsc() + (uint64_t)ms * tsc_ticks_per_ms;
    while (rdtsc() < target) {
        __asm__ volatile ("pause");
    }
}

void bios_reboot(void) {
    while (inb(0x64) & 0x02);
    outb(0x64, 0xFE);
    while (1) __asm__("hlt");
}

void bios_shutdown(void) {
    __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604));
    while (1) __asm__("hlt");
}

static uint64_t bios_scan_rsdp(uintptr_t start, uintptr_t end) {
    if (end <= start || end - start < 8) return 0;

    uintptr_t p = (start + 15u) & ~(uintptr_t)15u;
    for (; p <= end - 8; p += 16) {
        const volatile uint8_t *b = (const volatile uint8_t *)p;
        static const char sig[8] = "RSD PTR ";
        unsigned i;
        for (i = 0; i < 8; i++)
            if (b[i] != (uint8_t)sig[i]) break;
        if (i == 8) return (uint64_t)p;
    }
    return 0;
}

static uint64_t bios_find_rsdp(void) {
    uint16_t ebda_segment =
        *(volatile uint16_t *)(uintptr_t)0x40E;
    uintptr_t ebda = (uintptr_t)ebda_segment << 4;

    if (ebda >= 0x80000 && ebda < 0xA0000) {
        uint64_t found = bios_scan_rsdp(ebda, ebda + 1024);
        if (found) return found;
    }

    return bios_scan_rsdp(0xE0000, 0x100000);
}

static inline void outw(uint16_t port, uint16_t val) {
    __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint32_t pci_cfg_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off) {
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) | ((uint32_t)func << 8) | (off & 0xFC);
    __asm__ volatile ("outl %0, %1" : : "a"(addr), "Nd"((uint16_t)0xCF8));
    uint32_t val;
    __asm__ volatile ("inl %1, %0" : "=a"(val) : "Nd"((uint16_t)0xCFC));
    return val;
}
static uint32_t find_vga_lfb(void) {
    for (uint8_t slot = 0; slot < 32; slot++) {
        uint32_t id = pci_cfg_read32(0, slot, 0, 0x00);
        if (id == 0xFFFFFFFFU) continue;
        uint32_t cls = pci_cfg_read32(0, slot, 0, 0x08) >> 16;
        if (cls == 0x0300) {
            uint32_t bar0 = pci_cfg_read32(0, slot, 0, 0x10) & ~0x0FU;
            if (bar0) return bar0;
        }
    }
    return 0xFD000000U;
}
static void vbe_dispi_set_1024x768x32(void) {
    outw(0x01CE, 4); outw(0x01CF, 0x0000); /* VBE_DISPI_INDEX_ENABLE = disabled */
    outw(0x01CE, 1); outw(0x01CF, 1024);   /* XRES = 1024 */
    outw(0x01CE, 2); outw(0x01CF, 768);    /* YRES = 768 */
    outw(0x01CE, 3); outw(0x01CF, 32);     /* BPP = 32 */
    outw(0x01CE, 4); outw(0x01CF, 0x0041); /* ENABLED | LFB_ENABLED */
}

__attribute__((section(".text.entry")))
void bios_entry(VesaModeInfo *vesa) {
    calibrate_tsc();

    uint32_t fb_addr = (vesa && vesa->bpp == 32 && vesa->framebuffer >= 0x1000000U) ? vesa->framebuffer : 0;
    uint32_t w = fb_addr ? vesa->width  : 1024;
    uint32_t h = fb_addr ? vesa->height : 768;
    uint32_t p = fb_addr ? (vesa->pitch / 4) : 1024;
    if (!fb_addr) {
        vbe_dispi_set_1024x768x32();
        fb_addr = find_vga_lfb();
    }

    ps2_screen_w = (int32_t)w;
    ps2_screen_h = (int32_t)h;
    ps2_mx = ps2_screen_w / 2;
    ps2_my = ps2_screen_h / 2;

    ps2_mouse_init();

    BootInfo info;
    info.framebuffer = (uint32_t *)(uintptr_t)fb_addr;
    info.width       = w;
    info.height      = h;
    info.pitch       = p;
    info.acpi_rsdp   = bios_find_rsdp();
    info.tz_offset_sec = 0; info.tz_valid = 0;
    info.poll_input  = bios_poll_input;
    info.sleep_ms    = bios_sleep_ms;
    info.reboot      = bios_reboot;
    info.shutdown    = bios_shutdown;

    kernel_main(&info);
    while (1) __asm__("hlt");
}



uint32_t g_mouse_dbg = 0;







