#include "drivers/net.h"
#include "drivers/pci.h"
#include <string.h>

static inline void outb(uint16_t p, uint8_t v)  { __asm__ volatile ("outb %0, %1" : : "a"(v), "Nd"(p)); }
static inline void outw(uint16_t p, uint16_t v) { __asm__ volatile ("outw %0, %1" : : "a"(v), "Nd"(p)); }
static inline void outl(uint16_t p, uint32_t v) { __asm__ volatile ("outl %0, %1" : : "a"(v), "Nd"(p)); }
static inline uint8_t  inb(uint16_t p) { uint8_t v;  __asm__ volatile ("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline uint16_t inw(uint16_t p) { uint16_t v; __asm__ volatile ("inw %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline uint32_t inl(uint16_t p) { uint32_t v; __asm__ volatile ("inl %1, %0" : "=a"(v) : "Nd"(p)); return v; }

static uint16_t io_base = 0;
static int      nic_ok = 0, tx_cur = 0, arp_valid = 0;
static uint16_t rx_off = 0, ping_seq = 1;
static uint8_t  my_mac[6], arp_mac[6];
static uint32_t my_ip = 0x0A00020FU, gw_ip = 0x0A000202U, net_mask = 0xFFFFFF00U, arp_ip = 0;
static uint32_t rx_cnt = 0, tx_cnt = 0;
static volatile int dns_got = 0;
static volatile uint16_t dns_txid = 0x534F, dns_got_id = 0;
static volatile uint32_t dns_got_ip = 0;
static uint32_t dns_server_ip = 0x0A000203U; /* QEMU SLIRP DNS 10.0.2.3 */
static int      tcp_state = 0, tcp_fin = 0; /* 0=CLOSED, 1=SYN_SENT, 2=ESTAB */
static uint16_t tcp_sport = 49152, tcp_dport = 0;
static uint32_t tcp_rip = 0, tcp_seq = 0x12340000U, tcp_ack = 0;
static uint8_t  tcp_rx_buf[8192];
static uint16_t tcp_rx_head = 0, tcp_rx_tail = 0;
static uint16_t bswap16(uint16_t v);
static uint32_t bswap32(uint32_t v);
static uint16_t inet_csum(const void *data, int len);
static void rtl_send_raw(const void *pkt, uint16_t len);

static uint16_t tcp_csum(uint32_t sip, uint32_t dip, const uint8_t *seg, uint16_t slen) {
    uint32_t sum = ((sip>>16)&0xFFFFU) + (sip&0xFFFFU) + ((dip>>16)&0xFFFFU) + (dip&0xFFFFU) + 6U + slen;
    const uint16_t *p = (const uint16_t *)seg; int n = slen;
    while (n > 1) { sum += bswap16(*p++); n -= 2; }
    if (n == 1) sum += (uint16_t)(*(const uint8_t *)p) << 8;
    while (sum >> 16) sum = (sum & 0xFFFFU) + (sum >> 16);
    return bswap16((uint16_t)~sum);
}
static void tcp_send_seg(uint8_t flags, const void *data, uint16_t dlen) {
    if (!nic_ok || dlen > 1400) return;
    uint8_t f[1514] = {0}; memcpy(f, arp_mac, 6); memcpy(f + 6, my_mac, 6); f[12] = 0x08; f[13] = 0x00;
    uint16_t tlen = (uint16_t)(20 + dlen), iplen = (uint16_t)(20 + tlen);
    f[14] = 0x45; f[16] = (uint8_t)(iplen>>8); f[17] = (uint8_t)(iplen&0xFF); f[22] = 64; f[23] = 6;
    uint32_t sip = bswap32(my_ip), dip = bswap32(tcp_rip); memcpy(f + 26, &sip, 4); memcpy(f + 30, &dip, 4);
    uint16_t ipcs = inet_csum(f + 14, 20); f[24] = (uint8_t)(ipcs&0xFF); f[25] = (uint8_t)(ipcs>>8);
    uint8_t *t = f + 34; uint32_t sq = bswap32(tcp_seq), ak = bswap32(tcp_ack);
    t[0]=(uint8_t)(tcp_sport>>8); t[1]=(uint8_t)(tcp_sport&0xFF); t[2]=(uint8_t)(tcp_dport>>8); t[3]=(uint8_t)(tcp_dport&0xFF);
    memcpy(t + 4, &sq, 4); memcpy(t + 8, &ak, 4); t[12] = 0x50; t[13] = flags; t[14] = 0x20; t[15] = 0x00;
    if (dlen > 0 && data) memcpy(t + 20, data, dlen);
    uint16_t tcs = tcp_csum(my_ip, tcp_rip, t, tlen); memcpy(t + 16, &tcs, 2);
    rtl_send_raw(f, (uint16_t)(14 + iplen));
}
static volatile int ping_got = 0;
static volatile uint16_t ping_got_seq = 0;

static uint8_t rx_ring[8192 + 16 + 1536] __attribute__((aligned(256)));
static uint8_t tx_bufs[4][1536]      __attribute__((aligned(256)));

static uint16_t bswap16(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }
static uint32_t bswap32(uint32_t v) { return ((v>>24)&0xFF)|(((v>>16)&0xFF)<<8)|(((v>>8)&0xFF)<<16)|((v&0xFF)<<24); }

static uint16_t inet_csum(const void *data, int len) {
    const uint16_t *p = (const uint16_t *)data; uint32_t sum = 0;
    while (len > 1) { sum += *p++; len -= 2; }
    if (len == 1) sum += *(const uint8_t *)p;
    while (sum >> 16) sum = (sum & 0xFFFFU) + (sum >> 16);
    return (uint16_t)~sum;
}

static void rtl_send_raw(const void *pkt, uint16_t len) {
    if (!nic_ok || !pkt || len == 0 || len > 1514) return;
    uint16_t plen = len < 60 ? 60 : len;
    memset(tx_bufs[tx_cur], 0, plen);
    memcpy(tx_bufs[tx_cur], pkt, len);
    outl((uint16_t)(io_base + 0x20 + tx_cur * 4), (uint32_t)(uintptr_t)tx_bufs[tx_cur]);
    outl((uint16_t)(io_base + 0x10 + tx_cur * 4), (uint32_t)plen);
    tx_cur = (tx_cur + 1) & 3; tx_cnt++;
}

static void send_arp_req(uint32_t target_ip) {
    uint8_t f[42] = {0}; memset(f, 0xFF, 6); memcpy(f + 6, my_mac, 6);
    f[12] = 0x08; f[13] = 0x06; f[15] = 1; f[16] = 0x08; f[18] = 6; f[19] = 4; f[21] = 1;
    memcpy(f + 22, my_mac, 6);
    uint32_t sip = bswap32(my_ip), tip = bswap32(target_ip);
    memcpy(f + 28, &sip, 4); memcpy(f + 38, &tip, 4);
    rtl_send_raw(f, 42);
}

static void handle_frame(const uint8_t *f, uint16_t len) {
    if (len < 14) return;
    rx_cnt++;
    uint16_t et = (uint16_t)((f[12] << 8) | f[13]);
    if (et == 0x0806 && len >= 42) {
        uint16_t op = (uint16_t)((f[20] << 8) | f[21]);
        uint32_t sip, tip; memcpy(&sip, f + 28, 4); memcpy(&tip, f + 38, 4);
        sip = bswap32(sip); tip = bswap32(tip);
        if (op == 2) { arp_ip = sip; memcpy(arp_mac, f + 22, 6); arp_valid = 1; }
        else if (op == 1 && tip == my_ip) {
            uint8_t r[42]; memcpy(r, f + 6, 6); memcpy(r + 6, my_mac, 6);
            r[12]=0x08; r[13]=0x06; r[14]=0; r[15]=1; r[16]=0x08; r[17]=0; r[18]=6; r[19]=4; r[20]=0; r[21]=2;
            memcpy(r + 22, my_mac, 6); uint32_t ns = bswap32(my_ip), nt = bswap32(sip);
            memcpy(r + 28, &ns, 4); memcpy(r + 32, f + 22, 6); memcpy(r + 38, &nt, 4);
            rtl_send_raw(r, 42);
        }
    } else if (et == 0x0800 && len >= 42 && f[23] == 17) {
        uint8_t ihl = (uint8_t)((f[14] & 0x0F) * 4);
        if (len < (uint16_t)(14 + ihl + 8)) return;
        const uint8_t *udp = f + 14 + ihl;
        uint16_t dport = (uint16_t)((udp[2] << 8) | udp[3]);
        uint16_t ulen  = (uint16_t)((udp[4] << 8) | udp[5]);
        if (dport == 53053 && ulen >= 20 && (uint16_t)(14 + ihl + ulen) <= len) {
            const uint8_t *dns = udp + 8; uint16_t dlen = (uint16_t)(ulen - 8);
            uint16_t id = (uint16_t)((dns[0] << 8) | dns[1]);
            uint16_t qd = (uint16_t)((dns[4] << 8) | dns[5]);
            uint16_t an = (uint16_t)((dns[6] << 8) | dns[7]);
            uint16_t p = 12;
            for (uint16_t q = 0; q < qd && p < dlen; q++) {
                while (p < dlen && dns[p]) { if ((dns[p] & 0xC0) == 0xC0) { p += 2; goto q_next; } p += (uint16_t)(dns[p] + 1); }
                if (p < dlen) p++;
            q_next: p += 4;
            }
            for (uint16_t a = 0; a < an && p + 12 <= dlen; a++) {
                if ((dns[p] & 0xC0) == 0xC0) p += 2;
                else { while (p < dlen && dns[p]) p += (uint16_t)(dns[p] + 1); if (p < dlen) p++; }
                if (p + 10 > dlen) break;
                uint16_t rtype = (uint16_t)((dns[p] << 8) | dns[p+1]), rdlen = (uint16_t)((dns[p+8] << 8) | dns[p+9]);
                p += 10;
                if (rtype == 1 && rdlen == 4 && p + 4 <= dlen) {
                    dns_got_id = id;
                    dns_got_ip = ((uint32_t)dns[p]<<24)|((uint32_t)dns[p+1]<<16)|((uint32_t)dns[p+2]<<8)|dns[p+3];
                    dns_got = 1; break;
                }
                p += rdlen;
            }
        }
    } else if (et == 0x0800 && len >= 54 && f[23] == 6) {
        uint8_t ihl = (uint8_t)((f[14] & 0x0F) * 4);
        uint16_t tot = (uint16_t)((f[16] << 8) | f[17]);
        if (tot > len - 14 || tot < ihl + 20) return;
        const uint8_t *t = f + 14 + ihl;
        uint16_t sp = (uint16_t)((t[0]<<8)|t[1]), dp = (uint16_t)((t[2]<<8)|t[3]);
        if (dp != tcp_sport || sp != tcp_dport) return;
        uint32_t rseq, rack; memcpy(&rseq, t + 4, 4); memcpy(&rack, t + 8, 4); rseq = bswap32(rseq); rack = bswap32(rack);
        uint8_t thl = (uint8_t)((t[12] >> 4) * 4), flg = t[13];
        uint16_t plen = (tot > (uint16_t)(ihl + thl)) ? (uint16_t)(tot - ihl - thl) : 0;
        if (tcp_state == 1 && (flg & 0x12) == 0x12) {
            tcp_ack = rseq + 1; tcp_seq = rack; tcp_state = 2; tcp_send_seg(0x10, 0, 0);
        } else if (tcp_state == 2) {
            if (plen > 0 && rseq == tcp_ack) {
                const uint8_t *pl = t + thl;
                for (uint16_t i = 0; i < plen; i++) {
                    uint16_t nxt = (uint16_t)((tcp_rx_head + 1) & 8191U);
                    if (nxt != tcp_rx_tail) { tcp_rx_buf[tcp_rx_head] = pl[i]; tcp_rx_head = nxt; }
                }
                tcp_ack += plen;
            }
            if (flg & 0x01) { tcp_ack++; tcp_fin = 1; }
            if (plen > 0 || (flg & 0x01)) tcp_send_seg(0x10, 0, 0);
        }
    } else if (et == 0x0800 && len >= 34 && f[23] == 1) {
        uint8_t ihl = (uint8_t)((f[14] & 0x0F) * 4);
        if (len < (uint16_t)(14 + ihl + 8)) return;
        const uint8_t *ic = f + 14 + ihl;
        if (ic[0] == 0) { ping_got = 1; ping_got_seq = (uint16_t)((ic[6] << 8) | ic[7]); }
        else if (ic[0] == 8 && len <= 1514) {
            uint8_t r[1514]; memcpy(r, f, len);
            memcpy(r, f + 6, 6); memcpy(r + 6, my_mac, 6);
            memcpy(r + 26, f + 30, 4); memcpy(r + 30, f + 26, 4);
            r[14 + ihl] = 0; r[14 + ihl + 2] = 0; r[14 + ihl + 3] = 0;
            uint16_t cs = inet_csum(r + 14 + ihl, len - (14 + ihl));
            r[14 + ihl + 2] = (uint8_t)(cs & 0xFF); r[14 + ihl + 3] = (uint8_t)(cs >> 8);
            rtl_send_raw(r, len);
        }
    }
}

void net_poll(void) {
    if (!nic_ok) return;
    outw((uint16_t)(io_base + 0x3E), 0xFFFF);
    while (!(inb((uint16_t)(io_base + 0x37)) & 0x01)) {
        uint32_t hdr = *(uint32_t *)(rx_ring + rx_off);
        uint16_t st = (uint16_t)(hdr & 0xFFFFU), plen = (uint16_t)(hdr >> 16);
        if (!(st & 1) || plen < 14 || plen > 1536) { rx_off = 0; outw((uint16_t)(io_base + 0x38), 0xFFF0); break; }
        handle_frame(rx_ring + rx_off + 4, (uint16_t)(plen - 4));
        rx_off = (uint16_t)((rx_off + plen + 4 + 3) & ~3U);
        if (rx_off >= 8192) rx_off -= 8192;
        outw((uint16_t)(io_base + 0x38), (uint16_t)(rx_off - 16));
    }
}

void net_init(void) {
    PciDevice dev;
    if (!pci_find_class(0x02, 0x00, -1, &dev)) return;
    if (dev.vendor_id != 0x10EC || dev.device_id != 0x8139) return;
    io_base = (uint16_t)(dev.bar0 & ~0x3ULL);
    if (!io_base) return;
    uint16_t cmd = pci_read16(dev.bus, dev.slot, dev.func, 0x04);
    pci_write16(dev.bus, dev.slot, dev.func, 0x04, (uint16_t)(cmd | 0x05));
    outb((uint16_t)(io_base + 0x52), 0x00);
    outb((uint16_t)(io_base + 0x37), 0x10);
    for (int i = 0; i < 100000; i++) if (!(inb((uint16_t)(io_base + 0x37)) & 0x10)) break;
    for (int i = 0; i < 6; i++) my_mac[i] = inb((uint16_t)(io_base + i));
    memset(rx_ring, 0, sizeof(rx_ring));
    outl((uint16_t)(io_base + 0x30), (uint32_t)(uintptr_t)rx_ring);
    outw((uint16_t)(io_base + 0x3C), 0x0005);
    outl((uint16_t)(io_base + 0x44), 0x0000008FU);
    outb((uint16_t)(io_base + 0x37), 0x0C);
    nic_ok = 1;
    send_arp_req(gw_ip);
}

int net_link_up(void) {
    if (!nic_ok) return 0;
    return (inw((uint16_t)(io_base + 0x64)) & 0x0004U) ? 1 : 0;
}

void net_get_status(SonionNetStatus *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->present = nic_ok; out->link_up = net_link_up();
    memcpy(out->mac, my_mac, 6); out->ip = my_ip; out->gw = gw_ip; out->mask = net_mask;
    out->rx_pkts = rx_cnt; out->tx_pkts = tx_cnt;
}

int net_ping(uint32_t dst_ip, uint32_t timeout_ms) {
    if (!nic_ok || !net_link_up()) return -1;
    uint32_t hop = ((dst_ip & net_mask) == (my_ip & net_mask)) ? dst_ip : gw_ip;
    if (!arp_valid || arp_ip != hop) {
        arp_valid = 0; send_arp_req(hop);
        for (uint32_t t = 0; t < 250000 && !arp_valid; t++) net_poll();
        if (!arp_valid) return -2;
    }
    uint8_t f[74] = {0}; uint16_t seq = ping_seq++;
    memcpy(f, arp_mac, 6); memcpy(f + 6, my_mac, 6); f[12] = 0x08; f[13] = 0x00;
    f[14] = 0x45; f[17] = 60; f[22] = 64; f[23] = 1;
    uint32_t sip = bswap32(my_ip), dip = bswap32(dst_ip);
    memcpy(f + 26, &sip, 4); memcpy(f + 30, &dip, 4);
    uint16_t ipcs = inet_csum(f + 14, 20); f[24] = (uint8_t)(ipcs & 0xFF); f[25] = (uint8_t)(ipcs >> 8);
    f[34] = 8; f[38] = 0x53; f[39] = 0x4F; f[40] = (uint8_t)(seq >> 8); f[41] = (uint8_t)(seq & 0xFF);
    memcpy(f + 42, "sonionOS-ICMP-echo-payload-32b!!", 32);
    uint16_t iccs = inet_csum(f + 34, 40); f[36] = (uint8_t)(iccs & 0xFF); f[37] = (uint8_t)(iccs >> 8);
    ping_got = 0; rtl_send_raw(f, 74);
    uint32_t loops = (timeout_ms ? timeout_ms : 1000) * 600U;
    for (uint32_t i = 0; i < loops; i++) {
        net_poll();
        if (ping_got && ping_got_seq == seq) return (int)(i / 600U) + 1;
    }
    return -3;
}
int net_dns_resolve(const char *host, uint32_t *out_ip) {
    if (!nic_ok || !net_link_up() || !host || !*host || !out_ip) return -1;
    uint32_t hop = ((dns_server_ip & net_mask) == (my_ip & net_mask)) ? dns_server_ip : gw_ip;
    if (!arp_valid || arp_ip != hop) {
        arp_valid = 0; send_arp_req(hop);
        for (uint32_t t = 0; t < 250000 && !arp_valid; t++) net_poll();
        if (!arp_valid) return -2;
    }
    uint8_t f[320] = {0}; uint16_t id = ++dns_txid;
    memcpy(f, arp_mac, 6); memcpy(f + 6, my_mac, 6); f[12] = 0x08; f[13] = 0x00;
    uint8_t *dns = f + 42; uint16_t dp = 12;
    dns[0] = (uint8_t)(id >> 8); dns[1] = (uint8_t)(id & 0xFF); dns[2] = 0x01; dns[5] = 1;
    const char *s = host;
    while (*s && dp + 68 < 260) {
        const char *dot = s; while (*dot && *dot != '.') dot++;
        uint8_t l = (uint8_t)(dot - s); if (!l) break;
        dns[dp++] = l; memcpy(dns + dp, s, l); dp += l;
        s = (*dot == '.') ? dot + 1 : dot;
    }
    dns[dp++] = 0; dns[dp++] = 0; dns[dp++] = 1; dns[dp++] = 0; dns[dp++] = 1;
    uint16_t ulen = (uint16_t)(8 + dp), iplen = (uint16_t)(20 + ulen);
    f[14] = 0x45; f[16] = (uint8_t)(iplen >> 8); f[17] = (uint8_t)(iplen & 0xFF); f[22] = 64; f[23] = 17;
    uint32_t sip = bswap32(my_ip), dip = bswap32(dns_server_ip);
    memcpy(f + 26, &sip, 4); memcpy(f + 30, &dip, 4);
    uint16_t ipcs = inet_csum(f + 14, 20); f[24] = (uint8_t)(ipcs & 0xFF); f[25] = (uint8_t)(ipcs >> 8);
    uint8_t *udp = f + 34;
    udp[0] = (uint8_t)(53053 >> 8); udp[1] = (uint8_t)(53053 & 0xFF); udp[2] = 0; udp[3] = 53;
    udp[4] = (uint8_t)(ulen >> 8); udp[5] = (uint8_t)(ulen & 0xFF);
    dns_got = 0; rtl_send_raw(f, (uint16_t)(14 + iplen));
    for (uint32_t i = 0; i < 900000; i++) {
        net_poll();
        if (dns_got && dns_got_id == id) { *out_ip = dns_got_ip; return 0; }
    }
    return -3;
}
int net_tcp_connect(uint32_t dst_ip, uint16_t dst_port) {
    if (!nic_ok || !net_link_up() || !dst_ip || !dst_port) return -1;
    uint32_t hop = ((dst_ip & net_mask) == (my_ip & net_mask)) ? dst_ip : gw_ip;
    if (!arp_valid || arp_ip != hop) {
        arp_valid = 0; send_arp_req(hop);
        for (uint32_t t = 0; t < 250000 && !arp_valid; t++) net_poll();
        if (!arp_valid) return -2;
    }
    tcp_rip = dst_ip; tcp_dport = dst_port; tcp_sport++; if (tcp_sport < 49152) tcp_sport = 49152;
    tcp_rx_head = tcp_rx_tail = 0; tcp_fin = 0; tcp_state = 1; tcp_seq += 0x10000U;
    tcp_send_seg(0x02, 0, 0); tcp_seq++;
    for (uint32_t i = 0; i < 900000; i++) { net_poll(); if (tcp_state == 2) return 0; }
    tcp_state = 0; return -3;
}
int net_tcp_send(const void *data, uint16_t len) {
    if (tcp_state != 2 || !data || len == 0) return -1;
    uint16_t sent = 0; const uint8_t *p = (const uint8_t *)data;
    while (sent < len) {
        uint16_t chunk = (uint16_t)((len - sent > 1200) ? 1200 : (len - sent));
        tcp_send_seg(0x18, p + sent, chunk); tcp_seq += chunk; sent += chunk; net_poll();
    }
    return (int)sent;
}
int net_tcp_recv(void *buf, uint16_t max_len, uint32_t timeout_ms) {
    if (!buf || max_len == 0) return -1;
    uint8_t *out = (uint8_t *)buf; uint16_t got = 0;
    uint32_t loops = (timeout_ms ? timeout_ms : 500) * 600U;
    for (uint32_t i = 0; i < loops && got < max_len; i++) {
        net_poll();
        while (tcp_rx_tail != tcp_rx_head && got < max_len) {
            out[got++] = tcp_rx_buf[tcp_rx_tail];
            tcp_rx_tail = (uint16_t)((tcp_rx_tail + 1) & 8191U);
        }
        if (got > 0 && tcp_rx_tail == tcp_rx_head) break;
        if (tcp_fin && tcp_rx_tail == tcp_rx_head) break;
    }
    return (int)got;
}
void net_tcp_close(void) {
    if (tcp_state == 2) { tcp_send_seg(0x11, 0, 0); tcp_seq++; for (int i = 0; i < 5000; i++) net_poll(); }
    tcp_state = 0; tcp_fin = 0;
}