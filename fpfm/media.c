/* Image viewer and silent video player: JPEG/BMP images, MJPEG-AVI, MP4/3GP (H.264 baseline). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "plat.h"
#include "media.h"
#include "png.h"
#include "h263.h"
#include "sysinfo.h"
#include "audio.h"
extern void (*audio_trace)(const char *stage);
#include "tjpgd.h"
#include "h264bsd_decoder.h"

static char errbuf[96];
const char *media_error(void) { return errbuf; }
static int fail(const char *m) { snprintf(errbuf, sizeof errbuf, "%s", m); return -2; }

static const uint8_t font8x16[][16] = {
#include "font8x16.h"
};

static int ext_is(const char *name, const char *ext) {
	size_t n = strlen(name), e = strlen(ext), i;
	if (n < e + 1 || name[n - e - 1] != '.') return 0;
	for (i = 0; i < e; i++) { char c = name[n - e + i]; if (c >= 'A' && c <= 'Z') c += 32; if (c != ext[i]) return 0; }
	return 1;
}
int media_kind(const char *name) {
	if (ext_is(name, "jpg") || ext_is(name, "jpeg") || ext_is(name, "bmp") || ext_is(name, "png") || ext_is(name, "gif")) return 1;
	if (ext_is(name, "avi") || ext_is(name, "mp4") || ext_is(name, "3gp") || ext_is(name, "m4v") || ext_is(name, "mov") || ext_is(name, "3g2")) return 2;
	if (ext_is(name, "mp3") || ext_is(name, "m4a") || ext_is(name, "aac") || ext_is(name, "wav") || ext_is(name, "ogg") || ext_is(name, "oga") ||
		ext_is(name, "flac") || ext_is(name, "opus") || ext_is(name, "mp2")) return 3;
	return 0;
}

/* ------------------------------------------------------------ screen output */
static uint16_t *fb; static int SW, SH;
static int16_t umap[1024], vmap[1024];
static int map_key[6], dst_w, dst_h, dst_x, dst_y;

static void geometry(int sw, int sh, int rot) {
	int dispw = rot ? sh : sw, disph = rot ? sw : sh, i;
	int key[6] = { sw, sh, rot, SW, SH, 1 };
	if (!memcmp(key, map_key, sizeof key)) return;
	memcpy(map_key, key, sizeof key);
	dst_w = SW; dst_h = disph * SW / dispw;
	if (dst_h > SH) { dst_h = SH; dst_w = dispw * SH / disph; }
	if (dst_w < 1) dst_w = 1;
	if (dst_h < 1) dst_h = 1;
	dst_x = (SW - dst_w) / 2; dst_y = (SH - dst_h) / 2;
	for (i = 0; i < dst_w; i++) umap[i] = (int16_t)(i * dispw / dst_w);
	for (i = 0; i < dst_h; i++) vmap[i] = (int16_t)(i * disph / dst_h);
}

typedef struct {
	int sw, sh;
	const uint16_t *rgb; int rgbs;             /* RGB565 source ... */
	const uint8_t *y, *u, *v; int ys, uvs;     /* ... or planar YUV 4:2:0 */
} src_t;

static int32_t t_y[256], t_rv[256], t_gu[256], t_gv[256], t_bu[256]; static int t_ready;
static uint16_t c_r[1024], c_g[1024], c_b[1024];     /* clamp + 565 packing, index = value + 256 */
static void yuv_prep(void) {
	int i;
	for (i = 0; i < 256; i++) {
		t_y[i] = 298 * (i - 16) + 128; t_rv[i] = 409 * (i - 128); t_gu[i] = -100 * (i - 128);
		t_gv[i] = -208 * (i - 128); t_bu[i] = 516 * (i - 128);
	}
	for (i = 0; i < 1024; i++) {
		int v = i - 256; if (v < 0) v = 0; if (v > 255) v = 255;
		c_r[i] = (uint16_t)((v & 0xf8) << 8); c_g[i] = (uint16_t)((v & 0xfc) << 3); c_b[i] = (uint16_t)(v >> 3);
	}
	t_ready = 1;
}
/* draw the source into the screen rectangle (letterboxed); rot: 0 none, 1 = 90 cw, 2 = 90 ccw */
static void render(const src_t *s, int rot) {
	int dx, dy;
	geometry(s->sw, s->sh, rot);
	if (!t_ready) yuv_prep();
	if (rot == 0) {
		for (dy = 0; dy < dst_h; dy++) {
			uint16_t *o = fb + (dst_y + dy) * SW + dst_x;
			int sy = vmap[dy];
			if (s->rgb) {
				const uint16_t *row = s->rgb + sy * s->rgbs;
				for (dx = 0; dx < dst_w; dx++) o[dx] = row[umap[dx]];
			} else {
				const uint8_t *yr = s->y + sy * s->ys, *ur = s->u + (sy >> 1) * s->uvs, *vr = s->v + (sy >> 1) * s->uvs;
				int lc = -1, rv = 0, gg = 0, bu = 0;
				for (dx = 0; dx < dst_w; dx++) {
					int sx = umap[dx], cx = sx >> 1, c;
					if (cx != lc) { lc = cx; rv = t_rv[vr[cx]] + 256 * 256; bu = t_bu[ur[cx]] + 256 * 256; gg = t_gu[ur[cx]] + t_gv[vr[cx]] + 256 * 256; }
					c = t_y[yr[sx]];
					o[dx] = c_r[(c + rv) >> 8] | c_g[(c + gg) >> 8] | c_b[(c + bu) >> 8];
				}
			}
		}
		return;
	}
	/* rotated: outer loop over source rows (sequential reads), inner loop writes a column */
	{
		static int16_t xm[1024];
		for (dy = 0; dy < dst_h; dy++) xm[dy] = rot == 1 ? vmap[dy] : (int16_t)(s->sw - 1 - vmap[dy]);
		for (dx = 0; dx < dst_w; dx++) {
			int sy = rot == 1 ? s->sh - 1 - umap[dx] : umap[dx];
			uint16_t *o = fb + dst_y * SW + dst_x + dx;
			if (s->rgb) {
				const uint16_t *row = s->rgb + sy * s->rgbs;
				for (dy = 0; dy < dst_h; dy++, o += SW) *o = row[xm[dy]];
			} else {
				const uint8_t *yr = s->y + sy * s->ys, *ur = s->u + (sy >> 1) * s->uvs, *vr = s->v + (sy >> 1) * s->uvs;
				int lc = -1, rv = 0, gg = 0, bu = 0;
				for (dy = 0; dy < dst_h; dy++, o += SW) {
					int sx = xm[dy], cx = sx >> 1, c;
					if (cx != lc) { lc = cx; rv = t_rv[vr[cx]] + 256 * 256; bu = t_bu[ur[cx]] + 256 * 256; gg = t_gu[ur[cx]] + t_gv[vr[cx]] + 256 * 256; }
					c = t_y[yr[sx]];
					*o = c_r[(c + rv) >> 8] | c_g[(c + gg) >> 8] | c_b[(c + bu) >> 8];
				}
			}
		}
	}
}
static void clear_screen(void) { memset(fb, 0, (size_t)SW * SH * 2); }

static void text(int x, int y, const char *s, uint16_t fg, uint16_t bg) {
	for (; *s && x + 8 <= SW; s++, x += 8) {
		int c = (unsigned char)*s - 0x20, r, b;
		if (c < 0 || c >= 224) c = '?' - 0x20;
		for (r = 0; r < 16 && y + r < SH; r++) {
			uint8_t bits = font8x16[c][r];
			for (b = 0; b < 8; b++) fb[(y + r) * SW + x + b] = (bits >> (7 - b)) & 1 ? fg : bg;
		}
	}
}
static void bar(int y, const char *s) {
	char buf[96]; int n = SW / 8;
	snprintf(buf, sizeof buf, "%-*.*s", n, n, s);
	text(0, y, buf, 0xffff, 0x2104);
}

static void textbox(const char *s);
static int pmenu(const char **it, int n);
static void stats_box(void);
static uint32_t file_size(const char *path);
static void fmt_size(char *o, size_t n, uint32_t v);
static int vmenu(int video);

/* ------------------------------------------------------------ JPEG */
typedef struct { const uint8_t *p; size_t n, pos; uint16_t *out; int ow, oh; } jctx_t;
static size_t jin(JDEC *jd, uint8_t *buf, size_t len) {
	jctx_t *c = (jctx_t*)jd->device;
	if (len > c->n - c->pos) len = c->n - c->pos;
	if (buf) memcpy(buf, c->p + c->pos, len);
	c->pos += len;
	return len;
}
static int jout(JDEC *jd, void *bitmap, JRECT *r) {
	jctx_t *c = (jctx_t*)jd->device; const uint16_t *s = bitmap; int y, w = r->right - r->left + 1;
	for (y = r->top; y <= r->bottom; y++, s += w) {
		if (y >= c->oh) continue;
		{ int ww = w; if (r->left + ww > c->ow) ww = c->ow - r->left; if (ww > 0) memcpy(c->out + y * c->ow + r->left, s, (size_t)ww * 2); }
	}
	return 1;
}
/* decodes into *out (malloc'd if *out==NULL or too small for ow*oh); max_dim: pick the smallest scale so that both sides <= max_dim */
static size_t jpeg_budget; static int jpeg_ow, jpeg_oh;   /* budget: max decoded bytes (0 = use max_dim) */
static int jpeg_decode(const uint8_t *data, size_t n, int max_dim, uint16_t **out, size_t *cap, int *w, int *h) {
	JDEC jd; jctx_t c; void *pool; JRESULT r; int sc = 0;
	pool = malloc(8192);
	if (!pool) return -1;
	c.p = data; c.n = n; c.pos = 0;
	r = jd_prepare(&jd, jin, pool, 8192, &c);
	if (r != JDR_OK) { free(pool); return -2; }
	jpeg_ow = jd.width; jpeg_oh = jd.height;
	if (jpeg_budget) while (sc < 3 && (size_t)((jd.width + (1 << sc) - 1) >> sc) * ((jd.height + (1 << sc) - 1) >> sc) * 2 > jpeg_budget) sc++;
	else while (sc < 3 && ((jd.width >> sc) > max_dim || (jd.height >> sc) > max_dim)) sc++;
	c.ow = (jd.width + (1 << sc) - 1) >> sc; c.oh = (jd.height + (1 << sc) - 1) >> sc;
	if (!*out || *cap < (size_t)c.ow * c.oh * 2) {
		free(*out); *cap = (size_t)c.ow * c.oh * 2; *out = malloc(*cap);
		if (!*out) { *cap = 0; free(pool); return -1; }
	}
	c.out = *out;
	r = jd_decomp(&jd, jout, (uint8_t)sc);
	free(pool);
	if (r != JDR_OK) return -3;
	*w = c.ow; *h = c.oh;
	return 0;
}

/* ------------------------------------------------------------ BMP */
static uint16_t *bmp_decode(const uint8_t *d, size_t n, int *w, int *h) {
	uint32_t off, hs; int32_t bw, bh; int bpp, top, x, y, stride, pal_n = 0; const uint8_t *pal; uint16_t *o;
	if (n < 54 || d[0] != 'B' || d[1] != 'M') return NULL;
	off = d[10] | d[11] << 8 | d[12] << 16 | (uint32_t)d[13] << 24;
	hs = d[14] | d[15] << 8 | d[16] << 16 | (uint32_t)d[17] << 24;
	bw = (int32_t)(d[18] | d[19] << 8 | d[20] << 16 | (uint32_t)d[21] << 24);
	bh = (int32_t)(d[22] | d[23] << 8 | d[24] << 16 | (uint32_t)d[25] << 24);
	bpp = d[28] | d[29] << 8;
	if (d[30] | d[31] | d[32] | d[33]) { if (!((d[30] == 3) && bpp == 16)) return NULL; }  /* only uncompressed (or 565 bitfields) */
	top = bh < 0; if (top) bh = -bh;
	if (bw <= 0 || bh <= 0 || bw > 8192 || bh > 8192) return NULL;
	if (bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) return NULL;
	pal = d + 14 + hs; if (bpp == 8) pal_n = 256;
	stride = ((bw * bpp + 31) / 32) * 4;
	if ((size_t)off + (size_t)stride * bh > n) return NULL;
	o = malloc((size_t)bw * bh * 2);
	if (!o) return NULL;
	for (y = 0; y < bh; y++) {
		const uint8_t *row = d + off + (size_t)stride * (top ? y : bh - 1 - y);
		for (x = 0; x < bw; x++) {
			int r, g, b;
			if (bpp == 24) { b = row[x * 3]; g = row[x * 3 + 1]; r = row[x * 3 + 2]; }
			else if (bpp == 32) { b = row[x * 4]; g = row[x * 4 + 1]; r = row[x * 4 + 2]; }
			else if (bpp == 16) { int v = row[x * 2] | row[x * 2 + 1] << 8; o[y * bw + x] = (d[30] == 3) ? v : (uint16_t)(((v >> 10 & 31) << 11) | ((v >> 5 & 31) << 6) | (v & 31)); continue; }
			else { const uint8_t *e = pal + row[x] * 4; (void)pal_n; b = e[0]; g = e[1]; r = e[2]; }
			o[y * bw + x] = (uint16_t)(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
		}
	}
	*w = bw; *h = bh;
	return o;
}

/* ------------------------------------------------------------ image viewer */
static uint8_t *read_file(const char *path, size_t limit, size_t *n) {
	FILE *f = fopen(path, "rb"); long sz; uint8_t *b;
	if (!f) return NULL;
	fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
	if (sz <= 0 || (size_t)sz > limit) { fclose(f); return NULL; }
	b = malloc((size_t)sz);
	if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = NULL; }
	fclose(f);
	*n = (size_t)sz;
	return b;
}
static void sys_screen(void) { fb = plat_fb(&SW, &SH); }


/* ------------------------------------------------------------ loading splash */
static void loading(const char *name) {
	plat_present_wait();
	int bw = SW - 24, bx = 12, by = SH / 2 - 24, x, y; char l[40]; int n = bw / 8 - 1;
	for (y = by; y < by + 48; y++) for (x = bx; x < bx + bw; x++)
		fb[y * SW + x] = (y == by || y == by + 47 || x == bx || x == bx + bw - 1) ? 0x4a9f : 0x2104;
	snprintf(l, sizeof l, "%-*.*s", n, n, "Loading...");
	text(bx + 4, by + 6, l, 0xffff, 0x2104);
	snprintf(l, sizeof l, "%-*.*s", n, n, name);
	text(bx + 4, by + 26, l, 0xc618, 0x2104);
	plat_present();
}

/* ------------------------------------------------------------ GIF */
typedef struct {
	FILE *f; int w, h, bg, gn; long first;
	uint8_t gpal[768]; uint16_t *canvas, *prev; uint8_t *idx, *cd; size_t cdcap;
	int disp, dl, dt, dw, dh;          /* disposal of the previous frame and its rectangle */
} gif_t;

static uint16_t lz_prefix[4096]; static uint8_t lz_suffix[4096], lz_stack[4100];
static int lzw_decode(const uint8_t *src, size_t n, int mincode, uint8_t *out, size_t outn) {
	int clear = 1 << mincode, end = clear + 1, next = clear + 2, size = mincode + 1, mask = (1 << size) - 1, old = -1, first = 0;
	uint32_t bits = 0; int nb = 0; size_t p = 0, o = 0;
	if (mincode < 2 || mincode > 11) return -1;
	while (o < outn) {
		int code, in, sp = 0;
		while (nb < size) { if (p >= n) goto done; bits |= (uint32_t)src[p++] << nb; nb += 8; }
		code = (int)(bits & (uint32_t)mask); bits >>= size; nb -= size;
		if (code == clear) { size = mincode + 1; mask = (1 << size) - 1; next = clear + 2; old = -1; continue; }
		if (code == end) break;
		if (old < 0) { if (code >= clear) return -1; out[o++] = (uint8_t)code; old = code; first = code; continue; }
		in = code;
		if (code >= next) { if (code > next) return -1; lz_stack[sp++] = (uint8_t)first; code = old; }
		while (code >= clear) { if (sp >= 4096 || code >= 4096) return -1; lz_stack[sp++] = lz_suffix[code]; code = lz_prefix[code]; }
		first = code; lz_stack[sp++] = (uint8_t)code;
		while (sp && o < outn) out[o++] = lz_stack[--sp];
		if (next < 4096) { lz_prefix[next] = (uint16_t)old; lz_suffix[next] = (uint8_t)first; next++; if (next > mask && size < 12) { size++; mask = (1 << size) - 1; } }
		old = in;
	}
done:
	while (o < outn) out[o++] = 0;
	return 0;
}

static void gif_free(gif_t *g) {
	if (g->f) fclose(g->f);
	free(g->canvas); free(g->prev); free(g->idx); free(g->cd);
	memset(g, 0, sizeof *g);
}
static uint16_t pal565(const uint8_t *p) { return (uint16_t)(((p[0] & 0xf8) << 8) | ((p[1] & 0xfc) << 3) | (p[2] >> 3)); }

static int gif_open(gif_t *g, const char *path) {
	uint8_t h[13]; uint32_t tot, fr, big;
	memset(g, 0, sizeof *g);
	g->f = fopen(path, "rb");
	if (!g->f) return fail("Cannot open file");
	if (fread(h, 1, 13, g->f) != 13 || memcmp(h, "GIF8", 4)) { gif_free(g); return fail("Not a GIF file"); }
	g->w = h[6] | h[7] << 8; g->h = h[8] | h[9] << 8; g->bg = h[11];
	if (h[10] & 0x80) { g->gn = 2 << (h[10] & 7); if (fread(g->gpal, 3, (size_t)g->gn, g->f) != (size_t)g->gn) { gif_free(g); return fail("Bad GIF"); } }
	g->first = ftell(g->f);
	if (g->w < 1 || g->h < 1 || (long)g->w * g->h > 3000000L) { gif_free(g); return fail("GIF too large"); }
	plat_meminfo(&tot, &fr, &big);
	if (big < (uint32_t)g->w * g->h * 3 + 200000u) { gif_free(g); return fail("Not enough memory for this GIF"); }
	g->canvas = calloc((size_t)g->w * g->h, 2); g->idx = malloc((size_t)g->w * g->h);
	if (!g->canvas || !g->idx) { gif_free(g); return fail("Out of memory"); }
	return 0;
}

/* reads blocks until the next picture is composited into the canvas. returns 1 = frame, 0 = end of file, -1 = error */
static int gif_next(gif_t *g, int *delay_ms) {
	int tr = -1, gdisp = 0, c; *delay_ms = 100;
	for (;;) {
		c = fgetc(g->f);
		if (c == 0x3b || c == EOF) return 0;
		if (c == 0x21) {
			int lab = fgetc(g->f), bl;
			while ((bl = fgetc(g->f)) > 0) {
				uint8_t b[256];
				if (fread(b, 1, (size_t)bl, g->f) != (size_t)bl) return -1;
				if (lab == 0xf9 && bl >= 4) { gdisp = (b[0] >> 2) & 7; tr = (b[0] & 1) ? b[3] : -1; *delay_ms = (b[1] | b[2] << 8) * 10; }
			}
			continue;
		}
		if (c == 0x2c) {
			uint8_t d[9], lpal[768]; const uint8_t *pal; int pn, x0, y0, w, h, mincode, interlace, bl; size_t cn = 0, y, x, ro;
			if (fread(d, 1, 9, g->f) != 9) return -1;
			x0 = d[0] | d[1] << 8; y0 = d[2] | d[3] << 8; w = d[4] | d[5] << 8; h = d[6] | d[7] << 8;
			interlace = d[8] & 0x40;
			pal = g->gpal; pn = g->gn;
			if (d[8] & 0x80) { pn = 2 << (d[8] & 7); if (fread(lpal, 3, (size_t)pn, g->f) != (size_t)pn) return -1; pal = lpal; }
			mincode = fgetc(g->f);
			/* previous frame's disposal */
			if (g->disp == 2) { int yy; for (yy = g->dt; yy < g->dt + g->dh && yy < g->h; yy++) { int xx; for (xx = g->dl; xx < g->dl + g->dw && xx < g->w; xx++) g->canvas[yy * g->w + xx] = 0; } }
			else if (g->disp == 3 && g->prev) memcpy(g->canvas, g->prev, (size_t)g->w * g->h * 2);
			if (gdisp == 3) { if (!g->prev) g->prev = malloc((size_t)g->w * g->h * 2); if (g->prev) memcpy(g->prev, g->canvas, (size_t)g->w * g->h * 2); else gdisp = 1; }
			/* gather the compressed data */
			while ((bl = fgetc(g->f)) > 0) {
				if (cn + 256 > g->cdcap) { size_t nc = g->cdcap ? g->cdcap * 2 : 16384; uint8_t *t = realloc(g->cd, nc); if (!t) return -1; g->cd = t; g->cdcap = nc; }
				if (fread(g->cd + cn, 1, (size_t)bl, g->f) != (size_t)bl) return -1;
				cn += (size_t)bl;
			}
			if (w < 1 || h < 1 || (size_t)w * h > (size_t)g->w * g->h) { g->disp = 0; return 1; }
			if (lzw_decode(g->cd, cn, mincode, g->idx, (size_t)w * h)) return -1;
			ro = 0;
			for (y = 0; y < (size_t)h; y++) {
				size_t row;
				if (!interlace) row = y;
				else {   /* passes: 0,8,16.. / 4,12.. / 2,6.. / 1,3.. */
					size_t p1 = ((size_t)h + 7) / 8, p2 = ((size_t)h + 3) / 8, p3 = ((size_t)h + 1) / 4;
					if (y < p1) row = y * 8; else if (y < p1 + p2) row = (y - p1) * 8 + 4; else if (y < p1 + p2 + p3) row = (y - p1 - p2) * 4 + 2; else row = (y - p1 - p2 - p3) * 2 + 1;
				}
				if (y0 + (int)row >= g->h) { ro += (size_t)w; continue; }
				for (x = 0; x < (size_t)w; x++) {
					int ix = g->idx[ro + x];
					if (x0 + (int)x >= g->w || ix == tr || ix >= pn) continue;
					g->canvas[(y0 + row) * g->w + x0 + x] = pal565(pal + ix * 3);
				}
				ro += (size_t)w;
			}
			g->disp = gdisp; g->dl = x0; g->dt = y0; g->dw = w; g->dh = h;
			return 1;
		}
		return -1;
	}
}

static int gif_view(const char *path, const char *name) {
	gif_t g; int rot = 0, info = 1, ret = 0, code, down, paused = 0, delay = 100, nframes = 0, animated = 1, r, redraw;
	uint32_t due; char t[96];
	sys_screen(); loading(name);
	if (gif_open(&g, path)) return -2;
	clear_screen();
	due = plat_ms();
	for (;;) {
		src_t s; int fno;
		r = gif_next(&g, &delay);
		if (r <= 0) {
			if (!nframes) { gif_free(&g); return fail(r < 0 ? "Bad GIF data" : "GIF has no pictures"); }
			if (r < 0 || nframes == 1) { animated = 0; r = 1; delay = 100; goto show_static; }
			fseek(g.f, g.first, SEEK_SET); g.disp = 0; memset(g.canvas, 0, (size_t)g.w * g.h * 2);
			fno = nframes; nframes = 0; (void)fno;
			continue;
		}
		nframes++;
		if (delay < 20) delay = 100;     /* the usual browser rule for 0/10 ms delays */
	show_static:
		memset(&s, 0, sizeof s); s.sw = g.w; s.sh = g.h; s.rgb = g.canvas; s.rgbs = g.w;
		redraw = 1;
		for (;;) {
			uint32_t now;
			if (redraw) {
				render(&s, rot);
				if (info) { snprintf(t, sizeof t, "%s  %dx%d  #%d", name, g.w, g.h, nframes); bar(0, t); bar(SH - 16, "</>:prev/next ^:rotate"); }
				plat_present_start(); plat_present_wait();
				redraw = 0;
			}
			plat_idle_reset();
			if (plat_key(&code, &down)) {
				if (!down) continue;
				if (code == K_RSOFT) { ret = 0; goto out; }
				if (code == K_OK) { paused = !paused; due = plat_ms(); continue; }
				if (code == K_LEFT) { ret = -1; goto out; }
				if (code == K_RIGHT) { ret = 1; goto out; }
				if (code == K_UP) { rot = (rot + 1) % 3; clear_screen(); redraw = 1; continue; }
				if (code == K_DOWN || code == K_STAR) { info = !info; clear_screen(); redraw = 1; continue; }
				if (code == K_HASH) { rot = (rot + 1) % 3; clear_screen(); redraw = 1; continue; }
				if (code == K_LSOFT) {
					int a = vmenu(0);
					if (a == 1) { paused = !paused; due = plat_ms(); }
					else if (a == 2) rot = (rot + 1) % 3;
					else if (a == 3) info = !info;
					else if (a == 4) {
						char b[300], fs[16]; fmt_size(fs, sizeof fs, file_size(path));
						snprintf(b, sizeof b, "Properties\n%.26s\nType   GIF %s\nSize   %dx%d\nFile   %s\nFrames %d (decoded so far)", name, animated ? "animated" : "still", g.w, g.h, fs, nframes);
						textbox(b);
					}
					else if (a == 5) stats_box();
					else if (a == 6) { ret = 0; goto out; }
					clear_screen(); redraw = 1; due = plat_ms(); continue;
				}
				continue;
			}
			now = plat_ms();
			if (animated && !paused && now - due >= (uint32_t)delay) { due += (uint32_t)delay; if (now - due > (uint32_t)delay * 2) due = now; break; }
			plat_sleep(5);
		}
		if (!animated) { /* static: only keys matter (handled above), never reached */ }
	}
out:
	gif_free(&g);
	return ret;
}

/* ------------------------------------------------------------ dialogs drawn straight into the frame buffer */
static void panel_fill(int x, int y, int w, int h) {
	int i, j;
	for (j = y; j < y + h && j < SH; j++) for (i = x; i < x + w && i < SW; i++)
		fb[j * SW + i] = (j == y || j == y + h - 1 || i == x || i == x + w - 1) ? 0x4a9f : 0x2104;
}
static void textbox(const char *s) {   /* shows lines, waits for a key */
	plat_present_wait();
	int lines = 1, i, x, y, code, down; const char *p = s; char l[40];
	for (p = s; *p; p++) if (*p == '\n') lines++;
	x = 8; y = (SH - (lines * 16 + 12)) / 2;
	if (y < 0) y = 0;
	panel_fill(x, y, SW - 16, lines * 16 + 12);
	p = s;
	for (i = 0; i < lines; i++) {
		const char *e = strchr(p, '\n'); size_t n = e ? (size_t)(e - p) : strlen(p), cols = (SW - 16) / 8 - 1;
		snprintf(l, sizeof l, "%-*.*s", (int)cols, (int)(n < cols ? n : cols), "");
		memcpy(l, p, n < cols ? n : cols);
		text(x + 4, y + 6 + i * 16, l, i == 0 ? 0xffe0 : 0xffff, 0x2104);
		p = e ? e + 1 : p + n;
	}
	plat_present();
	for (;;) { if (plat_key(&code, &down) && down) return; plat_sleep(20); }
}
static int pmenu(const char **it, int n) {   /* returns the chosen index or -1 */
	int sel = 0, i, code, down, cols = (SW - 24) / 8 - 1, y = 24, rows = n * 16 + 8;
	uint16_t *bk;
	plat_present_wait();     /* never draw while the LCD is still reading the frame buffer */
	bk = malloc((size_t)SW * rows * 2);
	if (bk) memcpy(bk, fb + y * SW, (size_t)SW * rows * 2);
	for (;;) {
		char l[40];
		panel_fill(12, y, SW - 24, n * 16 + 8);
		for (i = 0; i < n; i++) {
			snprintf(l, sizeof l, " %-*.*s", cols, cols, it[i]);
			text(16, y + 4 + i * 16, l, i == sel ? 0x0000 : 0xffff, i == sel ? 0xffe0 : 0x2104);
		}
		plat_present();
		for (;;) {
			if (plat_key(&code, &down)) {
				if (!down) continue;
				if (code == K_UP) { sel = (sel + n - 1) % n; break; }
				if (code == K_DOWN) { sel = (sel + 1) % n; break; }
				if (code == K_OK || code == K_LSOFT || code == K_RSOFT) {
					if (bk) { memcpy(fb + y * SW, bk, (size_t)SW * rows * 2); free(bk); }
					return code == K_RSOFT ? -1 : sel;
				}
			} else plat_sleep(20);
		}
	}
}
static void stats_box(void) {
	char b[400];
	plat_cpu_freeze(1); sysinfo_text(b, sizeof b); plat_cpu_freeze(0);
	textbox(b);
}
static uint32_t file_size(const char *path) {
	FILE *f = fopen(path, "rb"); long n = 0;
	if (f) { fseek(f, 0, SEEK_END); n = ftell(f); fclose(f); }
	return (uint32_t)n;
}
static void fmt_size(char *o, size_t n, uint32_t v) {
	if (v >= 1048576) snprintf(o, n, "%u.%u M", (unsigned)(v >> 20), (unsigned)((v & 1048575) * 10 >> 20));
	else snprintf(o, n, "%u K", (unsigned)((v + 1023) >> 10));
}
/* common menu of the video and GIF players: 0 none, 1 pause, 2 rotate, 3 bars, 4 properties, 5 stats, 6 close */
int media_frameskip = 0;
static int vmenu(int video) {
	static char fsl[24];
	const char *it[7] = { "Pause / resume", "Rotate", "Bars on/off", "Properties", "System stats", fsl, "Close" };
	const char *gi[6] = { "Pause / resume", "Rotate", "Bars on/off", "Properties", "System stats", "Close" };
	int r;
	snprintf(fsl, sizeof fsl, "Frame skipping: %s", media_frameskip ? "On" : "Off");
	r = video ? pmenu(it, 7) : pmenu(gi, 6);
	return r < 0 ? 0 : r + 1;
}

/* ------------------------------------------------------------ image viewer (zoom + pan) */
static const int zq_tab[] = { 4, 6, 8, 12, 16, 24, 32 };    /* zoom in quarters: 1x .. 8x */

int media_image(const char *path, const char *name) {
	uint8_t *data; size_t n; uint16_t *img = NULL; size_t cap = 0; int w = 0, h = 0, rot = 0, info = 1, ret = 0, code, down, zi = 0, u0 = 0, v0 = 0;
	char t[96], kind[8] = "BMP"; uint32_t tot, fr, big, fsz;
	if (ext_is(name, "gif")) return gif_view(path, name);
	sys_screen(); loading(name);
	plat_meminfo(&tot, &fr, &big);
	fsz = file_size(path);
	data = read_file(path, big > (1u << 20) ? big - (1u << 20) : 0, &n);
	if (!data) return fail("Cannot read image (too large for free memory?)");
	jpeg_ow = jpeg_oh = 0;
	if (ext_is(name, "bmp")) {
		img = bmp_decode(data, n, &w, &h);
		if (!img) { free(data); return fail("Unsupported BMP"); }
	} else if (ext_is(name, "jpg") || ext_is(name, "jpeg")) {
		int r;
		snprintf(kind, sizeof kind, "JPEG");
		jpeg_budget = big > n + 400000u ? big - n - 400000u : 0;
		if (jpeg_budget > (5u << 20)) jpeg_budget = 5u << 20;
		if (jpeg_budget < 200000) jpeg_budget = 200000;
		r = jpeg_decode(data, n, 1024, &img, &cap, &w, &h);
		jpeg_budget = 0;
		if (r) { free(data); free(img); return fail(r == -1 ? "Out of memory" : "Unsupported JPEG (progressive?)"); }
	} else if (ext_is(name, "png")) {
		int r, fw = 0, fh = 0;
		size_t bud = big > n + 400000u ? big - n - 400000u : 0;
		snprintf(kind, sizeof kind, "PNG");
		if (bud > (5u << 20)) bud = 5u << 20;
		if (bud < 200000) bud = 200000;
		r = png_decode(data, n, 1024, bud, &img, &w, &h, &fw, &fh);
		if (r) { free(data); return fail(r == -1 ? "Out of memory" : "Unsupported or damaged PNG"); }
		if (fw != w || fh != h) { jpeg_ow = fw; jpeg_oh = fh; }
	} else { free(data); return fail("Unknown image type"); }
	free(data);
	clear_screen();
	for (;;) {
		src_t s; int dw = rot ? h : w, dh = rot ? w : h, f256, zq = zq_tab[zi], vw, vh, sx0, sy0, swn, shn;
		f256 = SW * 256 / dw < SH * 256 / dh ? SW * 256 / dw : SH * 256 / dh;
		vw = SW * 1024 / (f256 * zq); vh = SH * 1024 / (f256 * zq);
		if (vw > dw) vw = dw; if (vh > dh) vh = dh;
		if (vw < 8) vw = 8; if (vh < 8) vh = 8;
		if (u0 > dw - vw) u0 = dw - vw; if (v0 > dh - vh) v0 = dh - vh;
		if (u0 < 0) u0 = 0; if (v0 < 0) v0 = 0;
		if (rot == 0) { sx0 = u0; sy0 = v0; swn = vw; shn = vh; }
		else if (rot == 1) { sx0 = v0; sy0 = h - u0 - vw; swn = vh; shn = vw; }
		else { sx0 = w - v0 - vh; sy0 = u0; swn = vh; shn = vw; }
		clear_screen();      /* the picture may now cover a smaller area than the last frame did (zoom out) */
		memset(&s, 0, sizeof s);
		s.sw = swn; s.sh = shn; s.rgb = img + (size_t)sy0 * w + sx0; s.rgbs = w;
		render(&s, rot);
		if (info) {
			snprintf(t, sizeof t, "%s  %dx%d  %d.%dx", name, jpeg_ow ? jpeg_ow : w, jpeg_oh ? jpeg_oh : h, zq / 4, (zq % 4) * 25 / 10);
			bar(0, t); bar(SH - 16, zi ? "Arrows:pan */#:zoom OK:fit" : "</>:next ^:rot */#:zoom");
		}
		plat_present_start(); plat_present_wait();
		for (;;) {
			if (!plat_key(&code, &down)) { plat_sleep(15); continue; }
			if (!down) continue;
			if (code == K_RSOFT) { ret = 0; goto out; }
			if (code == K_OK) { if (zi) { zi = 0; u0 = v0 = 0; break; } ret = 0; goto out; }
			if (code == K_VOLUP || code == K_VOLDOWN || code == K_HASH || code == K_STAR) {   /* # / vol up = zoom in, * / vol down = zoom out */
				int zin = code == K_VOLUP || code == K_HASH;
				int nz = zi + (zin ? 1 : -1), cu = u0 + vw / 2, cv = v0 + vh / 2;
				if (nz < 0 || nz >= 7) continue;
				if (zin && f256 * zq_tab[nz] > 4096) continue;     /* at most 4x magnification of source pixels */
				zi = nz;
				{ int q = zq_tab[zi], nvw = SW * 1024 / (f256 * q), nvh = SH * 1024 / (f256 * q);
				  if (nvw > dw) nvw = dw; if (nvh > dh) nvh = dh;
				  u0 = cu - nvw / 2; v0 = cv - nvh / 2; }
				break;
			}
			if (code == K_LEFT || code == K_RIGHT) {
				if (!zi) { ret = code == K_LEFT ? -1 : 1; goto out; }
				u0 += (code == K_LEFT ? -1 : 1) * (vw / 3 > 0 ? vw / 3 : 1); break;
			}
			if (code == K_UP || code == K_DOWN) {
				if (zi) { v0 += (code == K_UP ? -1 : 1) * (vh / 3 > 0 ? vh / 3 : 1); break; }
				if (code == K_UP) { rot = (rot + 1) % 3; u0 = v0 = 0; clear_screen(); break; }
				info = !info; clear_screen(); break;
			}
			if (zi && (code == '1' || code == '3' || code == '7' || code == '9')) {      /* numpad diagonals: pan */
				int dx = vw / 3 > 0 ? vw / 3 : 1, dy = vh / 3 > 0 ? vh / 3 : 1;
				u0 += (code == '1' || code == '7') ? -dx : dx; v0 += (code == '1' || code == '3') ? -dy : dy; break;
			}
			if (code == K_LSOFT) {
				static const char *it[] = { "Zoom in", "Zoom out", "Fit to screen", "Rotate", "Bars on/off", "Properties", "System stats", "Close" };
				int r = pmenu(it, 8);
				if (r == 0 || r == 1) { /* same as the volume keys */
					int nz = zi + (r == 0 ? 1 : -1);
					if (nz >= 0 && nz < 7 && !(r == 0 && f256 * zq_tab[nz] > 4096)) {
						int cu = u0 + vw / 2, cv = v0 + vh / 2, q = zq_tab[nz], nvw = SW * 1024 / (f256 * q), nvh = SH * 1024 / (f256 * q);
						zi = nz; if (nvw > dw) nvw = dw; if (nvh > dh) nvh = dh;
						u0 = cu - nvw / 2; v0 = cv - nvh / 2;
					}
				}
				else if (r == 2) { zi = 0; u0 = v0 = 0; }
				else if (r == 3) { rot = (rot + 1) % 3; zi = 0; u0 = v0 = 0; }
				else if (r == 4) info = !info;
				else if (r == 5) {
					char b[300], fs[16], bs[16];
					fmt_size(fs, sizeof fs, fsz); fmt_size(bs, sizeof bs, (uint32_t)((size_t)w * h * 2));
					snprintf(b, sizeof b, "Properties\n%.26s\nType   %s\nSize   %dx%d\nFile   %s\nIn RAM %dx%d (%s)", name, kind,
						jpeg_ow ? jpeg_ow : w, jpeg_oh ? jpeg_oh : h, fs, w, h, bs);
					textbox(b);
				}
				else if (r == 6) stats_box();
				else if (r == 7) { ret = 0; goto out; }
				clear_screen(); break;
			}
		}
	}
out:
	free(img);
	return ret;
}


/* ------------------------------------------------------------ audio files: information screen (no sound output in fpdoom yet) */
static void fmt_time(char *o, uint32_t ms);
static void channels_name(char *o, size_t n, int ch) {
	if (ch == 1) snprintf(o, n, "mono"); else if (ch == 2) snprintf(o, n, "stereo"); else snprintf(o, n, "%d ch", ch);
}
static void fill_rect(int x, int y, int w, int h, uint16_t c) {
	int i, j;
	for (j = y; j < y + h && j < SH; j++) for (i = x; i < x + w && i < SW; i++) fb[j * SW + i] = c;
}
/* embedded cover picture (JPEG) scaled into a square */
static int draw_cover(const char *path, const ainfo_t *a, int x, int y, int sz) {
	FILE *f; uint8_t *d; uint16_t *img = NULL; size_t cap = 0; int w = 0, h = 0, i, j, ok = 0;
	if (!a->cover_len || a->cover_len > (3u << 20)) return 0;
	f = fopen(path, "rb");
	if (!f) return 0;
	d = malloc(a->cover_len);
	if (d && !fseek(f, (long)a->cover_off, SEEK_SET) && fread(d, 1, a->cover_len, f) == a->cover_len && jpeg_decode(d, a->cover_len, 160, &img, &cap, &w, &h) == 0) {
		for (j = 0; j < sz; j++) for (i = 0; i < sz; i++) fb[(y + j) * SW + x + i] = img[(j * h / sz) * w + i * w / sz];
		ok = 1;
	}
	free(d); free(img); fclose(f);
	return ok;
}
static void text_lines(int x, int y, const char *s, int maxlines, uint16_t fg) {   /* wraps at the screen width */
	int cols = (SW - x * 2) / 8, l; char b[64];
	for (l = 0; l < maxlines && *s; l++) {
		size_t n = strlen(s); if ((int)n > cols) n = (size_t)cols;
		snprintf(b, sizeof b, "%-*.*s", cols, (int)n, s);
		text(x, y + l * 16, b, fg, 0x0000);
		s += n;
	}
}
/* stage markers for the audio screen: /fpfm_trace.txt holds the last stage reached (helps to find a hang) */
static void atrace(const char *stage) {
	FILE *f = fopen("/fpfm_trace.txt", "wb");
	if (f) { fputs(stage, f); fclose(f); }
}
/* title / artist / album lines; long ones scroll when the marquee is on. Returns 1 if anything scrolls */
static int audio_lines(const ainfo_t *a, const char *ttl, int off, int clear) {
	int cols = (SW - 16) / 8, any = 0, i; const char *ln[3]; int y[3] = { 146, 180, 196 }; uint16_t fg[3] = { 0xffe0, 0xffff, 0xc618 };
	ln[0] = ttl; ln[1] = a->artist; ln[2] = a->album;
	for (i = 0; i < 3; i++) {
		if (plat_marquee && (int)strlen(ln[i]) > cols) {
			char b[64]; marq_window(b, cols, ln[i], off); text(8, y[i], b, fg[i], 0x0000); any = 1;
			if (i == 0) fill_rect(8, 162, SW - 16, 16, 0x0000);
		} else if (clear) text_lines(8, y[i], ln[i], i == 0 ? 2 : 1, fg[i]);
	}
	return any;
}
int media_audio(const char *path, const char *name) {
	ainfo_t a; int r, code, down, ret = 0, redraw = 1; char t[96], ch[12], len[16] = "?:??", len2[16];
	static const char *it[] = { "Properties", "System stats", "Close" };
	char note[40] = ""; int mq_off = 0, mq_any = 0; uint32_t mq_t = 0;
	sys_screen(); loading(name);
	audio_trace = atrace; atrace("probe start");
	r = audio_probe(path, &a);
	atrace("probe returned");
	if (r == -2) return fail("Cannot open file");
	if (r) return fail("Audio format not recognised");
	if (a.duration_ms) fmt_time(len, a.duration_ms);
	channels_name(ch, sizeof ch, a.channels);
	if (!plat_audio_available()) snprintf(note, sizeof note, "No audio output yet");
	for (;;) {
		if (redraw) {
			clear_screen();
			snprintf(t, sizeof t, "%s  %s", a.container, a.codec); bar(0, t);
			atrace("cover");
			if (!(a.cover_len && draw_cover(path, &a, (SW - 112) / 2, 24, 112))) { fill_rect((SW - 112) / 2, 24, 112, 112, 0x2104); text((SW - 112) / 2 + 20, 24 + 48, "no cover art", 0x7bef, 0x2104); }
			mq_any = audio_lines(&a, a.title[0] ? a.title : name, mq_off, 1);
			mq_t = plat_ms() + (mq_off ? (uint32_t)marq_period() : 1200u);
			if (a.year[0]) text_lines(8, 212, a.year, 1, 0xc618);
			snprintf(t, sizeof t, "%u.%u kHz %s", (unsigned)(a.rate / 1000), (unsigned)(a.rate % 1000 / 100), ch);
			text_lines(8, 230, t, 1, 0x07ff);
			if (a.bitrate) snprintf(t, sizeof t, "%u kbps%s  %s", (unsigned)a.bitrate, a.estimated ? " (est.)" : "", len); else snprintf(t, sizeof t, "%s", len);
			text_lines(8, 246, t, 1, 0x07ff);
			fill_rect(8, 266, SW - 16, 1, 0x7bef); fill_rect(8, 272, SW - 16, 1, 0x7bef); fill_rect(8, 266, 1, 7, 0x7bef); fill_rect(SW - 9, 266, 1, 7, 0x7bef);
			fmt_time(len2, 0); snprintf(t, sizeof t, "%s / %s", len2, len); text_lines(8, 274, t, 1, 0xffff);
			text(8, 288, note, 0xfd20, 0x0000);
			bar(SH - 16, "Menu    </>:track    Close");
			atrace("present");
			plat_present();
			atrace("waiting for keys");
			redraw = 0;
		}
		if (!plat_key(&code, &down)) {
			if (plat_marquee && mq_any && plat_ms() >= mq_t) {      /* marquee tick */
				mq_off++; mq_t = plat_ms() + (uint32_t)marq_period();
				audio_lines(&a, a.title[0] ? a.title : name, mq_off, 0);
				plat_present();
			}
			plat_sleep(20); continue;
		}
		if (!down) continue;
		if (code == K_RSOFT) { ret = 0; break; }
		if (code == K_LEFT) { ret = -1; break; }
		if (code == K_RIGHT) { ret = 1; break; }
		if (code == K_OK) { snprintf(note, sizeof note, "No audio output yet"); redraw = 1; continue; }
		if (code == K_LSOFT) {
			int m = pmenu(it, 3);
			if (m == 0) {
				char b[420], fs[16], d[16] = "unknown", cv[24] = "none";
				fmt_size(fs, sizeof fs, a.file_size); if (a.duration_ms) fmt_time(d, a.duration_ms);
				if (a.cover_len) snprintf(cv, sizeof cv, "JPEG %u K", (unsigned)(a.cover_len >> 10));
				snprintf(b, sizeof b, "Properties\n%.26s\nFormat  %s\nCodec   %.18s\nRate    %u Hz, %s\nBits    %d\nBitrate %u kbps\nLength  %s%s\nFile    %s\nCover   %s", name, a.container, a.codec,
					(unsigned)a.rate, ch, a.bits, (unsigned)a.bitrate, d, a.estimated ? " (est.)" : "", fs, cv);
				textbox(b);
			} else if (m == 1) stats_box();
			else if (m == 2) { ret = 0; break; }
			redraw = 1;
		}
	}
	return ret;
}

/* ------------------------------------------------------------ video containers */
typedef struct {
	FILE *f;
	int codec;                  /* 1 = MJPEG, 2 = H.264, 3 = H.263, 4 = MPEG-4 part 2 */
	int w, h;
	uint32_t n, maxsz;
	uint32_t *off, *size, *ms;
	uint8_t *key;               /* 1 byte per frame */
	uint8_t *ps; int ps_len;    /* H.264 SPS/PPS in Annex-B form */
	int nal_len;
	int prof;                   /* H.264 profile_idc */
} vid_t;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }

static void vid_free(vid_t *v) {
	if (v->f) fclose(v->f);
	free(v->off); free(v->size); free(v->ms); free(v->key); free(v->ps);
	memset(v, 0, sizeof *v);
}
static int vid_alloc(vid_t *v, uint32_t n) {
	if (n == 0 || n > 200000) return 0;
	v->n = n;
	v->off = malloc(n * 4); v->size = malloc(n * 4); v->ms = malloc(n * 4); v->key = malloc(n);
	return v->off && v->size && v->ms && v->key;
}

/* ---- MP4 / 3GP ---- */
static const uint8_t *box_find(const uint8_t *p, const uint8_t *end, const char *type, const uint8_t **pend) {
	while (p + 8 <= end) {
		uint32_t sz = be32(p);
		if (sz < 8 || p + sz > end) { if (sz == 0) sz = (uint32_t)(end - p); else return NULL; }
		if (!memcmp(p + 4, type, 4)) { *pend = p + sz; return p + 8; }
		p += sz;
	}
	return NULL;
}

static int mp4_open(vid_t *v, const char *path) {
	uint8_t hdr[16]; uint8_t *moov = NULL; uint32_t moovsz = 0; long pos = 0, fsz;
	const uint8_t *e, *trak, *te, *p, *pe;
	const uint8_t *stsd = NULL, *stts = NULL, *stsc = NULL, *stsz = NULL, *stco = NULL, *stss = NULL; int co64 = 0;
	uint32_t timescale = 1000, i, n, nch, k;
	v->f = fopen(path, "rb");
	if (!v->f) return fail("Cannot open file");
	fseek(v->f, 0, SEEK_END); fsz = ftell(v->f);
	while (pos + 8 <= fsz) {
		uint32_t sz; fseek(v->f, pos, SEEK_SET);
		if (fread(hdr, 1, 8, v->f) != 8) break;
		sz = be32(hdr);
		if (sz == 1) { if (fread(hdr + 8, 1, 8, v->f) != 8) break; sz = be32(hdr + 12); if (be32(hdr + 8)) break; }
		else if (sz == 0) sz = (uint32_t)(fsz - pos);
		if (sz < 8) break;
		if (!memcmp(hdr + 4, "moov", 4)) {
			if (sz > (8u << 20)) return fail("moov too large");
			moov = malloc(sz); moovsz = sz;
			if (!moov) return fail("Out of memory");
			fseek(v->f, pos, SEEK_SET);
			if (fread(moov, 1, sz, v->f) != sz) { free(moov); return fail("Truncated file"); }
			break;
		}
		pos += sz;
	}
	if (!moov) return fail("No moov box (not an MP4/3GP?)");
	e = moov + moovsz;
	p = moov + 8;
	for (;;) {
		const uint8_t *mdia, *mdiaend, *hdlr, *hend, *minf, *minfend, *stbl, *stblend, *mdhd, *mdhdend;
		trak = box_find(p, e, "trak", &te);
		if (!trak) break;
		p = te;
		mdia = box_find(trak, te, "mdia", &mdiaend); if (!mdia) continue;
		hdlr = box_find(mdia, mdiaend, "hdlr", &hend); if (!hdlr || hdlr + 12 > hend || memcmp(hdlr + 8, "vide", 4)) continue;
		mdhd = box_find(mdia, mdiaend, "mdhd", &mdhdend);
		if (mdhd) timescale = mdhd[0] == 1 ? be32(mdhd + 20) : be32(mdhd + 12);
		if (!timescale) timescale = 1000;
		minf = box_find(mdia, mdiaend, "minf", &minfend); if (!minf) continue;
		stbl = box_find(minf, minfend, "stbl", &stblend); if (!stbl) continue;
		stsd = box_find(stbl, stblend, "stsd", &pe);
		stts = box_find(stbl, stblend, "stts", &pe);
		stsc = box_find(stbl, stblend, "stsc", &pe);
		stsz = box_find(stbl, stblend, "stsz", &pe);
		stco = box_find(stbl, stblend, "stco", &pe);
		if (!stco) { stco = box_find(stbl, stblend, "co64", &pe); co64 = stco != NULL; }
		stss = box_find(stbl, stblend, "stss", &pe);
		break;
	}
	if (!stsd || !stts || !stsc || !stsz || !stco) { free(moov); return fail("No video track"); }
	{ /* sample entry */
		const uint8_t *en = stsd + 8; const char *t = (const char*)(en + 4);
		if (!memcmp(t, "avc1", 4) || !memcmp(t, "avc3", 4)) v->codec = 2;
		else if (!memcmp(t, "jpeg", 4) || !memcmp(t, "mjpa", 4)) v->codec = 1;
		else if (!memcmp(t, "s263", 4) || !memcmp(t, "h263", 4)) v->codec = 3;
		else if (!memcmp(t, "mp4v", 4)) v->codec = 4;
		else {
			char m[96]; snprintf(m, sizeof m, "Video codec '%.4s' not supported yet", t);
			free(moov); return fail(m);
		}
		v->w = (int)be16(en + 32); v->h = (int)be16(en + 34);
		if (v->codec == 4) {   /* esds -> DecoderSpecificInfo (VOL header) */
			const uint8_t *c, *cend, *q;
			c = box_find(en + 86, en + be32(en), "esds", &cend);
			if (c && c + 4 < cend) {
				q = c + 4;
				while (q + 2 < cend) {
					uint8_t tag = *q++; uint32_t len = 0; int k2;
					for (k2 = 0; k2 < 4 && q < cend; k2++) { uint8_t b = *q++; len = (len << 7) | (b & 0x7f); if (!(b & 0x80)) break; }
					if (tag == 0x03) { q += 3; if (q[-1] & 0x80) q += 2; if (q[-1] & 0x40) { if (q < cend) q += 1 + *q; } if (q[-1] & 0x20) q += 2; }
					else if (tag == 0x04) q += 13;
					else if (tag == 0x05) {
						if (q + len <= cend && len > 0) { v->ps = malloc(len); if (v->ps) { memcpy(v->ps, q, len); v->ps_len = (int)len; } }
						break;
					} else q += len;
				}
			}
		}
		if (v->codec == 2) {
			const uint8_t *ch = en + 86, *ce = en + be32(en), *c, *cend; int cnt, j; uint8_t *o;
			c = box_find(ch, ce, "avcC", &cend);
			if (!c || c + 7 > cend) { free(moov); return fail("No avcC"); }
			v->prof = c[1];
			v->nal_len = (c[4] & 3) + 1;
			if (v->nal_len != 4) { free(moov); return fail("Unsupported NAL length size"); }
			v->ps = malloc((size_t)(cend - c) + 64); o = v->ps;
			if (!v->ps) { free(moov); return fail("Out of memory"); }
			cnt = c[5] & 31; c += 6;
			for (j = 0; j < cnt * 1 + 0 || 0; j++) {
				uint32_t l; if (c + 2 > cend) break; l = be16(c); c += 2;
				if (c + l > cend) break;
				o[0] = o[1] = 0; o[2] = 0; o[3] = 1; memcpy(o + 4, c, l); o += 4 + l; c += l;
			}
			if (c < cend) {
				cnt = *c++;
				for (j = 0; j < cnt; j++) {
					uint32_t l; if (c + 2 > cend) break; l = be16(c); c += 2;
					if (c + l > cend) break;
					o[0] = o[1] = 0; o[2] = 0; o[3] = 1; memcpy(o + 4, c, l); o += 4 + l; c += l;
				}
			}
			v->ps_len = (int)(o - v->ps);
		}
	}
	n = be32(stsz + 8);
	if (!vid_alloc(v, n)) { free(moov); return fail("Too many frames / out of memory"); }
	/* sizes */
	{ uint32_t fixed = be32(stsz + 4);
	  for (i = 0; i < n; i++) { v->size[i] = fixed ? fixed : be32(stsz + 12 + i * 4); if (v->size[i] > v->maxsz) v->maxsz = v->size[i]; } }
	/* offsets */
	nch = be32(stco + 4);
	{ uint32_t ns = be32(stsc + 4), si = 0, s = 0;
	  for (k = 0; k < nch && s < n; k++) {
		uint32_t cnt, o32, hi = 0, off; const uint8_t *e2 = stsc + 8;
		while (si + 1 < ns && be32(e2 + (si + 1) * 12) <= k + 1) si++;
		cnt = ns ? be32(e2 + si * 12 + 4) : 1;
		if (co64) { hi = be32(stco + 8 + k * 8); o32 = be32(stco + 8 + k * 8 + 4); } else o32 = be32(stco + 8 + k * 4);
		(void)hi; off = o32;
		for (i = 0; i < cnt && s < n; i++, s++) { v->off[s] = off; off += v->size[s]; }
	  }
	  for (; s < n; s++) { v->off[s] = 0; v->size[s] = 0; }
	}
	/* times */
	{ uint32_t ne = be32(stts + 4), j, s = 0, dts = 0, whole = 0, frac = 0;  /* ms = dts*1000/timescale without 64-bit math */
	  for (j = 0; j < ne && s < n; j++) {
		uint32_t cnt = be32(stts + 8 + j * 8), d = be32(stts + 12 + j * 8);
		for (i = 0; i < cnt && s < n; i++, s++) {
			v->ms[s] = whole + frac * 1000 / timescale;
			frac += d;
			if (frac >= timescale) { whole += (frac / timescale) * 1000; frac %= timescale; }
		}
		(void)dts;
	  }
	  for (; s < n; s++) v->ms[s] = n ? v->ms[s ? s - 1 : 0] : 0;
	}
	/* sync samples */
	if (stss) {
		uint32_t cnt = be32(stss + 4);
		memset(v->key, 0, n);
		for (i = 0; i < cnt; i++) { uint32_t s = be32(stss + 8 + i * 4); if (s >= 1 && s <= n) v->key[s - 1] = 1; }
	} else memset(v->key, 1, n);
	free(moov);
	return 0;
}

/* ---- AVI ---- */
static int fcc_is(const uint8_t *p, const char *a, const char *b, const char *c, const char *d) {
	const char *l[4]; int i, k;
	l[0] = a; l[1] = b; l[2] = c; l[3] = d;
	for (i = 0; i < 4; i++) {
		for (k = 0; k < 4; k++) { int x = p[k], y = l[i][k]; if (x >= 'a' && x <= 'z') x -= 32; if (y >= 'a' && y <= 'z') y -= 32; if (x != y) break; }
		if (k == 4) return 1;
	}
	return 0;
}
static int avi_open(vid_t *v, const char *path) {
	uint8_t h[12], ch[8]; long pos, fsz; uint32_t scale = 1, rate = 25, cnt = 0, i, dur_us, rem = 0, ms = 0;
	long movi = 0, movi_end = 0; int got = 0;
	v->f = fopen(path, "rb");
	if (!v->f) return fail("Cannot open file");
	fseek(v->f, 0, SEEK_END); fsz = ftell(v->f); fseek(v->f, 0, SEEK_SET);
	if (fread(h, 1, 12, v->f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "AVI ", 4)) return fail("Not an AVI file");
	pos = 12;
	while (pos + 8 <= fsz) {
		uint32_t sz; fseek(v->f, pos, SEEK_SET);
		if (fread(ch, 1, 8, v->f) != 8) break;
		sz = le32(ch + 4);
		if (!memcmp(ch, "LIST", 4)) {
			uint8_t lt[4]; if (fread(lt, 1, 4, v->f) != 4) break;
			if (!memcmp(lt, "hdrl", 4)) {
				uint8_t *b = malloc(sz); const uint8_t *p, *e;
				if (!b) return fail("Out of memory");
				if (fread(b, 1, sz - 4, v->f) != sz - 4) { free(b); break; }
				p = b; e = b + sz - 4;
				while (p + 8 <= e) {   /* walk the hdrl children; strl lists contain strh/strf */
					uint32_t csz = le32(p + 4); const uint8_t *q, *qe;
					if (!memcmp(p, "LIST", 4) && !memcmp(p + 8, "strl", 4) && !got) {
						q = p + 12; qe = p + 8 + csz; if (qe > e) qe = e;
						{ const uint8_t *strh = NULL, *strf = NULL;
						  while (q + 8 <= qe) {
							uint32_t qs = le32(q + 4);
							if (!memcmp(q, "strh", 4)) strh = q + 8;
							else if (!memcmp(q, "strf", 4)) strf = q + 8;
							q += 8 + qs + (qs & 1);
						  }
						  if (strh && strf && !memcmp(strh, "vids", 4)) {
							scale = le32(strh + 20); rate = le32(strh + 24);
							v->w = (int)le32(strf + 4); v->h = (int)le32(strf + 8); if (v->h < 0) v->h = -v->h;
							if (!memcmp(strf + 16, "MJPG", 4) || !memcmp(strf + 16, "mjpg", 4) || !memcmp(strh + 4, "MJPG", 4) || !memcmp(strh + 4, "mjpg", 4)) v->codec = 1;
							else if (fcc_is(strf + 16, "DIVX", "XVID", "FMP4", "MP4V") || fcc_is(strf + 16, "DX50", "DIV4", "DIV5", "3IV2") || fcc_is(strf + 16, "MP4S", "M4S2", "RMP4", "SEDG")) v->codec = 4;
							else if (fcc_is(strf + 16, "H263", "I263", "S263", "U263") || fcc_is(strf + 16, "VIV1", "VIV2", "x263", "L263")) v->codec = 3;
							else { char m[96]; snprintf(m, sizeof m, "AVI codec '%.4s' not supported yet", (const char*)(strf + 16)); free(b); return fail(m); }
							got = 1;
						  } }
					}
					p += 8 + csz + (csz & 1);
				}
				free(b);
			} else if (!memcmp(lt, "movi", 4)) { movi = pos + 12; movi_end = pos + 8 + sz; }
		}
		pos += 8 + sz + (sz & 1);
		if (movi && got) break;
	}
	if (!got) return fail("No video stream");
	if (!movi) return fail("No movi list");
	if (movi_end > fsz) movi_end = fsz;
	if (!scale || !rate) { scale = 1; rate = 25; }
	/* count video chunks */
	for (pos = movi; pos + 8 <= movi_end; ) {
		fseek(v->f, pos, SEEK_SET);
		if (fread(ch, 1, 8, v->f) != 8) break;
		if (ch[2] == 'd' && (ch[3] == 'c' || ch[3] == 'b') && ch[0] == '0' && ch[1] == '0') cnt++;
		pos += 8 + le32(ch + 4) + (le32(ch + 4) & 1);
	}
	if (!vid_alloc(v, cnt)) return fail("No frames / out of memory");
	dur_us = scale * 1000000u / rate;
	for (i = 0, pos = movi; pos + 8 <= movi_end && i < cnt; ) {
		uint32_t sz;
		fseek(v->f, pos, SEEK_SET);
		if (fread(ch, 1, 8, v->f) != 8) break;
		sz = le32(ch + 4);
		if (ch[0] == '0' && ch[1] == '0' && ch[2] == 'd' && (ch[3] == 'c' || ch[3] == 'b')) {
			v->off[i] = (uint32_t)pos + 8; v->size[i] = sz; v->key[i] = 1; v->ms[i] = ms;
			if (v->codec >= 3 && sz > 6) {   /* keyframe detection from the bitstream */
				uint8_t kb[96]; uint32_t kn = sz < sizeof kb ? sz : (uint32_t)sizeof kb, q;
				if (fread(kb, 1, kn, v->f) == kn) {
					v->key[i] = 0;
					if (v->codec == 3) v->key[i] = kn > 5 && (kb[4] & 2) == 0 ? 1 : 0;
					else for (q = 0; q + 4 < kn; q++)
						if (kb[q] == 0 && kb[q + 1] == 0 && kb[q + 2] == 1 && kb[q + 3] == 0xb6) { v->key[i] = (kb[q + 4] >> 6) == 0; break; }
				}
			}
			if (sz > v->maxsz) v->maxsz = sz;
			rem += dur_us; ms += rem / 1000; rem %= 1000; i++;
		}
		pos += 8 + sz + (sz & 1);
	}
	v->n = i;
	return 0;
}

/* ------------------------------------------------------------ video player */
static storage_t *h264;
static h263_t *h263;
static const char *vcodec_name(int c) { return c == 2 ? "H.264" : c == 3 ? "H.263" : c == 4 ? "MPEG-4" : "MJPEG"; }
static int h264_start(const vid_t *v) {
	uint32_t rd; const uint8_t *p = v->ps; int len = v->ps_len;
	if (h264) { h264bsdShutdown(h264); h264bsdFree(h264); h264 = NULL; }
	h264 = h264bsdAlloc();
	if (!h264 || h264bsdInit(h264, 1)) return -1;
	while (len > 0) {
		u32 r = h264bsdDecode(h264, (u8*)p, (u32)len, 0, &rd);
		if (r == H264BSD_ERROR || r == H264BSD_PARAM_SET_ERROR || r == H264BSD_MEMALLOC_ERROR) return -1;
		if (!rd && r != H264BSD_HDRS_RDY) break;
		p += rd; len -= (int)rd;
	}
	return 0;
}
/* feeds one AVCC sample (modified in place); returns 1 when a picture is ready, 0 if not, -1 on fatal error */
static int h264_frame(uint8_t *d, uint32_t n) {
	uint32_t pos = 0; int got = 0;
	while (pos + 4 <= n) {   /* length prefixes -> start codes */
		uint32_t l = be32(d + pos);
		d[pos] = 0; d[pos + 1] = 0; d[pos + 2] = 0; d[pos + 3] = 1;
		if (l > n - pos - 4) break;
		pos += 4 + l;
	}
	pos = 0;
	while (pos < n) {
		uint32_t rd = 0; u32 r = h264bsdDecode(h264, d + pos, n - pos, 0, &rd);
		if (r == H264BSD_MEMALLOC_ERROR) return -1;
		if (r == H264BSD_PIC_RDY) got = 1;
		if (!rd && r != H264BSD_HDRS_RDY) break;
		pos += rd;
	}
	return got;
}

static void fmt_time(char *o, uint32_t ms) { snprintf(o, 12, "%u:%02u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60)); }
static uint32_t find_frame(const vid_t *v, uint32_t t) {   /* last frame with ms <= t */
	uint32_t lo = 0, hi = v->n - 1;
	while (lo < hi) { uint32_t mid = (lo + hi + 1) / 2; if (v->ms[mid] <= t) lo = mid; else hi = mid - 1; }
	return lo;
}

int media_video(const char *path, const char *name) {
	vid_t v; uint8_t *buf = NULL; uint16_t *img = NULL; size_t cap = 0;
	uint32_t i = 0, t_base = 0, win_t, win_n = 0, drops = 0, dec_ms = 0, dec_n = 0, shown = 0; int fps10 = 0;
	int rot = 0, info = 1, paused = 0, ret = 0, w = 0, h = 0, have = 0, code, down, r;
	src_t cur; int busy = 0, mp4, pend = 0, vfail = 0, spd = 1, scrub = 0; uint32_t sc_t = 0, sc_tg = 0, sc_dl = 0;
	char t1[96], t2[40], ta[16], tb[16];
	memset(&v, 0, sizeof v); memset(&cur, 0, sizeof cur);
	sys_screen(); loading(name);
	mp4 = !ext_is(name, "avi");
	r = mp4 ? mp4_open(&v, path) : avi_open(&v, path);
	if (r) { vid_free(&v); return r; }
	if (!v.n || v.n > 200000) { vid_free(&v); return fail("No frames"); }
	buf = malloc(v.maxsz + 16);
	if (!buf) { vid_free(&v); return fail("Out of memory (frame buffer)"); }
	if (v.codec == 2 && h264_start(&v)) {
		char m[200]; int pf = v.prof;
		if (pf == 66) snprintf(m, sizeof m, "H.264 init failed");
		else snprintf(m, sizeof m, "H.264 %s profile unsupported. Only Baseline plays (no CABAC/B-frames); convert on a PC",
			pf == 77 ? "Main" : pf == 100 ? "High" : pf == 88 ? "Extended" : "this");
		free(buf); vid_free(&v); return fail(m);
	}
	if (v.codec >= 3) {
		h263 = h263_new();
		if (!h263) { free(buf); vid_free(&v); return fail("Out of memory"); }
		if (v.codec == 4 && v.ps && v.ps_len > 0) {
			int cr = h263_config(h263, v.ps, (size_t)v.ps_len);
			if (cr) { h263_free(h263); h263 = NULL; free(buf); vid_free(&v); return fail(cr == -2 && h263_err[0] ? h263_err : "Cannot parse MPEG-4 header"); }
		}
	}
	clear_screen();
	t_base = plat_ms(); win_t = plat_ms();
	while (i < v.n) {
		uint32_t now, due, tdec;
		/* ---- keys ---- */
		int seek = 0, redraw = 0; int32_t delta = 0;
		plat_idle_reset();
		while (pend || plat_key(&code, &down)) {
			if (pend) { code = pend; pend = 0; down = 1; }
			if (!down) continue;
			if (code == K_RSOFT) { ret = 0; goto out; }
			else if (code == K_OK) {
				if (spd != 1) { spd = 1; t_base = plat_ms() - v.ms[i ? i - 1 : 0]; redraw = 1; }
				else { paused = !paused; if (!paused) t_base = plat_ms() - v.ms[i ? i - 1 : 0]; redraw = 1; }
			}
			else if (code == K_LEFT) { delta = -10000; seek = 1; }
			else if (code == K_RIGHT) { delta = 10000; seek = 1; }
			else if (code == '7') { delta = -60000; seek = 1; }          /* long seek 1 min */
			else if (code == '9') { delta = 60000; seek = 1; }
			else if (code == '3' || code == '1') {                         /* fast forward / rewind, faster with each tap */
				int fw = code == '3';
				if (fw) spd = spd < 1 ? (spd == -2 ? 1 : spd / 2) : (spd == 1 ? 2 : spd < 16 ? spd * 2 : 16);
				else    spd = spd > 1 ? (spd == 2 ? 1 : spd / 2) : (spd == 1 ? -2 : spd > -16 ? spd * 2 : -16);
				paused = 0; sc_t = 0; redraw = 1;
				if (spd == 1) t_base = plat_ms() - v.ms[i ? i - 1 : 0];
			}
			/* volume keys, * and # are reserved for volume control (the video player has no sound yet) */
			else if (code == K_UP) { rot = (rot + 1) % 3; clear_screen(); redraw = 1; }
			else if (code == K_DOWN) { info = !info; clear_screen(); redraw = 1; }
			else if (code == K_LSOFT) {
				uint32_t cm = v.ms[i ? i - 1 : 0]; int a = vmenu(1);
				if (a == 1) { paused = !paused; }
				else if (a == 2) rot = (rot + 1) % 3;
				else if (a == 3) info = !info;
				else if (a == 4) {
					char b[400], fs[16]; uint32_t len = v.ms[v.n - 1] ? v.ms[v.n - 1] : 1;
					fmt_size(fs, sizeof fs, file_size(path));
					snprintf(b, sizeof b, "Properties\n%.26s\nType   %s %s\nSize   %dx%d\nFrames %u (%u.%u fps)\nLength %u:%02u\nFile   %s  %u kbps",
						name, mp4 ? "MP4/3GP" : "AVI", vcodec_name(v.codec), v.w, v.h, (unsigned)v.n,
						(unsigned)(v.n * 1000 / len), (unsigned)(v.n * 10000 / len % 10), (unsigned)(len / 60000), (unsigned)(len / 1000 % 60), fs,
						(unsigned)((uint32_t)(file_size(path) / 125) * 1000 / len));
					textbox(b);
				}
				else if (a == 5) stats_box();
				else if (a == 6) media_frameskip = !media_frameskip;
				else if (a == 7) { ret = 0; goto out; }
				t_base = plat_ms() - cm; clear_screen(); redraw = 1;
			}
		}
		if (seek) {
			uint32_t cm = v.ms[i ? i - 1 : 0], tgt, k;
			tgt = delta < 0 ? (cm > (uint32_t)-delta ? cm - (uint32_t)-delta : 0) : cm + (uint32_t)delta;
			k = find_frame(&v, tgt);
			if (delta > 0 && k + 1 >= v.n && v.n > 1) k = v.n - 2;
			while (k > 0 && !v.key[k]) k--;
			i = k; t_base = plat_ms() - v.ms[i]; spd = 1;
			if (v.codec == 2) h264_start(&v);
			have = v.codec >= 3 ? have : 0; paused = 0; drops = 0; clear_screen();
		}
		if (paused) {
			if (redraw && have) goto draw;
			if (redraw) goto ovl;
			plat_sleep(20); continue;
		}
		/* ---- fast forward / rewind ---- */
		if (spd != 1 && scrub != 2) {
			uint32_t nm = plat_ms();
			if (nm - sc_t < 250) { plat_sleep(10); continue; }
			sc_t = nm;
			{
				int32_t ci = i ? (int32_t)i - 1 : 0, k, tg;
				tg = (int32_t)v.ms[ci] + spd * 250;
				if (tg < 0) tg = 0;
				k = (int32_t)find_frame(&v, (uint32_t)tg);
				if (k >= (int32_t)v.n) k = (int32_t)v.n - 1;
				if (spd > 0) {
					int32_t k2 = k;
					while (k2 > ci && !v.key[k2]) k2--;
					if (k2 > ci) { i = (uint32_t)k2; scrub = 1; if (v.codec == 2) h264_start(&v); }
					else { scrub = 2; sc_tg = (uint32_t)tg; sc_dl = nm + 300; }   /* no key frame in between: decode ahead */
				} else {
					while (k > 0 && !v.key[k]) k--;
					if (k >= ci) { k = ci - 1; if (k < 0) k = 0; while (k > 0 && !v.key[k]) k--; }
					if (ci == 0) { spd = 1; t_base = plat_ms(); }
					i = (uint32_t)k; scrub = 1;
					if (v.codec == 2) h264_start(&v);
				}
			}
		}
		/* ---- late MJPEG frames are skipped ---- */
		now = plat_ms() - t_base;
		if (v.codec == 1 && !scrub) while (i + 1 < v.n && v.ms[i + 1] <= now) { i++; drops++; }
		/* ---- decode frame i ---- */
		tdec = plat_ms();
		if (v.size[i] == 0 || v.off[i] == 0) { i++; continue; }
		fseek(v.f, (long)v.off[i], SEEK_SET);
		if (fread(buf, 1, v.size[i], v.f) != v.size[i]) break;
		if (v.codec == 1) {
			if (jpeg_decode(buf, v.size[i], 640, &img, &cap, &w, &h) == 0) {
				memset(&cur, 0, sizeof cur); cur.sw = w; cur.sh = h; cur.rgb = img; cur.rgbs = w; have = 1;
			}
		} else if (v.codec >= 3) {
			int hr = h263_decode(h263, buf, v.size[i]);
			if (hr == 0) {
				int dw, dh; const uint8_t *py, *pu, *pv; int ys2, uvs2;
				h263_size(h263, &dw, &dh); h263_planes(h263, &py, &pu, &pv, &ys2, &uvs2);
				memset(&cur, 0, sizeof cur);
				cur.sw = dw; cur.sh = dh; cur.ys = ys2; cur.uvs = uvs2; cur.y = (uint8_t*)py; cur.u = (uint8_t*)pu; cur.v = (uint8_t*)pv;
				have = 1; vfail = 0;
			} else if (hr == 1) {
				if (!have) { i++; continue; }
			} else if (hr == -2 || (!have && ++vfail > 20)) {
				ret = fail(h263_err[0] ? h263_err : "Cannot decode this video"); goto out;
			} else if (hr == -1) { ret = fail("Out of memory (video)"); goto out; }
			else { if (!have) { i++; continue; } }
		} else {
			int g = h264_frame(buf, v.size[i]);
			if (g < 0) { ret = fail("H.264 decode error (out of memory?)"); goto out; }
			if (g) {
				u32 id, idr, err; u8 *pic = h264bsdNextOutputPicture(h264, &id, &idr, &err);
				if (pic) {
					u32 pw = h264bsdPicWidth(h264) * 16, ph = h264bsdPicHeight(h264) * 16, cf, cl, cw, ct, ch;
					h264bsdCroppingParams(h264, &cf, &cl, &cw, &ct, &ch);
					if (!cf) { cl = ct = 0; cw = pw; ch = ph; }
					memset(&cur, 0, sizeof cur);
					cur.sw = (int)cw; cur.sh = (int)ch; cur.ys = (int)pw; cur.uvs = (int)(pw / 2);
					cur.y = pic + ct * pw + cl;
					cur.u = pic + pw * ph + (ct / 2) * (pw / 2) + cl / 2;
					cur.v = pic + pw * ph + (pw / 2) * (ph / 2) + (ct / 2) * (pw / 2) + cl / 2;
					have = 1;
				} else g = 0;
			}
			if (!g) { i++; dec_ms += plat_ms() - tdec; dec_n++; continue; }
		}
		dec_ms += plat_ms() - tdec; dec_n++;
		if (scrub == 2) { if (v.ms[i] < sc_tg && plat_ms() < sc_dl && i + 1 < v.n) { i++; continue; } scrub = 1; }
		/* ---- wait until it is due ---- */
		due = v.ms[i];
		if (scrub) { scrub = 0; if (spd == 1) t_base = plat_ms() - due; due = 0; now = 1; }
		else for (;;) { now = plat_ms() - t_base; if (now >= due) break; plat_sleep(due - now > 8 ? 8 : (int)(due - now)); if (plat_key(&code, &down) && down) { pend = code; break; } }
		/* decode-bound codecs: dropping a decoded frame saves almost nothing, so when behind show every frame and slip the clock (slow motion) */
		if (!scrub && v.codec >= 2 && media_frameskip && now > due + 80 && i + 1 < v.n) {
			if (shown == 0 || now > due + 300) t_base += now - due;   /* far behind: re-sync */
			else { drops++; i++; continue; }                          /* slightly late: decoded but not shown */
		} else if (!scrub && v.codec >= 2 && !media_frameskip && now > due + 60) t_base += now - due;
		i++; shown++;
draw:
		if (busy) { plat_present_wait(); busy = 0; }
		if (have) render(&cur, rot);
ovl:
		if (busy) { plat_present_wait(); busy = 0; }
		if (info) {
			uint32_t pm = v.ms[i ? i - 1 : 0], tm = v.ms[v.n - 1];
			fmt_time(ta, pm); fmt_time(tb, tm);
			snprintf(t1, sizeof t1, "%s", name); bar(0, t1);
			if (spd != 1) snprintf(t2, sizeof t2, "%s/%s %s %dx", ta, tb, spd > 0 ? ">>" : "<<", spd > 0 ? spd : -spd);
			else snprintf(t2, sizeof t2, "%s/%s %d.%dfps d%u %ums", ta, tb, fps10 / 10, fps10 % 10, (unsigned)drops, (unsigned)(dec_n ? dec_ms / dec_n : 0));
			bar(SH - 16, t2);
		}
		plat_present_start(); busy = 1;
		if (plat_ms() - win_t >= 1000) { fps10 = (int)((win_n + 0) * 10000 / (plat_ms() - win_t)); win_n = 0; win_t = plat_ms(); } 
		win_n++;
	}
out:
	if (busy) plat_present_wait();
	if (h264) { h264bsdShutdown(h264); h264bsdFree(h264); h264 = NULL; }
	if (h263) { h263_free(h263); h263 = NULL; }
	free(img); free(buf); vid_free(&v);
	return ret;
}
