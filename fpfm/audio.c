/* Audio file metadata: MP3 (ID3v2, Xing/VBRI), AAC (ADTS, also inside .mp3), M4A/MP4 audio, WAV, FLAC, Ogg. Detection is by content. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"

void (*audio_trace)(const char *stage);
#define TR(s) do { if (audio_trace) audio_trace(s); } while (0)
static int ncase(const char *a, const char *b, size_t n) {
	for (; n; n--, a++, b++) { int x = *a | 32, y = *b | 32; if (x != y) return 1; if (!*a) break; }
	return 0;
}
static uint32_t b32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t l32(const uint8_t *p) { return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
static uint32_t l16(const uint8_t *p) { return (uint32_t)p[1] << 8 | p[0]; }
static uint32_t ss32(const uint8_t *p) { return (uint32_t)(p[0] & 127) << 21 | (p[1] & 127) << 14 | (p[2] & 127) << 7 | (p[3] & 127); }

/* n samples at rate -> ms without 64-bit math */
static uint32_t samples_ms(uint32_t n, uint32_t rate) { return rate ? n / rate * 1000 + (n % rate) * 1000 / rate : 0; }

static void set_text(char *dst, size_t cap, const uint8_t *p, size_t len, int enc) {
	size_t o = 0, i = 0;
	if (enc == 1 || enc == 2) {
		int be = enc == 2;
		if (len >= 2 && p[0] == 0xff && p[1] == 0xfe) { i = 2; be = 0; }
		else if (len >= 2 && p[0] == 0xfe && p[1] == 0xff) { i = 2; be = 1; }
		for (; i + 1 < len && o + 1 < cap; i += 2) {
			uint32_t c = be ? (uint32_t)p[i] << 8 | p[i + 1] : (uint32_t)p[i + 1] << 8 | p[i];
			if (!c) break;
			dst[o++] = c >= 0x20 && c < 0x7f ? (char)c : '?';
		}
	} else {
		for (; i < len && o + 1 < cap; i++) {
			if (!p[i]) break;
			if (p[i] >= 0x80) { if (p[i] >= 0xc0) dst[o++] = '?'; }    /* UTF-8: one '?' per non-ASCII character */
			else dst[o++] = p[i] >= 0x20 ? (char)p[i] : ' ';
		}
	}
	while (o && dst[o - 1] == ' ') o--;
	dst[o] = 0;
}

/* ---- ID3v2: returns offset of the first byte after the tag (0 = no tag) ---- */
static uint32_t id3v2(FILE *f, ainfo_t *a) {
	uint8_t h[10], fh[10]; uint32_t end, pos, hl; int ver;
	fseek(f, 0, SEEK_SET);
	if (fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3) || h[3] < 2 || h[3] > 4) return 0;
	ver = h[3]; end = 10 + ss32(h + 6) + ((h[5] & 0x10) ? 10 : 0); pos = 10; hl = ver == 2 ? 6 : 10;
	if (h[5] & 0x40) { uint8_t e[4]; if (fread(e, 1, 4, f) == 4) pos += ver == 4 ? ss32(e) : 4 + b32(e); }
	while (pos + hl <= end) {
		uint32_t fsz, rd; uint8_t buf[300]; char id[5] = { 0 };
		fseek(f, (long)pos, SEEK_SET);
		if (fread(fh, 1, hl, f) != hl || !fh[0]) break;
		memcpy(id, fh, ver == 2 ? 3 : 4);
		fsz = ver == 2 ? (uint32_t)fh[3] << 16 | fh[4] << 8 | fh[5] : ver == 4 ? ss32(fh + 4) : b32(fh + 4);
		if (pos + hl + fsz > end || !fsz) break;
		rd = fsz < sizeof buf ? fsz : (uint32_t)sizeof buf;
		if (fread(buf, 1, rd, f) != rd) break;
		if (!strcmp(id, "TIT2") || !strcmp(id, "TT2")) set_text(a->title, sizeof a->title, buf + 1, rd - 1, buf[0]);
		else if (!strcmp(id, "TPE1") || !strcmp(id, "TP1")) set_text(a->artist, sizeof a->artist, buf + 1, rd - 1, buf[0]);
		else if (!strcmp(id, "TALB") || !strcmp(id, "TAL")) set_text(a->album, sizeof a->album, buf + 1, rd - 1, buf[0]);
		else if (!strcmp(id, "TYER") || !strcmp(id, "TYE") || !strcmp(id, "TDRC")) { set_text(a->year, sizeof a->year, buf + 1, rd - 1, buf[0]); a->year[4] = 0; }
		else if (!strcmp(id, "TLEN")) { char t[16]; set_text(t, sizeof t, buf + 1, rd - 1, buf[0]); a->duration_ms = (uint32_t)atoi(t); }
		else if ((!strcmp(id, "APIC") || !strcmp(id, "PIC")) && !a->cover_len) {
			uint32_t k = 1;
			if (ver == 2) k += 3; else { while (k < rd && buf[k]) k++; k++; }   /* mime */
			k++;                                                                /* picture type */
			if (buf[0] == 1 || buf[0] == 2) { while (k + 1 < rd && (buf[k] || buf[k + 1])) k += 2; k += 2; }
			else { while (k < rd && buf[k]) k++; k++; }                         /* description */
			if (k + 2 < rd && buf[k] == 0xff && buf[k + 1] == 0xd8 && fsz > k) { a->cover_off = pos + hl + k; a->cover_len = fsz - k; }
		}
		pos += hl + fsz;
	}
	return end;
}

static const int br_tab[5][15] = {
	{ 0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448 },    /* v1 L1 */
	{ 0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384 },       /* v1 L2 */
	{ 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 },        /* v1 L3 */
	{ 0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256 },       /* v2 L1 */
	{ 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 } };          /* v2 L2/L3 */
static const uint32_t sr_tab[3][3] = { { 11025, 12000, 8000 }, { 0, 0, 0 }, { 22050, 24000, 16000 } };

/* MPEG audio header -> 1 when valid */
static int mpeg_hdr(const uint8_t *h, int *ver, int *layer, int *br, uint32_t *sr, int *ch, int *spf, int *flen) {
	int v = h[1] >> 3 & 3, l = h[1] >> 1 & 3, bi = h[2] >> 4, si = h[2] >> 2 & 3, pad = h[2] >> 1 & 1, t;
	if (h[0] != 0xff || (h[1] & 0xe0) != 0xe0 || v == 1 || l == 0 || bi == 0 || bi == 15 || si == 3) return 0;
	*ver = v == 3 ? 1 : 2; *layer = 4 - l; *ch = (h[3] >> 6) == 3 ? 1 : 2;
	*sr = v == 3 ? (si == 0 ? 44100 : si == 1 ? 48000 : 32000) : sr_tab[v][si];
	t = v == 3 ? (l == 3 ? 0 : l == 2 ? 1 : 2) : (l == 3 ? 3 : 4);
	*br = br_tab[t][bi];
	*spf = l == 3 ? 384 : (l == 2 || v == 3) ? 1152 : 576;
	*flen = l == 3 ? (12 * *br * 1000 / (int)*sr + pad) * 4 : (*spf / 8) * *br * 1000 / (int)*sr + pad;
	return *flen > 4;
}
static const uint32_t adts_sr[13] = { 96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350 };
static int adts_len(const uint8_t *h) { return (h[3] & 3) << 11 | h[4] << 3 | h[5] >> 5; }
static int is_adts(const uint8_t *h) { return h[0] == 0xff && (h[1] & 0xf6) == 0xf0 && ((h[2] >> 2) & 15) < 13 && adts_len(h) >= 7; }

static int probe_mpeg(FILE *f, ainfo_t *a, uint32_t start) {
	static uint8_t b[4096]; size_t n, i; uint32_t pos;
	fseek(f, (long)start, SEEK_SET);
	n = fread(b, 1, sizeof b, f);
	for (i = 0; i + 8 < n; i++) {
		int ver, layer, br, ch, spf, fl; uint32_t sr;
		if (b[i] != 0xff) continue;
		pos = start + (uint32_t)i;
		if (is_adts(b + i)) {   /* AAC: average the first frames */
			uint32_t tot = 0, cnt = 0, p = pos; uint8_t h[7]; int prof = b[i + 2] >> 6, sri = b[i + 2] >> 2 & 15, c = (b[i + 2] & 1) << 2 | b[i + 3] >> 6;
			while (cnt < 200) {
				int L; fseek(f, (long)p, SEEK_SET);
				if (fread(h, 1, 7, f) != 7 || !is_adts(h)) break;
				L = adts_len(h); tot += (uint32_t)L; p += (uint32_t)L; cnt++;
			}
			if (cnt < 3 && a->file_size - pos > 4000) continue;
			strcpy(a->container, "AAC"); snprintf(a->codec, sizeof a->codec, "AAC-%s", prof == 0 ? "Main" : prof == 1 ? "LC" : prof == 2 ? "SSR" : "LTP");
			a->rate = adts_sr[sri]; a->channels = c == 7 ? 8 : c ? c : 2; a->estimated = 1;
			{ uint32_t avg = tot / (cnt ? cnt : 1), frames = avg ? (a->file_size - pos) / avg : 0;
			  a->bitrate = avg * (a->rate / 100) / 1280;                      /* avg*8*rate/1024/1000 */
			  if (!a->duration_ms) a->duration_ms = samples_ms(frames * 1024, a->rate); }
			return 0;
		}
		if (mpeg_hdr(b + i, &ver, &layer, &br, &sr, &ch, &spf, &fl)) {
			uint8_t nx[4], x[64]; int v2, l2, b2, c2, s2, f2; uint32_t sr2; uint32_t frames = 0;
			fseek(f, (long)(pos + (uint32_t)fl), SEEK_SET);
			if (fread(nx, 1, 4, f) != 4 || !mpeg_hdr(nx, &v2, &l2, &b2, &sr2, &c2, &s2, &f2) || sr2 != sr) {
				/* a lone Xing frame may be followed by a different size frame; require a plausible second sync at least */
				if (!(nx[0] == 0xff && (nx[1] & 0xe0) == 0xe0)) continue;
			}
			strcpy(a->container, "MP3"); snprintf(a->codec, sizeof a->codec, "MPEG%d Layer %d", ver, layer);
			a->rate = sr; a->channels = ch; a->bitrate = (uint32_t)br;
			{ int off = 4 + (ver == 1 ? (ch == 1 ? 17 : 32) : (ch == 1 ? 9 : 17));
			  fseek(f, (long)pos, SEEK_SET);
			  if (fread(x, 1, 64, f) == 64) {
				if (off + 12 <= 64 && (!memcmp(x + off, "Xing", 4) || !memcmp(x + off, "Info", 4)) && (x[off + 7] & 1)) frames = b32(x + off + 8);
				else if (!memcmp(x + 36, "VBRI", 4)) frames = b32(x + 36 + 14);
			  } }
			if (frames) {
				uint32_t ms = samples_ms(frames * (uint32_t)spf, sr);
				if (!a->duration_ms) a->duration_ms = ms;
				if (ms) a->bitrate = (a->file_size - pos) / (ms / 8 ? ms / 8 : 1) ;   /* bytes*8 / ms = kbit/s */
			} else if (br) { if (!a->duration_ms) a->duration_ms = (a->file_size - pos) / (uint32_t)br * 8; a->estimated = 1; }
			return 0;
		}
	}
	return -1;
}

/* ---- MP4 / M4A ---- */
static const uint8_t *bfind(const uint8_t *p, const uint8_t *e, const char *t, const uint8_t **pe) {
	while (p + 8 <= e) {
		uint32_t sz = b32(p);
		if (sz < 8 || p + sz > e) { if (sz == 0) sz = (uint32_t)(e - p); else return NULL; }
		if (!memcmp(p + 4, t, 4)) { *pe = p + sz; return p + 8; }
		p += sz;
	}
	return NULL;
}
static int probe_mp4(FILE *f, ainfo_t *a) {
	uint8_t h[16], *moov = NULL; uint32_t msz = 0, ts = 1000, dur = 0; long pos = 0, fsz = (long)a->file_size, moov_pos = 0;
	const uint8_t *e, *p, *pe, *tr, *te;
	while (pos + 8 <= fsz) {
		uint32_t sz; fseek(f, pos, SEEK_SET);
		if (fread(h, 1, 8, f) != 8) break;
		sz = b32(h);
		if (sz == 1) { if (fread(h + 8, 1, 8, f) != 8) break; sz = b32(h + 12); }
		else if (sz == 0) sz = (uint32_t)(fsz - pos);
		if (sz < 8) break;
		if (!memcmp(h + 4, "moov", 4)) {
			if (sz > (6u << 20)) return -1;
			moov = malloc(sz); msz = sz; moov_pos = pos;
			if (!moov) return -1;
			fseek(f, pos, SEEK_SET);
			if (fread(moov, 1, sz, f) != sz) { free(moov); return -1; }
			break;
		}
		pos += sz;
	}
	if (!moov) return -1;
	e = moov + msz;
	p = bfind(moov + 8, e, "mvhd", &pe);
	if (p) { if (p[0] == 1) { ts = b32(p + 20); dur = b32(p + 28); } else { ts = b32(p + 12); dur = b32(p + 16); } if (ts) a->duration_ms = samples_ms(dur, ts); }
	p = moov + 8;
	for (;;) {
		const uint8_t *mdia, *me, *hd, *he, *minf, *mie, *stbl, *se, *stsd, *sde;
		tr = bfind(p, e, "trak", &te); if (!tr) break; p = te;
		mdia = bfind(tr, te, "mdia", &me); if (!mdia) continue;
		hd = bfind(mdia, me, "hdlr", &he); if (!hd || memcmp(hd + 8, "soun", 4)) continue;
		minf = bfind(mdia, me, "minf", &mie); if (!minf) continue;
		stbl = bfind(minf, mie, "stbl", &se); if (!stbl) continue;
		stsd = bfind(stbl, se, "stsd", &sde); if (!stsd || stsd + 8 + 36 > sde) continue;
		{ const uint8_t *en = stsd + 8; char t[5]; memcpy(t, en + 4, 4); t[4] = 0;
		  a->channels = (int)(en[24] << 8 | en[25]); a->bits = (int)(en[26] << 8 | en[27]); a->rate = (uint32_t)(en[32] << 8 | en[33]);
		  strcpy(a->container, "M4A");
		  if (!strcmp(t, "mp4a")) {
			const uint8_t *es, *ee; strcpy(a->codec, "AAC");
			es = bfind(en + 36, en + b32(en), "esds", &ee);
			if (es) { /* object type: 0x40 AAC, 0x6b MP3 */
				const uint8_t *q = es + 4, *qe = ee; uint32_t br = 0;
				while (q + 2 < qe) {
					uint8_t tag = *q++; uint32_t len = 0; int k;
					for (k = 0; k < 4 && q < qe; k++) { len = len << 7 | (*q & 127); if (!(*q++ & 128)) break; }
					if (tag == 3) q += 3;
					else if (tag == 4 && q + 13 <= qe) {
						if (q[0] == 0x6b || q[0] == 0x69) strcpy(a->codec, "MP3");
						else if (q[0] == 0x40) strcpy(a->codec, "AAC");
						br = b32(q + 9) ? b32(q + 9) : b32(q + 5); q += 13;
					}
					else if (tag == 5 && q + 2 <= qe) { int ot = q[0] >> 3; if (ot == 2) strcpy(a->codec, "AAC-LC"); else if (ot == 5) strcpy(a->codec, "HE-AAC"); else if (ot == 29) strcpy(a->codec, "HE-AACv2"); break; }
					else break;
				}
				a->bitrate = br / 1000;
			}
		  } else snprintf(a->codec, sizeof a->codec, "%s", t);
		}
		break;
	}
	if (!a->bitrate && a->duration_ms) a->bitrate = (a->file_size / (a->duration_ms / 8 ? a->duration_ms / 8 : 1));
	/* tags: moov/udta/meta/ilst */
	{ const uint8_t *u = bfind(moov + 8, e, "udta", &pe);
	  if (u) {
		const uint8_t *m = bfind(u, pe, "meta", &te);
		if (m) {
			const uint8_t *se; const uint8_t *il = bfind(m + 4, te, "ilst", &se);
			if (il) {
				const uint8_t *q = il;
				while (q + 8 <= se) {
					uint32_t isz = b32(q); const uint8_t *d, *de;
					if (isz < 8 || q + isz > se) break;
					d = bfind(q + 8, q + isz, "data", &de);
					if (d && d + 8 <= de) {
						const uint8_t *val = d + 8; size_t vl = (size_t)(de - val);
						if (!memcmp(q + 4, "\251nam", 4)) set_text(a->title, sizeof a->title, val, vl, 3);
						else if (!memcmp(q + 4, "\251ART", 4)) set_text(a->artist, sizeof a->artist, val, vl, 3);
						else if (!memcmp(q + 4, "\251alb", 4)) set_text(a->album, sizeof a->album, val, vl, 3);
						else if (!memcmp(q + 4, "\251day", 4)) { set_text(a->year, sizeof a->year, val, vl, 3); a->year[4] = 0; }
						else if (!memcmp(q + 4, "covr", 4) && vl > 4 && val[0] == 0xff && val[1] == 0xd8) { a->cover_off = (uint32_t)moov_pos + (uint32_t)(val - moov); a->cover_len = (uint32_t)vl; }
					}
					q += isz;
				}
			}
		}
	  } }
	free(moov);
	return a->rate || a->channels ? 0 : -1;
}

static int probe_wav(FILE *f, ainfo_t *a) {
	uint8_t h[12], c[8]; long pos = 12; uint32_t byterate = 0, data = 0; int tag = 0;
	fseek(f, 0, SEEK_SET);
	if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return -1;
	while (pos + 8 <= (long)a->file_size) {
		uint32_t sz; fseek(f, pos, SEEK_SET);
		if (fread(c, 1, 8, f) != 8) break;
		sz = l32(c + 4);
		if (!memcmp(c, "fmt ", 4) && sz >= 16) { uint8_t b[16]; if (fread(b, 1, 16, f) != 16) break; tag = (int)l16(b); a->channels = (int)l16(b + 2); a->rate = l32(b + 4); byterate = l32(b + 8); a->bits = (int)l16(b + 14); }
		else if (!memcmp(c, "data", 4)) { data = sz; if (data > a->file_size - (uint32_t)pos - 8) data = a->file_size - (uint32_t)pos - 8; break; }
		pos += 8 + sz + (sz & 1);
	}
	if (!byterate) return -1;
	strcpy(a->container, "WAV");
	snprintf(a->codec, sizeof a->codec, tag == 1 ? "PCM %d-bit" : tag == 3 ? "Float %d-bit" : tag == 0x55 ? "MP3 (%d)" : tag == 0x11 ? "IMA ADPCM (%d)" : tag == 2 ? "MS ADPCM (%d)" : "Format 0x%x", tag == 1 || tag == 3 ? a->bits : tag == 0x55 || tag == 0x11 || tag == 2 ? 0 : tag);
	a->duration_ms = data / (byterate / 1000 ? byterate / 1000 : 1);
	a->bitrate = byterate / 125;
	return 0;
}

static int probe_flac(FILE *f, ainfo_t *a) {
	uint8_t h[4]; uint32_t pos = 4;
	fseek(f, 0, SEEK_SET);
	if (fread(h, 1, 4, f) != 4 || memcmp(h, "fLaC", 4)) return -1;
	for (;;) {
		uint8_t bh[4], *b; uint32_t sz, last;
		fseek(f, (long)pos, SEEK_SET);
		if (fread(bh, 1, 4, f) != 4) break;
		last = bh[0] >> 7; sz = (uint32_t)bh[1] << 16 | bh[2] << 8 | bh[3];
		if ((bh[0] & 127) == 0 && sz >= 34) {
			uint8_t si[34]; uint32_t total_lo;
			if (fread(si, 1, 34, f) != 34) break;
			a->rate = (uint32_t)si[10] << 12 | si[11] << 4 | si[12] >> 4;
			a->channels = ((si[12] >> 1) & 7) + 1; a->bits = (((si[12] & 1) << 4) | si[13] >> 4) + 1;
			total_lo = b32(si + 14);   /* low 32 bits of the 36-bit sample count */
			a->duration_ms = samples_ms(total_lo, a->rate);
			strcpy(a->container, "FLAC"); snprintf(a->codec, sizeof a->codec, "FLAC %d-bit", a->bits);
		} else if ((bh[0] & 127) == 4 && sz < 65536 && (b = malloc(sz))) {
			if (fread(b, 1, sz, f) == sz && sz > 8) {
				uint32_t vl = l32(b), p = 4 + vl, cnt; 
				if (p + 4 <= sz) {
					cnt = l32(b + p); p += 4;
					while (cnt-- && p + 4 <= sz) {
						uint32_t L = l32(b + p); p += 4;
						if (L > sz - p) break;
						if (L > 6 && !ncase((char*)b + p, "TITLE=", 6)) set_text(a->title, sizeof a->title, b + p + 6, L - 6, 3);
						else if (L > 7 && !ncase((char*)b + p, "ARTIST=", 7)) set_text(a->artist, sizeof a->artist, b + p + 7, L - 7, 3);
						else if (L > 6 && !ncase((char*)b + p, "ALBUM=", 6)) set_text(a->album, sizeof a->album, b + p + 6, L - 6, 3);
						else if (L > 5 && !ncase((char*)b + p, "DATE=", 5)) { set_text(a->year, sizeof a->year, b + p + 5, L - 5, 3); a->year[4] = 0; }
						p += L;
					}
				}
			}
			free(b);
		}
		if (last) break;
		pos += 4 + sz;
	}
	if (a->duration_ms) a->bitrate = a->file_size / (a->duration_ms / 8 ? a->duration_ms / 8 : 1);
	return a->rate ? 0 : -1;
}

static int probe_ogg(FILE *f, ainfo_t *a) {
	uint8_t b[512], *t = malloc(32768); size_t n, i, tn; uint32_t gran = 0;
	if (!t) return -1;
	fseek(f, 0, SEEK_SET);
	n = fread(b, 1, sizeof b, f);
	if (n < 64 || memcmp(b, "OggS", 4)) { free(t); return -1; }
	i = 27 + b[26];
	if (i + 20 < n && !memcmp(b + i, "\001vorbis", 7)) { strcpy(a->codec, "Vorbis"); a->channels = b[i + 11]; a->rate = l32(b + i + 12); a->bitrate = l32(b + i + 20) / 1000; }
	else if (i + 20 < n && !memcmp(b + i, "OpusHead", 8)) { strcpy(a->codec, "Opus"); a->channels = b[i + 9]; a->rate = 48000; }
	else if (i + 8 < n && !memcmp(b + i, "\177FLAC", 5)) { strcpy(a->codec, "FLAC (Ogg)"); a->rate = (uint32_t)b[i + 27] << 12 | b[i + 28] << 4 | b[i + 29] >> 4; a->channels = ((b[i + 29] >> 1) & 7) + 1; }
	else { free(t); return -1; }
	strcpy(a->container, "OGG");
	/* duration: granule position of the last page */
	{ long from = (long)a->file_size > 32768 ? (long)a->file_size - 32768 : 0;
	  fseek(f, from, SEEK_SET); tn = fread(t, 1, 32768, f);
	  for (i = tn; i >= 14; i--) if (!memcmp(t + i - 14, "OggS", 4)) { gran = l32(t + i - 14 + 6); break; }
	  if (tn < 14) gran = 0; }
	free(t);
	if (gran && a->rate) { a->duration_ms = samples_ms(gran, a->rate); if (!a->bitrate) a->bitrate = a->file_size / (a->duration_ms / 8 ? a->duration_ms / 8 : 1); }
	return 0;
}

int audio_probe(const char *path, ainfo_t *a) {
	FILE *f = fopen(path, "rb"); uint8_t h[12]; int r = -1; uint32_t start;
	memset(a, 0, sizeof *a);
	if (!f) return -2;
	fseek(f, 0, SEEK_END); a->file_size = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET);
	if (fread(h, 1, 12, f) != 12) { fclose(f); return -1; }
	if (!memcmp(h, "RIFF", 4)) r = probe_wav(f, a);
	else if (!memcmp(h, "fLaC", 4)) r = probe_flac(f, a);
	else if (!memcmp(h, "OggS", 4)) r = probe_ogg(f, a);
	else if (!memcmp(h + 4, "ftyp", 4)) { TR("mp4"); r = probe_mp4(f, a); }
	else { TR("id3"); start = id3v2(f, a); TR("mpeg scan"); r = probe_mpeg(f, a, start); }
	TR("probe done");
	fclose(f);
	return r;
}
