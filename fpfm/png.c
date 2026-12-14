/* Small streaming PNG decoder (own inflate with a 32 KB window; rows are unfiltered, converted and averaged down on the fly). */
#include <stdlib.h>
#include <string.h>
#include "png.h"

#define BG 0x78      /* colour that transparent pixels are blended with */

typedef struct { uint16_t cnt[16]; uint16_t sym[288]; uint16_t fast[512]; } huff_t;

typedef struct {
	/* input */
	const uint8_t *s, *e; uint32_t bb; int bc; int over;
	/* window */
	uint8_t *win; uint32_t wp, fp;
	huff_t lit, dst;
	/* image */
	uint32_t W, H; int depth, ctype, interlace, spp, bpp; size_t rb;
	uint8_t pal[768], palA[256]; int npal;
	int pass, py, pw, ph, px0, pdx, y0, dy;
	uint8_t *cur, *prev, *rgb; size_t have, lb;
	uint32_t *acc; int accn; int d; uint32_t ow, oh;
	uint16_t *out;
	int done, err;
} P;

static const uint16_t lbase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const uint8_t lext[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const uint16_t dbase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
static const uint8_t dext[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };

/* ---- pixels */
static void pack_row(P *p, int oy, const uint32_t *a, uint32_t rows) {
	uint32_t ox;
	for (ox = 0; ox < p->ow; ox++) {
		uint32_t cols = p->W - ox * p->d; uint32_t n, r, g, b;
		if (cols > (uint32_t)p->d) cols = p->d;
		n = cols * rows; r = a[ox * 3] / n; g = a[ox * 3 + 1] / n; b = a[ox * 3 + 2] / n;
		p->out[(size_t)oy * p->ow + ox] = (uint16_t)(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
	}
}
static void put565(P *p, int ox, int oy, const uint8_t *c) {
	p->out[(size_t)oy * p->ow + ox] = (uint16_t)(((c[0] & 0xf8) << 8) | ((c[1] & 0xfc) << 3) | (c[2] >> 3));
}

/* current (unfiltered) row -> p->rgb (3 bytes per pixel) */
static void to_rgb(P *p, const uint8_t *row, int n) {
	int x, dp = p->depth; uint8_t *o = p->rgb;
	for (x = 0; x < n; x++, o += 3) {
		int r, g, b, a = 255;
		switch (p->ctype) {
		case 0: case 4: {
			int v;
			if (dp == 16) { v = row[x * p->spp * 2]; if (p->ctype == 4) a = row[x * 4 + 2]; }
			else if (dp == 8) { v = row[x * p->spp]; if (p->ctype == 4) a = row[x * 2 + 1]; }
			else { int bit = x * dp, m = (1 << dp) - 1; v = (row[bit >> 3] >> (8 - dp - (bit & 7))) & m; v = v * 255 / m; }
			r = g = b = v; break; }
		case 2: case 6:
			if (dp == 16) { r = row[x * p->spp * 2]; g = row[x * p->spp * 2 + 2]; b = row[x * p->spp * 2 + 4]; if (p->ctype == 6) a = row[x * 8 + 6]; }
			else { r = row[x * p->spp]; g = row[x * p->spp + 1]; b = row[x * p->spp + 2]; if (p->ctype == 6) a = row[x * 4 + 3]; }
			break;
		default: {
			int idx;
			if (dp == 8) idx = row[x]; else { int bit = x * dp; idx = (row[bit >> 3] >> (8 - dp - (bit & 7))) & ((1 << dp) - 1); }
			if (idx >= p->npal) idx = 0;
			r = p->pal[idx * 3]; g = p->pal[idx * 3 + 1]; b = p->pal[idx * 3 + 2]; a = p->palA[idx]; }
		}
		if (a != 255) { r = (r * a + BG * (255 - a)) / 255; g = (g * a + BG * (255 - a)) / 255; b = (b * a + BG * (255 - a)) / 255; }
		o[0] = (uint8_t)r; o[1] = (uint8_t)g; o[2] = (uint8_t)b;
	}
}

static void start_pass(P *p) {
	static const uint8_t X0[7] = { 0,4,0,2,0,1,0 }, Y0[7] = { 0,0,4,0,2,0,1 }, DX[7] = { 8,8,4,4,2,2,1 }, DY[7] = { 8,8,8,4,4,2,2 };
	for (;;) {
		if (!p->interlace) { if (p->pass > 0) { p->done = 1; return; } p->px0 = 0; p->pdx = 1; p->y0 = 0; p->dy = 1; p->pw = p->W; p->ph = p->H; }
		else {
			if (p->pass >= 7) { p->done = 1; return; }
			p->px0 = X0[p->pass]; p->pdx = DX[p->pass]; p->y0 = Y0[p->pass]; p->dy = DY[p->pass];
			p->pw = p->W > (uint32_t)p->px0 ? (p->W - p->px0 + p->pdx - 1) / p->pdx : 0;
			p->ph = p->H > (uint32_t)p->y0 ? (p->H - p->y0 + p->dy - 1) / p->dy : 0;
		}
		p->pass++;
		if (p->pw > 0 && p->ph > 0) break;
	}
	p->py = 0; p->rb = ((size_t)p->pw * p->spp * p->depth + 7) / 8; p->lb = p->rb + 1; p->have = 0;
	memset(p->prev, 0, p->rb + 8);
}

static void row_done(P *p) {
	size_t i, rb = p->rb; int bpp = p->bpp; uint8_t *r = p->cur + 1, *pr = p->prev; int f = p->cur[0];
	if (f > 4) { p->err = 1; return; }
	for (i = 0; i < rb; i++) {
		int a = i >= (size_t)bpp ? r[i - bpp] : 0, b = pr[i], c = i >= (size_t)bpp ? pr[i - bpp] : 0, v = r[i];
		switch (f) {
		case 1: v += a; break;
		case 2: v += b; break;
		case 3: v += (a + b) >> 1; break;
		case 4: { int pa = b - c, pb = a - c, pc = pa + pb, q;
			if (pa < 0) pa = -pa; if (pb < 0) pb = -pb; if (pc < 0) pc = -pc;
			q = (pa <= pb && pa <= pc) ? a : pb <= pc ? b : c; v += q; break; }
		}
		r[i] = (uint8_t)v;
	}
	{
		int y = p->y0 + p->py * p->dy;
		to_rgb(p, r, p->pw);
		if (!p->interlace) {
			if (p->d == 1) { int x; for (x = 0; x < p->pw; x++) put565(p, x, y, p->rgb + x * 3); }
			else {
				int x; uint32_t *a = p->acc;
				for (x = 0; x < p->pw; x++) { uint32_t *q = a + (x / p->d) * 3; q[0] += p->rgb[x * 3]; q[1] += p->rgb[x * 3 + 1]; q[2] += p->rgb[x * 3 + 2]; }
				p->accn++;
				if (p->accn == p->d || (uint32_t)y == p->H - 1) { pack_row(p, y / p->d, a, p->accn); memset(a, 0, (size_t)p->ow * 12); p->accn = 0; }
			}
		} else if (y % p->d == 0) {
			int x;
			for (x = 0; x < p->pw; x++) { int fx = p->px0 + x * p->pdx; if (fx % p->d == 0) put565(p, fx / p->d, y / p->d, p->rgb + x * 3); }
		}
	}
	{ uint8_t *t = p->cur; p->cur = p->prev; p->prev = t; }      /* cur and prev have the same size; the new prev has its filter byte too, so shift */
	/* prev must hold the row bytes at offset 0: copy back */
	memmove(p->prev, p->prev + 1, rb);
	p->py++;
	if (p->py >= p->ph) start_pass(p);
}

/* bytes from the inflater */
static void feed(P *p, const uint8_t *b, size_t n) {
	while (n && !p->done && !p->err) {
		size_t k = p->lb - p->have;
		if (k > n) k = n;
		memcpy(p->cur + p->have, b, k); p->have += k; b += k; n -= k;
		if (p->have == p->lb) { row_done(p); p->have = 0; }
	}
}
static void flush(P *p) {
	while (p->fp != p->wp && !p->done && !p->err) {
		uint32_t i = p->fp & 0x7fff, n = p->wp - p->fp;
		if (n > 0x8000 - i) n = 0x8000 - i;
		feed(p, p->win + i, n); p->fp += n;
	}
}

/* ---- inflate */
static int need(P *p, int n) {
	while (p->bc < n) { uint32_t b = 0; if (p->s < p->e) b = *p->s++; else p->over++; p->bb |= b << p->bc; p->bc += 8; }
	return 0;
}
static uint32_t bits(P *p, int n) {
	uint32_t v;
	if (!n) return 0;
	need(p, n); v = p->bb & ((1u << n) - 1); p->bb >>= n; p->bc -= n; return v;
}
static int build(huff_t *h, const uint8_t *lens, int n) {
	uint16_t offs[16]; int i, L, k; uint32_t code;
	memset(h->cnt, 0, sizeof h->cnt); memset(h->fast, 0, sizeof h->fast);
	for (i = 0; i < n; i++) h->cnt[lens[i]]++;
	h->cnt[0] = 0;
	for (offs[1] = 0, L = 1; L < 15; L++) offs[L + 1] = offs[L] + h->cnt[L];
	for (i = 0; i < n; i++) if (lens[i]) h->sym[offs[lens[i]]++] = (uint16_t)i;
	code = 0; k = 0;
	for (L = 1; L < 16; L++) {
		int j;
		for (j = 0; j < h->cnt[L]; j++, k++, code++) {
			if (L <= 9) {
				uint32_t rev = 0, c = code; int t; uint32_t q;
				for (t = 0; t < L; t++) { rev = (rev << 1) | (c & 1); c >>= 1; }
				for (q = rev; q < 512; q += 1u << L) h->fast[q] = (uint16_t)((h->sym[k] << 4) | L);
			}
		}
		code <<= 1;
	}
	return 0;
}
static int decode(P *p, huff_t *h) {
	int sum = 0, cur = 0, len = 0; uint16_t f;
	need(p, 15);
	f = h->fast[p->bb & 511];
	if (f) { int l = f & 15; p->bb >>= l; p->bc -= l; return f >> 4; }
	do {
		uint32_t b = p->bb & 1; p->bb >>= 1; p->bc--;
		cur = 2 * cur + (int)b; len++;
		if (len > 15) return -1;
		sum += h->cnt[len]; cur -= h->cnt[len];
	} while (cur >= 0);
	return h->sym[sum + cur];
}
static void outb(P *p, uint8_t b) { p->win[p->wp & 0x7fff] = b; p->wp++; }

static int inflate_all(P *p) {
	int final;
	do {
		int type; final = (int)bits(p, 1); type = (int)bits(p, 2);
		if (type == 0) {
			uint32_t len, nlen;
			p->bb >>= p->bc & 7; p->bc -= p->bc & 7;
			len = bits(p, 16); nlen = bits(p, 16);
			if ((len ^ 0xffff) != nlen) return -1;
			while (len--) { outb(p, (uint8_t)bits(p, 8)); if (p->wp - p->fp >= 8192) { flush(p); if (p->done) return 0; if (p->err) return -1; } if (p->over > 8) return -1; }
		} else if (type == 1 || type == 2) {
			uint8_t lens[320]; int i;
			if (type == 1) {
				for (i = 0; i < 144; i++) lens[i] = 8;
				for (; i < 256; i++) lens[i] = 9;
				for (; i < 280; i++) lens[i] = 7;
				for (; i < 288; i++) lens[i] = 8;
				build(&p->lit, lens, 288);
				for (i = 0; i < 30; i++) lens[i] = 5;
				build(&p->dst, lens, 30);
			} else {
				static const uint8_t ord[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
				int hlit = (int)bits(p, 5) + 257, hdist = (int)bits(p, 5) + 1, hclen = (int)bits(p, 4) + 4, n = 0;
				uint8_t cl[19]; huff_t ch;
				if (hlit > 286 || hdist > 30) return -1;
				memset(cl, 0, sizeof cl);
				for (i = 0; i < hclen; i++) cl[ord[i]] = (uint8_t)bits(p, 3);
				build(&ch, cl, 19);
				while (n < hlit + hdist) {
					int s = decode(p, &ch), rep, val = 0;
					if (s < 0) return -1;
					if (s < 16) { lens[n++] = (uint8_t)s; continue; }
					if (s == 16) { if (!n) return -1; val = lens[n - 1]; rep = 3 + (int)bits(p, 2); }
					else if (s == 17) rep = 3 + (int)bits(p, 3);
					else rep = 11 + (int)bits(p, 7);
					if (n + rep > hlit + hdist) return -1;
					while (rep--) lens[n++] = (uint8_t)val;
				}
				build(&p->lit, lens, hlit);
				build(&p->dst, lens + hlit, hdist);
			}
			for (;;) {
				int s = decode(p, &p->lit);
				if (s < 0 || p->over > 8) return -1;
				if (s < 256) outb(p, (uint8_t)s);
				else if (s == 256) break;
				else {
					int len, dist, ds; uint32_t from;
					s -= 257; if (s >= 29) return -1;
					len = lbase[s] + (int)bits(p, lext[s]);
					ds = decode(p, &p->dst); if (ds < 0 || ds >= 30) return -1;
					dist = dbase[ds] + (int)bits(p, dext[ds]);
					if ((uint32_t)dist > p->wp) return -1;
					from = p->wp - dist;
					while (len--) { outb(p, p->win[from & 0x7fff]); from++; }
				}
				if (p->wp - p->fp >= 8192) { flush(p); if (p->done) return 0; if (p->err) return -1; }
			}
		} else return -1;
	} while (!final);
	flush(p);
	return 0;
}

static uint32_t be32(const uint8_t *q) { return (uint32_t)q[0] << 24 | q[1] << 16 | q[2] << 8 | q[3]; }

int png_decode(uint8_t *data, size_t n, int maxdim, size_t budget, uint16_t **outp, int *w, int *h, int *fw, int *fh) {
	P *p; size_t pos = 8, cpos = 0, i; int rc = -2, gotihdr = 0;
	uint8_t *z;
	*outp = NULL;
	if (n < 33 || memcmp(data, "\x89PNG\r\n\x1a\n", 8)) return -2;
	p = calloc(1, sizeof *p);
	if (!p) return -1;
	memset(p->palA, 255, sizeof p->palA);
	z = data;      /* joined IDAT data is built in place, at the start of the buffer (always behind the read position) */
	while (pos + 12 <= n) {
		uint32_t len = be32(data + pos); const uint8_t *t = data + pos + 4, *c = data + pos + 8;
		if (len > n - pos - 12) len = (uint32_t)(n - pos - 12);
		if (!memcmp(t, "IHDR", 4) && len >= 13) {
			p->W = be32(c); p->H = be32(c + 4); p->depth = c[8]; p->ctype = c[9]; p->interlace = c[12]; gotihdr = 1;
		} else if (!memcmp(t, "PLTE", 4)) {
			p->npal = len / 3 > 256 ? 256 : (int)(len / 3); memcpy(p->pal, c, (size_t)p->npal * 3);
		} else if (!memcmp(t, "tRNS", 4) && p->ctype == 3) {
			for (i = 0; i < len && i < 256; i++) p->palA[i] = c[i];
		} else if (!memcmp(t, "IDAT", 4)) {
			memmove(z + cpos, c, len); cpos += len;
		} else if (!memcmp(t, "IEND", 4)) break;
		pos += 12 + (size_t)len;
	}
	if (!gotihdr || !p->W || !p->H || p->W > 65535 || p->H > 65535 || cpos < 6) goto bad;
	switch (p->ctype) {
	case 0: if (p->depth != 1 && p->depth != 2 && p->depth != 4 && p->depth != 8 && p->depth != 16) goto bad; p->spp = 1; break;
	case 2: if (p->depth != 8 && p->depth != 16) goto bad; p->spp = 3; break;
	case 3: if (p->depth > 8 || p->depth == 3 || p->depth == 5 || p->depth == 6 || p->depth == 7 || !p->depth) goto bad; p->spp = 1; break;
	case 4: if (p->depth != 8 && p->depth != 16) goto bad; p->spp = 2; break;
	case 6: if (p->depth != 8 && p->depth != 16) goto bad; p->spp = 4; break;
	default: goto bad;
	}
	p->bpp = (p->spp * p->depth + 7) / 8;
	/* reduction factor */
	{
		uint32_t big = p->W > p->H ? p->W : p->H; int d = 1;
		while ((int)((big + d - 1) / d) > maxdim) d++;
		for (;;) {
			uint32_t ow = (p->W + d - 1) / d, oh = (p->H + d - 1) / d;
			if ((size_t)ow * oh * 2 <= budget || ow < 8) break;
			d++;
		}
		p->d = d; p->ow = (p->W + d - 1) / d; p->oh = (p->H + d - 1) / d;
	}
	{
		size_t maxrb = ((size_t)p->W * p->spp * p->depth + 7) / 8;
		p->out = calloc((size_t)p->ow * p->oh, 2);
		p->win = malloc(0x8000);
		p->cur = malloc(maxrb + 16); p->prev = malloc(maxrb + 16); p->rgb = malloc((size_t)p->W * 3 + 3);
		p->acc = calloc((size_t)p->ow * 3 + 3, 4);
		if (!p->out || !p->win || !p->cur || !p->prev || !p->rgb || !p->acc) { rc = -1; goto bad; }
	}
	start_pass(p);
	p->s = z + 2; p->e = z + cpos;      /* skip the zlib header */
	if ((z[0] & 15) != 8) goto bad;
	if (inflate_all(p) < 0 && !p->done) {
		/* damaged stream: keep what was decoded if most of the picture is there */
		if (p->interlace || p->pass == 0 || p->py < (int)(p->H / 2)) goto bad;
	}
	if (!p->interlace && !p->done && p->accn) pack_row(p, (int)(p->y0 + (p->py - 1) * p->dy) / p->d, p->acc, (uint32_t)p->accn);
	*outp = p->out; p->out = NULL;
	*w = (int)p->ow; *h = (int)p->oh; *fw = (int)p->W; *fh = (int)p->H;
	rc = 0;
bad:
	free(p->out); free(p->win); free(p->cur); free(p->prev); free(p->rgb); free(p->acc); free(p);
	return rc;
}
