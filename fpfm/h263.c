/* H.263 baseline + MPEG-4 part 2 (simple profile, I/P VOPs) decoder.
 * Written for fpfm; tables extracted into h263tab.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "h263.h"
#include "h263tab.h"

const char *h263_err = "";

#define E_OOM (-1)
#define E_UNSUP (-2)
#define E_BAD (-3)

typedef struct { uint16_t *tab; int bits; } vlc_t;

struct h263 {
    /* bit reader */
    uint8_t *buf; size_t bufcap; uint32_t pos, nbits;
    /* stream */
    int mp4;            /* 1 = MPEG-4 VOL seen */
    int have_vol;
    int w, h, mbw, mbh;
    int time_bits, resync_dis, quant_type, data_part, interlaced, verid;
    int ptype_p, qp, rnd, fcode, dc_thr_off, key;
    int pkt_start;
    /* frames */
    uint8_t *fr[2][3]; int cur, have_ref;
    int ys, uvs;
    /* per MB state */
    int16_t *mvx, *mvy;      /* 8x8 block grid, stride 2*mbw */
    int16_t *dc[3];          /* dequantised DC; luma grid 2mbw, chroma mbw */
    int16_t (*ac[3])[16];
    uint8_t *qtab;
    /* tables */
    vlc_t v_inter, v_intra, v_mvd, v_mcbpc_p, v_mcbpc_i, v_cbpy;
    uint8_t maxlev[2][2][64], maxrun[2][2][64];   /* [intra][last][..] */
    int tabs_ok;
};

/* ---------- bit reader ---------- */
static inline uint32_t peek(h263_t *s, int n)
{
    uint32_t p = s->pos; const uint8_t *b = s->buf + (p >> 3);
    uint32_t v = ((uint32_t)b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3];
    return (v << (p & 7)) >> (32 - n);
}
static inline void skip(h263_t *s, int n) { s->pos += n; }
static inline uint32_t getb(h263_t *s, int n) { uint32_t v; if (!n) return 0; v = peek(s, n); s->pos += n; return v; }
static inline int get1(h263_t *s) { return getb(s, 1); }

/* ---------- vlc ---------- */
static int vlc_build(vlc_t *v, const uint16_t (*t)[2], int n, int bits)
{
    int i, k;
    v->bits = bits;
    v->tab = (uint16_t *)calloc((size_t)1 << bits, 2);
    if (!v->tab) return E_OOM;
    for (i = 0; i < n; i++) {
        int len = t[i][1], code = t[i][0], base;
        if (!len) continue;
        base = code << (bits - len);
        for (k = 0; k < (1 << (bits - len)); k++) v->tab[base + k] = (uint16_t)((len << 8) | i);
    }
    return 0;
}
static inline int vlc_get(h263_t *s, vlc_t *v)
{
    uint16_t e = v->tab[peek(s, v->bits)];
    if (!e) return -1;
    s->pos += e >> 8;
    return e & 255;
}

static void free_tabs(h263_t *s)
{
    free(s->v_inter.tab); free(s->v_intra.tab); free(s->v_mvd.tab);
    free(s->v_mcbpc_p.tab); free(s->v_mcbpc_i.tab); free(s->v_cbpy.tab);
    s->v_inter.tab = s->v_intra.tab = s->v_mvd.tab = 0;
    s->v_mcbpc_p.tab = s->v_mcbpc_i.tab = s->v_cbpy.tab = 0;
}

static int init_tabs(h263_t *s)
{
    int i;
    if (s->tabs_ok) return 0;
    if (vlc_build(&s->v_inter, rl_inter_vlc, 102, 12) || vlc_build(&s->v_intra, rl_intra_vlc, 102, 12) ||
        vlc_build(&s->v_mvd, mv_vlc, 33, 12) || vlc_build(&s->v_mcbpc_p, mcbpc_inter_vlc, 28, 13) ||
        vlc_build(&s->v_mcbpc_i, mcbpc_intra_vlc, 9, 9) || vlc_build(&s->v_cbpy, cbpy_vlc, 16, 6)) {
        free_tabs(s); return E_OOM;
    }
    memset(s->maxlev, 0, sizeof s->maxlev); memset(s->maxrun, 0, sizeof s->maxrun);
    for (i = 0; i < 102; i++) {
        int last = i >= H263_LAST0;
        int r = rl_inter_run[i], l = rl_inter_level[i];
        if (s->maxlev[0][last][r] < l) s->maxlev[0][last][r] = l;
        if (s->maxrun[0][last][l] < r) s->maxrun[0][last][l] = r;
        last = i >= H263_LAST0_INTRA;
        r = rl_intra_run[i]; l = rl_intra_level[i];
        if (s->maxlev[1][last][r] < l) s->maxlev[1][last][r] = l;
        if (s->maxrun[1][last][l] < r) s->maxrun[1][last][l] = r;
    }
    s->tabs_ok = 1;
    return 0;
}

/* ---------- IDCT (Chen-Wang, IEEE 1180) ---------- */
#define W1 2841
#define W2 2676
#define W3 2408
#define W5 1609
#define W6 1108
#define W7 565
static void idct(int16_t *blk)
{
    int i, x0, x1, x2, x3, x4, x5, x6, x7, x8;
    for (i = 0; i < 8; i++) {
        int16_t *b = blk + 8 * i;
        x1 = b[4] << 11; x2 = b[6]; x3 = b[2]; x4 = b[1]; x5 = b[7]; x6 = b[5]; x7 = b[3];
        if (!(x1 | x2 | x3 | x4 | x5 | x6 | x7)) {
            int v = b[0] << 3;
            b[0] = b[1] = b[2] = b[3] = b[4] = b[5] = b[6] = b[7] = (int16_t)v;
            continue;
        }
        x0 = (b[0] << 11) + 128;
        x8 = W7 * (x4 + x5); x4 = x8 + (W1 - W7) * x4; x5 = x8 - (W1 + W7) * x5;
        x8 = W3 * (x6 + x7); x6 = x8 - (W3 - W5) * x6; x7 = x8 - (W3 + W5) * x7;
        x8 = x0 + x1; x0 -= x1;
        x1 = W6 * (x3 + x2); x2 = x1 - (W2 + W6) * x2; x3 = x1 + (W2 - W6) * x3;
        x1 = x4 + x6; x4 -= x6; x6 = x5 + x7; x5 -= x7;
        x7 = x8 + x3; x8 -= x3; x3 = x0 + x2; x0 -= x2;
        x2 = (181 * (x4 + x5) + 128) >> 8; x4 = (181 * (x4 - x5) + 128) >> 8;
        b[0] = (x7 + x1) >> 8; b[1] = (x3 + x2) >> 8; b[2] = (x0 + x4) >> 8; b[3] = (x8 + x6) >> 8;
        b[4] = (x8 - x6) >> 8; b[5] = (x0 - x4) >> 8; b[6] = (x3 - x2) >> 8; b[7] = (x7 - x1) >> 8;
    }
    for (i = 0; i < 8; i++) {
        int16_t *b = blk + i;
        x1 = b[32] << 8; x2 = b[48]; x3 = b[16]; x4 = b[8]; x5 = b[56]; x6 = b[40]; x7 = b[24];
        x0 = (b[0] << 8) + 8192;
        x8 = W7 * (x4 + x5) + 4; x4 = (x8 + (W1 - W7) * x4) >> 3; x5 = (x8 - (W1 + W7) * x5) >> 3;
        x8 = W3 * (x6 + x7) + 4; x6 = (x8 - (W3 - W5) * x6) >> 3; x7 = (x8 - (W3 + W5) * x7) >> 3;
        x8 = x0 + x1; x0 -= x1;
        x1 = W6 * (x3 + x2) + 4; x2 = (x1 - (W2 + W6) * x2) >> 3; x3 = (x1 + (W2 - W6) * x3) >> 3;
        x1 = x4 + x6; x4 -= x6; x6 = x5 + x7; x5 -= x7;
        x7 = x8 + x3; x8 -= x3; x3 = x0 + x2; x0 -= x2;
        x2 = (181 * (x4 + x5) + 128) >> 8; x4 = (181 * (x4 - x5) + 128) >> 8;
        b[0] = (x7 + x1) >> 14; b[8] = (x3 + x2) >> 14; b[16] = (x0 + x4) >> 14; b[24] = (x8 + x6) >> 14;
        b[32] = (x8 - x6) >> 14; b[40] = (x0 - x4) >> 14; b[48] = (x3 - x2) >> 14; b[56] = (x7 - x1) >> 14;
    }
}

static inline uint8_t clip8(int v) { return v < 0 ? 0 : v > 255 ? 255 : (uint8_t)v; }

static void put_block(uint8_t *dst, int st, int16_t *blk, int nz)
{
    int i, j;
    if (nz == 0) {
        int v = clip8((blk[0] + 4) >> 3);
        for (j = 0; j < 8; j++) memset(dst + j * st, v, 8);
        return;
    }
    idct(blk);
    for (j = 0; j < 8; j++) for (i = 0; i < 8; i++) dst[j * st + i] = clip8(blk[j * 8 + i]);
}
static void add_block(uint8_t *dst, int st, int16_t *blk, int nz)
{
    int i, j;
    if (nz == 0) {
        int v = (blk[0] + 4) >> 3;
        if (!v) return;
        for (j = 0; j < 8; j++) for (i = 0; i < 8; i++) dst[j * st + i] = clip8(dst[j * st + i] + v);
        return;
    }
    idct(blk);
    for (j = 0; j < 8; j++) for (i = 0; i < 8; i++) dst[j * st + i] = clip8(dst[j * st + i] + blk[j * 8 + i]);
}

/* ---------- motion compensation ---------- */
static void mc(uint8_t *dst, int ds, const uint8_t *ref, int rs, int W, int H,
               int x, int y, int fx, int fy, int bw, int bh, int rnd)
{
    uint8_t tmp[17 * 17];
    const uint8_t *sp = ref + (long)y * rs + x;
    int srs = rs, i, j;
    if (x < 0 || y < 0 || x + bw + fx > W || y + bh + fy > H) {
        for (j = 0; j <= bh; j++) {
            int yy = y + j; yy = yy < 0 ? 0 : yy >= H ? H - 1 : yy;
            for (i = 0; i <= bw; i++) {
                int xx = x + i; xx = xx < 0 ? 0 : xx >= W ? W - 1 : xx;
                tmp[j * 17 + i] = ref[yy * rs + xx];
            }
        }
        sp = tmp; srs = 17;
    }
    if (!fx && !fy) {
        for (j = 0; j < bh; j++) memcpy(dst + j * ds, sp + j * srs, bw);
    } else if (fx && !fy) {
        for (j = 0; j < bh; j++) for (i = 0; i < bw; i++)
            dst[j * ds + i] = (sp[j * srs + i] + sp[j * srs + i + 1] + 1 - rnd) >> 1;
    } else if (!fx && fy) {
        for (j = 0; j < bh; j++) for (i = 0; i < bw; i++)
            dst[j * ds + i] = (sp[j * srs + i] + sp[(j + 1) * srs + i] + 1 - rnd) >> 1;
    } else {
        for (j = 0; j < bh; j++) for (i = 0; i < bw; i++)
            dst[j * ds + i] = (sp[j * srs + i] + sp[j * srs + i + 1] + sp[(j + 1) * srs + i] +
                               sp[(j + 1) * srs + i + 1] + 2 - rnd) >> 2;
    }
}

/* ---------- allocation ---------- */
static void free_frames(h263_t *s)
{
    int i, k;
    for (i = 0; i < 2; i++) { free(s->fr[i][0]); for (k = 0; k < 3; k++) s->fr[i][k] = 0; }
    free(s->mvx); free(s->mvy); free(s->qtab);
    s->mvx = s->mvy = 0; s->qtab = 0;
    for (k = 0; k < 3; k++) { free(s->dc[k]); free(s->ac[k]); s->dc[k] = 0; s->ac[k] = 0; }
}

static int alloc_frames(h263_t *s, int w, int h)
{
    int mbw = (w + 15) >> 4, mbh = (h + 15) >> 4, i, k;
    size_t ysz, csz;
    if (s->fr[0][0] && s->w == w && s->h == h) return 0;
    free_frames(s);
    s->w = w; s->h = h; s->mbw = mbw; s->mbh = mbh;
    s->ys = mbw * 16; s->uvs = mbw * 8;
    ysz = (size_t)s->ys * mbh * 16; csz = (size_t)s->uvs * mbh * 8;
    for (i = 0; i < 2; i++) {
        uint8_t *p = (uint8_t *)malloc(ysz + 2 * csz);
        if (!p) { free_frames(s); return E_OOM; }
        memset(p, 128, ysz + 2 * csz);
        s->fr[i][0] = p; s->fr[i][1] = p + ysz; s->fr[i][2] = p + ysz + csz;
    }
    s->mvx = (int16_t *)calloc((size_t)mbw * mbh * 4, 2);
    s->mvy = (int16_t *)calloc((size_t)mbw * mbh * 4, 2);
    s->qtab = (uint8_t *)calloc((size_t)mbw * mbh, 1);
    s->dc[0] = (int16_t *)malloc((size_t)mbw * mbh * 4 * 2);
    s->dc[1] = (int16_t *)malloc((size_t)mbw * mbh * 2);
    s->dc[2] = (int16_t *)malloc((size_t)mbw * mbh * 2);
    s->ac[0] = (int16_t (*)[16])malloc((size_t)mbw * mbh * 4 * 32);
    s->ac[1] = (int16_t (*)[16])malloc((size_t)mbw * mbh * 32);
    s->ac[2] = (int16_t (*)[16])malloc((size_t)mbw * mbh * 32);
    for (k = 0; k < 3; k++) if (!s->dc[k] || !s->ac[k]) { free_frames(s); return E_OOM; }
    if (!s->mvx || !s->mvy || !s->qtab) { free_frames(s); return E_OOM; }
    s->have_ref = 0; s->cur = 0;
    return 0;
}

/* ---------- coefficient decoding ---------- */
/* decode run/level list into blk (quantised levels, raster order via scan).
 * if dq: dequantise on the fly with qp.  returns last position (or -1 none, <-1 error). */
static int get_coefs(h263_t *s, int16_t *blk, int intra, int i, const uint8_t *scan, int dq, int qp)
{
    vlc_t *v = intra && s->mp4 ? &s->v_intra : &s->v_inter;
    const uint8_t *rr = intra && s->mp4 ? rl_intra_run : rl_inter_run;
    const uint8_t *rlv = intra && s->mp4 ? rl_intra_level : rl_inter_level;
    int ti = intra && s->mp4 ? 1 : 0;
    int l0 = ti ? H263_LAST0_INTRA : H263_LAST0;
    int qmul = 2 * qp, qadd = (qp - 1) | 1;
    int lastpos = -1;
    for (;;) {
        int last, run, level, idx, pos;
        if (s->pos > s->nbits) return E_BAD;
        if (peek(s, 7) == 3) {
            skip(s, 7);
            if (!s->mp4) {
                last = get1(s); run = getb(s, 6); level = (int8_t)getb(s, 8);
                if (level == 0 || level == -128) return E_BAD;
            } else if (!get1(s)) {
                idx = vlc_get(s, v); if (idx < 0) return E_BAD;
                last = idx >= l0; run = rr[idx]; level = rlv[idx];
                level += s->maxlev[ti][last][run];
                if (get1(s)) level = -level;
            } else if (!get1(s)) {
                idx = vlc_get(s, v); if (idx < 0) return E_BAD;
                last = idx >= l0; run = rr[idx]; level = rlv[idx];
                run += s->maxrun[ti][last][level] + 1;
                if (get1(s)) level = -level;
            } else {
                last = get1(s); run = getb(s, 6); get1(s);
                level = getb(s, 12); get1(s);
                if (level >= 2048) level -= 4096;
                if (level == 0) return E_BAD;
            }
        } else {
            idx = vlc_get(s, v); if (idx < 0) return E_BAD;
            last = idx >= l0; run = rr[idx]; level = rlv[idx];
            if (get1(s)) level = -level;
        }
        pos = i + run;
        if (pos > 63) return E_BAD;
        if (dq) {
            level = level > 0 ? level * qmul + qadd : level * qmul - qadd;
            if (level < -2048) level = -2048; else if (level > 2047) level = 2047;
        }
        blk[scan[pos]] = (int16_t)level;
        lastpos = pos; i = pos + 1;
        if (last) break;
    }
    return lastpos;
}

/* ---------- MV ---------- */
static int get_mvcomp(h263_t *s, int pred, int *err)
{
    int code = vlc_get(s, &s->v_mvd), sign, shift, val, bits;
    if (code < 0) { *err = 1; return pred; }
    if (code == 0) return pred;
    sign = get1(s);
    shift = s->fcode - 1;
    val = code;
    if (shift) { val = (val - 1) << shift; val |= getb(s, shift); val++; }
    if (sign) val = -val;
    val += pred;
    bits = 5 + s->fcode;
    val = (int)((unsigned)(val + (1 << (bits - 1))) & ((1u << bits) - 1)) - (1 << (bits - 1));
    return val;
}

static int mb_avail(h263_t *s, int gx, int gy)
{
    int mx = gx >> 1, my = gy >> 1;
    if (gx < 0 || gy < 0 || mx >= s->mbw || my >= s->mbh) return 0;
    return my * s->mbw + mx >= s->pkt_start;
}

static int med3(int a, int b, int c)
{
    int mx = a > b ? a : b, mn = a > b ? b : a;
    return c > mx ? mx : c < mn ? mn : c;
}

static void pred_mv(h263_t *s, int bx, int by, int n, int *px, int *py)
{
    int gs = s->mbw * 2, cx, ax, ay, bxv, byv, cxv, cyv;
    int aa, ab, ac;
    static const int coff[4] = { 2, 1, 1, -1 };
    cx = bx + coff[n];
    aa = mb_avail(s, bx - 1, by);
    ab = mb_avail(s, bx, by - 1);
    ac = mb_avail(s, cx, by - 1);
    /* C for block 3 is inside the current MB (always available) */
    if (n == 3) ac = 1, ab = 1;
    if (n == 2) ac = 1, ab = 1;
    ax = aa ? s->mvx[by * gs + bx - 1] : 0; ay = aa ? s->mvy[by * gs + bx - 1] : 0;
    bxv = ab ? s->mvx[(by - 1) * gs + bx] : 0; byv = ab ? s->mvy[(by - 1) * gs + bx] : 0;
    cxv = ac ? s->mvx[(by - 1) * gs + cx] : 0; cyv = ac ? s->mvy[(by - 1) * gs + cx] : 0;
    if (!ab && !ac) { *px = ax; *py = ay; return; }
    *px = med3(ax, bxv, cxv); *py = med3(ay, byv, cyv);
}

/* ---------- intra DC (mpeg4) ---------- */
static int dc_size(h263_t *s, int chroma)
{
    int sz;
    if (!chroma) {
        static const uint8_t lc[13][2] = {{3,3},{3,2},{2,2},{2,3},{1,3},{1,4},{1,5},{1,6},{1,7},{1,8},{1,9},{1,10},{1,11}};
        for (sz = 0; sz < 13; sz++) if ((int)peek(s, lc[sz][1]) == lc[sz][0]) { skip(s, lc[sz][1]); return sz; }
    } else {
        static const uint8_t cc[13][2] = {{3,2},{2,2},{1,2},{1,3},{1,4},{1,5},{1,6},{1,7},{1,8},{1,9},{1,10},{1,11},{1,12}};
        for (sz = 0; sz < 13; sz++) if ((int)peek(s, cc[sz][1]) == cc[sz][0]) { skip(s, cc[sz][1]); return sz; }
    }
    return -1;
}

static int ydc_scale(int q) { return q < 5 ? 8 : q < 9 ? 2 * q : q < 25 ? q + 8 : 2 * q - 16; }
static int cdc_scale(int q) { return q < 5 ? 8 : q < 25 ? (q + 13) / 2 : q - 6; }

static inline int rdiv(int a, int b) { return (a > 0 ? a + (b >> 1) : a - (b >> 1)) / b; }

/* ---------- macroblock ---------- */
static const int8_t dq_tab[4] = { -1, -2, 1, 2 };
static const uint8_t chroma_round[16] = { 0,0,0,1,1,1,1,1,1,1,1,1,1,1,2,2 };

static void skip_mb(h263_t *s, int mbx, int mby)
{
    int j, gs = s->mbw * 2, ys = s->ys, uvs = s->uvs;
    uint8_t *cy = s->fr[s->cur][0], *cu = s->fr[s->cur][1], *cv = s->fr[s->cur][2];
    uint8_t *ry = s->fr[s->cur ^ 1][0], *ru = s->fr[s->cur ^ 1][1], *rv = s->fr[s->cur ^ 1][2];
    for (j = 0; j < 4; j++) { s->mvx[(mby*2+(j>>1))*gs + mbx*2+(j&1)] = 0; s->mvy[(mby*2+(j>>1))*gs + mbx*2+(j&1)] = 0; }
    for (j = 0; j < 16; j++) memcpy(cy + (mby*16+j)*ys + mbx*16, ry + (mby*16+j)*ys + mbx*16, 16);
    for (j = 0; j < 8; j++) {
        memcpy(cu + (mby*8+j)*uvs + mbx*8, ru + (mby*8+j)*uvs + mbx*8, 8);
        memcpy(cv + (mby*8+j)*uvs + mbx*8, rv + (mby*8+j)*uvs + mbx*8, 8);
    }
    s->qtab[mby * s->mbw + mbx] = (uint8_t)s->qp;
}

static int decode_mb(h263_t *s, int mbx, int mby)
{
    int mbidx = mby * s->mbw + mbx;
    int intra = 0, cbpc, cbpy, cbp, mv4 = 0, dquant = 0, acpred = 0, n, c;
    int16_t blk[64];
    int gs = s->mbw * 2;
    uint8_t *cy = s->fr[s->cur][0], *cu = s->fr[s->cur][1], *cv = s->fr[s->cur][2];
    uint8_t *ry = s->fr[s->cur ^ 1][0], *ru = s->fr[s->cur ^ 1][1], *rv = s->fr[s->cur ^ 1][2];
    int ys = s->ys, uvs = s->uvs;
    int W = s->mbw * 16, H = s->mbh * 16;
    int *mvs4x = 0, mxs[4] = {0,0,0,0}, mys[4] = {0,0,0,0};
    int idx;
    (void)mvs4x;

    if (s->ptype_p) {
        if (get1(s)) {                      /* not coded: skip */
            int j;
            for (j = 0; j < 4; j++) { s->mvx[(mby*2+(j>>1))*gs + mbx*2+(j&1)] = 0; s->mvy[(mby*2+(j>>1))*gs + mbx*2+(j&1)] = 0; }
            for (j = 0; j < 16; j++) memcpy(cy + (mby*16+j)*ys + mbx*16, ry + (mby*16+j)*ys + mbx*16, 16);
            for (j = 0; j < 8; j++) {
                memcpy(cu + (mby*8+j)*uvs + mbx*8, ru + (mby*8+j)*uvs + mbx*8, 8);
                memcpy(cv + (mby*8+j)*uvs + mbx*8, rv + (mby*8+j)*uvs + mbx*8, 8);
            }
            s->qtab[mbidx] = (uint8_t)s->qp;
            return 0;
        }
        idx = vlc_get(s, &s->v_mcbpc_p);
        if (idx < 0 || idx == 20) return E_BAD;
        if (idx >= 24) { idx = 16 + (idx - 24); dquant = 1; }   /* inter4v+Q */
        cbpc = idx & 3;
        switch (idx >> 2) {
        case 0: break;
        case 1: intra = 1; break;
        case 2: dquant = 1; break;
        case 3: intra = 1; dquant = 1; break;
        case 4: mv4 = 1; break;
        }
        if (idx >= 16 && idx < 20) mv4 = 1;
    } else {
        idx = vlc_get(s, &s->v_mcbpc_i);
        if (idx < 0 || idx == 8) return E_BAD;
        intra = 1; cbpc = idx & 3; dquant = idx >= 4;
    }
    if (intra && s->mp4) acpred = get1(s);
    cbpy = vlc_get(s, &s->v_cbpy);
    if (cbpy < 0) return E_BAD;
    if (!intra) cbpy ^= 15;
    cbp = (cbpy << 2) | cbpc;
    if (dquant) {
        s->qp += dq_tab[getb(s, 2)];
        if (s->qp < 1) s->qp = 1; else if (s->qp > 31) s->qp = 31;
    }
    s->qtab[mbidx] = (uint8_t)s->qp;

    if (!intra) {
        int px, py, j;
        if (mv4 && s->mp4 == 0 && 0) return E_UNSUP;
        for (j = 0; j < (mv4 ? 4 : 1); j++) {
            int bx = mbx * 2 + (mv4 ? (j & 1) : 0), by = mby * 2 + (mv4 ? (j >> 1) : 0), err = 0, vx, vy;
            pred_mv(s, bx, by, mv4 ? j : 0, &px, &py);
            vx = get_mvcomp(s, px, &err); vy = get_mvcomp(s, py, &err);
            if (err) return E_BAD;
            mxs[j] = vx; mys[j] = vy;
            s->mvx[by * gs + bx] = (int16_t)vx; s->mvy[by * gs + bx] = (int16_t)vy;
        }
        if (!mv4) {
            for (j = 1; j < 4; j++) {
                int bx = mbx * 2 + (j & 1), by = mby * 2 + (j >> 1);
                s->mvx[by * gs + bx] = (int16_t)mxs[0]; s->mvy[by * gs + bx] = (int16_t)mys[0];
            }
        }
        /* prediction */
        if (!mv4) {
            int mx = mxs[0], my = mys[0], cmx = (mx >> 1) | (mx & 1), cmy = (my >> 1) | (my & 1);
            mc(cy + mby*16*ys + mbx*16, ys, ry, ys, W, H, mbx*16 + (mx >> 1), mby*16 + (my >> 1), mx & 1, my & 1, 16, 16, s->rnd);
            mc(cu + mby*8*uvs + mbx*8, uvs, ru, uvs, W/2, H/2, mbx*8 + (cmx >> 1), mby*8 + (cmy >> 1), cmx & 1, cmy & 1, 8, 8, s->rnd);
            mc(cv + mby*8*uvs + mbx*8, uvs, rv, uvs, W/2, H/2, mbx*8 + (cmx >> 1), mby*8 + (cmy >> 1), cmx & 1, cmy & 1, 8, 8, s->rnd);
        } else {
            int sx = 0, sy = 0, cmx, cmy;
            for (j = 0; j < 4; j++) {
                int mx = mxs[j], my = mys[j];
                mc(cy + (mby*16 + (j>>1)*8)*ys + mbx*16 + (j&1)*8, ys, ry, ys, W, H,
                   mbx*16 + (j&1)*8 + (mx >> 1), mby*16 + (j>>1)*8 + (my >> 1), mx & 1, my & 1, 8, 8, s->rnd);
                sx += mx; sy += my;
            }
            cmx = ((sx >> 3) & ~1) + chroma_round[sx & 15];
            cmy = ((sy >> 3) & ~1) + chroma_round[sy & 15];
            /* sign handling: replicate arithmetic on negative sums */
            mc(cu + mby*8*uvs + mbx*8, uvs, ru, uvs, W/2, H/2, mbx*8 + (cmx >> 1), mby*8 + (cmy >> 1), cmx & 1, cmy & 1, 8, 8, s->rnd);
            mc(cv + mby*8*uvs + mbx*8, uvs, rv, uvs, W/2, H/2, mbx*8 + (cmx >> 1), mby*8 + (cmy >> 1), cmx & 1, cmy & 1, 8, 8, s->rnd);
        }
    } else {
        int j;
        for (j = 0; j < 4; j++) {
            int bx = mbx * 2 + (j & 1), by = mby * 2 + (j >> 1);
            s->mvx[by * gs + bx] = 0; s->mvy[by * gs + bx] = 0;
        }
    }

    /* blocks */
    for (n = 0; n < 6; n++) {
        int coded = (cbp >> (5 - n)) & 1, nz = -1, i0 = 0;
        int chroma = n >= 4;
        const uint8_t *scan = scan_zigzag;
        uint8_t *dst;
        int dstride;
        memset(blk, 0, sizeof blk);
        if (n < 4) { dst = cy + (mby*16 + (n>>1)*8)*ys + mbx*16 + (n&1)*8; dstride = ys; }
        else { dst = (n == 4 ? cu : cv) + mby*8*uvs + mbx*8; dstride = uvs; }

        if (!intra) {
            if (coded) {
                nz = get_coefs(s, blk, 0, 0, scan_zigzag, 1, s->qp);
                if (nz < -1) return nz;
                add_block(dst, dstride, blk, nz);
            }
            continue;
        }
        if (!s->mp4) {
            int dcv = getb(s, 8);
            if ((dcv & 0x7f) == 0) return E_BAD;
            if (dcv == 255) dcv = 128;
            blk[0] = (int16_t)(dcv * 8);
            nz = 0;
            if (coded) {
                int r = get_coefs(s, blk, 1, 1, scan_zigzag, 1, s->qp);
                if (r < -1) return r;
                if (r > 0) nz = r;
            }
            put_block(dst, dstride, blk, nz);
            continue;
        }
        /* MPEG-4 intra */
        {
            int gx, gy, gstride, pl, a, b, cc, dir, pred, scale, size, diff, level, k;
            int16_t *dcg, (*acg)[16];
            int qdc;
            if (s->dc_thr_off) return E_UNSUP;
            if (!chroma) { gstride = gs; gx = mbx*2 + (n&1); gy = mby*2 + (n>>1); pl = 0; }
            else { gstride = s->mbw; gx = mbx; gy = mby; pl = n - 3; }
            dcg = s->dc[pl]; acg = s->ac[pl];
            {
                int la = chroma ? (gx > 0 && gy*s->mbw + gx - 1 >= s->pkt_start)
                                : mb_avail(s, gx - 1, gy);
                int ta = chroma ? (gy > 0 && (gy-1)*s->mbw + gx >= s->pkt_start)
                                : mb_avail(s, gx, gy - 1);
                int ba = chroma ? (gx > 0 && gy > 0 && (gy-1)*s->mbw + gx - 1 >= s->pkt_start)
                                : mb_avail(s, gx - 1, gy - 1);
                a = la ? dcg[gy*gstride + gx - 1] : 1024;
                b = ba ? dcg[(gy-1)*gstride + gx - 1] : 1024;
                cc = ta ? dcg[(gy-1)*gstride + gx] : 1024;
                if (abs(a - b) < abs(b - cc)) { pred = cc; dir = 1; } else { pred = a; dir = 0; }
                scale = chroma ? cdc_scale(s->qp) : ydc_scale(s->qp);
                qdc = rdiv(pred, scale);
                size = dc_size(s, chroma);
                if (size < 0) return E_BAD;
                diff = 0;
                if (size) {
                    diff = getb(s, size);
                    if (diff < (1 << (size - 1))) diff = diff - (1 << size) + 1;
                    if (size > 8) get1(s);
                }
                level = qdc + diff;
                if (level < 0) return E_BAD;
                blk[0] = (int16_t)level;
                if (acpred) scan = dir ? scan_alt_h : scan_alt_v;
                if (coded) {
                    nz = get_coefs(s, blk, 1, 1, scan, 0, 0);
                    if (nz < -1) return nz;
                }
                /* AC prediction */
                if (acpred) {
                    int16_t *pa = 0; int differ;
                    if (dir == 0) {
                        if (la) {
                            pa = acg[gy*gstride + gx - 1];
                            differ = chroma ? 1 : !(n & 1);
                            for (k = 1; k < 8; k++) {
                                int v = pa[k];
                                if (differ) { int qn = s->qtab[chroma ? gy*s->mbw + gx - 1 : (gy>>1)*s->mbw + ((gx-1)>>1)]; if (qn != s->qp) v = rdiv(v * qn, s->qp); }
                                blk[8 * k] += v;
                            }
                        }
                    } else {
                        if (ta) {
                            pa = acg[(gy-1)*gstride + gx];
                            differ = chroma ? 1 : !(n >> 1);
                            for (k = 1; k < 8; k++) {
                                int v = pa[8 + k];
                                if (differ) { int qn = s->qtab[chroma ? (gy-1)*s->mbw + gx : ((gy-1)>>1)*s->mbw + (gx>>1)]; if (qn != s->qp) v = rdiv(v * qn, s->qp); }
                                blk[k] += v;
                            }
                        }
                    }
                }
                /* store for later prediction */
                {
                    int16_t *st = acg[gy*gstride + gx];
                    for (k = 1; k < 8; k++) { st[k] = blk[8 * k]; st[8 + k] = blk[k]; }
                    dcg[gy*gstride + gx] = (int16_t)(level * scale);
                }
                /* dequantise */
                {
                    int qmul = 2 * s->qp, qadd = (s->qp - 1) | 1, anynz = 0;
                    for (k = 1; k < 64; k++) {
                        int v = blk[k];
                        if (v) {
                            v = v > 0 ? v * qmul + qadd : v * qmul - qadd;
                            if (v < -2048) v = -2048; else if (v > 2047) v = 2047;
                            blk[k] = (int16_t)v; anynz = 1;
                        }
                    }
                    blk[0] = (int16_t)(level * scale);
                    put_block(dst, dstride, blk, anynz ? 1 : 0);
                }
                (void)i0; (void)a;
            }
        }
    }
    (void)c;
    return 0;
}

/* ---------- headers ---------- */
static int mp4_vol(h263_t *s)
{
    int shape, i;
    int w, h;
    getb(s, 1);                       /* random accessible */
    getb(s, 8);                       /* object type */
    s->verid = 1;
    if (get1(s)) { s->verid = getb(s, 4); getb(s, 3); }
    i = getb(s, 4);
    if (i == 15) getb(s, 16);
    if (get1(s)) {                    /* vol control */
        getb(s, 2); getb(s, 1);
        if (get1(s)) {
            getb(s, 15); get1(s); getb(s, 15); get1(s); getb(s, 15); get1(s);
            getb(s, 3); getb(s, 11); get1(s); getb(s, 15); get1(s);
        }
    }
    shape = getb(s, 2);
    if (shape != 0) { h263_err = "Unsupported MPEG-4 shape"; return E_UNSUP; }
    get1(s);
    i = getb(s, 16);
    if (i <= 0) return E_BAD;
    { int b = 1; while ((1 << b) < i) b++; s->time_bits = b; }
    get1(s);
    if (get1(s)) getb(s, s->time_bits);
    get1(s); w = getb(s, 13); get1(s); h = getb(s, 13); get1(s);
    if (w < 16 || h < 16 || w > 1024 || h > 1024) return E_BAD;
    s->interlaced = get1(s);
    if (s->interlaced) { h263_err = "Interlaced MPEG-4 unsupported"; return E_UNSUP; }
    get1(s);                          /* obmc disable */
    i = getb(s, s->verid == 1 ? 1 : 2);
    if (i) { h263_err = "MPEG-4 sprites/GMC unsupported"; return E_UNSUP; }
    if (get1(s)) { h263_err = "MPEG-4 >8 bit unsupported"; return E_UNSUP; }
    s->quant_type = get1(s);
    if (s->quant_type) { h263_err = "MPEG-4 matrix quantiser unsupported"; return E_UNSUP; }
    if (s->verid != 1) { if (get1(s)) { h263_err = "MPEG-4 quarter-pel unsupported"; return E_UNSUP; } }
    if (!get1(s)) { h263_err = "MPEG-4 complexity estimation unsupported"; return E_UNSUP; }
    s->resync_dis = get1(s);
    s->data_part = get1(s);
    if (s->data_part) { h263_err = "MPEG-4 data partitioning unsupported"; return E_UNSUP; }
    if (s->verid != 1) { if (get1(s)) return E_UNSUP; if (get1(s)) return E_UNSUP; }
    if (get1(s)) { h263_err = "MPEG-4 scalability unsupported"; return E_UNSUP; }
    if (alloc_frames(s, w, h)) return E_OOM;
    s->mp4 = 1; s->have_vol = 1;
    return 0;
}

static int find_sc(const uint8_t *b, size_t n, size_t from)
{
    size_t i;
    for (i = from; i + 3 < n; i++)
        if (b[i] == 0 && b[i + 1] == 0 && b[i + 2] == 1) return (int)i;
    return -1;
}

static int h263_hdr(h263_t *s)
{
    int fmt, w, h, pt;
    static const short dims[6][2] = { {0,0}, {128,96}, {176,144}, {352,288}, {704,576}, {1408,1152} };
    getb(s, 22);                      /* PSC (checked by caller) */
    getb(s, 8);                       /* TR */
    if (get1(s) != 1) return E_BAD;
    if (get1(s) != 0) return E_BAD;
    getb(s, 3);                       /* split, doc camera, freeze */
    fmt = getb(s, 3);
    if (fmt == 7) { h263_err = "H.263+ unsupported"; return E_UNSUP; }
    if (fmt < 1 || fmt > 5) return E_BAD;
    pt = get1(s);
    if (get1(s)) { /* UMV: MC clamps outside anyway */ }
    if (get1(s)) { h263_err = "H.263 SAC mode unsupported"; return E_UNSUP; }
    if (get1(s)) { h263_err = "H.263 advanced prediction unsupported"; return E_UNSUP; }
    if (get1(s)) { h263_err = "H.263 PB frames unsupported"; return E_UNSUP; }
    w = dims[fmt][0]; h = dims[fmt][1];
    s->qp = getb(s, 5);
    if (s->qp < 1) return E_BAD;
    if (get1(s)) return E_UNSUP;      /* CPM */
    while (get1(s)) getb(s, 8);
    s->ptype_p = pt; s->rnd = 0; s->fcode = 1; s->mp4 = 0;
    if (alloc_frames(s, w, h)) return E_OOM;
    return 0;
}

/* video packet / gob resync (mpeg-4).  returns mb number or -1 if no marker */
static int mp4_resync(h263_t *s)
{
    uint32_t p = s->pos, cand;
    int zeros = (s->ptype_p ? s->fcode + 15 : 16), nb, q;
    uint32_t save;
    if (p & 7) cand = (p + 7) & ~7u; else cand = p + 8;
    if (cand + 24 > s->nbits) return -1;
    save = s->pos; s->pos = cand;
    if (peek(s, 17 + (zeros - 16)) != 1) { s->pos = save; return -1; }
    skip(s, zeros + 1);
    nb = 1; while ((1 << nb) < s->mbw * s->mbh) nb++;
    q = getb(s, nb);
    s->qp = getb(s, 5);
    if (s->qp < 1) s->qp = 1;
    if (get1(s)) {                    /* header extension */
        while (get1(s)) ;
        get1(s); getb(s, s->time_bits); get1(s);
        getb(s, 2);
        getb(s, 3);
        if (s->ptype_p) getb(s, 3);
    }
    return q;
}

static int decode_mbs(h263_t *s)
{
    int total = s->mbw * s->mbh, idx = 0, gobh = s->h <= 400 ? 1 : s->h <= 800 ? 2 : 4;
    int gs = s->mbw * 2, k;
    for (k = 0; k < 3; k++) {
        int n = k ? s->mbw * s->mbh : s->mbw * s->mbh * 4, i;
        for (i = 0; i < n; i++) { s->dc[k][i] = 1024; memset(s->ac[k][i], 0, 32); }
    }
    memset(s->mvx, 0, (size_t)gs * s->mbh * 2 * 2);
    memset(s->mvy, 0, (size_t)gs * s->mbh * 2 * 2);
    s->pkt_start = 0;
    while (idx < total) {
        int mbx = idx % s->mbw, mby = idx / s->mbw, r;
        if (s->pos > s->nbits) return E_BAD;
        if (s->mp4) {
            if (idx > 0 && !s->resync_dis) {
                int m = mp4_resync(s);
                if (m >= 0) {
                    if (m >= total || m < idx) return E_BAD;
                    if (m > idx && !s->ptype_p) return E_BAD;
                    while (idx < m) { skip_mb(s, idx % s->mbw, idx / s->mbw); idx++; }
                    idx = m; s->pkt_start = m;
                    mbx = idx % s->mbw; mby = idx / s->mbw;
                }
            }
        } else if (mbx == 0 && idx > 0) {
            /* optional GOB header: zeros then 1 */
            uint32_t save = s->pos; int z = 0;
            while (z < 40 && !peek(s, 1) && s->pos + 32 < s->nbits) { skip(s, 1); z++; }
            if (z >= 16 && peek(s, 1)) {
                int gn;
                skip(s, 1);
                gn = getb(s, 5);
                if (gn == 0) return E_BAD;
                getb(s, 2);
                s->qp = getb(s, 5);
                if (s->qp < 1) return E_BAD;
                s->pkt_start = idx;
                if (gn * gobh * s->mbw != idx) {
                    if (gn * gobh * s->mbw < idx || gn * gobh >= s->mbh) return E_BAD;
                    idx = gn * gobh * s->mbw; s->pkt_start = idx; mbx = 0; mby = idx / s->mbw;
                }
            } else s->pos = save;
        }
        r = decode_mb(s, mbx, mby);
#ifdef H263_DBG
        if (r) fprintf(stderr,"mb %d,%d err %d pos %u/%u\n",mbx,mby,r,s->pos,s->nbits);
#endif
        if (r) return r;
        idx++;
    }
    return 0;
}

h263_t *h263_new(void)
{
    h263_t *s = (h263_t *)calloc(1, sizeof *s);
    return s;
}

void h263_free(h263_t *s)
{
    if (!s) return;
    free_frames(s); free_tabs(s); free(s->buf); free(s);
}

static int feed(h263_t *s, const uint8_t *data, size_t n)
{
    if (n + 300 > s->bufcap) {
        uint8_t *nb = (uint8_t *)realloc(s->buf, n + 300);
        if (!nb) return E_OOM;
        s->buf = nb; s->bufcap = n + 300;
    }
    memcpy(s->buf, data, n); memset(s->buf + n, 0, 300);
    s->pos = 0; s->nbits = (uint32_t)n * 8;
    return 0;
}

static int run(h263_t *s, int decode_pic)
{
    int r = init_tabs(s);
    size_t n = s->nbits >> 3;
    if (r) return r;
    if (n >= 3 && s->buf[0] == 0 && s->buf[1] == 0 && (s->buf[2] & 0xfc) == 0x80) {
        /* H.263 PSC */
        if (!decode_pic) return E_BAD;
        r = h263_hdr(s);
        if (r) return r;
        s->key = !s->ptype_p;
        if (s->ptype_p && !s->have_ref) return E_BAD;
        s->cur ^= 1;
        r = decode_mbs(s);
        if (r) { s->cur ^= 1; return r; }
        s->have_ref = 1;
        return 0;
    }
    {
        int p = find_sc(s->buf, n, 0);
        while (p >= 0) {
            int code = s->buf[p + 3], np;
            s->pos = (uint32_t)(p + 4) * 8;
            if (code >= 0x20 && code <= 0x2f) {
                r = mp4_vol(s);
                if (r) return r;
            } else if (code == 0xb6) {
                int type, coded;
                if (!decode_pic) return 0;
                if (!s->have_vol) { h263_err = "MPEG-4 stream without VOL"; return E_BAD; }
                type = getb(s, 2);
                if (type > 1) { h263_err = type == 2 ? "MPEG-4 B-frames unsupported" : "MPEG-4 sprites unsupported"; return E_UNSUP; }
                while (get1(s)) ;
                get1(s); getb(s, s->time_bits); get1(s);
                coded = get1(s);
                if (!coded) return 1;
                s->ptype_p = type; s->rnd = 0;
                if (type) s->rnd = get1(s);
                s->dc_thr_off = 0;
                { int thr = getb(s, 3); if (thr) s->dc_thr_off = 1; }
                s->qp = getb(s, 5);
                if (s->qp < 1) return E_BAD;
                s->fcode = 1;
                if (type) { s->fcode = getb(s, 3); if (s->fcode < 1) return E_BAD; }
                if (type && !s->have_ref) return E_BAD;
                s->key = !type;
                s->cur ^= 1;
                r = decode_mbs(s);
                if (r) { s->cur ^= 1; return r; }
                s->have_ref = 1;
                return 0;
            }
            np = find_sc(s->buf, n, p + 4);
            p = np;
        }
    }
    return decode_pic ? E_BAD : 0;
}

int h263_config(h263_t *s, const uint8_t *data, size_t n)
{
    int r = feed(s, data, n);
    if (r) return r;
    return run(s, 0);
}

int h263_decode(h263_t *s, const uint8_t *data, size_t n)
{
    int r = feed(s, data, n);
    if (r) return r;
    return run(s, 1);
}

int h263_size(h263_t *s, int *w, int *h)
{
    if (!s->fr[0][0]) return -1;
    *w = s->w; *h = s->h;
    return 0;
}

void h263_planes(h263_t *s, const uint8_t **y, const uint8_t **u, const uint8_t **v, int *ys, int *uvs)
{
    *y = s->fr[s->cur][0]; *u = s->fr[s->cur][1]; *v = s->fr[s->cur][2];
    *ys = s->ys; *uvs = s->uvs;
}

int h263_is_key(h263_t *s) { return s->key; }
