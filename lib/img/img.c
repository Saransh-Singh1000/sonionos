#include "img.h"
#include <stdlib.h>
#include <string.h>
#ifndef SONION_KERNEL
#include <stdio.h>
#include "usyscall.h"
#endif

char g_img_err[96] = "none";
#ifndef SONION_KERNEL
#define IMG_ERR(...) snprintf(g_img_err, sizeof(g_img_err), __VA_ARGS__)
#else
#define IMG_ERR(...) ((void)0)
#endif
static uint16_t rd16le(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t rd32be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

typedef struct { const uint8_t *s; size_t len, pos; uint32_t bb; int bc; } BitStr;
static int bs_bits(BitStr *bs, int n) {
    while (bs->bc < n) {
        if (bs->pos >= bs->len) return -1;
        bs->bb |= (uint32_t)bs->s[bs->pos++] << bs->bc;
        bs->bc += 8;
    }
    int v = (int)(bs->bb & ((1U << n) - 1));
    bs->bb >>= n; bs->bc -= n;
    return v;
}

typedef struct { uint16_t cnt[16], sym[288]; } PngHuff;
static void ph_build(PngHuff *h, const uint8_t *lens, int n) {
    uint16_t offs[16];
    for (int i = 0; i < 16; i++) h->cnt[i] = 0;
    for (int i = 0; i < n; i++) if (lens[i]) h->cnt[lens[i]]++;
    offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->cnt[i];
    for (int i = 0; i < n; i++) if (lens[i]) h->sym[offs[lens[i]]++] = (uint16_t)i;
}
static int ph_dec(BitStr *bs, const PngHuff *h) {
    int code = 0, first = 0, idx = 0;
    for (int l = 1; l <= 15; l++) {
        int bit = bs_bits(bs, 1); if (bit < 0) return -1;
        code |= bit;
        int c = h->cnt[l];
        if (code - c < first) return h->sym[idx + (code - first)];
        idx += c; first = (first + c) << 1; code <<= 1;
    }
    return -1;
}

static int png_inflate(const uint8_t *z, size_t zlen, uint8_t *out, size_t out_cap) {
    static const uint16_t lbase[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t  lext[29]  = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t dbase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t  dext[30]  = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    static const uint8_t  clord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    if (zlen < 6) return 0;
    size_t zhdr = (z[1] & 0x20) ? 6 : 2;
    if (zlen <= zhdr + 4) return 0;
    BitStr bs = { z + zhdr, zlen - zhdr, 0, 0, 0 };
    size_t op = 0; int bfinal = 0;
    while (!bfinal) {
        bfinal = bs_bits(&bs, 1);
        int btype = bs_bits(&bs, 2);
        if (bfinal < 0 || btype < 0 || btype == 3) return 0;
        if (btype == 0) {
            bs.bb = 0; bs.bc = 0;
            if (bs.pos + 4 > bs.len) return 0;
            uint16_t len = rd16le(bs.s + bs.pos); bs.pos += 4;
            if (bs.pos + len > bs.len || op + len > out_cap) return 0;
            memcpy(out + op, bs.s + bs.pos, len); op += len; bs.pos += len;
        } else {
            PngHuff hl, hd;
            if (btype == 1) {
                uint8_t ll[288], dl[32];
                for (int i = 0; i < 144; i++) ll[i] = 8;
                for (int i = 144; i < 256; i++) ll[i] = 9;
                for (int i = 256; i < 280; i++) ll[i] = 7;
                for (int i = 280; i < 288; i++) ll[i] = 8;
                for (int i = 0; i < 32; i++) dl[i] = 5;
                ph_build(&hl, ll, 288); ph_build(&hd, dl, 32);
            } else {
                int hlit = bs_bits(&bs, 5) + 257, hdist = bs_bits(&bs, 5) + 1, hclen = bs_bits(&bs, 4) + 4;
                uint8_t cl[19] = {0}, lens[320] = {0};
                for (int i = 0; i < hclen; i++) cl[clord[i]] = (uint8_t)bs_bits(&bs, 3);
                PngHuff hc; ph_build(&hc, cl, 19);
                int idx = 0, tot = hlit + hdist;
                while (idx < tot) {
                    int s = ph_dec(&bs, &hc); if (s < 0) return 0;
                    if (s < 16) lens[idx++] = (uint8_t)s;
                    else if (s == 16) { int r = bs_bits(&bs, 2) + 3; uint8_t p = idx ? lens[idx - 1] : 0; while (r-- && idx < tot) lens[idx++] = p; }
                    else if (s == 17) { int r = bs_bits(&bs, 3) + 3; while (r-- && idx < tot) lens[idx++] = 0; }
                    else if (s == 18) { int r = bs_bits(&bs, 7) + 11; while (r-- && idx < tot) lens[idx++] = 0; }
                }
                ph_build(&hl, lens, hlit); ph_build(&hd, lens + hlit, hdist);
            }
            while (1) {
                int sym = ph_dec(&bs, &hl); if (sym < 0) return 0;
                if (sym < 256) { if (op >= out_cap) return 0; out[op++] = (uint8_t)sym; }
                else if (sym == 256) break;
                else {
                    int li = sym - 257; if (li >= 29) return 0;
                    int len = lbase[li] + bs_bits(&bs, lext[li]);
                    int di = ph_dec(&bs, &hd); if (di < 0 || di >= 30) return 0;
                    int dist = dbase[di] + bs_bits(&bs, dext[di]);
                    if ((size_t)dist > op || op + (size_t)len > out_cap) return 0;
                    for (int k = 0; k < len; k++) { out[op] = out[op - dist]; op++; }
                }
            }
        }
    }
    return op == out_cap;
}
static uint8_t paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p, pc = p > c ? p - c : c - p;
    return (uint8_t)((pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c));
}

static int decode_png(const uint8_t *b, size_t len, Image *out) {
    static const uint8_t sig[8] = {0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A};
    if (len < 33 || memcmp(b, sig, 8) != 0) { IMG_ERR( "bad_sig len=%u b0=%02X", (unsigned)len, len?b[0]:0); return 0; }
    int w = 0, h = 0, bd = 0, ct = 0;
    uint8_t pal[256 * 3] = {0}, trns[256];
    for (int i = 0; i < 256; i++) trns[i] = 0xFF;
    uint8_t *zbuf = (uint8_t *)malloc(len);
    size_t zlen = 0, pos = 8;
    if (!zbuf) { IMG_ERR( "zbuf_malloc_fail len=%u", (unsigned)len); return 0; }
    while (pos + 12 <= len) {
        uint32_t clen = rd32be(b + pos), ctype = rd32be(b + pos + 4); pos += 8;
        if (pos + clen + 4 > len) { IMG_ERR( "trunc pos=%u clen=%u len=%u", (unsigned)pos, (unsigned)clen, (unsigned)len); free(zbuf); return 0; }
        if (ctype == 0x49484452 && clen >= 13) {
            w = (int)rd32be(b + pos); h = (int)rd32be(b + pos + 4); bd = b[pos + 8]; ct = b[pos + 9];
        } else if (ctype == 0x504C5445) {
            memcpy(pal, b + pos, clen < sizeof(pal) ? clen : sizeof(pal));
        } else if (ctype == 0x74524E53) {
            memcpy(trns, b + pos, clen < 256 ? clen : 256);
        } else if (ctype == 0x49444154) {
            memcpy(zbuf + zlen, b + pos, clen); zlen += clen;
        } else if (ctype == 0x49454E44) break;
        pos += clen + 4;
    }
    int ch = (ct == 0 || ct == 3) ? 1 : (ct == 4 ? 2 : (ct == 2 ? 3 : (ct == 6 ? 4 : 0)));
    if (w <= 0 || h <= 0 || bd != 8 || ch == 0) { free(zbuf); return 0; }
    size_t stride = (size_t)w * ch, raw_sz = (size_t)h * (stride + 1);
    uint8_t *raw = (uint8_t *)malloc(raw_sz);
    if (!raw) { IMG_ERR( "raw_malloc_fail %u", (unsigned)raw_sz); free(zbuf); return 0; } if (!png_inflate(zbuf, zlen, raw, raw_sz)) { IMG_ERR( "inflate_fail zlen=%u raw=%u", (unsigned)zlen, (unsigned)raw_sz); free(zbuf); free(raw); return 0; }
    free(zbuf);
    uint32_t *px = (uint32_t *)malloc((size_t)w * h * 4);
    if (!px) { IMG_ERR( "px_malloc_fail %dx%d", w, h); free(raw); return 0; }
    for (int y = 0; y < h; y++) {
        uint8_t f = raw[(size_t)y * (stride + 1)];
        uint8_t *cur = raw + (size_t)y * (stride + 1) + 1;
        uint8_t *prv = (y > 0) ? (raw + (size_t)(y - 1) * (stride + 1) + 1) : 0;
        for (size_t i = 0; i < stride; i++) {
            int a = (i >= (size_t)ch) ? cur[i - ch] : 0, up = prv ? prv[i] : 0;
            int ul = (prv && i >= (size_t)ch) ? prv[i - ch] : 0;
            if (f == 1) cur[i] = (uint8_t)(cur[i] + a);
            else if (f == 2) cur[i] = (uint8_t)(cur[i] + up);
            else if (f == 3) cur[i] = (uint8_t)(cur[i] + ((a + up) >> 1));
            else if (f == 4) cur[i] = (uint8_t)(cur[i] + paeth(a, up, ul));
        }
        for (int x = 0; x < w; x++) {
            const uint8_t *p = cur + x * ch;
            uint8_t r = 0, g = 0, bl = 0, al = 0xFF;
            if (ct == 0) { r = g = bl = p[0]; }
            else if (ct == 2) { r = p[0]; g = p[1]; bl = p[2]; }
            else if (ct == 3) { uint8_t idx = p[0]; r = pal[idx*3]; g = pal[idx*3+1]; bl = pal[idx*3+2]; al = trns[idx]; }
            else if (ct == 4) { r = g = bl = p[0]; al = p[1]; }
            else if (ct == 6) { r = p[0]; g = p[1]; bl = p[2]; al = p[3]; }
            px[y * w + x] = ((uint32_t)al << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | bl;
        }
    }
    free(raw); out->width = w; out->height = h; out->pixels = px;
    return 1;
}

#ifndef SONION_KERNEL
static int is_svg_buf(const uint8_t *buf, size_t len) {
    size_t i = 0;
    while (i < len && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == '\r' || buf[i] == '\n')) i++;
    if (i + 4 <= len && memcmp(buf + i, "<svg", 4) == 0) return 1;
    if (i + 5 <= len && memcmp(buf + i, "<?xml", 5) == 0) return 1;
    return 0;
}

#endif
int img_decode(const uint8_t *buf, size_t len, Image *out) {
    if (!buf || !out || len < 4) return 0;
    out->width = 0; out->height = 0; out->pixels = 0;
    if (len >= 8 && buf[0] == 0x89 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G')
        return decode_png(buf, len, out);
#ifndef SONION_KERNEL
    if (is_svg_buf(buf, len))
        return img_decode_svg(buf, len, 0, 0, out);
#endif
    return 0;
}

#ifndef SONION_KERNEL
static uint8_t *read_file_all(const char *path, size_t *out_len) {
    SonionStat st = {0};
    if (sys_stat(path, &st) != 0 || st.size == 0) { IMG_ERR( "stat_fail %s", path); return 0; }
    int fd = sys_open(path, "rb");
    if (fd < 0) { IMG_ERR( "open_fail fd=%d", fd); return 0; }
    uint8_t *buf = (uint8_t *)malloc((size_t)st.size + 1);
    if (!buf) { sys_close(fd); IMG_ERR( "buf_malloc_fail %u", st.size); return 0; }
    size_t total = 0;
    while (total < (size_t)st.size) {
        size_t want = (size_t)st.size - total; if (want > 32768) want = 32768;
        long n = sys_read(fd, buf + total, want);
        if (n <= 0) break;
        total += (size_t)n;
    }
    sys_close(fd);
    buf[total] = 0; if (out_len) *out_len = total;
    return buf;
}
int img_load(const char *path, Image *out) {
    size_t rd = 0; uint8_t *buf = read_file_all(path, &rd); if (!buf) return 0;
    int ok = img_decode(buf, rd, out); free(buf); return ok;
}
int img_load_svg(const char *path, int target_w, int target_h, Image *out) {
    size_t rd = 0; uint8_t *buf = read_file_all(path, &rd); if (!buf) return 0;
    int ok = img_decode_svg(buf, rd, target_w, target_h, out); free(buf); return ok;
}
#endif

void img_blit(uint32_t *dst, int dst_w, int dst_h, const Image *src, int dx, int dy, int dw, int dh) {
    if (!dst || !src || !src->pixels || dw <= 0 || dh <= 0) return;
    for (int y = 0; y < dh; y++) {
        int ty = dy + y; if (ty < 0 || ty >= dst_h) continue;
        int sy = (y * src->height) / dh;
        for (int x = 0; x < dw; x++) {
            int tx = dx + x; if (tx < 0 || tx >= dst_w) continue;
            int sx = (x * src->width) / dw;
            uint32_t sp = src->pixels[sy * src->width + sx], a = sp >> 24;
            if (a == 0) continue;
            if (a == 255) { dst[ty * dst_w + tx] = sp & 0x00FFFFFFU; continue; }
            uint32_t dp = dst[ty * dst_w + tx], ia = 255 - a;
            uint32_t r = (((sp >> 16) & 0xFF) * a + ((dp >> 16) & 0xFF) * ia) >> 8;
            uint32_t g = (((sp >> 8)  & 0xFF) * a + ((dp >> 8)  & 0xFF) * ia) >> 8;
            uint32_t b = (( sp        & 0xFF) * a + ( dp        & 0xFF) * ia) >> 8;
            dst[ty * dst_w + tx] = (r << 16) | (g << 8) | b;
        }
    }
}
void img_free(Image *img) { if (img && img->pixels) { free(img->pixels); img->pixels = 0; } }