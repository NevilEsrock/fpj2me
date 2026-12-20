/* textfind.h - plain-text search / replace helpers for the viewer and editor.
 * cs = 0: ASCII case-insensitive (bytes >= 0x80 must match exactly); cs = 1: exact match.
 * No regular expressions. */
#ifndef TEXTFIND_H
#define TEXTFIND_H
#include <stdlib.h>
#include <string.h>

static int tf_lc(int c, int cs) { return !cs && c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* byte offset of the first match of f (length fl > 0) in t (length tl) at or after 'from'; -1 if none */
static long tf_find(const char *t, size_t tl, size_t from, const char *f, size_t fl, int cs) {
	size_t i, j; int c0;
	if (!fl || tl < fl) return -1;
	c0 = tf_lc((unsigned char)f[0], cs);
	for (i = from; i + fl <= tl; i++) {
		if (tf_lc((unsigned char)t[i], cs) != c0) continue;
		for (j = 1; j < fl; j++)
			if (tf_lc((unsigned char)t[i + j], cs) != tf_lc((unsigned char)f[j], cs)) break;
		if (j == fl) return (long)i;
	}
	return -1;
}

/* number of non-overlapping matches, scanning left to right */
static int tf_count(const char *t, size_t tl, const char *f, size_t fl, int cs) {
	int n = 0; long p; size_t from = 0;
	while ((p = tf_find(t, tl, from, f, fl, cs)) >= 0) { n++; from = (size_t)p + fl; }
	return n;
}

/* position of the match that starts at byte p: 1-based number among all matches (scanning from the
   start), and the total.  A match that is not on the left-to-right chain (overlap) counts as the
   previous chain match, never beyond the total. */
static int tf_pos(const char *t, size_t tl, const char *f, size_t fl, int cs, size_t p, int *total) {
	int n = 0, idx = 0; long q; size_t from = 0;
	while ((q = tf_find(t, tl, from, f, fl, cs)) >= 0) {
		n++; if ((size_t)q <= p) idx = n;
		from = (size_t)q + fl;
	}
	*total = n;
	return idx ? idx : (n ? 1 : 0);
}

/* new malloc'ed, NUL-terminated copy of t with every match of f replaced by r; *outlen = its length.
 * Returns NULL if out of memory. */
static char *tf_replace(const char *t, size_t tl, const char *f, size_t fl,
		const char *r, size_t rl, int cs, size_t *outlen) {
	int n = tf_count(t, tl, f, fl, cs);
	size_t nl = tl + (size_t)n * rl - (size_t)n * fl, from = 0, o = 0;
	char *b = malloc(nl + 1); long p;
	if (!b) return NULL;
	while ((p = tf_find(t, tl, from, f, fl, cs)) >= 0) {
		memcpy(b + o, t + from, (size_t)p - from); o += (size_t)p - from;
		memcpy(b + o, r, rl); o += rl;
		from = (size_t)p + fl;
	}
	memcpy(b + o, t + from, tl - from); o += tl - from;
	b[o] = 0;
	if (outlen) *outlen = o;
	return b;
}
#endif
