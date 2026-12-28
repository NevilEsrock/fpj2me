#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "guiutil.h"
#include "gui_env.h"
/* Over a paused game the big buffers come from a block of the Java heap that main.c lent (bump allocation; a block is given back only
   when it is the last one, which is how the pop-up pictures come and go). Everything else, and all small requests, use malloc. */
static unsigned char *ar_base; static size_t ar_size, ar_top;
void *gui_malloc(size_t n);
void gui_arena_set(void *p, size_t n) { ar_base = p; ar_size = n; ar_top = 0; }
void *gui_tmp(size_t n) {          /* a big buffer that is gone again before the GUI returns (pop-up pictures) */
	if (ar_base) {
		size_t need = (n + 8 + 7) & ~(size_t)7;
		if (ar_top + need <= ar_size) { unsigned char *p = ar_base + ar_top; *(size_t *)p = need; ar_top += need; return p + 8; }
	}
	return NULL;
}
void *gui_malloc(size_t n) { return genv_can_alloc(n + 24576) ? malloc(n) : NULL; }
void *gui_calloc(size_t n, size_t m) { void *p = gui_malloc(n * m); if (p) memset(p, 0, n * m); return p; }
void gui_free(void *p) {
	unsigned char *c = p;
	if (ar_base && c > ar_base && c < ar_base + ar_size) { size_t need = *(size_t *)(c - 8); if ((size_t)(c - 8 - ar_base) + need == ar_top) ar_top -= need; return; }
	free(p);
}
#define malloc(n) gui_malloc(n)
#define calloc(n, m) gui_calloc(n, m)
#define free(p) gui_free(p)

/* ---- manifest */
static int ci_eq(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; } return 1; }
int mf_get(const char *mf, const char *key, char *out, int n) {
	size_t kl = strlen(key); const char *p = mf;
	while (*p) {
		const char *e = p; int o = 0;
		while (*e && *e != '\n') e++;
		if (ci_eq(p, key, kl) && p[kl] == ':') {
			const char *v = p + kl + 1;
			for (;;) {
				const char *le = e; if (le > v && le[-1] == '\r') le--;
				while (*v == ' ' && o == 0) v++;
				while (v < le && o < n - 1) out[o++] = *v++;
				if (*e != '\n' || e[1] != ' ') break;
				v = e + 2; e = v; while (*e && *e != '\n') e++;       /* continuation line */
			}
			out[o] = 0; return 1;
		}
		p = *e ? e + 1 : e;
	}
	return 0;
}
int mf_field(const char *val, int k, char *out, int n) {
	const char *p = val; int o = 0;
	while (k > 0 && *p) { if (*p == ',') k--; p++; }
	if (k > 0) { out[0] = 0; return 0; }
	while (*p == ' ') p++;
	while (*p && *p != ',' && o < n - 1) out[o++] = *p++;
	while (o > 0 && out[o - 1] == ' ') o--;
	out[o] = 0; return o > 0;
}

/* ---- png icon */
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
int png_icon(const uint8_t *d, uint32_t n, int size, uint16_t *px, uint8_t *al) {
	static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
	uint32_t w = 0, h = 0, zl = 0, rawlen, stride, bpp, bits, y;
	int depth = 0, ctype = -1, il = 0, np = 0, nt = 0, ch;
	uint8_t pal[256][3], tr[256], *z = NULL, *raw = NULL; int ok = 0;
	if (n < 33 || memcmp(d, sig, 8)) return 0;
	memset(tr, 255, sizeof tr);
	{ uint32_t q = 8;
	  while (q + 12 <= n) {
		uint32_t len = be32(d + q); const uint8_t *t = d + q + 4, *c = d + q + 8;
		if (len > n || q + 12 + len > n) return 0;
		if (!memcmp(t, "IHDR", 4) && len >= 13) { w = be32(c); h = be32(c + 4); depth = c[8]; ctype = c[9]; il = c[12]; }
		else if (!memcmp(t, "PLTE", 4)) { np = len / 3 > 256 ? 256 : len / 3; for (int i = 0; i < np; i++) memcpy(pal[i], c + i * 3, 3); }
		else if (!memcmp(t, "tRNS", 4) && ctype == 3) { nt = len > 256 ? 256 : len; memcpy(tr, c, nt); }
		else if (!memcmp(t, "IDAT", 4)) zl += len;
		else if (!memcmp(t, "IEND", 4)) break;
		q += 12 + len;
	  } }
	if (!w || !h || w > 512 || h > 512 || il || !zl || (ctype != 0 && ctype != 2 && ctype != 3 && ctype != 4 && ctype != 6)) return 0;
	if (!(depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16) || (ctype == 3 && depth > 8) || ((ctype == 2 || ctype == 4 || ctype == 6) && depth < 8)) return 0;
	ch = ctype == 0 ? 1 : ctype == 2 ? 3 : ctype == 3 ? 1 : ctype == 4 ? 2 : 4;
	bits = ch * depth; stride = (w * bits + 7) / 8; bpp = bits >= 8 ? bits / 8 : 1; rawlen = (stride + 1) * h;
	z = malloc(zl); raw = malloc(rawlen);
	if (!z || !raw) goto done;
	{ uint32_t q = 8, zp = 0;
	  while (q + 12 <= n) { uint32_t len = be32(d + q); if (!memcmp(d + q + 4, "IDAT", 4)) { memcpy(z + zp, d + q + 8, len); zp += len; } q += 12 + len; }
	  if (zp < 6 || res_inflate(z + 2, zp - 2, raw, rawlen)) goto done; }
	for (y = 0; y < h; y++) {
		uint8_t *row = raw + y * (stride + 1) + 1, *prev = y ? row - (stride + 1) : NULL; int ft = row[-1];
		for (uint32_t i = 0; i < stride; i++) {
			int x = i >= bpp ? row[i - bpp] : 0, b = prev ? prev[i] : 0, c = (prev && i >= bpp) ? prev[i - bpp] : 0, v = row[i];
			switch (ft) {
			case 1: v += x; break; case 2: v += b; break; case 3: v += (x + b) >> 1; break;
			case 4: { int pp = x + b - c, pa = pp > x ? pp - x : x - pp, pb = pp > b ? pp - b : b - pp, pc = pp > c ? pp - c : c - pp; v += (pa <= pb && pa <= pc) ? x : (pb <= pc ? b : c); break; }
			}
			row[i] = (uint8_t)v;
		}
	}
	for (int oy = 0; oy < size; oy++) for (int ox = 0; ox < size; ox++) {
		uint32_t sx = (uint32_t)ox * w / size, sy = (uint32_t)oy * h / size; const uint8_t *row = raw + sy * (stride + 1) + 1;
		unsigned r, g, b, a = 255;
		if (ctype == 3 || ctype == 0) {
			unsigned v;
			if (depth == 8) v = row[sx]; else if (depth == 16) v = row[sx * 2];
			else { unsigned per = 8 / depth; v = (row[sx / per] >> (8 - depth - (sx % per) * depth)) & ((1u << depth) - 1); }
			if (ctype == 3) { if ((int)v >= np) v = 0; r = pal[v][0]; g = pal[v][1]; b = pal[v][2]; a = tr[v]; }
			else { if (depth < 8) v = v * 255 / ((1u << depth) - 1); r = g = b = v; }
		} else {
			unsigned st = depth / 8; const uint8_t *q = row + sx * ch * st;
			if (ctype == 4) { r = g = b = q[0]; a = q[st]; }
			else { r = q[0]; g = q[st]; b = q[2 * st]; if (ctype == 6) a = q[3 * st]; }
		}
		px[oy * size + ox] = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
		al[oy * size + ox] = (uint8_t)a;
	}
	ok = 1;
done:
	free(z); free(raw);
	return ok;
}

/* ---- key = value files */
static char *slurp(const char *path, long *n) {
	FILE *f = fopen(path, "rb"); char *b; long k;
	if (!f) return NULL;
	b = malloc(16385); if (!b) { fclose(f); return NULL; }
	k = (long)fread(b, 1, 16384, f); fclose(f); b[k] = 0; *n = k; return b;
}
static int key_of(const char *line, const char *e, char *k, int kn) {      /* key of "key = value" (not a comment) */
	const char *p = line, *eq;
	while (p < e && (*p == ' ' || *p == '\t')) p++;
	if (p >= e || *p == '#') return 0;
	for (eq = p; eq < e && *eq != '='; eq++) ;
	if (eq >= e) return 0;
	while (eq > p && (eq[-1] == ' ' || eq[-1] == '\t')) eq--;
	if (eq - p >= kn) return 0;
	memcpy(k, p, eq - p); k[eq - p] = 0; return 1;
}
static void val_of(const char *line, const char *e, char *v, int vn) {
	const char *p = memchr(line, '=', e - line) ; int o = 0;
	p++; while (p < e && (*p == ' ' || *p == '\t')) p++;
	while (p < e && o < vn - 1) v[o++] = *p++;
	while (o > 0 && (v[o - 1] <= ' ')) o--;
	v[o] = 0;
}
int gcfg_get(const char *path, const char *key, char *out, int n) {
	long len; char *b = slurp(path, &len), *p; int found = 0;
	if (!b) return 0;
	for (p = b; *p && !found;) {
		char *e = strchr(p, '\n'); char k[48];
		if (!e) e = p + strlen(p);
		if (key_of(p, e, k, sizeof k) && !strcmp(k, key)) { val_of(p, e, out, n); found = 1; }
		p = *e ? e + 1 : e;
	}
	free(b); return found;
}
static int write_all(const char *path, const char *b, size_t n) { FILE *f = fopen(path, "wb"); if (!f) return 0; fwrite(b, 1, n, f); fclose(f); return 1; }
int gcfg_set(const char *path, const char *key, const char *val) {
	long len = 0; char *b = slurp(path, &len), *o, *p; size_t on = 0; int done = 0, ok;
	if (!b) { b = malloc(2); if (!b) return 0; b[0] = 0; }
	o = malloc(len + strlen(key) + strlen(val) + 16);
	if (!o) { free(b); return 0; }
	for (p = b; *p;) {
		char *e = strchr(p, '\n'); char k[48]; size_t ll;
		if (!e) e = p + strlen(p);
		ll = (size_t)(e - p) + (*e ? 1 : 0);
		if (!done && key_of(p, e, k, sizeof k) && !strcmp(k, key)) { on += sprintf(o + on, "%s = %s\n", key, val); done = 1; }
		else { memcpy(o + on, p, ll); on += ll; }
		p += ll;
	}
	if (!done) { if (on && o[on - 1] != '\n') o[on++] = '\n'; on += sprintf(o + on, "%s = %s\n", key, val); }
	ok = write_all(path, o, on); free(o); free(b); return ok;
}
int gcfg_unset(const char *path, const char *key) {
	long len = 0; char *b = slurp(path, &len), *o, *p; size_t on = 0; int ok;
	if (!b) return 1;
	o = malloc(len + 1); if (!o) { free(b); return 0; }
	for (p = b; *p;) {
		char *e = strchr(p, '\n'); char k[48]; size_t ll;
		if (!e) e = p + strlen(p);
		ll = (size_t)(e - p) + (*e ? 1 : 0);
		if (!(key_of(p, e, k, sizeof k) && !strcmp(k, key))) { memcpy(o + on, p, ll); on += ll; }
		p += ll;
	}
	ok = write_all(path, o, on); free(o); free(b); return ok;
}
int gcfg_each(const char *path, gcfg_cb cb, void *ctx) {
	long len; char *b = slurp(path, &len), *p;
	if (!b) return 0;
	for (p = b; *p;) {
		char *e = strchr(p, '\n'); char k[48], v[160];
		if (!e) e = p + strlen(p);
		if (key_of(p, e, k, sizeof k)) { val_of(p, e, v, sizeof v); cb(ctx, k, v); }
		p = *e ? e + 1 : e;
	}
	free(b); return 1;
}
