#include "img.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_POLY_PTS 2048
typedef struct { float x, y; } Pt2;
typedef struct {
    uint32_t *px; int w, h;
    float vx, vy, vw, vh, sx, sy;
    float ma, mb, mc, md, me, mf;
    uint32_t stroke_col, fill_col;
    int has_stroke, has_fill;
    float stroke_w;
} SvgCtx;

static float svg_atof(const char *s, const char **endp) {
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n' || *s == ',') s++;
    float sign = 1.0f, val = 0.0f, frac = 0.1f;
    if (*s == '-') { sign = -1.0f; s++; } else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') val = val * 10.0f + (float)(*s++ - '0');
    if (*s == '.') { s++; while (*s >= '0' && *s <= '9') { val += (float)(*s++ - '0') * frac; frac *= 0.1f; } }
    if (*s == 'e' || *s == 'E') {
        s++; int es = 1, ev = 0;
        if (*s == '-') { es = -1; s++; } else if (*s == '+') s++;
        while (*s >= '0' && *s <= '9') ev = ev * 10 + (*s++ - '0');
        while (ev-- > 0) val = (es > 0) ? (val * 10.0f) : (val * 0.1f);
    }
    if (endp) *endp = s;
    return sign * val;
}
static int has_num(const char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n' || *s == ',') s++;
    return ((*s >= '0' && *s <= '9') || *s == '-' || *s == '+' || *s == '.');
}
static uint32_t parse_color(const char *v, int *valid) {
    if (!v || !*v || strncmp(v, "none", 4) == 0 || strncmp(v, "transparent", 11) == 0) { if (valid) *valid = 0; return 0; }
    if (valid) *valid = 1;
    if (strncmp(v, "currentColor", 12) == 0 || strncmp(v, "white", 5) == 0) return 0xFFF8FAFCU;
    if (strncmp(v, "black", 5) == 0) return 0xFF0F172AU;
    if (v[0] == '#') {
        uint32_t hex = 0; int n = 0;
        for (const char *p = v + 1; n < 8; p++, n++) {
            char c = *p; uint32_t d = 0;
            if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
            else break;
            hex = (hex << 4) | d;
        }
        if (n == 3) { uint32_t r=(hex>>8)&0xF, g=(hex>>4)&0xF, b=hex&0xF; hex=(r<<20)|(r<<16)|(g<<12)|(g<<8)|(b<<4)|b; }
        else if (n == 8) return ((hex & 0xFFU) << 24) | (hex >> 8);
        return 0xFF000000U | hex;
    }
    return 0xFFF8FAFCU;
}
static int find_attr(const char *tag, const char *end, const char *attr, char *out, size_t max_out) {
    size_t alen = strlen(attr);
    for (const char *p = tag; p + alen + 2 < end; p++) {
        if ((p == tag || p[-1] == ' ' || p[-1] == '\t' || p[-1] == '\n' || p[-1] == '\r' || p[-1] == ';') &&
            strncmp(p, attr, alen) == 0 && (p[alen] == '=' || p[alen] == ':')) {
            const char *q = p + alen + 1;
            while (*q == ' ' && q < end) q++;
            char quote = (*q == '"' || *q == '\'') ? *q++ : 0;
            size_t i = 0;
            while (q < end && (quote ? (*q != quote) : (*q != ' ' && *q != '>' && *q != '/' && *q != ';' && *q != '"')) && i + 1 < max_out)
                out[i++] = *q++;
            out[i] = 0; return 1;
        }
    }
    return 0;
}
static float map_x(const SvgCtx *c, float x, float y) { return ((c->ma * x + c->mc * y + c->me) - c->vx) * c->sx; }
static float map_y(const SvgCtx *c, float x, float y) { return ((c->mb * x + c->md * y + c->mf) - c->vy) * c->sy; }
static void plot_aa(SvgCtx *c, int x, int y, uint32_t col, float cov) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h || cov <= 0.0f) return;
    if (cov > 1.0f) cov = 1.0f;
    uint32_t sa = (uint32_t)(cov * (float)(col >> 24)); if (sa == 0) return;
    uint32_t dp = c->px[y * c->w + x], da = dp >> 24;
    if (sa == 255 || da == 0) { c->px[y * c->w + x] = (sa << 24) | (col & 0x00FFFFFFU); return; }
    uint32_t ia = 255 - sa;
    uint32_t r = (((col >> 16) & 0xFF) * sa + ((dp >> 16) & 0xFF) * ia) >> 8;
    uint32_t g = (((col >> 8)  & 0xFF) * sa + ((dp >> 8)  & 0xFF) * ia) >> 8;
    uint32_t b = (( col        & 0xFF) * sa + ( dp        & 0xFF) * ia) >> 8;
    c->px[y * c->w + x] = ((sa + ((da * ia) >> 8)) << 24) | (r << 16) | (g << 8) | b;
}
static void draw_line_aa(SvgCtx *c, float x0, float y0, float x1, float y1, uint32_t col, float sw) {
    float px0 = map_x(c, x0, y0), py0 = map_y(c, x0, y0), px1 = map_x(c, x1, y1), py1 = map_y(c, x1, y1);
    float mscale = sqrtf(fabsf(c->ma * c->md - c->mb * c->mc)); if (mscale < 1e-4f) mscale = 1.0f; float rad = 0.5f * sw * c->sx * mscale; if (rad < 0.65f) rad = 0.65f;
    int minx = (int)((px0 < px1 ? px0 : px1) - rad - 2), maxx = (int)((px0 > px1 ? px0 : px1) + rad + 2);
    int miny = (int)((py0 < py1 ? py0 : py1) - rad - 2), maxy = (int)((py0 > py1 ? py0 : py1) + rad + 2);
    float dx = px1 - px0, dy = py1 - py0, len2 = dx * dx + dy * dy;
    for (int y = miny; y <= maxy; y++) for (int x = minx; x <= maxx; x++) {
        float fx = (float)x + 0.5f - px0, fy = (float)y + 0.5f - py0;
        float t = (len2 > 1e-6f) ? ((fx * dx + fy * dy) / len2) : 0.0f;
        if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
        float cx = px0 + t * dx - ((float)x + 0.5f), cy = py0 + t * dy - ((float)y + 0.5f);
        float cov = rad + 0.5f - sqrtf(cx * cx + cy * cy);
        if (cov > 0.0f) plot_aa(c, x, y, col, cov);
    }
}
static void fill_subpaths_svg(SvgCtx *c, const Pt2 *pts, const int *starts, const int *counts, int nsub, uint32_t col) {
    int total = 0; for (int s = 0; s < nsub; s++) total += counts[s];
    if (total < 3) return;
    float miny = 1e9f, maxy = -1e9f;
    for (int s = 0; s < nsub; s++) for (int i = 0; i < counts[s]; i++) {
        float py = map_y(c, pts[starts[s] + i].x, pts[starts[s] + i].y); if (py < miny) miny = py; if (py > maxy) maxy = py;
    }
    int y0 = (int)miny, y1 = (int)maxy + 1;
    if (y0 < 0) y0 = 0; if (y1 >= c->h) y1 = c->h - 1;
    float xs[256];
    for (int y = y0; y <= y1; y++) {
        for (int sub = 0; sub < 4; sub++) {
            float sy = (float)y + ((float)sub + 0.5f) * 0.25f; int cnt = 0;
            for (int s = 0; s < nsub; s++) {
                int st = starts[s], n = counts[s]; if (n < 3) continue;
                for (int i = 0, j = n - 1; i < n && cnt < 256; j = i++) {
                    float ay = map_y(c, pts[st + j].x, pts[st + j].y), by = map_y(c, pts[st + i].x, pts[st + i].y);
                    if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) {
                        float ax = map_x(c, pts[st + j].x, pts[st + j].y), bx = map_x(c, pts[st + i].x, pts[st + i].y);
                        xs[cnt++] = ax + (sy - ay) * (bx - ax) / (by - ay);
                    }
                }
            }
            for (int i = 1; i < cnt; i++) { float v = xs[i]; int k = i - 1; while (k >= 0 && xs[k] > v) { xs[k + 1] = xs[k]; k--; } xs[k + 1] = v; }
            for (int i = 0; i + 1 < cnt; i += 2) {
                float fx0 = xs[i], fx1 = xs[i + 1];
                int ix0 = (int)fx0, ix1 = (int)fx1;
                if (ix0 == ix1) { plot_aa(c, ix0, y, col, (fx1 - fx0) * 0.25f); continue; }
                plot_aa(c, ix0, y, col, ((float)(ix0 + 1) - fx0) * 0.25f);
                for (int x = ix0 + 1; x < ix1; x++) plot_aa(c, x, y, col, 0.25f);
                plot_aa(c, ix1, y, col, (fx1 - (float)ix1) * 0.25f);
            }
        }
    }
}
static void fill_poly_svg(SvgCtx *c, const Pt2 *pts, int n, uint32_t col) { int st = 0; fill_subpaths_svg(c, pts, &st, &n, 1, col); }
static void draw_ellipse_svg(SvgCtx *c, float cx, float cy, float rx, float ry, int fill, uint32_t fc, int stroke, uint32_t sc, float sw) {
    Pt2 pts[48];
    for (int i = 0; i < 48; i++) { float a = (float)i * 6.2831853f / 48.0f; pts[i].x = cx + cosf(a) * rx; pts[i].y = cy + sinf(a) * ry; }
    if (fill) fill_poly_svg(c, pts, 48, fc);
    if (stroke) for (int i = 0; i < 48; i++) draw_line_aa(c, pts[i].x, pts[i].y, pts[(i + 1) % 48].x, pts[(i + 1) % 48].y, sc, sw);
}
static void emit_arc(SvgCtx *c, Pt2 *poly, int *pn, float x0, float y0, float rx, float ry, float phi_deg, int fa, int fs, float x1, float y1, int do_st, uint32_t sc, float sw) {
    if (rx < 0) rx = -rx; if (ry < 0) ry = -ry;
    if (rx < 1e-4f || ry < 1e-4f || (fabsf(x0 - x1) < 1e-4f && fabsf(y0 - y1) < 1e-4f)) {
        if (do_st) draw_line_aa(c, x0, y0, x1, y1, sc, sw);
        if (*pn < MAX_POLY_PTS) poly[(*pn)++] = (Pt2){x1, y1}; return;
    }
    float phi = phi_deg * 0.0174532925f, cp = cosf(phi), sp = sinf(phi);
    float dx = (x0 - x1) * 0.5f, dy = (y0 - y1) * 0.5f;
    float x1p = cp * dx + sp * dy, y1p = -sp * dx + cp * dy;
    float lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
    if (lam > 1.0f) { float sl = sqrtf(lam); rx *= sl; ry *= sl; }
    float rx2 = rx * rx, ry2 = ry * ry, x1p2 = x1p * x1p, y1p2 = y1p * y1p;
    float num = rx2 * ry2 - rx2 * y1p2 - ry2 * x1p2; if (num < 0.0f) num = 0.0f;
    float den = rx2 * y1p2 + ry2 * x1p2;
    float f = (den > 1e-9f) ? sqrtf(num / den) : 0.0f; if (fa == fs) f = -f;
    float cxp = f * (rx * y1p) / ry, cyp = f * -(ry * x1p) / rx;
    float cx = cp * cxp - sp * cyp + (x0 + x1) * 0.5f, cy = sp * cxp + cp * cyp + (y0 + y1) * 0.5f;
    float ux = (x1p - cxp) / rx, uy = (y1p - cyp) / ry, vx = (-x1p - cxp) / rx, vy = (-y1p - cyp) / ry;
    float t1 = atan2f(uy, ux), dt = atan2f(ux * vy - uy * vx, ux * vx + uy * vy);
    if (!fs && dt > 0.0f) dt -= 6.2831853f; else if (fs && dt < 0.0f) dt += 6.2831853f;
    int steps = (int)(fabsf(dt) * 20.0f) + 24; if (steps > 96) steps = 96;
    float px = x0, py = y0;
    for (int i = 1; i <= steps; i++) {
        float a = t1 + dt * (float)i / (float)steps, ca = cosf(a) * rx, sa = sinf(a) * ry;
        float nx = cp * ca - sp * sa + cx, ny = sp * ca + cp * sa + cy;
        if (do_st) draw_line_aa(c, px, py, nx, ny, sc, sw);
        if (*pn < MAX_POLY_PTS) poly[(*pn)++] = (Pt2){nx, ny};
        px = nx; py = ny;
    }
}
static void draw_path_svg(SvgCtx *c, const char *d, int do_fill, uint32_t fc, int do_st, uint32_t sc, float sw) {
    const char *p = d; char cmd = 0, prev_u = 0; float cx = 0, cy = 0, sx = 0, sy = 0, bx = 0, by = 0;
    Pt2 poly[MAX_POLY_PTS]; int pn = 0, starts[32], counts[32], nsub = 0; starts[0] = 0;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',') p++;
        if (!*p) break;
        if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) cmd = *p++;
        if (!cmd) break;
        int rel = (cmd >= 'a' && cmd <= 'z'); char u = rel ? (char)(cmd - 32) : cmd;
        if (u == 'Z') { if (do_st) draw_line_aa(c, cx, cy, sx, sy, sc, sw); if (nsub < 32 && pn > starts[nsub]) { counts[nsub] = pn - starts[nsub]; nsub++; if (nsub < 32) starts[nsub] = pn; } cx = sx; cy = sy; prev_u = 'Z'; cmd = 0; continue; }
        if (u == 'M') { if (nsub < 32 && pn > starts[nsub]) { counts[nsub] = pn - starts[nsub]; nsub++; if (nsub < 32) starts[nsub] = pn; } float x = svg_atof(p, &p), y = svg_atof(p, &p); if (rel) { x += cx; y += cy; } cx = sx = bx = x; cy = sy = by = y; if (pn < MAX_POLY_PTS) poly[pn++] = (Pt2){cx, cy}; cmd = rel ? 'l' : 'L'; prev_u = 'M'; continue; }
        while (has_num(p)) {
            if (u == 'L') { float x = svg_atof(p, &p), y = svg_atof(p, &p); if (rel) { x += cx; y += cy; } if (do_st) draw_line_aa(c, cx, cy, x, y, sc, sw); if (pn < MAX_POLY_PTS) poly[pn++] = (Pt2){x, y}; cx = bx = x; cy = by = y; }
            else if (u == 'H') { float x = svg_atof(p, &p); if (rel) x += cx; if (do_st) draw_line_aa(c, cx, cy, x, cy, sc, sw); if (pn < MAX_POLY_PTS) poly[pn++] = (Pt2){x, cy}; cx = bx = x; by = cy; }
            else if (u == 'V') { float y = svg_atof(p, &p); if (rel) y += cy; if (do_st) draw_line_aa(c, cx, cy, cx, y, sc, sw); if (pn < MAX_POLY_PTS) poly[pn++] = (Pt2){cx, y}; cy = by = y; bx = cx; }
            else if (u == 'C' || u == 'S') {
                float x1 = (u == 'S') ? ((prev_u == 'C' || prev_u == 'S') ? 2*cx - bx : cx) : svg_atof(p, &p);
                float y1 = (u == 'S') ? ((prev_u == 'C' || prev_u == 'S') ? 2*cy - by : cy) : svg_atof(p, &p);
                if (u == 'C' && rel) { x1 += cx; y1 += cy; }
                float x2 = svg_atof(p, &p), y2 = svg_atof(p, &p), x = svg_atof(p, &p), y = svg_atof(p, &p); if (rel) { x2 += cx; y2 += cy; x += cx; y += cy; }
                float px = cx, py = cy;
                for (int i = 1; i <= 14; i++) { float t = (float)i / 14.0f, it = 1.0f - t; float nx = it*it*it*cx + 3*it*it*t*x1 + 3*it*t*t*x2 + t*t*t*x, ny = it*it*it*cy + 3*it*it*t*y1 + 3*it*t*t*y2 + t*t*t*y; if (do_st) draw_line_aa(c, px, py, nx, ny, sc, sw); if (pn < MAX_POLY_PTS) poly[pn++] = (Pt2){nx, ny}; px = nx; py = ny; }
                bx = x2; by = y2; cx = x; cy = y;
            } else if (u == 'Q' || u == 'T') {
                float x1 = (u == 'T') ? ((prev_u == 'Q' || prev_u == 'T') ? 2*cx - bx : cx) : svg_atof(p, &p);
                float y1 = (u == 'T') ? ((prev_u == 'Q' || prev_u == 'T') ? 2*cy - by : cy) : svg_atof(p, &p);
                if (u == 'Q' && rel) { x1 += cx; y1 += cy; }
                float x = svg_atof(p, &p), y = svg_atof(p, &p); if (rel) { x += cx; y += cy; }
                float px = cx, py = cy;
                for (int i = 1; i <= 12; i++) { float t = (float)i / 12.0f, it = 1.0f - t; float nx = it*it*cx + 2*it*t*x1 + t*t*x, ny = it*it*cy + 2*it*t*y1 + t*t*y; if (do_st) draw_line_aa(c, px, py, nx, ny, sc, sw); if (pn < MAX_POLY_PTS) poly[pn++] = (Pt2){nx, ny}; px = nx; py = ny; }
                bx = x1; by = y1; cx = x; cy = y;
            } else if (u == 'A') {
                float rx = svg_atof(p, &p), ry = svg_atof(p, &p), rot = svg_atof(p, &p); int fa = (int)svg_atof(p, &p), fs = (int)svg_atof(p, &p);
                float x = svg_atof(p, &p), y = svg_atof(p, &p); if (rel) { x += cx; y += cy; }
                emit_arc(c, poly, &pn, cx, cy, rx, ry, rot, fa, fs, x, y, do_st, sc, sw); cx = bx = x; cy = by = y;
            } else break;
            prev_u = u;
        }
    }
    if (nsub < 32 && pn > starts[nsub]) { counts[nsub] = pn - starts[nsub]; nsub++; } if (do_fill && nsub > 0) fill_subpaths_svg(c, poly, starts, counts, nsub, fc);
}
static void draw_poly_pts(SvgCtx *c, const char *s, int closed, int df, uint32_t fc, int ds, uint32_t sc, float sw) {
    Pt2 pts[MAX_POLY_PTS]; int n = 0;
    while (has_num(s) && n < MAX_POLY_PTS) { pts[n].x = svg_atof(s, &s); if (!has_num(s)) break; pts[n].y = svg_atof(s, &s); n++; }
    if (df && n >= 3) fill_poly_svg(c, pts, n, fc);
    if (ds && n >= 2) { for (int i = 0; i + 1 < n; i++) draw_line_aa(c, pts[i].x, pts[i].y, pts[i+1].x, pts[i+1].y, sc, sw); if (closed) draw_line_aa(c, pts[n-1].x, pts[n-1].y, pts[0].x, pts[0].y, sc, sw); }
}
static void apply_style(const char *tag, const char *end, SvgCtx *c) {
    char buf[96];
    if (find_attr(tag, end, "fill", buf, sizeof(buf))) c->fill_col = parse_color(buf, &c->has_fill);
    if (find_attr(tag, end, "stroke", buf, sizeof(buf))) c->stroke_col = parse_color(buf, &c->has_stroke);
    if (find_attr(tag, end, "stroke-width", buf, sizeof(buf))) c->stroke_w = svg_atof(buf, 0);
    if (find_attr(tag, end, "transform", buf, sizeof(buf))) {
        const char *mt = strstr(buf, "matrix(");
        if (mt) {
            mt += 7;
            float a = svg_atof(mt, &mt), b = svg_atof(mt, &mt), cc = svg_atof(mt, &mt), d = svg_atof(mt, &mt), e = svg_atof(mt, &mt), f = svg_atof(mt, 0);
            float na = c->ma*a + c->mc*b, nb = c->mb*a + c->md*b, nc = c->ma*cc + c->mc*d, nd = c->mb*cc + c->md*d, ne = c->ma*e + c->mc*f + c->me, nf = c->mb*e + c->md*f + c->mf;
            c->ma = na; c->mb = nb; c->mc = nc; c->md = nd; c->me = ne; c->mf = nf;
        }
        const char *tr = strstr(buf, "translate(");
        if (tr) { tr += 10; float tx = svg_atof(tr, &tr), ty = has_num(tr) ? svg_atof(tr, 0) : 0; c->me += c->ma*tx + c->mc*ty; c->mf += c->mb*tx + c->md*ty; }
        const char *sc = strstr(buf, "scale(");
        if (sc) { sc += 6; float sx = svg_atof(sc, &sc), sy = has_num(sc) ? svg_atof(sc, 0) : sx; c->ma *= sx; c->mb *= sx; c->mc *= sy; c->md *= sy; }
        const char *rt = strstr(buf, "rotate(");
        if (rt) { rt += 7; float ang = svg_atof(rt, 0) * 0.0174532925f, cs = cosf(ang), sn = sinf(ang); float na = c->ma*cs + c->mc*sn, nb = c->mb*cs + c->md*sn, nc = -c->ma*sn + c->mc*cs, nd = -c->mb*sn + c->md*cs; c->ma = na; c->mb = nb; c->mc = nc; c->md = nd; }
    }
}
static int img_decode_svg_raw(const uint8_t *buf, size_t len, int target_w, int target_h, Image *out) {
    if (!buf || !len || !out || target_w <= 0 || target_h <= 0) return 0;
    char *xml = (char *)malloc(len + 1); if (!xml) return 0; memcpy(xml, buf, len); xml[len] = 0;
    SvgCtx base = {0}; base.w = target_w; base.h = target_h; base.vw = 24; base.vh = 24; base.ma = base.md = 1.0f;
    base.fill_col = 0xFFF8FAFCU; base.has_fill = 1; base.stroke_col = 0xFFF8FAFCU; base.has_stroke = 0; base.stroke_w = 2.0f;
    base.px = (uint32_t *)malloc((size_t)target_w * (size_t)target_h * 4); if (!base.px) { free(xml); return 0; }
    memset(base.px, 0, (size_t)target_w * (size_t)target_h * 4);
    SvgCtx stk[8]; int sp = 0; char attr[2048];
    for (const char *p = xml; *p; ) {
        const char *lt = strchr(p, '<'); if (!lt) break; const char *gt = strchr(lt, '>'); if (!gt) break;
        if (lt[1] == '/' && lt[2] == 'g' && sp > 0) { base = stk[--sp]; p = gt + 1; continue; }
        if (strncmp(lt + 1, "svg", 3) == 0) {
            if (find_attr(lt, gt, "viewBox", attr, sizeof(attr))) { const char *vp = attr; base.vx = svg_atof(vp, &vp); base.vy = svg_atof(vp, &vp); base.vw = svg_atof(vp, &vp); base.vh = svg_atof(vp, &vp); }
            else { if (find_attr(lt, gt, "width", attr, sizeof(attr))) base.vw = svg_atof(attr, 0); if (find_attr(lt, gt, "height", attr, sizeof(attr))) base.vh = svg_atof(attr, 0); }
            apply_style(lt, gt, &base); if (base.vw <= 0) base.vw = 24; if (base.vh <= 0) base.vh = 24;
            base.sx = (float)target_w / base.vw; base.sy = (float)target_h / base.vh;
        } else if (lt[1] == 'g' && (lt[2] == ' ' || lt[2] == '>')) {
            if (gt[-1] != '/' && sp < 8) { stk[sp++] = base; apply_style(lt, gt, &base); }
        } else {
            SvgCtx c = base; apply_style(lt, gt, &c);
            if (strncmp(lt + 1, "path", 4) == 0 && find_attr(lt, gt, "d", attr, sizeof(attr))) draw_path_svg(&c, attr, c.has_fill, c.fill_col, c.has_stroke, c.stroke_col, c.stroke_w);
            else if (strncmp(lt + 1, "circle", 6) == 0) { float cx = find_attr(lt, gt, "cx", attr, 32) ? svg_atof(attr, 0) : 0, cy = find_attr(lt, gt, "cy", attr, 32) ? svg_atof(attr, 0) : 0, r = find_attr(lt, gt, "r", attr, 32) ? svg_atof(attr, 0) : 0; draw_ellipse_svg(&c, cx, cy, r, r, c.has_fill, c.fill_col, c.has_stroke, c.stroke_col, c.stroke_w); }
            else if (strncmp(lt + 1, "ellipse", 7) == 0) { float cx = find_attr(lt, gt, "cx", attr, 32) ? svg_atof(attr, 0) : 0, cy = find_attr(lt, gt, "cy", attr, 32) ? svg_atof(attr, 0) : 0, rx = find_attr(lt, gt, "rx", attr, 32) ? svg_atof(attr, 0) : 0, ry = find_attr(lt, gt, "ry", attr, 32) ? svg_atof(attr, 0) : 0; draw_ellipse_svg(&c, cx, cy, rx, ry, c.has_fill, c.fill_col, c.has_stroke, c.stroke_col, c.stroke_w); }
            else if (strncmp(lt + 1, "rect", 4) == 0) {
                float x = find_attr(lt, gt, "x", attr, 32) ? svg_atof(attr, 0) : 0, y = find_attr(lt, gt, "y", attr, 32) ? svg_atof(attr, 0) : 0;
                float w = find_attr(lt, gt, "width", attr, 32) ? svg_atof(attr, 0) : 0, h = find_attr(lt, gt, "height", attr, 32) ? svg_atof(attr, 0) : 0;
                float rx = find_attr(lt, gt, "rx", attr, 32) ? svg_atof(attr, 0) : (find_attr(lt, gt, "ry", attr, 32) ? svg_atof(attr, 0) : 0);
                if (rx > w * 0.5f) rx = w * 0.5f; if (rx > h * 0.5f) rx = h * 0.5f;
                Pt2 rp[MAX_POLY_PTS]; int rn = 0, st = 0;
                rp[rn++] = (Pt2){x + rx, y}; rp[rn++] = (Pt2){x + w - rx, y};
                emit_arc(&c, rp, &rn, x + w - rx, y, rx, rx, 0, 0, 1, x + w, y + rx, c.has_stroke, c.stroke_col, c.stroke_w);
                rp[rn++] = (Pt2){x + w, y + h - rx};
                emit_arc(&c, rp, &rn, x + w, y + h - rx, rx, rx, 0, 0, 1, x + w - rx, y + h, c.has_stroke, c.stroke_col, c.stroke_w);
                rp[rn++] = (Pt2){x + rx, y + h};
                emit_arc(&c, rp, &rn, x + rx, y + h, rx, rx, 0, 0, 1, x, y + h - rx, c.has_stroke, c.stroke_col, c.stroke_w);
                rp[rn++] = (Pt2){x, y + rx};
                emit_arc(&c, rp, &rn, x, y + rx, rx, rx, 0, 0, 1, x + rx, y, c.has_stroke, c.stroke_col, c.stroke_w);
                if (c.has_stroke) { draw_line_aa(&c, x+rx, y, x+w-rx, y, c.stroke_col, c.stroke_w); draw_line_aa(&c, x+w, y+rx, x+w, y+h-rx, c.stroke_col, c.stroke_w); draw_line_aa(&c, x+w-rx, y+h, x+rx, y+h, c.stroke_col, c.stroke_w); draw_line_aa(&c, x, y+h-rx, x, y+rx, c.stroke_col, c.stroke_w); }
                if (c.has_fill && rn >= 3) fill_subpaths_svg(&c, rp, &st, &rn, 1, c.fill_col);
            } else if (strncmp(lt + 1, "line", 4) == 0) { float x1 = find_attr(lt, gt, "x1", attr, 32) ? svg_atof(attr, 0) : 0, y1 = find_attr(lt, gt, "y1", attr, 32) ? svg_atof(attr, 0) : 0, x2 = find_attr(lt, gt, "x2", attr, 32) ? svg_atof(attr, 0) : 0, y2 = find_attr(lt, gt, "y2", attr, 32) ? svg_atof(attr, 0) : 0; draw_line_aa(&c, x1, y1, x2, y2, c.stroke_col, c.stroke_w); }
            else if (strncmp(lt + 1, "polygon", 7) == 0 && find_attr(lt, gt, "points", attr, sizeof(attr))) draw_poly_pts(&c, attr, 1, c.has_fill, c.fill_col, c.has_stroke, c.stroke_col, c.stroke_w);
            else if (strncmp(lt + 1, "polyline", 8) == 0 && find_attr(lt, gt, "points", attr, sizeof(attr))) draw_poly_pts(&c, attr, 0, c.has_fill, c.fill_col, c.has_stroke, c.stroke_col, c.stroke_w);
        }
        p = gt + 1;
    }
    free(xml); out->width = (uint32_t)target_w; out->height = (uint32_t)target_h; out->pixels = base.px; return 1;
}
int img_decode_svg(const uint8_t *buf, size_t len, int target_w, int target_h, Image *out) {
    if (!buf || !len || !out || target_w <= 0 || target_h <= 0) return 0;
    if (target_w > 128 || target_h > 128) return img_decode_svg_raw(buf, len, target_w, target_h, out);
    Image hi = {0};
    if (!img_decode_svg_raw(buf, len, target_w * 2, target_h * 2, &hi) || !hi.pixels) return 0;
    uint32_t *dst = (uint32_t *)malloc((size_t)target_w * (size_t)target_h * 4);
    if (!dst) { img_free(&hi); return 0; }
    int hw = target_w * 2;
    for (int y = 0; y < target_h; y++) for (int x = 0; x < target_w; x++) {
        uint32_t p0 = hi.pixels[(y*2)*hw + x*2], p1 = hi.pixels[(y*2)*hw + x*2+1];
        uint32_t p2 = hi.pixels[(y*2+1)*hw + x*2], p3 = hi.pixels[(y*2+1)*hw + x*2+1];
        uint32_t a0 = p0>>24, a1 = p1>>24, a2 = p2>>24, a3 = p3>>24, asum = a0 + a1 + a2 + a3;
        if (asum == 0) { dst[y*target_w + x] = 0; continue; }
        uint32_t r = (((p0>>16)&0xFF)*a0 + ((p1>>16)&0xFF)*a1 + ((p2>>16)&0xFF)*a2 + ((p3>>16)&0xFF)*a3) / asum;
        uint32_t g = (((p0>>8)&0xFF)*a0  + ((p1>>8)&0xFF)*a1  + ((p2>>8)&0xFF)*a2  + ((p3>>8)&0xFF)*a3)  / asum;
        uint32_t b = ((p0&0xFF)*a0       + (p1&0xFF)*a1       + (p2&0xFF)*a2       + (p3&0xFF)*a3)       / asum;
        uint32_t avg = asum / 4; avg = avg + ((255 - avg) * avg) / 380; if (avg > 255) avg = 255; dst[y*target_w + x] = (avg << 24) | (r << 16) | (g << 8) | b;
    }
    img_free(&hi); out->width = (uint32_t)target_w; out->height = (uint32_t)target_h; out->pixels = dst;
    return 1;
}