/* lcdui.c - native 2D graphics for javax.microedition.lcdui (RGB565 surfaces), PNG, fonts, screen scaling. */
#include "vm.h"
#include "fontdata.h"
#include "fpmath.h"
#ifdef FPMATH_PC
#include <math.h>
#endif

/* ---- platform hooks (phone: main.c, PC: host_main.c) ---- */
uint16_t *plat_fb(int *w, int *h);        /* LCD framebuffer */
int plat_flip(void);                      /* start LCD refresh; 0 = done, >0 = ms to wait before retrying */
int plat_key_poll(int *code, int *down);  /* raw phone key codes; 1 if an event was returned */
int plat_ready(void);                     /* 0 = a frame may be drawn now, else ms to wait */
const char *fs_dir = "";
const char *fs_prefix = "";                  /* file-name prefix (used when per-game folders are unavailable) */
int fs_83 = 0;                               /* 1 = FAT card: only 8.3 file names work */
/* Make a FAT-safe 8-character name: upper-case letters/digits/_, long names become 6 chars + 2 hash chars.
   (Legacy: only used to find data written by older versions that had no long file name support.) */
void fs_short83(const char *in, char *out) {
    char t[72]; int n = 0; uint32_t h = 2166136261u;
    for (; *in && n < 64; in++) {
        unsigned c = (unsigned char)*in; h = (h ^ c) * 16777619u;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) c = '_';
        t[n++] = (char)c;
    }
    t[n] = 0;
    if (n == 0) { out[0] = '_'; out[1] = 0; return; }
    if (n <= 8) { memcpy(out, t, n + 1); return; }
    memcpy(out, t, 6);
    { const char *b = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"; out[6] = b[h % 36]; out[7] = b[(h / 36) % 36]; out[8] = 0; }
}
/* Long file name for the FAT card: keeps the readable name, replaces characters FAT cannot store with '_',
   and shortens very long names (first 56 chars + 2 hash chars) so the whole name stays below 64 chars. */
void fs_longname(const char *in, char *out) {
    int n = 0; uint32_t h = 2166136261u; const char *p;
    for (p = in; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    for (; *in && n < 56; in++) {
        unsigned c = (unsigned char)*in;
        if (c < 32 || c >= 127 || strchr("\\/:*?\"<>|", (int)c)) c = '_';
        out[n++] = (char)c;
    }
    if (*in) { const char *b = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"; out[n++] = b[h % 36]; out[n++] = b[(h / 36) % 36]; }
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '.')) n--;
    while (n > 0 && out[0] == ' ') { memmove(out, out + 1, n); n--; }
    if (!n) out[n++] = '_';
    out[n] = 0;
}                  /* prefix for saved-data (RMS) files */

typedef uint16_t px_t;
#define ARR16(r) ((px_t *)(OW(r) + 2))
#define ARR8(r) ((uint8_t *)(OW(r) + 2))
#define ARR32(r) ((int32_t *)(OW(r) + 2))
#define ALEN(r) ((int)OW(r)[1])

static inline px_t rgb565(uint32_t c) { return (px_t)(((c >> 8) & 0xf800) | ((c >> 5) & 0x07e0) | ((c >> 3) & 0x1f)); }
static inline uint32_t rgb888(px_t p) {
    uint32_t r = p >> 11, g = (p >> 5) & 63, b = p & 31;
    return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}
static inline px_t blend565(px_t d, px_t s, unsigned a) { /* a: 0..255 */
    unsigned ia = 255 - a;
    unsigned dr = d >> 11, dg = (d >> 5) & 63, db = d & 31, sr = s >> 11, sg = (s >> 5) & 63, sb = s & 31;
    return (px_t)((((dr * ia + sr * a) / 255) << 11) | (((dg * ia + sg * a) / 255) << 5) | ((db * ia + sb * a) / 255));
}
#define NPE(x) do { if (!(x)) { vm_throw("java/lang/NullPointerException", NULL); return; } } while (0)

/* ---------------------------------------------------------------- primitives */
static int gx_alpha = 255;   /* 255 = opaque; set by Gfx.alpha() around line/triangle drawing (DirectGraphics ARGB colours) */
static inline void putpx(px_t *d, px_t c) { *d = gx_alpha >= 255 ? c : blend565(*d, c, (unsigned)gx_alpha); }
static void g_alpha(slot_t *a) { gx_alpha = a[0] < 0 ? 0 : a[0] > 255 ? 255 : a[0]; }
/* fillRect(short[] p, int stride, x0, y0, x1, y1, color565) - rect already clipped, x1/y1 exclusive */
static void g_fillRect(slot_t *a) {
    NPE(a[0]);
    px_t *p = ARR16(a[0]); int stride = a[1], x0 = a[2], y0 = a[3], x1 = a[4], y1 = a[5]; px_t c = (px_t)a[6];
    uint32_t c2 = c | (uint32_t)c << 16;
    if (gx_alpha < 255) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) putpx(&p[y * stride + x], c); return; }
    for (int y = y0; y < y1; y++) {
        px_t *r = p + y * stride + x0; int n = x1 - x0;
        if (((uintptr_t)r & 2) && n) { *r++ = c; n--; }
        uint32_t *r4 = (uint32_t *)r;
        for (int k = n >> 1; k > 0; k--) *r4++ = c2;
        if (n & 1) *(px_t *)r4 = c;
    }
}
/* line(p, stride, cx0,cy0,cx1,cy1 (exclusive), x0,y0,x1,y1, color, dotted) */
static void g_line(slot_t *a) {
    NPE(a[0]);
    px_t *p = ARR16(a[0]); int stride = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int x0 = a[6], y0 = a[7], x1 = a[8], y1 = a[9]; px_t c = (px_t)a[10]; int dotted = a[11];
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy, n = 0;
    if (dx > 100000 || -dy > 100000) return;
    for (;;) {
        if (x0 >= cx0 && x0 < cx1 && y0 >= cy0 && y0 < cy1 && (!dotted || !(n & 2))) putpx(&p[y0 * stride + x0], c);
        n++;
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void hspan(px_t *p, int stride, int cx0, int cy0, int cx1, int cy1, int y, int xl, int xr, px_t c) {
    if (y < cy0 || y >= cy1) return;
    if (xl < cx0) xl = cx0;
    if (xr >= cx1) xr = cx1 - 1;
    for (px_t *r = p + y * stride + xl, *e = p + y * stride + xr; r <= e; r++) putpx(r, c);
}
static void fill_tri(px_t *p, int stride, int cx0, int cy0, int cx1, int cy1, int x0, int y0, int x1, int y1, int x2, int y2, px_t c) {
    int ymin = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2), ymax = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    int xs[3] = { x0, x1, x2 }, ys[3] = { y0, y1, y2 };
    if (ymin < cy0) ymin = cy0;
    if (ymax >= cy1) ymax = cy1 - 1;
    for (int y = ymin; y <= ymax; y++) {
        int xl = 0x7fffffff, xr = -0x7fffffff;
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3, ya = ys[i], yb = ys[j], xa = xs[i], xb = xs[j];
            if (ya == yb) { if (y == ya) { if (xa < xl) xl = xa; if (xb < xl) xl = xb; if (xa > xr) xr = xa; if (xb > xr) xr = xb; } continue; }
            if ((y < ya && y < yb) || (y > ya && y > yb)) continue;
            /* always from the upper vertex, rounded to nearest (floor of x+0.5): triangles sharing an edge agree exactly */
            if (ya > yb) { int t = xa; xa = xb; xb = t; t = ya; ya = yb; yb = t; }
            int64_t nn = (int64_t)(xb - xa) * (y - ya) * 2 + (yb - ya), dd = (int64_t)(yb - ya) * 2, fq = nn / dd;
            if (nn % dd < 0) fq--;
            int x = xa + (int)fq;
            if (x < xl) xl = x;
            if (x > xr) xr = x;
        }
        if (xl <= xr) hspan(p, stride, cx0, cy0, cx1, cy1, y, xl, xr, c);
    }
}
static void g_tri(slot_t *a) {
    NPE(a[0]);
    fill_tri(ARR16(a[0]), a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], (px_t)a[12]);
}

/* Triangle with a strict area rule (pixel centres, top-left rule): neighbouring triangles of a polygon tile exactly,
   thin/degenerate triangles draw nothing, and alpha blending never hits a pixel twice. Used by DirectGraphics. */
/* ---- debug capture (config: dump_poly = 1, press 0 in a game): the last translucent polygons/triangles drawn */
int gfx_dump_poly = 0;
void m3g_cap_arm(void); void m3g_cap_stop(void); void m3g_cap_frame(void);
#define DP_N 96
#define DP_V 64
static struct { int alpha, c, n, tx, ty, cx0, cy0, cx1, cy1; int16_t x[DP_V], y[DP_V]; } dp_ring[DP_N];
static int dp_head, dp_count;
static void dp_add(int n, const int32_t *xs, const int32_t *ys, int tx, int ty, int c, int cx0, int cy0, int cx1, int cy1) {
    if (!gfx_dump_poly || gx_alpha >= 255) return;
    int k = dp_head; dp_head = (dp_head + 1) % DP_N; if (dp_count < DP_N) dp_count++;
    dp_ring[k].alpha = gx_alpha; dp_ring[k].c = c; dp_ring[k].n = n; dp_ring[k].tx = tx; dp_ring[k].ty = ty;
    dp_ring[k].cx0 = cx0; dp_ring[k].cy0 = cy0; dp_ring[k].cx1 = cx1; dp_ring[k].cy1 = cy1;
    for (int i = 0; i < n && i < DP_V; i++) { dp_ring[k].x[i] = (int16_t)xs[i]; dp_ring[k].y[i] = (int16_t)ys[i]; }
}
void gfx_dump_write(const char *path) {
    FILE *f = fopen(path, "w"); if (!f) return;
    for (int i = 0; i < dp_count; i++) {
        int k = (dp_head - dp_count + i + DP_N * 2) % DP_N;
        fprintf(f, "P a=%d c=%d n=%d t=%d,%d clip=%d,%d,%d,%d:", dp_ring[k].alpha, dp_ring[k].c, dp_ring[k].n, dp_ring[k].tx, dp_ring[k].ty, dp_ring[k].cx0, dp_ring[k].cy0, dp_ring[k].cx1, dp_ring[k].cy1);
        for (int j = 0; j < dp_ring[k].n && j < DP_V; j++) fprintf(f, " %d,%d", dp_ring[k].x[j], dp_ring[k].y[j]);
        fprintf(f, "\n");
    }
    fclose(f);
}

static void g_tri2(slot_t *a) {
    NPE(a[0]);
    px_t *p = ARR16(a[0]); int stride = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int x0 = a[6], y0 = a[7], x1 = a[8], y1 = a[9], x2 = a[10], y2 = a[11]; px_t c = (px_t)a[12];
    int64_t area = (int64_t)(x1 - x0) * (y2 - y0) - (int64_t)(y1 - y0) * (x2 - x0);
    { int32_t tx3[3] = { x0, x1, x2 }, ty3[3] = { y0, y1, y2 }; dp_add(3, tx3, ty3, 0, 0, (int)c, cx0, cy0, cx1, cy1); }
    if (!area) return;
    if (area < 0) { int t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2), maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2), maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    if (minx < cx0) minx = cx0;
    if (miny < cy0) miny = cy0;
    if (maxx > cx1) maxx = cx1;       /* pixels minx .. maxx-1 */
    if (maxy > cy1) maxy = cy1;
    int xv[3] = { x0, x1, x2 }, yv[3] = { y0, y1, y2 };
    int64_t A[3], B[3]; int tl[3];
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3, dx = xv[j] - xv[i], dy = yv[j] - yv[i];
        A[i] = -(int64_t)dy * 2;          /* change of e per +1 pixel in x (doubled coordinates) */
        B[i] = (int64_t)dx * 2;           /* per +1 pixel in y */
        tl[i] = dy < 0 || (dy == 0 && dx > 0);
    }
    for (int y = miny; y < maxy; y++) {
        int64_t e[3];
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3;
            e[i] = (int64_t)(xv[j] - xv[i]) * 2 * (2 * y + 1 - 2 * yv[i]) - (int64_t)(yv[j] - yv[i]) * 2 * (2 * minx + 1 - 2 * xv[i]);
        }
        px_t *r = p + y * stride + minx;
        for (int x = minx; x < maxx; x++, r++) {
            if ((e[0] > 0 || (e[0] == 0 && tl[0])) && (e[1] > 0 || (e[1] == 0 && tl[1])) && (e[2] > 0 || (e[2] == 0 && tl[2]))) putpx(r, c);
            e[0] += A[0] * 2; e[1] += A[1] * 2; e[2] += A[2] * 2;
        }
    }
}

/* General polygon (concave allowed), even-odd rule, pixel-centre sampling. xs/ys int[] + offsets, tx/ty translation. */
static void g_poly(slot_t *a) {
    NPE(a[0]); NPE(a[6]); NPE(a[8]);
    px_t *p = ARR16(a[0]); int stride = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int32_t *xs = ARR32(a[6]) + a[7], *ys = ARR32(a[8]) + a[9]; int n = a[10], tx = a[11], ty = a[12]; px_t c = (px_t)a[13];
    dp_add(n, xs, ys, tx, ty, (int)c, cx0, cy0, cx1, cy1);
    if (n < 3 || n > 256) return;
    if (a[7] < 0 || a[9] < 0 || a[7] + n > ALEN(a[6]) || a[9] + n > ALEN(a[8])) { vm_throw("java/lang/ArrayIndexOutOfBoundsException", NULL); return; }
    int miny = 0x7fffffff, maxy = -0x7fffffff;
    for (int i = 0; i < n; i++) { int y = ys[i] + ty; if (y < miny) miny = y; if (y > maxy) maxy = y; }
    if (miny < cy0) miny = cy0;
    if (maxy > cy1) maxy = cy1;                 /* rows miny .. maxy-1 */
    for (int y = miny; y < maxy; y++) {
        int64_t cr[256]; int nc = 0;
        for (int i = 0; i < n; i++) {
            int j = i + 1 == n ? 0 : i + 1;
            int64_t xa = xs[i] + tx, ya = ys[i] + ty, xb = xs[j] + tx, yb = ys[j] + ty;
            if (ya == yb) continue;
            int64_t lo = ya < yb ? ya : yb, hi = ya < yb ? yb : ya;
            if (!(2 * y + 1 >= 2 * lo && 2 * y + 1 < 2 * hi)) continue;     /* centre y+0.5 in [lo, hi) */
            /* exact pixel boundary: first pixel whose centre is right of the edge crossing. The edge is always
               evaluated from its upper vertex so two polygons sharing an edge agree to the pixel (no seams). */
            if (ya > yb) { int64_t t = xa; xa = xb; xb = t; t = ya; ya = yb; yb = t; }
            int64_t D = 2 * (yb - ya), N = 2 * xa * (yb - ya) + (2 * y + 1 - 2 * ya) * (xb - xa);
            int64_t num = 2 * N - D, den = 2 * D, q = num / den;          /* ceil((N/D) - 1/2) */
            if (num % den > 0) q++;
            int k = nc++;
            while (k > 0 && cr[k - 1] > q) { cr[k] = cr[k - 1]; k--; }
            cr[k] = q;
        }
        for (int i = 0; i + 1 < nc; i += 2) {
            int64_t xl = cr[i], xr = cr[i + 1];   /* inclusive right edge (Nokia style) */
            if (xl < cx0) xl = cx0;
            if (xr >= cx1) xr = cx1 - 1;
            for (px_t *q = p + y * stride + xl, *e = p + y * stride + xr; q <= e; q++) putpx(q, c);
        }
    }
}

static int16_t sintab[361]; static int sintab_ok;
static void init_sin(void) {
    if (sintab_ok) return;
    for (int i = 0; i <= 360; i++) sintab[i] = (int16_t)(sin(i * 3.14159265358979 / 180.0) * 16384.0 + (sin(i * 3.14159265358979 / 180.0) < 0 ? -0.5 : 0.5));
    sintab_ok = 1;
}
static int isin(int d) { d %= 360; if (d < 0) d += 360; return sintab[d]; }
static int icos(int d) { return isin(d + 90); }
/* arc(p,stride,cx0,cy0,cx1,cy1, x,y,w,h, start, arc, color, fill) */
static void g_arc(slot_t *a) {
    NPE(a[0]);
    px_t *p = ARR16(a[0]); int stride = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int x = a[6], y = a[7], w = a[8], h = a[9], st = a[10], ar = a[11]; px_t c = (px_t)a[12]; int fill = a[13];
    if (w < 0 || h < 0) return;
    init_sin();
    if (ar > 360) ar = 360;
    if (ar < -360) ar = -360;
    int step = (w + h) < 48 ? 10 : (w + h) < 160 ? 5 : 3;
    int sgn = ar < 0 ? -1 : 1, total = ar < 0 ? -ar : ar;
    int ccx = (x * 2 + w) , ccy = (y * 2 + h);   /* centre*2 */
    int px_ = 0, py_ = 0, have = 0, fx = 0, fy = 0, d = 0;
    for (;;) {
        int deg = st + sgn * d;
        int ex = (ccx * 16384 + w * icos(deg)) / 32768 + ((ccx * 16384 + w * icos(deg)) < 0 ? 0 : 0);
        int ey = (ccy * 16384 - h * isin(deg)) / 32768;
        if (have) {
            if (fill) fill_tri(p, stride, cx0, cy0, cx1, cy1, ccx / 2, ccy / 2, px_, py_, ex, ey, c);
            else { slot_t l[12] = { a[0], stride, cx0, cy0, cx1, cy1, px_, py_, ex, ey, c, 0 }; g_line(l); }
        } else { fx = ex; fy = ey; }
        px_ = ex; py_ = ey; have = 1;
        if (d >= total) break;
        d += step; if (d > total) d = total;
    }
    (void)fx; (void)fy;
}

/* ---------------------------------------------------------------- blit */
/* blit(dst, dstride, cx0,cy0,cx1,cy1, src, sstride, alpha, sx,sy,sw,sh, dx,dy, transform) */
static void blit_core(px_t *dst, int dstr, int cx0, int cy0, int cx1, int cy1, const px_t *src, int sstr, const uint8_t *al, int sx, int sy, int sw, int sh, int dx, int dy, int tr) {
    int swap = tr >= 4;
    int tw = swap ? sh : sw, th = swap ? sw : sh;
    int i0 = 0, j0 = 0, i1 = tw, j1 = th;
    if (dx < cx0) i0 = cx0 - dx;
    if (dy < cy0) j0 = cy0 - dy;
    if (dx + i1 > cx1) i1 = cx1 - dx;
    if (dy + j1 > cy1) j1 = cy1 - dy;
    if (i0 >= i1 || j0 >= j1) return;
    if (tr == 0) {
        for (int j = j0; j < j1; j++) {
            px_t *d = dst + (dy + j) * dstr + dx;
            const px_t *s = src + (sy + j) * sstr + sx;
            if (!al) { memcpy(d + i0, s + i0, (size_t)(i1 - i0) * 2); continue; }
            const uint8_t *m = al + (sy + j) * sstr + sx;
            int i = i0;
            while (i < i1) {
                /* four mask bytes at a time: all clear = skip, all opaque = copy */
                if (i + 4 <= i1 && !((uintptr_t)(m + i) & 3)) {
                    uint32_t q4 = *(const uint32_t *)(m + i);
                    if (q4 == 0) { i += 4; continue; }
                    if (q4 == 0xffffffffu) { d[i] = s[i]; d[i + 1] = s[i + 1]; d[i + 2] = s[i + 2]; d[i + 3] = s[i + 3]; i += 4; continue; }
                }
                unsigned q = m[i]; if (q == 255) d[i] = s[i]; else if (q) d[i] = blend565(d[i], s[i], q);
                i++;
            }
        }
        return;
    }
    /* transformed: source offset o = base + i*di + j*dj, no per-pixel switch */
    int base, di, dj;
    switch (tr) {
    case 1: base = (sy + sh - 1) * sstr + sx;          di = 1;     dj = -sstr; break;
    case 2: base = sy * sstr + sx + sw - 1;            di = -1;    dj = sstr;  break;
    case 3: base = (sy + sh - 1) * sstr + sx + sw - 1; di = -1;    dj = -sstr; break;
    case 4: base = sy * sstr + sx;                     di = sstr;  dj = 1;     break;
    case 5: base = (sy + sh - 1) * sstr + sx;          di = -sstr; dj = 1;     break;
    case 6: base = sy * sstr + sx + sw - 1;            di = sstr;  dj = -1;    break;
    default: base = (sy + sh - 1) * sstr + sx + sw - 1; di = -sstr; dj = -1;   break;
    }
    for (int j = j0; j < j1; j++) {
        px_t *d = dst + (dy + j) * dstr + dx;
        int o = base + i0 * di + j * dj;
        if (!al) for (int i = i0; i < i1; i++, o += di) d[i] = src[o];
        else for (int i = i0; i < i1; i++, o += di) { unsigned q = al[o]; if (q == 255) d[i] = src[o]; else if (q) d[i] = blend565(d[i], src[o], q); }
    }
}
static void g_blit(slot_t *a) {
    NPE(a[0]); NPE(a[6]);
    blit_core(ARR16(a[0]), a[1], a[2], a[3], a[4], a[5], ARR16(a[6]), a[7], a[8] ? ARR8(a[8]) : NULL, a[9], a[10], a[11], a[12], a[13], a[14], a[15]);
}
/* drawRegion/drawImage in one native call: region(Graphics, Image, sx,sy,sw,sh, transform, x,y, anchor); returns 1 when the image pixels are swapped out
   (the Java side restores them and calls again) */
static struct { int init, gpix, gw, gx0, gy0, gx1, gy1, gtx, gty, ipix, iw, ih, ial, ilru, iclk; Class *ic; } rg;
static int rfs(Class *c, const char *name, const char *desc, int stat) {
    for (int i = 0; i < c->nfields; i++) if (((c->fields[i].access & ACC_STATIC) != 0) == stat && !strcmp(c->fields[i].name, name) && !strcmp(c->fields[i].desc, desc)) return c->fields[i].slot;
    return -1;
}
static void g_region(slot_t *a) {
    if (!rg.init) {
        Class *g = class_find("javax/microedition/lcdui/Graphics"), *im = class_find("javax/microedition/lcdui/Image");
        rg.ic = im;
        rg.gpix = rfs(g, "pix", "[S", 0); rg.gw = rfs(g, "w", "I", 0); rg.gx0 = rfs(g, "x0", "I", 0); rg.gy0 = rfs(g, "y0", "I", 0); rg.gx1 = rfs(g, "x1", "I", 0); rg.gy1 = rfs(g, "y1", "I", 0);
        rg.gtx = rfs(g, "tx", "I", 0); rg.gty = rfs(g, "ty", "I", 0);
        rg.ipix = rfs(im, "pix", "[S", 0); rg.iw = rfs(im, "w", "I", 0); rg.ih = rfs(im, "h", "I", 0); rg.ial = rfs(im, "alpha", "[B", 0); rg.ilru = rfs(im, "lru", "I", 0); rg.iclk = rfs(im, "clock", "I", 1);
        rg.init = 1;
    }
    ref_t g = (ref_t)a[0], im = (ref_t)a[1];
    if (!g || !im) { vm_throw("java/lang/NullPointerException", NULL); a[0] = 0; return; }
    const uint32_t *G = OW(g), *I = OW(im);
    int iw = (int)I[rg.iw], ih = (int)I[rg.ih];
    int sx = a[2], sy = a[3], sw = a[4], sh = a[5], tr = a[6], dx = a[7], dy = a[8], anchor = a[9];
    if (tr < 0 || tr > 7 || sx < 0 || sy < 0 || sw < 0 || sh < 0 || sx + sw > iw || sy + sh > ih) { vm_throw("java/lang/IllegalArgumentException", NULL); a[0] = 0; return; }
    if (!I[rg.ipix]) { a[0] = 1; return; }
    ((uint32_t *)I)[rg.ilru] = (uint32_t)(++rg.ic->statics[rg.iclk]);
    int tw = tr >= 4 ? sh : sw, th = tr >= 4 ? sw : sh;
    /* anchors: HCENTER 1, VCENTER 2, LEFT 4, RIGHT 8, TOP 16, BOTTOM 32 */
    int ax = (anchor & 1) ? dx - tw / 2 : (anchor & 8) ? dx - tw : dx;
    int ay = (anchor & 32) ? dy - th : (anchor & 2) ? dy - th / 2 : dy;
    ref_t pix = (ref_t)G[rg.gpix]; if (!pix) { a[0] = 0; return; }
    ref_t ipx = (ref_t)I[rg.ipix], ial = (ref_t)I[rg.ial];
    blit_core(ARR16(pix), (int)G[rg.gw], (int)G[rg.gx0], (int)G[rg.gy0], (int)G[rg.gx1], (int)G[rg.gy1], ARR16(ipx), iw, ial ? ARR8(ial) : NULL, sx, sy, sw, sh, ax + (int)G[rg.gtx], ay + (int)G[rg.gty], tr);
    a[0] = 0;
}
/* drawRGB(dst,dstride,clip4, int[] rgb, off, scan, x,y,w,h, processAlpha) */
static void g_drawRGB(slot_t *a) {
    NPE(a[0]); NPE(a[6]);
    px_t *dst = ARR16(a[0]); int dstr = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int32_t *rgb = ARR32(a[6]); int off = a[7], scan = a[8], x = a[9], y = a[10], w = a[11], h = a[12], pa = a[13];
    int n = ALEN(a[6]);
    for (int j = 0; j < h; j++) {
        int yy = y + j; if (yy < cy0 || yy >= cy1) continue;
        for (int i = 0; i < w; i++) {
            int xx = x + i; if (xx < cx0 || xx >= cx1) continue;
            int o = off + j * scan + i; if (o < 0 || o >= n) continue;
            uint32_t v = (uint32_t)rgb[o]; px_t *d = &dst[yy * dstr + xx];
            if (!pa) *d = rgb565(v);
            else { unsigned q = v >> 24; if (q == 255) *d = rgb565(v); else if (q) *d = blend565(*d, rgb565(v), q); }
        }
    }
}
/* getRGB(pix, alpha, stride, int[] out, off, scan, x,y,w,h) */
static void g_getRGB(slot_t *a) {
    NPE(a[0]); NPE(a[3]);
    px_t *p = ARR16(a[0]); uint8_t *al = a[1] ? ARR8(a[1]) : NULL; int stride = a[2];
    int32_t *out = ARR32(a[3]); int off = a[4], scan = a[5], x = a[6], y = a[7], w = a[8], h = a[9], n = ALEN(a[3]);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int o = off + j * scan + i; if (o < 0 || o >= n) continue;
        int s = (y + j) * stride + x + i;
        out[o] = (int32_t)(((al ? (uint32_t)al[s] : 255u) << 24) | rgb888(p[s]));
    }
}

/* ---------------------------------------------------------------- text */
static const FontData *fd(int idx) { return &fp_fonts[(idx >= 0 && idx < 6) ? idx : 1]; }
static inline const Glyph *glyph(const FontData *f, unsigned ch) { if (ch < 32 || ch > 255) ch = '?'; return &f->g[ch - 32]; }
static uint16_t *str_chars(ref_t s, int *n) { *n = (int)OW(s)[vm.fld_str_count]; return (uint16_t *)(OW(OW(s)[vm.fld_str_value]) + 2); }

/* text(dst,stride,cx0,cy0,cx1,cy1, font, String s, off, len, x, y(top), color) */
static void g_text(slot_t *a) {
    NPE(a[0]); NPE(a[7]);
    px_t *dst = ARR16(a[0]); int dstr = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    const FontData *f = fd(a[6]); int n; uint16_t *ch = str_chars(a[7], &n);
    int off = a[8], len = a[9], x = a[10], y = a[11]; px_t c = (px_t)a[12];
    if (off < 0 || len < 0 || off + len > n) { vm_throw("java/lang/StringIndexOutOfBoundsException", NULL); return; }
    for (int i = 0; i < len; i++) {
        const Glyph *g = glyph(f, ch[off + i]);
        if (g->w) {
            int gx = x + g->xo, gy = y + g->yo, bs = (g->w + 7) >> 3; const uint8_t *b = f->bits + g->off;
            for (int r = 0; r < g->h; r++) {
                int yy = gy + r; if (yy < cy0 || yy >= cy1) continue;
                for (int k = 0; k < g->w; k++) {
                    int xx = gx + k; if (xx < cx0 || xx >= cx1) continue;
                    if (b[r * bs + (k >> 3)] & (0x80 >> (k & 7))) dst[yy * dstr + xx] = c;
                }
            }
        }
        x += g->adv;
    }
}
static void g_stringWidth(slot_t *a) {
    NPE(a[1]);
    const FontData *f = fd(a[0]); int n; uint16_t *ch = str_chars(a[1], &n); int off = a[2], len = a[3], w = 0;
    if (off < 0 || len < 0 || off + len > n) { vm_throw("java/lang/StringIndexOutOfBoundsException", NULL); return; }
    for (int i = 0; i < len; i++) w += glyph(f, ch[off + i])->adv;
    a[0] = w;
}
static void g_charWidth(slot_t *a) { a[0] = glyph(fd(a[0]), (unsigned)a[1])->adv; }
static void g_fontInfo(slot_t *a) { const FontData *f = fd(a[0]); a[0] = a[1] == 0 ? f->height : f->ascent; }

/* ---------------------------------------------------------------- PNG */
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
typedef struct { uint32_t w, h; int depth, ctype, interlace, alpha; uint8_t pal[256][3], trns[256]; int ntrns, npal; int key, kr, kg, kb; int haskey; int nidat; uint32_t idatsum; } Png;
static int png_parse(Png *P, const uint8_t *d, uint32_t n) {
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
    if (n < 33 || memcmp(d, sig, 8)) return 0;
    memset(P, 0, sizeof *P);
    uint32_t p = 8;
    while (p + 12 <= n) {
        uint32_t len = be32(d + p); const uint8_t *t = d + p + 4, *c = d + p + 8;
        if (len > n || p + 12 + len > n) return 0;
        if (!memcmp(t, "IHDR", 4) && len >= 13) { P->w = be32(c); P->h = be32(c + 4); P->depth = c[8]; P->ctype = c[9]; P->interlace = c[12]; }
        else if (!memcmp(t, "PLTE", 4)) { P->npal = len / 3 > 256 ? 256 : len / 3; for (int i = 0; i < P->npal; i++) { P->pal[i][0] = c[i * 3]; P->pal[i][1] = c[i * 3 + 1]; P->pal[i][2] = c[i * 3 + 2]; } }
        else if (!memcmp(t, "tRNS", 4)) {
            if (P->ctype == 3) { P->ntrns = len > 256 ? 256 : len; memcpy(P->trns, c, P->ntrns); for (int i = 0; i < P->ntrns; i++) if (P->trns[i] != 255) P->alpha = 1; }
            else if (P->ctype == 0 && len >= 2) { P->key = c[0] << 8 | c[1]; P->haskey = 1; P->alpha = 1; }
            else if (P->ctype == 2 && len >= 6) { P->kr = c[0] << 8 | c[1]; P->kg = c[2] << 8 | c[3]; P->kb = c[4] << 8 | c[5]; P->haskey = 1; P->alpha = 1; }
        }
        else if (!memcmp(t, "IDAT", 4)) { P->nidat++; P->idatsum += len; }   /* any number of chunks: they are concatenated again at decode time */
        else if (!memcmp(t, "IEND", 4)) break;
        p += 12 + len;
    }
    if (P->ctype == 4 || P->ctype == 6) P->alpha = 1;
    return P->w && P->h && P->w <= 4096 && P->h <= 4096 && P->interlace <= 1 && P->nidat && (P->depth == 1 || P->depth == 2 || P->depth == 4 || P->depth == 8 || P->depth == 16);
}
int jpeg_info(const uint8_t *d, int len, int *w, int *h);
int jpeg_decode(const uint8_t *d, int len, uint16_t *pix, int w, int h);
static int is_jpeg(slot_t *a) { int off = a[1], len = a[2]; return off >= 0 && len >= 4 && off + len <= ALEN(a[0]) && ARR8(a[0])[off] == 0xff && ARR8(a[0])[off + 1] == 0xd8; }
static void g_pngInfo(slot_t *a) {
    NPE(a[0]); NPE(a[3]);
    if (is_jpeg(a)) { int w, h; int ok = jpeg_info(ARR8(a[0]) + a[1], a[2], &w, &h); if (ok) { int32_t *o = ARR32(a[3]); o[0] = w; o[1] = h; o[2] = 0; } a[0] = ok; return; }
    int off = a[1], len = a[2]; Png *P = malloc(sizeof(Png));
    if (!P) { a[0] = 0; return; }
    int ok = off >= 0 && len >= 0 && off + len <= ALEN(a[0]) && png_parse(P, ARR8(a[0]) + off, len);
    if (ok) { int32_t *o = ARR32(a[3]); o[0] = (int32_t)P->w; o[1] = (int32_t)P->h; o[2] = P->alpha; }
    free(P);
    a[0] = ok;
}
static void g_pngDecode(slot_t *a) {
    NPE(a[0]); NPE(a[3]);
    if (is_jpeg(a)) {
        int w, h, ok = jpeg_info(ARR8(a[0]) + a[1], a[2], &w, &h);
        a[0] = ok && ALEN(a[3]) >= w * h && jpeg_decode(ARR8(a[0]) + a[1], a[2], (uint16_t *)ARR16(a[3]), w, h);
        return;
    }
    int off = a[1], len = a[2]; Png *P = malloc(sizeof(Png)); uint8_t *raw = NULL, *z = NULL; int ok = 0; ref_t rref = 0;
    if (!P) { a[0] = 0; return; }
    if (off < 0 || len < 0 || off + len > ALEN(a[0]) || !png_parse(P, ARR8(a[0]) + off, len)) goto done;
    {
        int ch = P->ctype == 0 ? 1 : P->ctype == 2 ? 3 : P->ctype == 3 ? 1 : P->ctype == 4 ? 2 : 4;
        uint32_t w = P->w, h = P->h, bits = ch * P->depth, stride = (w * bits + 7) / 8, bpp = bits >= 8 ? bits / 8 : 1;
        if (ALEN(a[3]) < (int)(w * h) || (a[4] && P->alpha && ALEN(a[4]) < (int)(w * h))) goto done;
        static const uint8_t ax[7] = { 0, 4, 0, 2, 0, 1, 0 }, ay[7] = { 0, 0, 4, 0, 2, 0, 1 }, sx[7] = { 8, 8, 4, 4, 2, 2, 1 }, sy[7] = { 8, 8, 8, 4, 4, 2, 2 };
        int npass = P->interlace ? 7 : 1;
        uint32_t rawlen = 0;
        for (int ps = 0; ps < npass; ps++) {
            uint32_t pw = npass == 1 ? w : (w + sx[ps] - 1 - ax[ps]) / sx[ps], ph = npass == 1 ? h : (h + sy[ps] - 1 - ay[ps]) / sy[ps];
            if (npass > 1 && (w <= ax[ps] || h <= ay[ps])) continue;
            rawlen += ((pw * bits + 7) / 8 + 1) * ph;
        }
        z = malloc(P->idatsum);
        if (plat_can_alloc(rawlen + 4096)) raw = malloc(rawlen);
        else {   /* big image and little C memory left: use the Java heap for the temporary buffer */
            rref = heap_alloc(class_array_by_name("[B"), (int)rawlen);
            if (rref) { root_push(&rref); raw = ARR8(rref); }
        }
        if (!z || !raw) goto done;
        uint32_t zp = 0;
        {   /* walk the chunks again and join the IDAT data (png_parse already checked the chunk lengths) */
            const uint8_t *d = ARR8(a[0]) + off; uint32_t q = 8, nn = (uint32_t)len;
            while (q + 12 <= nn) {
                uint32_t cl = be32(d + q);
                if (!memcmp(d + q + 4, "IDAT", 4)) { memcpy(z + zp, d + q + 8, cl); zp += cl; }
                else if (!memcmp(d + q + 4, "IEND", 4)) break;
                q += 12 + cl;
            }
        }
        if (zp < 6 || res_inflate(z + 2, zp - 2, raw, rawlen)) goto done;
        px_t *pix = ARR16(a[3]); uint8_t *al = (a[4] && P->alpha) ? ARR8(a[4]) : NULL;
        uint8_t *rp = raw;
        for (int ps = 0; ps < npass; ps++) {
            uint32_t pw = w, ph = h, x0 = 0, y0 = 0, dx = 1, dy = 1;
            if (npass > 1) {
                if (w <= ax[ps] || h <= ay[ps]) continue;
                x0 = ax[ps]; y0 = ay[ps]; dx = sx[ps]; dy = sy[ps];
                pw = (w + dx - 1 - x0) / dx; ph = (h + dy - 1 - y0) / dy;
            }
            uint32_t pstride = (pw * bits + 7) / 8;
            for (uint32_t y = 0; y < ph; y++) {
                uint8_t *row = rp + y * (pstride + 1) + 1, *prev = y ? row - (pstride + 1) : NULL; int ft = row[-1];
                for (uint32_t i = 0; i < pstride; i++) {
                    int x = i >= bpp ? row[i - bpp] : 0, b = prev ? prev[i] : 0, c = (prev && i >= bpp) ? prev[i - bpp] : 0, v = row[i];
                    switch (ft) {
                    case 1: v += x; break;
                    case 2: v += b; break;
                    case 3: v += (x + b) >> 1; break;
                    case 4: { int pp = x + b - c, pa = pp > x ? pp - x : x - pp, pb = pp > b ? pp - b : b - pp, pc = pp > c ? pp - c : c - pp;
                              v += (pa <= pb && pa <= pc) ? x : (pb <= pc ? b : c); break; }
                    }
                    row[i] = (uint8_t)v;
                }
                for (uint32_t x = 0; x < pw; x++) {
                    unsigned r, g, bl, aa = 255;
                    if (P->ctype == 3 || P->ctype == 0) {
                        unsigned v; int dep = P->depth;
                        if (dep == 8) v = row[x]; else if (dep == 16) v = row[x * 2];
                        else { unsigned per = 8 / dep; v = (row[x / per] >> (8 - dep - (x % per) * dep)) & ((1u << dep) - 1); }
                        if (P->ctype == 3) { r = P->pal[v][0]; g = P->pal[v][1]; bl = P->pal[v][2]; if ((int)v < P->ntrns) aa = P->trns[v]; }
                        else {
                            unsigned full = dep == 16 ? (unsigned)(row[x * 2] << 8 | row[x * 2 + 1]) : v;
                            if (dep < 8) v = v * 255 / ((1u << dep) - 1);
                            r = g = bl = v;
                            if (P->haskey && (int)full == P->key) aa = 0;
                        }
                    } else {
                        unsigned step = P->depth / 8; const uint8_t *q = row + x * ch * step;
                        if (P->ctype == 4) { r = g = bl = q[0]; aa = q[step]; }
                        else { r = q[0]; g = q[step]; bl = q[2 * step]; if (P->ctype == 6) aa = q[3 * step];
                               else if (P->haskey) {
                                   unsigned fr = step == 2 ? (q[0] << 8 | q[1]) : q[0], fg = step == 2 ? (q[2] << 8 | q[3]) : q[step], fb_ = step == 2 ? (q[4] << 8 | q[5]) : q[2 * step];
                                   if ((int)fr == P->kr && (int)fg == P->kg && (int)fb_ == P->kb) aa = 0; } }
                    }
                    uint32_t o = (y0 + y * dy) * w + x0 + x * dx;
                    pix[o] = rgb565(r << 16 | g << 8 | bl);
                    if (al) al[o] = (uint8_t)aa;
                }
            }
            rp += (pstride + 1) * ph;
        }
        ok = 1;
    }
done:
    free(z); if (rref) root_pop(1); else free(raw); free(P);
    a[0] = ok;
}

/* ---------------------------------------------------------------- screen */
uint64_t gfx_last_present;
int gfx_midlet_w = 240, gfx_midlet_h = 320, gfx_scale_mode = 1, gfx_fps_log = 0;
uint64_t plat_time_ms(void);
static void g_screenW(slot_t *a) { a[0] = gfx_midlet_w; }
static void g_screenH(slot_t *a) { a[0] = gfx_midlet_h; }
int gfx_lcd_w = 240, gfx_lcd_h = 320;   /* the LCD's own size as the game sees it (after draw_direction), for the system screens */
static void g_lcdW(slot_t *a) { a[0] = gfx_lcd_w; }
static void g_lcdH(slot_t *a) { a[0] = gfx_lcd_h; }

int gfx_soft_rot = 0;   /* 0..3: picture is stored turned in the framebuffer (draw_direction), LCD/platform untouched */
static int last_geo[7];
extern unsigned pf_pres_ms, pf_pres_n, pf_idle_ms, pf_gc_ms, pf_n3_ms;
static int present_core2(px_t *src, int sw, int sh, int srclen);
static int present_core(px_t *src, int sw, int sh, int srclen) { uint64_t t = plat_time_ms(); int r = present_core2(src, sw, sh, srclen); pf_pres_ms += (unsigned)(plat_time_ms() - t); pf_pres_n++; return r; }
static int present_core2(px_t *src, int sw, int sh, int srclen) {
    int fw, fh;
    int wt = plat_ready();
    if (wt > 0) return wt;
    px_t *fb = plat_fb(&fw, &fh);
    int pw = fw, ph = fh, rot = gfx_soft_rot & 3;
    if (rot & 1) { fw = ph; fh = pw; }      /* the game sees the turned screen */
    if (!fb || sw <= 0 || sh <= 0 || srclen < sw * sh) return 0;
    int dw, dh;
    switch (gfx_scale_mode) {
    case 0: dw = sw; dh = sh; break;
    case 3: dw = fw; dh = fh; break;
    case 2: { int k = fw / sw < fh / sh ? fw / sw : fh / sh; if (k < 1) k = 1; dw = sw * k; dh = sh * k; break; }
    default:
        if ((int64_t)fw * sh <= (int64_t)fh * sw) { dw = fw; dh = (int)((int64_t)sh * fw / sw); } else { dh = fh; dw = (int)((int64_t)sw * fh / sh); }
    }
    int ox = (fw - dw) / 2, oy = (fh - dh) / 2;
    int geo[7] = { fw, fh, dw, dh, sw, sh, rot };
    if (memcmp(geo, last_geo, sizeof geo)) { memset(fb, 0, (size_t)fw * fh * 2); memcpy(last_geo, geo, sizeof geo); }
    if (rot) {
        /* Walk the panel in its own scan order (left to right, top to bottom) and fetch the source pixel
           that belongs there, so the picture is written in the same direction the LCD refreshes. */
        static int16_t xm[1024], ym[1024];
        if (fw > 1024 || fh > 1024) return 0;
        for (int v = 0; v < fw; v++) xm[v] = (int16_t)((v >= ox && v < ox + dw) ? (int64_t)(v - ox) * sw / dw : -1);
        for (int v = 0; v < fh; v++) ym[v] = (int16_t)((v >= oy && v < oy + dh) ? (int64_t)(v - oy) * sh / dh : -1);
        for (int py = 0; py < ph; py++) {
            px_t *drow = fb + py * pw;
            if (rot == 1) { int sx = xm[py]; if (sx < 0) continue;
                for (int px = 0; px < pw; px++) { int sy = ym[fh - 1 - px]; if (sy >= 0) drow[px] = src[sy * sw + sx]; } }
            else if (rot == 3) { int sx = xm[fw - 1 - py]; if (sx < 0) continue;
                for (int px = 0; px < pw; px++) { int sy = ym[px]; if (sy >= 0) drow[px] = src[sy * sw + sx]; } }
            else { int sy = ym[fh - 1 - py]; if (sy < 0) continue; const px_t *srow = src + sy * sw;
                for (int px = 0; px < pw; px++) { int sx = xm[fw - 1 - px]; if (sx >= 0) drow[px] = srow[sx]; } }
        }
        goto flip;
    }
    static int16_t xmap[1024];
    int x0 = ox < 0 ? 0 : ox, x1 = ox + dw > fw ? fw : ox + dw, y0 = oy < 0 ? 0 : oy, y1 = oy + dh > fh ? fh : oy + dh;
    if (x1 - x0 > 1024) x1 = x0 + 1024;
    for (int x = x0; x < x1; x++) xmap[x - x0] = (int16_t)((int64_t)(x - ox) * sw / dw);
    int prev_sy = -1; px_t *prev_row = NULL;
    for (int y = y0; y < y1; y++) {
        int sy = (int)((int64_t)(y - oy) * sh / dh); px_t *drow = fb + y * fw + x0;
        if (sy == prev_sy && prev_row) { memcpy(drow, prev_row, (size_t)(x1 - x0) * 2); }
        else {
            const px_t *srow = src + sy * sw;
            if (dw == sw) memcpy(drow, srow + (x0 - ox), (size_t)(x1 - x0) * 2);
            else for (int x = 0; x < x1 - x0; x++) drow[x] = srow[xmap[x]];
        }
        prev_sy = sy; prev_row = drow;
    }
flip:
    m3g_cap_frame();
    plat_flip();
    if (gfx_fps_log) {
        static uint64_t t0; static int n;
        uint64_t t = plat_time_ms(); n++; gfx_last_present = t;
        if (!t0) t0 = t;
        if (t - t0 >= 5000) { printf("[fpjvm] %d frames in %d ms = %d.%d fps, heap free %u KB", n, (int)(t - t0), (int)(n * 1000 / (t - t0)), (int)(n * 10000 / (t - t0) % 10), (unsigned)(heap_free_bytes() >> 10));
        { static unsigned l_i, l_g, l_n; unsigned ci = pf_idle_ms, cg = pf_gc_ms, cn = pf_n3_ms; printf("  | per window: idle %u ms, GC %u ms, N3.render %u ms", ci - l_i, cg - l_g, cn - l_n); l_i = ci; l_g = cg; l_n = cn; }
        { extern int swap_on; extern unsigned swap_stats(unsigned *, unsigned *); if (swap_on) { unsigned r, rk, e = swap_stats(&r, &rk); printf("  | swap: %u evicted, %u restored (%u KB)", e, r, rk); } }
        printf("\n"); fflush(stdout);
#ifdef JZ_PROF
        { extern void jz_report(void); static int snaps; if (n <= 4 && t - t0 >= 12000 && snaps < 4) { snaps++; printf("[prof] --- snapshot after a slow window (loading?) ---\n"); jz_report(); fflush(stdout); } }
#endif
        t0 = t; n = 0; }
    }
    return 0;
}
int gfx_present_buf(uint16_t *src, int sw, int sh) { return present_core(src, sw, sh, sw * sh); }
static void g_present(slot_t *a) {
    NPE(a[0]);
    a[0] = present_core(ARR16(a[0]), a[1], a[2], (int)ALEN(a[0]));
}

/* ---------------------------------------------------------------- keys */
static int map_key(int raw) {
    if (raw >= 0x30 && raw <= 0x39) return raw;
    switch (raw) {
    case 0x04: return -1; case 0x05: return -2; case 0x06: return -3; case 0x07: return -4;
    case 0x0d: return -5; case 0x08: return -6; case 0x09: return -7; case 0x01: return -10;
    case 0x2a: return 42; case 0x23: return 35;
    }
    return 0;
}
int gfx_diag_keys = 0;   /* keys 1/3/7/9 act as the diagonal pairs UP+LEFT, UP+RIGHT, DOWN+LEFT, DOWN+RIGHT */
static int key_pend[2], key_npend;
static void g_pollKey(slot_t *a) {
    int raw, down;
    if (key_npend) { a[0] = key_pend[--key_npend]; return; }
    while (plat_key_poll(&raw, &down)) {
        int k = map_key(raw);
        if (!k) continue;
        if (gfx_dump_poly && k == 0x30) { if (down) { char pth[260]; snprintf(pth, sizeof pth, "%spolydump.txt", fs_dir); gfx_dump_write(pth); m3g_cap_arm(); } else m3g_cap_stop(); }
        if (gfx_diag_keys && (k == 0x31 || k == 0x33 || k == 0x37 || k == 0x39)) {
            int v = k == 0x31 || k == 0x33 ? -1 : -2;            /* up for 1,3  down for 7,9 */
            int h = k == 0x31 || k == 0x37 ? -3 : -4;            /* left for 1,7  right for 3,9 */
            key_pend[0] = ((h + 512) << 1) | (down ? 1 : 0);
            a[0] = ((v + 512) << 1) | (down ? 1 : 0);
            key_npend = 1;
            return;
        }
        a[0] = ((k + 512) << 1) | (down ? 1 : 0);
        return;
    }
    a[0] = -1;
}


/* ---------------------------------------------------------------- saved data files */
static int fs_path(ref_t name, char *out, int cap) {
    char nm[200], lg[72];
    if (!name) return 0;
    str_to_utf8(name, nm, sizeof nm);
    if (fs_83) {
        /* FAT card: long names; but keep using a file an older version wrote under an 8.3 name */
        char sh[16], old[300]; FILE *t;
        fs_longname(nm, lg);
        snprintf(out, cap, "%s%s%s.rms", fs_dir, fs_prefix, lg);
        if ((t = fopen(out, "rb"))) { fclose(t); return 1; }
        fs_short83(nm, sh);
        snprintf(old, sizeof old, "%s%s%s.rms", fs_dir, fs_prefix, sh);
        if ((t = fopen(old, "rb"))) { fclose(t); snprintf(out, cap, "%s", old); }
    }
    else snprintf(out, cap, "%s%s%s.rms", fs_dir, fs_prefix, nm);
    return 1;
}
static void g_fsRead(slot_t *a) {
    char path[300];
    if (!fs_path(a[0], path, sizeof path)) { a[0] = 0; return; }
    FILE *f = fopen(path, "rb");
    if (!f) { a[0] = 0; return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); a[0] = 0; return; }   /* empty file = deleted store */
    ref_t arr = heap_alloc(vm.prim_arr[T_BYTE], (int)n);
    if (!arr) { fclose(f); vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    size_t got = fread(OW(arr) + 2, 1, n, f);
    fclose(f);
    a[0] = got == (size_t)n ? arr : 0;
}
static void g_fsWrite(slot_t *a) {
    char path[300];
    if (!fs_path(a[0], path, sizeof path) || !a[1]) { a[0] = 0; return; }
    FILE *f = fopen(path, "wb");
    if (!f) { a[0] = 0; return; }
    int n = ALEN(a[1]);
    int ok = fwrite(OW(a[1]) + 2, 1, n, f) == (size_t)n;
    fclose(f);
    a[0] = ok;
}
static void g_fsDelete(slot_t *a) {
    char path[300];
    if (!fs_path(a[0], path, sizeof path)) { a[0] = 0; return; }
    FILE *f = fopen(path, "wb");   /* portable delete: truncate to empty */
    if (f) fclose(f);
    a[0] = f != NULL;
}
static void g_fsExists(slot_t *a) {
    char path[300];
    if (!fs_path(a[0], path, sizeof path)) { a[0] = 0; return; }
    FILE *f = fopen(path, "rb");
    if (!f) { a[0] = 0; return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fclose(f);
    a[0] = n > 0;
}


/* ---- optional swap file: immutable Images (decoded PNGs) are moved out of the Java heap when it runs full ---- */
int swap_on = 0; char swap_path[96] = "fpjvm.swp"; uint32_t swap_cap = 4096u * 1024;
static FILE *swf, *swr; static int sw_dirty; static uint32_t swf_end, swf_nev, swf_nrest, swf_restkb; static int swf_bad;
static int32_t sw_prev1, sw_prev2;   /* Image.clock at the start of the last two frames: pictures used since then are the working set */
static Class *img_cls; static int f_w, f_h, f_pix, f_alpha, f_mut, f_swp, f_lru, f_swa;
typedef struct { ref_t o; int32_t lru; uint32_t sz; } swcand;
static swcand sw_c[192]; static int sw_n; static int32_t sw_max;
static void sw_scan(ref_t r, void *u) {
    uint32_t *o = OW(r); (void)u;
    if (R2P(o[0]) != (void *)img_cls) return;
    if ((int32_t)o[f_lru] > sw_max) sw_max = (int32_t)o[f_lru];
    if (!o[f_pix] || !o[f_lru] || (o[f_mut] & 0xff) || sw_n >= 192) return;
    { uint32_t n = o[f_w] * o[f_h]; if (n < 128) return;
      sw_c[sw_n].o = r; sw_c[sw_n].lru = (int32_t)o[f_lru]; sw_c[sw_n].sz = n * 2 + (o[f_alpha] ? n : 0); sw_n++; }
}
static int swap_evict(uint32_t need) {
    uint32_t freed = 0, goal = need > 32768 ? need : 32768;
    if (!swap_on || swf_bad) return 0;
    if (!img_cls) {
        Field *f; img_cls = class_find("javax/microedition/lcdui/Image");
        if (!img_cls) { swf_bad = 1; return 0; }
#define FL(v, n, d) f = class_find_field(img_cls, n, d); if (!f) { swf_bad = 1; return 0; } v = f->slot;
        FL(f_w, "w", "I") FL(f_h, "h", "I") FL(f_pix, "pix", "[S") FL(f_alpha, "alpha", "[B") FL(f_mut, "mutable", "Z")
        FL(f_swp, "swp", "I") FL(f_lru, "lru", "I") FL(f_swa, "swa", "I")
    }
    if (!swf) {
        swf = fopen(swap_path, "w+b");
        if (!swf) { swf_bad = 1; fprintf(stderr, "[swap] cannot create %s\n", swap_path); return 0; }
        fprintf(stderr, "[swap] enabled: %s, up to %u KB\n", swap_path, swap_cap >> 10);
    }
    sw_n = 0; sw_max = 0; heap_each(sw_scan, NULL);
    while (freed < goal) {
        int best = -1, i, pass;
        /* least recently used first; pictures drawn in the last two frames go only when nothing older is left */
        for (pass = 0; pass < 3 && best < 0; pass++) {
            int32_t thr = pass == 0 ? sw_prev2 : pass == 1 ? sw_prev1 : sw_max - 3;
            for (i = 0; i < sw_n; i++)
                if (sw_c[i].o && sw_c[i].lru <= thr && (best < 0 || sw_c[i].lru < sw_c[best].lru)) best = i;
        }
        if (best < 0) break;
        { uint32_t *o = OW(sw_c[best].o); uint32_t n = o[f_w] * o[f_h], hasa = o[f_alpha] != 0;
          sw_c[best].o = 0;
          if (!o[f_swp]) {
              uint32_t tot = n * 2 + (hasa ? n : 0);
              if (swf_end + tot > swap_cap) continue;
              fseek(swf, swf_end, SEEK_SET);
              if (fwrite(ARR16(o[f_pix]), 2, n, swf) != n || (hasa && fwrite(ARR8(o[f_alpha]), 1, n, swf) != n)) {
                  fprintf(stderr, "[swap] write failed, disabled\n"); swf_bad = 1; break; }
              o[f_swp] = swf_end + 1; o[f_swa] = hasa; swf_end += tot; sw_dirty = 1;
          }
          o[f_pix] = 0; o[f_alpha] = 0; freed += n * 2 + (hasa ? n : 0); swf_nev++; }
    }
    return freed > 0;
}
static void g_swapRead(slot_t *a) {
    uint32_t off = (uint32_t)a[0]; ref_t p = a[1], al = a[2];
    uint32_t n = (uint32_t)ALEN(p);
    if (!swf) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    /* a file opened for writing may not be readable through the same handle (the USB file service refuses it): fall back to a second, read-only handle */
    {
        int ok = 0;
        if (fseek(swf, off, SEEK_SET) == 0 && fread(ARR16(p), 2, n, swf) == n && (!al || fread(ARR8(al), 1, n, swf) == n)) ok = 1;
        if (!ok) {
            fflush(swf);
            /* the USB file service keeps the tail of a written file in its own buffer until the handle is closed, so a second handle sees a short file:
               close the write handle (that flushes it on the host) and continue writing in append mode */
            if (sw_dirty) {
                fclose(swf); swf = fopen(swap_path, "ab");
                if (swr) { fclose(swr); swr = NULL; }
                sw_dirty = 0;
                if (!swf) { swf_bad = 1; fprintf(stderr, "[swap] cannot reopen %s\n", swap_path); vm_throw("java/lang/OutOfMemoryError", NULL); return; }
            }
            if (!swr) swr = fopen(swap_path, "rb");
            if (swr && fseek(swr, off, SEEK_SET) == 0 && fread(ARR16(p), 2, n, swr) == n && (!al || fread(ARR8(al), 1, n, swr) == n)) ok = 1;
        }
        if (!ok) { fprintf(stderr, "[swap] read failed at %u\n", off); vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    }
    swf_nrest++; swf_restkb += (n * (al ? 3 : 2)) >> 10;
}
static void g_swapFrame(slot_t *a) { sw_prev2 = sw_prev1; sw_prev1 = (int32_t)a[0]; }
unsigned swap_stats(unsigned *rest, unsigned *restkb) { unsigned e = swf_nev; *rest = swf_nrest; *restkb = swf_restkb; swf_nev = 0; swf_nrest = 0; swf_restkb = 0; return e; }
void swap_setup(void) { if (swap_on) heap_evict_hook = swap_evict; }

struct { const char *key; native_fn fn; } gfx_natives[] = {
    { "javax/microedition/lcdui/Gfx.swapRead(I[S[B)V", g_swapRead },
    { "javax/microedition/lcdui/Gfx.swapFrame(I)V", g_swapFrame },
#define G "javax/microedition/lcdui/Gfx."
    { G "region(Ljavax/microedition/lcdui/Graphics;Ljavax/microedition/lcdui/Image;IIIIIIIII)I", g_region },
    { G "fillRect([SIIIIII)V", g_fillRect },
    { G "line([SIIIIIIIIIII)V", g_line },
    { G "tri([SIIIIIIIIIIII)V", g_tri },
    { G "tri2([SIIIIIIIIIIII)V", g_tri2 },
    { G "alpha(I)V", g_alpha },
    { G "poly([SIIIII[II[IIIIII)V", g_poly },
    { G "arc([SIIIIIIIIIIIII)V", g_arc },
    { G "blit([SIIIII[SI[BIIIIIII)V", g_blit },
    { G "drawRGB([SIIIII[IIIIIIII)V", g_drawRGB },
    { G "getRGB([S[BI[IIIIIII)V", g_getRGB },
    { G "text([SIIIIIILjava/lang/String;IIIII)V", g_text },
    { G "stringWidth(ILjava/lang/String;II)I", g_stringWidth },
    { G "charWidth(II)I", g_charWidth },
    { G "fontInfo(II)I", g_fontInfo },
    { G "pngInfo([BII[I)I", g_pngInfo },
    { G "pngDecode([BII[S[B)I", g_pngDecode },
    { G "present([SII)I", g_present },
    { G "pollKey()I", g_pollKey },
    { G "screenW()I", g_screenW },
    { G "lcdW()I", g_lcdW },
    { G "lcdH()I", g_lcdH },
    { G "screenH()I", g_screenH },
#undef G
    { "javax/microedition/rms/Fs.read(Ljava/lang/String;)[B", g_fsRead },
    { "javax/microedition/rms/Fs.write(Ljava/lang/String;[B)Z", g_fsWrite },
    { "javax/microedition/rms/Fs.delete(Ljava/lang/String;)Z", g_fsDelete },
    { "javax/microedition/rms/Fs.exists(Ljava/lang/String;)Z", g_fsExists },
    { NULL, NULL }
};
