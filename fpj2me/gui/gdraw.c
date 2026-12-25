#include <string.h>
#include "gdraw.h"
#include "../fontdata.h"

#define C565(c) ((uint16_t)((((c) >> 19) & 31) << 11 | (((c) >> 10) & 63) << 5 | (((c) >> 3) & 31)))
static inline uint32_t from565(uint16_t p) { uint32_t r = p >> 11, gg = (p >> 5) & 63, b = p & 31; return (r << 3 | r >> 2) << 16 | (gg << 2 | gg >> 4) << 8 | (b << 3 | b >> 2); }
uint32_t gd_mix(uint32_t a, uint32_t b, int t) {
	uint32_t r = (((a >> 16) & 255) * (255 - t) + ((b >> 16) & 255) * t) / 255;
	uint32_t g = (((a >> 8) & 255) * (255 - t) + ((b >> 8) & 255) * t) / 255;
	uint32_t bl = ((a & 255) * (255 - t) + (b & 255) * t) / 255;
	return r << 16 | g << 8 | bl;
}
void gd_init(gd_t *g, uint16_t *px, int w, int h) { g->px = px; g->w = w; g->h = h; gd_unclip(g); }
void gd_unclip(gd_t *g) { g->cx0 = g->cy0 = 0; g->cx1 = g->w; g->cy1 = g->h; }
void gd_clip(gd_t *g, int x, int y, int w, int h) {
	g->cx0 = x < 0 ? 0 : x; g->cy0 = y < 0 ? 0 : y;
	g->cx1 = x + w > g->w ? g->w : x + w; g->cy1 = y + h > g->h ? g->h : y + h;
}
static inline void put(gd_t *g, int x, int y, uint32_t c) { if (x >= g->cx0 && x < g->cx1 && y >= g->cy0 && y < g->cy1) g->px[y * g->w + x] = C565(c); }
static inline void blend(gd_t *g, int x, int y, uint32_t c, int a) {      /* a 0..255 */
	if (a <= 0 || x < g->cx0 || x >= g->cx1 || y < g->cy0 || y >= g->cy1) return;
	if (a >= 255) { g->px[y * g->w + x] = C565(c); return; }
	g->px[y * g->w + x] = C565(gd_mix(from565(g->px[y * g->w + x]), c, a));
}
void gd_rect(gd_t *g, int x, int y, int w, int h, uint32_t c) {
	int x0 = x < g->cx0 ? g->cx0 : x, y0 = y < g->cy0 ? g->cy0 : y, x1 = x + w > g->cx1 ? g->cx1 : x + w, y1 = y + h > g->cy1 ? g->cy1 : y + h;
	uint16_t v = C565(c);
	for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) g->px[j * g->w + i] = v;
}
void gd_rect_a(gd_t *g, int x, int y, int w, int h, uint32_t c, int a) {
	for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) blend(g, i, j, c, a);
}
static unsigned isqrt(unsigned v) { unsigned r = 0, b = 1u << 30; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
/* coverage 0..255 of pixel (px,py) of a corner whose circle centre is (cx,cy), radius r (all in 1/2 pixel units to centre the sample) */
static int corner_cov(int dx, int dy, int r) {      /* dx,dy = distance of the pixel centre from the circle centre, in pixels (can be fractional via *2) */
	unsigned d = isqrt((unsigned)(dx * dx + dy * dy) * 64u);          /* distance * 16 *... dx,dy in half pixels: *64 -> sqrt = dist*8*2 = 16 * pixels */
	int edge = r * 16 + 8;                                             /* radius in 1/16 px, a little out so the outline is not thin */
	int c = (edge - (int)d) * 16 + 128;
	return c < 0 ? 0 : c > 255 ? 255 : c;
}
static void rr(gd_t *g, int x, int y, int w, int h, int r, uint32_t c, int alpha) {
	if (r * 2 > w) r = w / 2; if (r * 2 > h) r = h / 2; if (r < 0) r = 0;
	for (int j = 0; j < h; j++) {
		int ly = y + j; if (ly < g->cy0 || ly >= g->cy1) continue;
		for (int i = 0; i < w; i++) {
			int lx = x + i, a = alpha;
			if (lx < g->cx0 || lx >= g->cx1) continue;
			if (r) {
				int dx = -1, dy = -1;
				if (i < r) dx = r - i; else if (i >= w - r) dx = i - (w - r) + 1;
				if (j < r) dy = r - j; else if (j >= h - r) dy = j - (h - r) + 1;
				if (dx >= 0 && dy >= 0) a = a * corner_cov(dx * 2 - 1, dy * 2 - 1, r) / 255;
			}
			blend(g, lx, ly, c, a);
		}
	}
}
void gd_rrect(gd_t *g, int x, int y, int w, int h, int r, uint32_t c) { rr(g, x, y, w, h, r, c, 255); }
void gd_rrect_a(gd_t *g, int x, int y, int w, int h, int r, uint32_t c, int a) { rr(g, x, y, w, h, r, c, a); }
void gd_rframe(gd_t *g, int x, int y, int w, int h, int r, uint32_t c) {
	/* outline = filled box minus a box one pixel smaller, cut out with the surrounding pixels kept */
	for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
		int edge = i == 0 || j == 0 || i == w - 1 || j == h - 1;
		int dx = -1, dy = -1, a = 255;
		if (r) { if (i < r) dx = r - i; else if (i >= w - r) dx = i - (w - r) + 1;
		         if (j < r) dy = r - j; else if (j >= h - r) dy = j - (h - r) + 1; }
		if (dx >= 0 && dy >= 0) {
			int o = corner_cov(dx * 2 - 1, dy * 2 - 1, r), in = corner_cov(dx * 2 - 1, dy * 2 - 1, r - 1);
			a = o - in; if (a < 0) a = 0;
		} else if (!edge) continue;
		blend(g, x + i, y + j, c, a);
	}
}
void gd_vgrad(gd_t *g, int x, int y, int w, int h, uint32_t c0, uint32_t c1) {
	for (int j = 0; j < h; j++) gd_rect(g, x, y + j, w, 1, gd_mix(c0, c1, h > 1 ? j * 255 / (h - 1) : 0));
}
void gd_shadow(gd_t *g, int x, int y, int w, int h, int r, int spread) {
	for (int s = spread; s >= 1; s--) rr(g, x - s + 1, y + 2, w + 2 * s - 2, h + s, r + s, 0x000000, 70 / spread);
}
/* ---- text */
int gd_font_h(int f) { return fp_fonts[f].height; }
static unsigned nextch(const char **s) {
	unsigned c = (unsigned char)**s; (*s)++;
	if (c < 0x80) return c;
	if ((c & 0xe0) == 0xc0 && **s) { unsigned d = (unsigned char)**s; (*s)++; return ((c & 31) << 6 | (d & 63)) < 256 ? ((c & 31) << 6 | (d & 63)) : '?'; }
	while ((**s & 0xc0) == 0x80) (*s)++;
	return '?';
}
int gd_text_w(int font, const char *s) {
	const FontData *f = &fp_fonts[font]; int w = 0;
	while (*s) { unsigned c = nextch(&s); if (c < 32) c = '?'; w += f->g[c - 32].adv; }
	return w;
}
int gd_text(gd_t *g, int font, int x, int y, const char *s, uint32_t col) {
	const FontData *f = &fp_fonts[font]; int x0 = x;
	while (*s) {
		unsigned ch = nextch(&s); const Glyph *gl; int bs;
		if (ch < 32) ch = '?';
		gl = &f->g[ch - 32]; bs = (gl->w + 7) >> 3;
		if (x + gl->adv > g->cx0 && x < g->cx1)
			for (int r = 0; r < gl->h; r++) for (int c = 0; c < gl->w; c++)
				if (f->bits[gl->off + r * bs + (c >> 3)] & (0x80 >> (c & 7))) put(g, x + gl->xo + c, y + gl->yo + r, col);
		x += gl->adv;
	}
	return x - x0;
}
int gd_text_fit(gd_t *g, int font, int x, int y, int maxw, const char *s, uint32_t c) {
	char b[160]; int n = 0, dots = gd_text_w(font, "...");
	if (gd_text_w(font, s) <= maxw) return gd_text(g, font, x, y, s, c);
	{ const char *p = s; int w = 0;
	  while (*p && n < (int)sizeof b - 4) { const char *q = p; unsigned ch = nextch(&p); int aw; if (ch < 32) ch = '?'; aw = fp_fonts[font].g[ch - 32].adv; if (w + aw + dots > maxw) { p = q; break; } w += aw; while (q < p) b[n++] = *q++; } }
	memcpy(b + n, "...", 4);
	return gd_text(g, font, x, y, b, c);
}
int gd_text_c(gd_t *g, int font, int cx, int y, int maxw, const char *s, uint32_t c) {
	int w = gd_text_w(font, s);
	if (w > maxw) return gd_text_fit(g, font, cx - maxw / 2, y, maxw, s, c);
	return gd_text(g, font, cx - w / 2, y, s, c);
}
/* ---- image */
void gd_image(gd_t *g, int x, int y, int w, int h, const uint16_t *src, const uint8_t *alpha, int sw, int sh) {
	int r = w / 6;
	if (w <= 0 || h <= 0) return;
	for (int j = 0; j < h; j++) {
		int sy = j * sh / h;
		for (int i = 0; i < w; i++) {
			int sx = i * sw / w, a = alpha ? alpha[sy * sw + sx] : 255, dx = -1, dy = -1;
			if (r) { if (i < r) dx = r - i; else if (i >= w - r) dx = i - (w - r) + 1;
			         if (j < r) dy = r - j; else if (j >= h - r) dy = j - (h - r) + 1; }
			if (dx >= 0 && dy >= 0) a = a * corner_cov(dx * 2 - 1, dy * 2 - 1, r) / 255;
			blend(g, x + i, y + j, from565(src[sy * sw + sx]), a);
		}
	}
}
