#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl.h"
#include "plat.h"
#include "media.h"
#include "sysinfo.h"
#include "fs.h"
#include "textfind.h"
#include "cksum.h"

/* ---------------------------------------------------------------- state */
#define C_BG     0x10141a
#define C_TXT    0xe8e8e8
#define C_DIM    0x8a93a0
#define C_BAR    0x1d3a5f
#define C_SEL    0x2d6cdf
#define C_DIR    0xf2c14e
#define C_PANEL  0x222a35
#define C_WARN   0xff7b6b
static int TCW = 8, TCH = 16, TROW = 18, font_step = 1;
#define ROW_H    TROW
#define BAR_H    (TCH + 10)
#define TRW      (12 * TCW + 2 > W / 2 ? W / 2 : 12 * TCW + 2)      /* width of the right-hand header field */
#define POPW     (TCW > 8 ? W - 16 : W - 48)
#define POPX     ((W - POPW) / 2)
#define MAX_EDIT (1024 * 1024)
#define MAX_VIEW (1024 * 1024)
#define BIG_FILE (128 * 1024)   /* above this, word wrap is switched off (it is slow on huge text) */


/* ---------------------------------------------------------------- 8x16 bitmap font (from fpmenu) */
static const uint8_t font8x16[][16] = {
#include "font8x16.h"
};
#define F_NGLYPH ((int)(sizeof(font8x16) / 16))
static uint8_t font_a8[224][128];   /* 0x20..0xff */
static void tfont_build(int step);
static void font_prep(void) {
	int g, y, x;
	for (g = 0; g < F_NGLYPH && g < 224; g++)
		for (y = 0; y < 16; y++)
			for (x = 0; x < 8; x++) font_a8[g][y * 8 + x] = (font8x16[g][y] >> (7 - x)) & 1 ? 255 : 0;
}
static bool f8_dsc(const lv_font_t *f, lv_font_glyph_dsc_t *g, uint32_t c, uint32_t next) {
	(void)next;
	g->resolved_font = f;
	g->adv_w = 8; g->box_w = 8; g->box_h = 16; g->ofs_x = 0; g->ofs_y = 0;
	g->stride = 8; g->format = LV_FONT_GLYPH_FORMAT_A8;
	g->is_placeholder = 0;
	if (c == '\t') { g->adv_w = 32; g->box_w = 8; g->gid.index = 0; return true; }
	if (c < 0x20 || (int)(c - 0x20) >= F_NGLYPH) { c = '?'; g->is_placeholder = 1; }
	g->gid.index = c - 0x20;
	return true;
}
static const void *f8_bmp(lv_font_glyph_dsc_t *g, lv_draw_buf_t *buf) {
	(void)buf;
	return font_a8[g->gid.index];
}
/* scalable text font (list, viewer, editor, help): 4 steps; step 1 = the platform's 8x16 */
static uint8_t *t_a8; static int t_a8_own;
static bool ft_dsc(const lv_font_t *f, lv_font_glyph_dsc_t *g, uint32_t c, uint32_t next) {
	(void)next;
	g->resolved_font = f;
	g->adv_w = TCW; g->box_w = TCW; g->box_h = TCH; g->ofs_x = 0; g->ofs_y = 0;
	g->stride = TCW; g->format = LV_FONT_GLYPH_FORMAT_A8;
	g->is_placeholder = 0;
	if (c == '\t') { g->adv_w = TCW * 4; g->gid.index = 0; return true; }
	if (c < 0x20 || (int)(c - 0x20) >= F_NGLYPH) { c = '?'; g->is_placeholder = 1; }
	g->gid.index = c - 0x20;
	return true;
}
static const void *ft_bmp(lv_font_glyph_dsc_t *g, lv_draw_buf_t *buf) {
	(void)buf;
	return t_a8 + (size_t)g->gid.index * TCW * TCH;
}
static lv_font_t tfont;
#include "fontmono.h"
/* steps: 0 small (DejaVu Sans Mono 6x13), 1 default (the platform's 8x16), 2 medium (10x21), 3 large (12x24); all crisp, no scaling */
static void tfont_build(int step) {
	uint8_t *nb = NULL; int own = 0, g, x, y, w = 8, h = 16;
	const uint16_t *src = NULL;
	if (step < 0 || step > 3) step = 1;
	if (step == 0) { w = FM_S_W; h = FM_S_H; src = fm_s; }
	else if (step == 2) { w = FM_M_W; h = FM_M_H; src = fm_m; }
	else if (step == 3) { w = FM_L_W; h = FM_L_H; src = fm_l; }
	if (!src) nb = (uint8_t *)font_a8;
	else {
		nb = malloc((size_t)224 * w * h);
		if (!nb) { step = 1; w = 8; h = 16; nb = (uint8_t *)font_a8; }
		else {
			own = 1;
			for (g = 0; g < 224; g++) for (y = 0; y < h; y++) for (x = 0; x < w; x++)
				nb[((size_t)g * h + y) * w + x] = (src[g * h + y] >> (15 - x)) & 1 ? 255 : 0;
		}
	}
	if (t_a8_own) free(t_a8);
	t_a8 = nb; t_a8_own = own; TCW = w; TCH = h; TROW = h + 2; font_step = step;
	memset(&tfont, 0, sizeof tfont);
	tfont.get_glyph_dsc = ft_dsc; tfont.get_glyph_bitmap = ft_bmp; tfont.line_height = (int16_t)h; tfont.base_line = 0;
	tfont.static_bitmap = 1; tfont.underline_position = -2; tfont.underline_thickness = 1;
}
static lv_font_t font8 = { .get_glyph_dsc = f8_dsc, .get_glyph_bitmap = f8_bmp, .line_height = 16, .base_line = 0,
	.static_bitmap = 1, .underline_position = -2, .underline_thickness = 1 };

static int W, H;
static lv_display_t *disp;
static const lv_font_t *FONT;
static lv_obj_t *scr, *title, *softl, *softr, *softc, *body;

enum { S_LIST, S_MENU, S_VIEW, S_EDIT, S_INPUT, S_CONFIRM, S_MSG, S_HELP, S_CKMENU, S_CKRES, S_TOMENU, S_CHOICE, S_CLIP, S_FIND, S_CLIPV, S_SYMS };
static int state, prev_state;
static char cwd[512] = "/";
static fs_ent *ents; static int nent, sel, top;
static char *clipv; static int clip_n, clip_cut;      /* file clipboard: NUL-separated absolute paths */
static unsigned char *marks; static int multi;       /* multi-select mode: marks[i] for ents[i] */
int plat_numpad = 1;
int plat_marquee;
static int wrap_user = 1;
static int marked_count(void) { int i, c = 0; if (multi && marks) for (i = 0; i < nent; i++) c += marks[i]; return c; }
static char status[64];
static int lastkey;

static void set_text(lv_obj_t *o, const char *s) { lv_label_set_text(o, s); }
static const lv_font_t *lab_font;
static lv_obj_t *mk_label(lv_obj_t *p, int x, int y, int w, uint32_t col) {
	lv_obj_t *l = lv_label_create(p);
	lv_obj_set_pos(l, x, y); lv_obj_set_width(l, w);
	lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
	lv_obj_set_style_text_font(l, lab_font ? lab_font : FONT, 0);
	lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
	return l;
}
static lv_obj_t *mk_box(lv_obj_t *p, int x, int y, int w, int h, uint32_t col) {
	lv_obj_t *o = lv_obj_create(p);
	lv_obj_remove_style_all(o);
	lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h);
	lv_obj_set_style_bg_color(o, lv_color_hex(col), 0);
	lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
	lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
	return o;
}

/* ---------------------------------------------------------------- list box (files / menu) */
typedef struct {
	lv_obj_t *box, **row, **lab, *sb;
	int rows, n, sel, top, w;
	const char *(*text)(void *ctx, int i, uint32_t *col);
	void *ctx;
	int rh; const lv_font_t *font;
	int mq, mq_off, mq_sel;                /* marquee for the highlighted row (menus) */
	uint32_t (*bg)(void *ctx, int i);      /* optional row background (0 = none) */
} lbox_t;

static lbox_t *mq_lb; static uint32_t mq_t;
/* the text of row k; the highlighted row scrolls when it is wider than the box and the marquee is on */
static const char *lbox_str(lbox_t *l, int k, uint32_t *col, char *buf) {
	const char *s = l->text(l->ctx, k, col);
	if (l->mq && plat_marquee && k == l->sel) {
		int cw = lv_font_get_glyph_width(l->font, 'M', 0), cols = cw > 0 ? (l->w - 10) / cw : 0;
		if (cols > 0 && (int)strlen(s) > cols) { marq_window(buf, cols, s, l->mq_off); return buf; }
	}
	return s;
}
static void lbox_draw(lbox_t *l) {
	int i; char mb[160];
	if (l->sel >= l->n) l->sel = l->n - 1;
	if (l->sel < 0) l->sel = 0;
	if (l->sel < l->top) l->top = l->sel;
	if (l->sel >= l->top + l->rows) l->top = l->sel - l->rows + 1;
	if (l->top < 0) l->top = 0;
	for (i = 0; i < l->rows; i++) {
		int k = l->top + i; uint32_t col = C_TXT; const char *s = "";
		if (k < l->n) s = lbox_str(l, k, &col, mb);
		{ uint32_t bc = C_SEL; int on = k == l->sel && k < l->n;
		  if (!on && k < l->n && l->bg && (bc = l->bg(l->ctx, k)) != 0) on = 1; else if (!on) bc = C_SEL; else bc = C_SEL;
		  lv_obj_set_style_bg_color(l->row[i], lv_color_hex(bc), 0);
		  lv_obj_set_style_bg_opa(l->row[i], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0); }
		lv_obj_set_style_text_color(l->lab[i], lv_color_hex(k == l->sel ? 0xffffff : col), 0);
		set_text(l->lab[i], s);
	}
	if (l->mq) {
		if (l->sel != l->mq_sel) { l->mq_sel = l->sel; l->mq_off = 0; mq_t = plat_ms() + 1200; }
		mq_lb = l;
	}
	if (l->sb) {                    /* scroll bar: only when there are more rows than fit */
		if (l->n > l->rows) {
			int th = l->rows * l->rh, bh = th * l->rows / l->n, by;
			if (bh < 8) bh = 8;
			by = (th - bh) * l->top / (l->n - l->rows);
			lv_obj_set_pos(l->sb, l->w - 5, by);
			lv_obj_set_size(l->sb, 3, bh);
			lv_obj_remove_flag(l->sb, LV_OBJ_FLAG_HIDDEN);
		} else lv_obj_add_flag(l->sb, LV_OBJ_FLAG_HIDDEN);
	}
}
static void lbox_init2(lbox_t *l, lv_obj_t *parent, int x, int y, int w, int rows, const lv_font_t *font, int rh) {
	int i;
	l->rows = rows; l->row = malloc(rows * sizeof(void*)); l->lab = malloc(rows * sizeof(void*));
	l->rh = rh; l->font = font; l->mq = 1; l->mq_off = 0; l->mq_sel = -1; l->bg = NULL; l->ctx = NULL; l->w = w;
	l->box = mk_box(parent, x, y, w, rows * rh, C_BG);
	lab_font = font;
	for (i = 0; i < rows; i++) {
		l->row[i] = mk_box(l->box, 0, i * rh, w, rh, C_SEL);
		lv_obj_set_style_bg_opa(l->row[i], LV_OPA_TRANSP, 0);
		l->lab[i] = mk_label(l->row[i], 2, 1, w - 4, C_TXT);
	}
	lab_font = NULL;
	l->sb = mk_box(l->box, w - 4, 0, 3, 8, 0x5a6a85);
	lv_obj_add_flag(l->sb, LV_OBJ_FLAG_HIDDEN);
	l->n = l->sel = l->top = 0;
}
static void lbox_init(lbox_t *l, lv_obj_t *parent, int x, int y, int w, int rows) { lbox_init2(l, parent, x, y, w, rows, &tfont, ROW_H); }
static void lbox_row_refresh(lbox_t *l) {      /* only the highlighted row (marquee) */
	int r = l->sel - l->top; uint32_t col = C_TXT; char mb[160];
	if (r < 0 || r >= l->rows || l->sel >= l->n) return;
	set_text(l->lab[r], lbox_str(l, l->sel, &col, mb));
}
static void lbox_free(lbox_t *l) { if (mq_lb == l) mq_lb = NULL; lv_obj_delete(l->box); free(l->row); free(l->lab); }
static int lbox_key(lbox_t *l, int k) {
	int n = l->n;
	if (!n) return 0;
	if (k == K_UP) l->sel = l->sel ? l->sel - 1 : n - 1;
	else if (k == K_DOWN) l->sel = l->sel + 1 < n ? l->sel + 1 : 0;
	else if (k == K_LEFT || k == K_VOLUP) l->sel = l->sel > l->rows ? l->sel - l->rows : 0;
	else if (k == K_RIGHT || k == K_VOLDOWN) l->sel = l->sel + l->rows < n ? l->sel + l->rows : n - 1;
	else if (k == '1') l->sel = 0;
	else if (k == '7') l->sel = n - 1;
	else return 0;
	lbox_draw(l);
	return 1;
}

static lbox_t flist, menu;

/* ---------------------------------------------------------------- helpers */
static void soft(const char *l, const char *c, const char *r) { set_text(softl, l); set_text(softc, c); set_text(softr, r); }
static char title_full[256]; static int mq_toff;
static void title_draw(void) {
	/* keep the tail of long paths, or scroll them when the marquee is on */
	int cols = W / TCW - 1, n = (int)strlen(title_full); char buf[260]; const char *s = title_full;
	if (n > cols && plat_marquee) { marq_window(buf, cols, title_full, mq_toff); s = buf; }
	else if (n > cols) { snprintf(buf, sizeof buf, "~%s", s + n - cols + 1); s = buf; }
	set_text(title, s);
}
static lv_obj_t *titler;
static void set_title(const char *s) {
	snprintf(title_full, sizeof title_full, "%s", s); mq_toff = 0;
	if (titler) set_text(titler, "");
	lv_obj_set_width(title, W - 4);
	title_draw();
}
static void join(char *out, size_t sz, const char *dir, const char *name) {
	snprintf(out, sz, "%s%s%s", dir, dir[1] ? "/" : "", name);
}
static void fmt_size(char *o, size_t sz, uint32_t s) {
	if (s < 10000) snprintf(o, sz, "%uB", (unsigned)s);
	else if (s < 10000000) snprintf(o, sz, "%uK", (unsigned)(s >> 10));
	else snprintf(o, sz, "%uM", (unsigned)(s >> 20));
}
static int ci_cmp(const char *a, const char *b) {
	for (;; a++, b++) {
		int x = (unsigned char)*a, y = (unsigned char)*b;
		if (x >= 'A' && x <= 'Z') x += 32;
		if (y >= 'A' && y <= 'Z') y += 32;
		if (x != y) return x - y;
		if (!x) return 0;
	}
}
static int ent_cmp(const fs_ent *a, const fs_ent *b) {
	if (a->dir != b->dir) return b->dir - a->dir;
	return ci_cmp(a->name, b->name);
}
static void sort_ents(void) {
	int gap = nent / 2, i, j;
	for (; gap > 0; gap /= 2)
		for (i = gap; i < nent; i++) {
			fs_ent t = ents[i];
			for (j = i; j >= gap && ent_cmp(&ents[j - gap], &t) > 0; j -= gap) ents[j] = ents[j - gap];
			ents[j] = t;
		}
}

static void show_state(void);
static void fd_end_typing(void);
static void fd_sync_strings(void);
static void fd_soft(void);
static void msg(const char *fmt, const char *a);
static void open_media(fs_ent *e);

static int mq_off_l, mq_sel = -1; static char mq_cwd[512];
static uint32_t mark_bg(void *ctx, int i) { (void)ctx; return multi && marks && marks[i] ? 0xb02525 : 0; }
/* width in characters available for the name of row i */
static int name_avail(int i, char *sz) {
	int cols = W / TCW - 1, pw = multi ? 2 : 0; fs_ent *e = &ents[i];
	if (e->dir) return cols - pw - 1;
	fmt_size(sz, 16, e->size);
	return cols - pw - (int)strlen(sz) - 1;
}
static const char *file_text(void *ctx, int i, uint32_t *col) {
	static char buf[8][160]; static int bi;
	char *b = buf[bi++ & 7], sz[16], nm[130]; int nl;
	fs_ent *e = &ents[i]; const char *pre = "", *name = e->name; (void)ctx;
	if (multi) pre = marks && marks[i] ? "* " : "  ";
	nl = name_avail(i, sz);
	if (nl < 1) nl = 1;
	if (plat_marquee && i == flist.sel && (int)strlen(name) > nl) { marq_window(nm, nl, name, mq_off_l); name = nm; }
	if (e->dir) { *col = C_DIR; snprintf(b, 160, "%s/%.*s", pre, nl, name); }
	else snprintf(b, 160, "%s%-*.*s %s", pre, nl, nl, name, sz);
	if (multi && marks && marks[i]) *col = 0xffffff;
	return b;
}
static void reload(const char *keep) {
	int i;
	free(ents); ents = NULL; nent = 0;
	if (fs_list(cwd, &ents, &nent)) { ents = NULL; nent = 0; snprintf(status, sizeof status, "cannot read folder"); }
	sort_ents();
	free(marks); marks = calloc((size_t)nent + 1, 1); multi = 0;
	flist.n = nent; flist.sel = 0; flist.top = 0;
	if (keep) for (i = 0; i < nent; i++) if (!strcmp(ents[i].name, keep)) { flist.sel = i; break; }
	set_title(cwd);
	lbox_draw(&flist);
}
static void go_dir(const char *p, const char *keep) {
	snprintf(cwd, sizeof cwd, "%s", p);
	reload(keep);
}
static void go_up(void) {
	char *s; char keep[128];
	if (!cwd[1]) return;
	s = strrchr(cwd, '/');
	snprintf(keep, sizeof keep, "%s", s + 1);
	if (s == cwd) cwd[1] = 0; else *s = 0;
	reload(keep);
}

/* ---------------------------------------------------------------- multi-tap text entry */
static const char *tap_tab[10] = { " 0", ".,'?!-1@:/_", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9" };
static const char *sym_tab = "@#$%&*()+-=/\\:;\"<>[]{}_~^|`!?.,'";
static int shift_held, shift_used, sel_sticky, sel_anchor = -1;
static char *tclip; static size_t tclip_n;
static char note[24];
static int tap_mode;        /* 0 abc, 1 Abc, 2 ABC, 3 123, 4 D-pad (numpad = arrows) */
static int tap_key = -1, tap_idx; static uint32_t tap_time; static int tap_upper;
static const char *mode_name[] = { "abc", "Abc", "ABC", "123", "D-pad" };
#define TAP_MS 900

static lv_obj_t *ta;
static void ud_log_ins(const char *u);      /* undo log, see below */
static void ud_log_back(void);
static void ud_break(void);
static void ta_commit(void) { tap_key = -1; }
static char ta_prev_char(lv_obj_t *tw) {
	const char *t = lv_textarea_get_text(tw); uint32_t pos = lv_textarea_get_cursor_pos(tw);
	return pos ? t[pos - 1] : 0;
}
static void ta_add(lv_obj_t *tw, int c) {
	if (tw == ta) { char u[2] = { (char)c, 0 }; ud_log_ins(u); }
	lv_textarea_add_char(tw, c);
}
static void ta_back(lv_obj_t *tw) { if (tw == ta) ud_log_back(); lv_textarea_delete_char(tw); }
/* returns 1 if the key was consumed; one_line forbids newlines */
static int ta_key(lv_obj_t *tw, int k, int *changed) {
	const char *set = NULL; uint32_t now = plat_ms();
	*changed = 0;
	if (k == K_UP) { ta_commit(); lv_textarea_cursor_up(tw); return 1; }
	if (k == K_DOWN) { ta_commit(); lv_textarea_cursor_down(tw); return 1; }
	if (k == K_LEFT) { ta_commit(); lv_textarea_cursor_left(tw); return 1; }
	if (k == K_RIGHT) { ta_commit(); lv_textarea_cursor_right(tw); return 1; }
	if (k == K_RSOFT) { ta_commit(); ta_back(tw); *changed = 1; return 1; }
	if (k == K_HASH) { ta_commit(); tap_mode = (tap_mode + 1) % 5; return 1; }
	if (k == K_STAR) {
		/* symbol cycle */
		int n = (int)strlen(sym_tab);
		if (tap_key == 100 && now - tap_time < TAP_MS) { ta_back(tw); tap_idx = (tap_idx + 1) % n; }
		else { tap_key = 100; tap_idx = 0; }
		ta_add(tw, sym_tab[tap_idx]); tap_time = now; *changed = 1; return 1;
	}
	if (k >= '0' && k <= '9') {
		int d = k - '0', n, c;
		if (tap_mode >= 3) { ta_commit(); ta_add(tw, k); *changed = 1; return 1; }
		set = tap_tab[d]; n = (int)strlen(set);
		if (tap_key == d && now - tap_time < TAP_MS) { ta_back(tw); tap_idx = (tap_idx + 1) % n; }
		else {
			char p = ta_prev_char(tw);
			tap_key = d; tap_idx = 0;
			tap_upper = tap_mode == 2 || (tap_mode == 1 && (!p || p == ' ' || p == '\n'
				|| p == '.' || p == '!' || p == '?'));
			if (shift_held) tap_upper = !tap_upper;   /* call key = Shift */
		}
		c = set[tap_idx];
		if (tap_upper && c >= 'a' && c <= 'z') c -= 32;
		ta_add(tw, c); tap_time = now; *changed = 1;
		return 1;
	}
	return 0;
}

/* ---------------------------------------------------------------- text viewer / editor */
static int wrap = 1;
/* settings file next to the binary: key=value lines */
static void cfg_save(void) {
	FILE *f = fopen(plat_cfg_path(), "wb");
	if (!f) return;
	fprintf(f, "# fpfm settings\ntimeout=%d\nmarquee=%d\nfontsz=%d\nwrap=%d\nframeskip=%d\n", plat_get_timeout(), plat_marquee, font_step, wrap_user, media_frameskip);
	fclose(f); fs_sync();
}
static void cfg_load(void) {
	FILE *f = fopen(plat_cfg_path(), "rb"); char buf[300], *p; size_t n;
	if (!f) return;
	n = fread(buf, 1, sizeof buf - 1, f); fclose(f);
	buf[n] = 0;
	for (p = buf; *p; ) {
		int v;
		if (!strncmp(p, "timeout=", 8)) { v = atoi(p + 8); if (v >= 0 && v <= 3600) plat_set_timeout(v); }
		else if (!strncmp(p, "marquee=", 8)) { v = atoi(p + 8); if (v >= 0 && v <= 3) plat_marquee = v; }
		else if (!strncmp(p, "fontsz=", 7)) { v = atoi(p + 7); if (v >= 0 && v <= 3) font_step = v; }
		else if (!strncmp(p, "frameskip=", 10)) { v = atoi(p + 10); media_frameskip = v != 0; }
		else if (!strncmp(p, "wrap=", 5)) { v = atoi(p + 5); wrap_user = v != 0; wrap = wrap_user; }
		while (*p && *p != '\n') p++;
		if (*p) p++;
	}
}
static void apply_wrap(void);
static int mixed_eol;
static int resume_pos;
static lv_obj_t *ta; static char *ed_buf; static char ed_path[512], ed_name[128];
static int ed_eol, ed_dirty, ed_ro, ed_bom; /* ed_eol: 0 LF, 1 CRLF, 2 CR */
static const char *eol_name[] = { "LF", "CRLF", "CR" };
static char pending_edit[128];
static char find_str[64], repl_str[64];

static void ta_style(lv_obj_t *t, int ro) {
	lv_obj_set_style_text_font(t, &tfont, 0);
	lv_obj_set_style_text_color(t, lv_color_hex(C_TXT), 0);
	lv_obj_set_style_bg_color(t, lv_color_hex(C_BG), 0);
	lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(t, 0, 0);
	lv_obj_set_style_outline_width(t, 0, 0);
	lv_obj_set_style_shadow_width(t, 0, 0);
	lv_obj_set_style_radius(t, 0, 0);
	lv_obj_set_style_pad_all(t, 2, 0);
	lv_obj_set_style_text_line_space(t, 0, 0);
	lv_obj_set_style_bg_color(t, lv_color_hex(0xffffff), LV_PART_CURSOR | LV_STATE_FOCUSED);
	lv_obj_set_style_bg_opa(t, LV_OPA_COVER, LV_PART_CURSOR | LV_STATE_FOCUSED);
	lv_obj_set_style_border_width(t, 0, LV_PART_CURSOR | LV_STATE_FOCUSED);
	lv_obj_set_style_text_color(t, lv_color_hex(0x000000), LV_PART_CURSOR | LV_STATE_FOCUSED);
	lv_obj_set_style_anim_duration(t, 0, LV_PART_CURSOR | LV_STATE_FOCUSED);
	lv_obj_set_style_width(t, 6, LV_PART_SCROLLBAR);
	lv_obj_set_style_bg_color(t, lv_color_hex(C_DIM), LV_PART_SCROLLBAR);
	lv_obj_set_style_bg_opa(t, LV_OPA_70, LV_PART_SCROLLBAR);
	lv_textarea_set_text_selection(t, false);
	lv_obj_add_state(t, LV_STATE_FOCUSED);
}

static void title_plain(void) { if (titler) set_text(titler, ""); lv_obj_set_width(title, W - 4); }
static lv_obj_t *panel_ta;
static lv_obj_t *sa(void) { return state == S_INPUT ? panel_ta : ta; }      /* text area the selection works on */
static uint32_t cpos(void) { return lv_textarea_get_cursor_pos(sa()); }
static size_t byte_of(const char *t, uint32_t ci) {
	size_t b = 0;
	while (ci && t[b]) { b++; while (((uint8_t)t[b] & 0xc0) == 0x80) b++; ci--; }
	return b;
}
static uint32_t chars_upto(const char *t, size_t nbytes) {
	uint32_t n = 0; size_t i;
	for (i = 0; i < nbytes && t[i]; i++) if (((uint8_t)t[i] & 0xc0) != 0x80) n++;
	return n;
}
/* ---------------------------------------------------------------- undo / redo (editor)
 * Every change of the edited text is logged as an operation: at character position pos, the text
 * 'del' was removed and 'ins' was put there.  Operations are grouped (typing a word, one paste,
 * one replace ...); a pause of 1.5 s, moving the cursor or any other action starts a new group.
 * Undo / redo move whole groups.  The log is limited in size; the oldest groups are dropped. */
static void sel_clear(void);
typedef struct { uint32_t pos; char *del, *ins; } ud_op_t;
typedef struct { ud_op_t *op; int n, cap; size_t bytes; } ud_grp_t;
#define UD_MAXG 300
#define UD_BYTES (192 * 1024)
#define UD_BIGOP (64 * 1024)
static ud_grp_t *ud_u[UD_MAXG], *ud_r[UD_MAXG];
static int ud_un, ud_rn, ud_open, ud_quiet; static size_t ud_total; static uint32_t ud_last;
static int ud_active(void) { return ta && !ed_ro && !ud_quiet; }
static void ud_free_grp(ud_grp_t *g) {
	int i;
	for (i = 0; i < g->n; i++) { free(g->op[i].del); free(g->op[i].ins); }
	free(g->op); ud_total -= g->bytes; free(g);
}
static void ud_clear_redo(void) { while (ud_rn) ud_free_grp(ud_r[--ud_rn]); }
static void ud_clear(void) { ud_clear_redo(); while (ud_un) ud_free_grp(ud_u[--ud_un]); ud_open = 0; }
static void ud_break(void) { ud_open = 0; }
static char *ud_dup(const char *s, size_t n) { char *p = malloc(n + 1); if (p) { memcpy(p, s, n); p[n] = 0; } return p; }
static ud_grp_t *ud_group(void) {
	uint32_t now = plat_ms();
	ud_grp_t *g = ud_un ? ud_u[ud_un - 1] : NULL;
	if (ud_open && g && now - ud_last <= 1500 && g->n < 200 && g->bytes < 4096) return g;
	g = calloc(1, sizeof *g);
	if (!g) return NULL;
	if (ud_un == UD_MAXG) { ud_free_grp(ud_u[0]); memmove(ud_u, ud_u + 1, (UD_MAXG - 1) * sizeof ud_u[0]); ud_un--; }
	ud_u[ud_un++] = g; ud_open = 1;
	return g;
}
/* log one operation (pos in characters) */
static void ud_log(uint32_t pos, const char *del, size_t dl, const char *ins, size_t il) {
	ud_grp_t *g; ud_op_t *o;
	if (!ud_active() || (!dl && !il)) return;
	if (dl + il > UD_BIGOP) { ud_clear(); return; }
	ud_clear_redo();
	g = ud_group(); ud_last = plat_ms();
	if (!g) { ud_clear(); return; }
	o = g->n ? &g->op[g->n - 1] : NULL;
	if (o && !dl && !o->del[0] && o->ins[0] && pos == o->pos + chars_upto(o->ins, strlen(o->ins))) {          /* typing on */
		size_t ol = strlen(o->ins); char *n = realloc(o->ins, ol + il + 1);
		if (n) { memcpy(n + ol, ins, il); n[ol + il] = 0; o->ins = n; g->bytes += il; ud_total += il; goto done; }
	} else if (o && !il && !o->del[0] && o->ins[0]) {                                                       /* backspace in what was just typed */
		size_t ol = strlen(o->ins), cl = chars_upto(del, dl);
		if (pos + cl == o->pos + chars_upto(o->ins, ol) && ol >= dl && !memcmp(o->ins + ol - dl, del, dl)) {
			o->ins[ol - dl] = 0; g->bytes -= dl; ud_total -= dl;
			if (!o->ins[0]) { free(o->del); free(o->ins); g->n--; }
			goto done;
		}
	} else if (o && !il && !o->ins[0] && o->del[0] && pos + chars_upto(del, dl) == o->pos) {                 /* backspacing on */
		size_t ol = strlen(o->del); char *n = malloc(ol + dl + 1);
		if (n) { memcpy(n, del, dl); memcpy(n + dl, o->del, ol); n[ol + dl] = 0; free(o->del); o->del = n; o->pos = pos; g->bytes += dl; ud_total += dl; goto done; }
	}
	if (g->n == g->cap) {
		int nc = g->cap ? g->cap * 2 : 8; ud_op_t *n = realloc(g->op, nc * sizeof *n);
		if (!n) { ud_clear(); return; }
		g->op = n; g->cap = nc;
	}
	o = &g->op[g->n];
	o->pos = pos; o->del = ud_dup(del, dl); o->ins = ud_dup(ins, il);
	if (!o->del || !o->ins) { free(o->del); free(o->ins); ud_clear(); return; }
	g->n++; g->bytes += dl + il; ud_total += dl + il;
done:
	while (ud_total > UD_BYTES && ud_un > 1) {        /* over the limit: forget the oldest */
		ud_free_grp(ud_u[0]); memmove(ud_u, ud_u + 1, (ud_un - 1) * sizeof ud_u[0]); ud_un--;
	}
}
static void ud_log_ins(const char *u) { if (ud_active()) ud_log(lv_textarea_get_cursor_pos(ta), "", 0, u, strlen(u)); }
static void ud_log_back(void) {             /* the character before the cursor is about to be deleted */
	const char *t; uint32_t pos; size_t b, e;
	if (!ud_active()) return;
	pos = lv_textarea_get_cursor_pos(ta);
	if (!pos) return;
	t = lv_textarea_get_text(ta);
	e = byte_of(t, pos); b = byte_of(t, pos - 1);
	ud_log(pos - 1, t + b, e - b, "", 0);
}
/* delete cc characters before the cursor / insert text at the cursor, logged */
static void ed_ins(const char *u) { ud_log_ins(u); lv_textarea_add_text(ta, u); }
static void ud_apply(ud_op_t *o, int undo) {
	const char *rem = undo ? o->ins : o->del, *put = undo ? o->del : o->ins;
	size_t rb = strlen(rem), pb = strlen(put); uint32_t rc = chars_upto(rem, rb), pc = chars_upto(put, pb), i;
	ud_quiet = 1;
	if (rb + pb <= 512) {
		lv_textarea_set_cursor_pos(ta, (int)(o->pos + rc));
		for (i = 0; i < rc; i++) lv_textarea_delete_char(ta);
		if (pb) lv_textarea_add_text(ta, put);
	} else {
		const char *t = lv_textarea_get_text(ta); size_t tl = strlen(t), bs = byte_of(t, o->pos); char *nb = malloc(tl - rb + pb + 1);
		if (nb) {
			memcpy(nb, t, bs); memcpy(nb + bs, put, pb); memcpy(nb + bs + pb, t + bs + rb, tl - bs - rb + 1);
			lv_textarea_set_text(ta, nb); free(nb);
		}
	}
	lv_textarea_set_cursor_pos(ta, (int)(o->pos + (rb + pb <= 512 ? pc : 0)));      /* big ops: cursor at the start of the change */
	ud_quiet = 0;
}
static void ed_undo(int redo) {
	ud_grp_t *g; int i;
	if (ed_ro || !ta) return;
	if (!(redo ? ud_rn : ud_un)) { snprintf(note, sizeof note, redo ? "nothing to redo" : "nothing to undo"); return; }
	g = redo ? ud_r[--ud_rn] : ud_u[--ud_un];
	sel_clear(); tap_key = -1;
	if (redo) for (i = 0; i < g->n; i++) ud_apply(&g->op[i], 0);
	else for (i = g->n - 1; i >= 0; i--) ud_apply(&g->op[i], 1);
	if (redo) ud_u[ud_un++] = g; else ud_r[ud_rn++] = g;
	ud_open = 0; ed_dirty = 1;
	snprintf(note, sizeof note, redo ? "redo" : "undo");
}

static int sel_range(uint32_t *a, uint32_t *b) {
	uint32_t c;
	if (!sa() || sel_anchor < 0) return 0;
	c = cpos();
	if ((uint32_t)sel_anchor == c) return 0;
	*a = sel_anchor < (int)c ? (uint32_t)sel_anchor : c;
	*b = sel_anchor < (int)c ? c : (uint32_t)sel_anchor;
	return 1;
}
static void sel_show(void) {
	lv_obj_t *l = lv_textarea_get_label(sa()); uint32_t a, b;
	if (sel_range(&a, &b)) { lv_label_set_text_selection_start(l, a); lv_label_set_text_selection_end(l, b); }
	else { lv_label_set_text_selection_start(l, LV_LABEL_TEXT_SELECTION_OFF); lv_label_set_text_selection_end(l, LV_LABEL_TEXT_SELECTION_OFF); }
}
static void sel_clear(void) { sel_anchor = -1; sel_sticky = 0; if (sa()) sel_show(); }
static int defer_info, info_pending;
static void ed_head(void) {                 /* file name and line:column in the header */
	char b[96]; const char *t; uint32_t pos, line = 1, col = 1, i;
	t = lv_textarea_get_text(ta); pos = lv_textarea_get_cursor_pos(ta);
	for (i = 0; i < pos && t[i]; i++) { if (t[i] == '\n') { line++; col = 1; } else col++; }
	snprintf(b, sizeof b, "%s%s", (state == S_EDIT && ed_dirty) ? "*" : "", ed_name);
	lv_obj_set_width(title, W - TRW - 6);
	set_text(title, b);
	snprintf(b, sizeof b, "%u:%u %s", (unsigned)line, (unsigned)col, eol_name[ed_eol]);
	set_text(titler, b);
}
static void ed_info(void) {
	char b[96]; uint32_t a, e;
	if (state != S_EDIT && state != S_VIEW) return;
	if (defer_info) { info_pending = 1; return; }
	ed_head();
	if (note[0]) { snprintf(b, sizeof b, "%s", note); note[0] = 0; }
	else if (sel_range(&a, &e)) snprintf(b, sizeof b, "SEL %u", (unsigned)(e - a));
	else if (sel_sticky) snprintf(b, sizeof b, "SELECT");
	else if (state == S_EDIT) snprintf(b, sizeof b, "%s", mode_name[tap_mode]);
	else b[0] = 0;
	set_text(softc, b);
}
static void prog_show(const char *text, int pct);
static void prog_close(void);
static int open_text(const char *name, int ro) {
	char path[512]; FILE *f; long sz; size_t n, i, j; char *b;
	join(path, sizeof path, cwd, name);
	f = fopen(path, "rb");
	if (!f) { msg("Cannot open file", NULL); return 0; }
	fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
	if (sz > (ro ? MAX_VIEW : MAX_EDIT)) { fclose(f); msg("File too large (limit 1 MiB)", NULL); return 0; }
	{ uint32_t tot, fr, big; plat_meminfo(&tot, &fr, &big);
	  if (big < (uint32_t)sz * 3 + 256 * 1024) { fclose(f); msg("Not enough free memory for this file", NULL); return 0; } }
	{ char lb[160]; snprintf(lb, sizeof lb, "Loading...\n%s", name); prog_show(lb, -1); }
	b = malloc(sz + 1);
	if (!b) { fclose(f); msg("Out of memory", NULL); return 0; }
	n = fread(b, 1, sz, f); fclose(f);
	b[n] = 0;
	for (i = 0; i < n; i++) if (!b[i]) { free(b); msg("Binary file", NULL); return 0; }
	{
		size_t ncrlf = 0, nlf = 0, ncr = 0, start = 0;
		ed_bom = 0;
		if (n >= 3 && (uint8_t)b[0] == 0xef && (uint8_t)b[1] == 0xbb && (uint8_t)b[2] == 0xbf) { ed_bom = 1; start = 3; }
		for (i = start; i < n; i++) {
			if (b[i] == '\r') { if (i + 1 < n && b[i + 1] == '\n') { ncrlf++; i++; } else ncr++; }
			else if (b[i] == '\n') nlf++;
		}
		ed_eol = ncrlf >= nlf && ncrlf >= ncr && ncrlf ? 1 : (!nlf && !ncrlf && ncr) ? 2 : 0;
		for (i = start, j = 0; i < n; i++) {
			if (b[i] == '\r') {
				if (i + 1 < n && b[i + 1] == '\n') i++;
				b[j++] = '\n';
			} else b[j++] = b[i];
		}
		b[j] = 0;
		mixed_eol = (ncrlf && nlf) || (ncrlf && ncr) || (nlf && ncr);
	}
	ed_ro = ro; ed_dirty = 0; tap_key = -1;
	snprintf(ed_path, sizeof ed_path, "%s", path);
	snprintf(ed_name, sizeof ed_name, "%s", name);
	ud_clear();
	ta = lv_textarea_create(scr);
	lv_obj_set_pos(ta, 0, ROW_H); lv_obj_set_size(ta, W, H - ROW_H - BAR_H);
	ta_style(ta, 0);      /* cursor visible in viewer too */
	lv_textarea_set_text(ta, b);
	lv_textarea_set_cursor_pos(ta, 0);
	{ lv_obj_t *l = lv_textarea_get_label(ta);
	  lv_obj_set_style_bg_color(l, lv_color_hex(C_SEL), LV_PART_SELECTED);
	  lv_obj_set_style_bg_opa(l, LV_OPA_COVER, LV_PART_SELECTED);
	  lv_obj_set_style_text_color(l, lv_color_hex(0xffffff), LV_PART_SELECTED); }
	sel_anchor = -1; sel_sticky = 0;
	wrap = wrap_user;
	if (j > BIG_FILE && wrap) { wrap = 0; snprintf(note, sizeof note, "wrap off"); }
	apply_wrap();
	lv_obj_scroll_to_y(ta, 0, LV_ANIM_OFF);
	free(b);
	prog_close();
	lv_obj_add_flag(flist.box, LV_OBJ_FLAG_HIDDEN);
	if (resume_pos > 0) { lv_textarea_set_cursor_pos(ta, resume_pos); resume_pos = 0; }
	state = ro ? S_VIEW : S_EDIT;
	show_state();
	if (mixed_eol) msg(ro ? "Mixed line endings (%s shown)" : "Mixed line endings. Saving will make them all %s", eol_name[ed_eol]);
	return 1;
}
static int ed_save_to(const char *path, int quiet) {
	const char *t = lv_textarea_get_text(ta); size_t n = strlen(t), i, k = 0; FILE *f; char *w;
	f = fopen(path, "wb");
	if (!f) { if (!quiet) msg("Cannot write file", NULL); return 0; }
	w = malloc(8192);
	if (ed_bom) fwrite("\xef\xbb\xbf", 1, 3, f);
	if (ed_eol == 0 || !w) {
		if (fwrite(t, 1, n, f) != n) { fclose(f); free(w); if (!quiet) msg("Write failed", NULL); return 0; }
	} else {
		for (i = 0; i < n; i++) {
			if (k > 8190) { if (fwrite(w, 1, k, f) != k) { fclose(f); free(w); if (!quiet) msg("Write failed", NULL); return 0; } k = 0; }
			if (t[i] == '\n') { w[k++] = '\r'; if (ed_eol == 2) continue; }
			w[k++] = t[i];
		}
		if (k && fwrite(w, 1, k, f) != k) { fclose(f); free(w); if (!quiet) msg("Write failed", NULL); return 0; }
	}
	free(w);
	fclose(f); fs_sync();
	return 1;
}
static int ed_save(void) {
	if (!ed_save_to(ed_path, 0)) return 0;
	ed_dirty = 0;
	return 1;
}
/* memory guard for the editor: keep room for the text to grow; otherwise save a recovery copy and close */
static void ed_close(void);
static int mem_ok(size_t extra) {
	uint32_t tot, fr, big;
	size_t len = strlen(lv_textarea_get_text(ta));
	plat_meminfo(&tot, &fr, &big);
	if (big >= len + extra + 96 * 1024) return 1;
	{
		char rec[560]; int saved = 0;
		if (ed_dirty) { snprintf(rec, sizeof rec, "%s.recovered", ed_path); saved = ed_save_to(rec, 1); }
		ed_close();
		msg(saved ? "Out of memory: file closed. Your changes were saved as NAME.recovered" : "Out of memory: file closed", NULL);
	}
	return 0;
}
static void fd_destroy(void);
static void ed_close(void) {
	fd_destroy();
	lv_obj_delete(ta); ta = NULL; ud_clear(); sel_anchor = -1; sel_sticky = 0; title_plain();
	lv_obj_remove_flag(flist.box, LV_OBJ_FLAG_HIDDEN);
	state = S_LIST;
	{ char keep[128]; snprintf(keep, sizeof keep, "%s", ed_name); reload(keep); }
	show_state();
}

/* ---------------------------------------------------------------- modal panel: message / confirm / input */
static lv_obj_t *panel, *panel_lab;
static void (*on_confirm)(void);
static void (*on_input)(const char *text);
static int return_state;

static void panel_open(const char *text, int input, const char *init) {
	int ph = input ? 2 * TCH + 8 + TCH + 14 + 22 : TCH + 24;
	panel = mk_box(scr, 12, 0, W - 24, ph, C_PANEL);
	lv_obj_set_style_border_width(panel, 1, 0);
	lv_obj_set_style_border_color(panel, lv_color_hex(C_SEL), 0);
	panel_lab = mk_label(panel, 4, 4, W - 32, C_TXT);
	lv_label_set_long_mode(panel_lab, LV_LABEL_LONG_WRAP);
	set_text(panel_lab, text);
	panel_ta = NULL;
	if (input) {
		int ty = 2 * TCH + 8;
		lv_obj_update_layout(panel);
		if (lv_obj_get_height(panel_lab) > 2 * TCH) { ty = lv_obj_get_height(panel_lab) + 8; ph = ty + TCH + 14 + 22; lv_obj_set_height(panel, ph); }
		panel_ta = lv_textarea_create(panel);
		lv_obj_set_pos(panel_ta, 4, ty); lv_obj_set_size(panel_ta, W - 32, TCH + 14);
		lv_textarea_set_one_line(panel_ta, true);
		ta_style(panel_ta, 0);
		lv_obj_set_style_bg_color(panel_ta, lv_color_hex(0x0a0d12), 0);
		lv_textarea_set_text(panel_ta, init ? init : "");
		{ lv_obj_t *l = lv_textarea_get_label(panel_ta);
		  lv_obj_set_style_bg_color(l, lv_color_hex(C_SEL), LV_PART_SELECTED);
		  lv_obj_set_style_bg_opa(l, LV_OPA_COVER, LV_PART_SELECTED);
		  lv_obj_set_style_text_color(l, lv_color_hex(0xffffff), LV_PART_SELECTED); }
		sel_anchor = -1; sel_sticky = 0;
		tap_key = -1; tap_mode = 1;
	} else {
		int maxh = H - ROW_H - BAR_H - 6, lh;
		lv_obj_update_layout(panel);
		lh = lv_obj_get_height(panel_lab) + 12;
		if (lh > maxh) {      /* taller than the screen: keep the box in view and make it scrollable */
			lh = maxh;
			lv_obj_add_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
			lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_ON);
			lv_obj_set_style_bg_color(panel, lv_color_hex(0x5a6a85), LV_PART_SCROLLBAR);
			lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_SCROLLBAR);
			lv_obj_set_style_width(panel, 3, LV_PART_SCROLLBAR);
		}
		lv_obj_set_height(panel, lh); ph = lh;
	}
	lv_obj_set_y(panel, ROW_H + (H - ROW_H - BAR_H - ph) / 2);
}
/* arrow keys scroll a panel taller than the screen; returns 1 if the key was used */
static int panel_scroll(int k) {
	int d = 0;
	if (!panel || !lv_obj_has_flag(panel, LV_OBJ_FLAG_SCROLLABLE)) return 0;
	if (k == K_UP) d = TROW; else if (k == K_DOWN) d = -TROW;
	else if (k == K_LEFT || k == K_VOLUP) d = TROW * 5; else if (k == K_RIGHT || k == K_VOLDOWN) d = -TROW * 5;
	else return 0;
	lv_obj_scroll_by(panel, 0, d, LV_ANIM_OFF);
	return 1;
}
static lv_obj_t *pbar;
static void panel_close(void) {
	if (panel) lv_obj_delete(panel);
	panel = panel_lab = panel_ta = NULL; pbar = NULL;
}
/* modal progress/loading panel: text + optional bar (pct < 0 = no bar); safe to call repeatedly */
static void prog_show(const char *text, int pct) {
	if (!panel) {
		panel_open(text, 0, NULL);
		if (pct >= 0) {
			int h = (int)lv_obj_get_height(panel_lab);
			pbar = lv_bar_create(panel);
			lv_obj_set_pos(pbar, 4, h + 8); lv_obj_set_size(pbar, W - 32, 10);
			lv_bar_set_range(pbar, 0, 100);
			lv_obj_set_style_bg_color(pbar, lv_color_hex(0x0a0d12), 0);
			lv_obj_set_style_bg_color(pbar, lv_color_hex(C_SEL), LV_PART_INDICATOR);
			lv_obj_set_style_radius(pbar, 0, 0); lv_obj_set_style_radius(pbar, 0, LV_PART_INDICATOR);
			lv_obj_set_height(panel, h + 30);
			lv_obj_set_y(panel, (H - lv_obj_get_height(panel)) / 2 - 8);
		}
	} else set_text(panel_lab, text);
	if (pbar) lv_bar_set_value(pbar, pct < 0 ? 0 : pct > 100 ? 100 : pct, LV_ANIM_OFF);
	lv_timer_handler();
}
static void prog_close(void) { panel_close(); }

static void msg(const char *fmt, const char *a) {
	char b[400]; snprintf(b, sizeof b, fmt, a ? a : "");
	panel_close();
	return_state = state == S_MSG ? return_state : state;
	panel_open(b, 0, NULL);
	state = S_MSG;
	soft("", "", "OK");
}
static void ask(const char *text, void (*yes)(void)) {
	panel_close();
	return_state = state;
	panel_open(text, 0, NULL);
	on_confirm = yes; state = S_CONFIRM;
	soft("Yes", "", "No");
}
/* ---------------------------------------------------------------- clipboard history
 * Up to CH_MAX copied texts, newest first (entry 0 is what Paste inserts).  The history is
 * kept in memory only.  A copy that does not fit (20 entries, or the memory limit) can
 * still be pasted once; it just is not kept in the history. */
#define CH_MAX 20
#define CH_BYTES (256 * 1024)
static char *ch_t[CH_MAX]; static size_t ch_l[CH_MAX], ch_bytes; static int ch_n;
static char *ch_pend; static size_t ch_pend_n;
static int clip_use(const char *s, size_t n) {         /* make s the pasteable clipboard */
	char *p = malloc(n + 1);
	if (!p) return 0;
	memcpy(p, s, n); p[n] = 0;
	free(tclip); tclip = p; tclip_n = n;
	return 1;
}
static int ch_find(const char *s, size_t n) {
	int i;
	for (i = 0; i < ch_n; i++) if (ch_l[i] == n && !memcmp(ch_t[i], s, n)) return i;
	return -1;
}
static void ch_top(int i) {
	char *t = ch_t[i]; size_t l = ch_l[i];
	memmove(ch_t + 1, ch_t, i * sizeof ch_t[0]); memmove(ch_l + 1, ch_l, i * sizeof ch_l[0]);
	ch_t[0] = t; ch_l[0] = l;
}
static void ch_del(int i) {
	free(ch_t[i]); ch_bytes -= ch_l[i];
	memmove(ch_t + i, ch_t + i + 1, (ch_n - i - 1) * sizeof ch_t[0]);
	memmove(ch_l + i, ch_l + i + 1, (ch_n - i - 1) * sizeof ch_l[0]);
	ch_n--;
}
/* add as newest entry; 0 if the memory limit stops it */
static int ch_add(const char *s, size_t n) {
	uint32_t tot, fr, big; char *p;
	if (ch_bytes + n > CH_BYTES) return 0;
	plat_meminfo(&tot, &fr, &big);
	if (big < n + 128 * 1024) return 0;
	p = malloc(n + 1);
	if (!p) return 0;
	memcpy(p, s, n); p[n] = 0;
	memmove(ch_t + 1, ch_t, ch_n * sizeof ch_t[0]); memmove(ch_l + 1, ch_l, ch_n * sizeof ch_l[0]);
	ch_t[0] = p; ch_l[0] = n; ch_n++; ch_bytes += n;
	return 1;
}
static void ch_mem_warn(void) {
	msg("Clipboard history memory is full. The copy can be pasted, but is not kept in the history. Delete older entries in Clipboard history.", NULL);
}
static void ch_full_yes(void) {
	panel_close(); state = return_state;
	ch_del(ch_n - 1);
	if (ch_pend) { if (!ch_add(ch_pend, ch_pend_n)) ch_mem_warn(); free(ch_pend); ch_pend = NULL; }
	if (state != S_MSG) show_state();
}
/* keep a copy in the history (ui = 0: inside a text box, where no dialog can be shown) */
static void ch_record(const char *s, size_t n, int ui) {
	int i;
	if (!n) return;
	if ((i = ch_find(s, n)) >= 0) { if (i) ch_top(i); return; }
	if (ch_n >= CH_MAX) {
		if (!ui) return;
		free(ch_pend); ch_pend = malloc(n + 1);
		if (!ch_pend) return;
		memcpy(ch_pend, s, n); ch_pend[n] = 0; ch_pend_n = n;
		ask("Clipboard history is full (20). Replace the oldest entry with this copy? No: it can be pasted once, but is not kept.", ch_full_yes);
		return;
	}
	if (!ch_add(s, n) && ui) ch_mem_warn();
}

/* soft keys of a text-entry box: Copy/Cut while text is selected, Del turns into Back when the box is empty */
static void in_soft(void) {
	uint32_t a, b; char c[16];
	if (sel_range(&a, &b)) { snprintf(c, sizeof c, "SEL %u", (unsigned)(b - a)); soft("Copy", c, "Cut"); }
	else soft("OK", sel_sticky ? "SELECT" : mode_name[tap_mode], panel_ta && !lv_textarea_get_text(panel_ta)[0] ? "Back" : "Del");
}
static void in_seldel(void) {
	uint32_t a, b, n;
	if (!sel_range(&a, &b)) { sel_clear(); return; }
	lv_textarea_set_cursor_pos(panel_ta, b);
	for (n = b - a; n; n--) lv_textarea_delete_char(panel_ta);
	sel_clear();
}
static void in_copy(int cut) {
	const char *t = lv_textarea_get_text(panel_ta); uint32_t a, b; size_t bs, be;
	if (!sel_range(&a, &b)) { a = 0; b = chars_upto(t, strlen(t)); }     /* nothing selected: the whole text */
	bs = byte_of(t, a); be = byte_of(t, b);
	if (be == bs) return;
	if (!clip_use(t + bs, be - bs)) return;
	ch_record(tclip, tclip_n, 0);
	if (cut) { if (!sel_range(&a, &b)) { sel_anchor = 0; lv_textarea_set_cursor_pos(panel_ta, (int)b); } in_seldel(); }
	else { sel_clear(); lv_textarea_set_cursor_pos(panel_ta, (int)b); }
}
static void in_paste(void) {
	char tmp[256]; size_t i, n = 0;
	if (!tclip_n) return;
	for (i = 0; i < tclip_n && n < sizeof tmp - 1; i++) if (tclip[i] != '\n' && tclip[i] != '\r') tmp[n++] = tclip[i];
	tmp[n] = 0;
	in_seldel(); tap_key = -1;
	lv_textarea_add_text(panel_ta, tmp);
}
static void prompt(const char *text, const char *init, void (*done)(const char *)) {
	panel_close();
	return_state = state;
	panel_open(text, 1, init);
	sel_anchor = -1; sel_sticky = 0;
	on_input = done; state = S_INPUT;
	in_soft();
}
static void panel_done(void) { panel_close(); state = return_state; show_state(); }

/* ---------------------------------------------------------------- file operations */
static char op_path[512];
static fs_ent *cur(void) { return nent ? &ents[flist.sel] : NULL; }

#ifndef CP_DELAY
#define CP_DELAY 400
#endif
static uint32_t cp_t0, cp_last, cp_files; static char cp_name[128]; static int cp_cancel, cp_shown;
static int cp_hook(uint32_t done, uint32_t total) {
	int code, down; uint32_t now = plat_ms();
	while (plat_key(&code, &down)) if (down && code == K_RSOFT) cp_cancel = 1;
	if (!cp_cancel && now - cp_t0 >= CP_DELAY && now - cp_last > 120) {
		char b[200]; if (!panel) soft("", "", "Cancel"); int pct = (int)(done / (total / 100 + 1)); if (pct > 100) pct = 100;
		cp_last = now; cp_shown = 1;
		snprintf(b, sizeof b, "Copying (file %u)\n%s\n%d%%\nRight soft = cancel", (unsigned)cp_files, cp_name, pct);
		prog_show(b, pct);
#ifdef HOSTSHOT
		{ extern void shot(void); shot(); }
#endif
	}
	return cp_cancel;
}
static int copy_tree(const char *src, const char *dstdir, const char *name, int depth) {
	char s[512], d[512], sn[128];
	fs_ent *v = NULL; int n = 0, i, r = 0;
	if (depth > 12) return -9;
	if (fs_short_name(dstdir, name, sn)) return -8;
	join(d, sizeof d, dstdir, sn);
	if (fs_isdir(src)) {
		if (!strncmp(d, src, strlen(src)) && (d[strlen(src)] == '/' || !d[strlen(src)])) return -7; /* into itself */
		if (fs_mkdir(d)) return -6;
		if (fs_list(src, &v, &n)) return -5;
		for (i = 0; i < n && !r; i++) {
			join(s, sizeof s, src, v[i].name);
			r = copy_tree(s, d, v[i].name, depth + 1);
		}
		free(v);
		return r;
	}
	cp_files++; snprintf(cp_name, sizeof cp_name, "%.40s", sn);
	return fs_copyfile(src, d);
}
static int remove_tree(const char *path, int depth) {
	fs_ent *v = NULL; int n = 0, i, r = 0; char s[512];
	if (depth > 12) return -9;
	if (fs_isdir(path)) {
		if (fs_list(path, &v, &n)) return -5;
		for (i = 0; i < n && !r; i++) {
			join(s, sizeof s, path, v[i].name);
			r = remove_tree(s, depth + 1);
		}
		free(v);
		if (r || n >= 3000) return fs_remove_force(path);   /* damaged folder: drop it as a whole */
	}
	return fs_remove(path);
}

static int has_ro(const char *path, int depth) {
	fs_ent *v = NULL; int n = 0, i, r = 0; char s[512];
	if (fs_readonly(path)) return 1;
	if (depth > 12 || !fs_isdir(path)) return 0;
	if (fs_list(path, &v, &n)) return 0;
	for (i = 0; i < n && !r; i++) { join(s, sizeof s, path, v[i].name); r = has_ro(s, depth + 1); }
	free(v);
	return r;
}
static void do_edit_ro(void) { panel_close(); state = S_LIST; show_state(); open_text(pending_edit, 0); }
static void do_delete(void) {
	int r = 0, i;
	if (multi) {
		panel_close(); prog_show("Deleting...", -1);
		for (i = 0; i < nent && !r; i++) if (marks[i]) { char p[512]; join(p, sizeof p, cwd, ents[i].name); r = remove_tree(p, 0); }
		prog_close();
	} else r = remove_tree(op_path, 0);
	panel_close(); state = S_LIST; show_state();
	reload(NULL);
	if (r) msg("Delete failed", NULL);
}
static void do_mkdir_cb(const char *name) {
	char path[512], sn[128];
	panel_close(); state = S_LIST;
	if (!name[0] || fs_short_name(cwd, name, sn)) { show_state(); msg("Bad name", NULL); return; }
	join(path, sizeof path, cwd, sn);
	if (fs_mkdir(path)) { show_state(); msg("Cannot create folder", NULL); return; }
	reload(sn); show_state();
}
static void do_newfile_cb(const char *name) {
	char path[512], sn[128]; FILE *f;
	panel_close(); state = S_LIST;
	if (!name[0] || fs_short_name(cwd, name, sn)) { show_state(); msg("Bad name", NULL); return; }
	join(path, sizeof path, cwd, sn);
	f = fopen(path, "wb");
	if (!f) { show_state(); msg("Cannot create file", NULL); return; }
	fclose(f); fs_sync();
	reload(sn); show_state();
	open_text(sn, 0);
}
static void do_rename_cb(const char *name) {
	char src[512], dst[512], sn[128]; fs_ent *e = cur(); int r;
	panel_close(); state = S_LIST;
	if (e && !strcmp(name, e->name)) { show_state(); return; }
	join(dst, sizeof dst, cwd, name);
	if (e && fs_exists(dst)) { show_state(); msg("Name already exists", NULL); return; }
	if (!e || !name[0] || fs_short_name(cwd, name, sn)) { show_state(); msg("Bad name", NULL); return; }
	join(src, sizeof src, cwd, e->name); join(dst, sizeof dst, cwd, sn);
	r = fs_move(src, cwd, sn);
	reload(sn); show_state();
	if (r) msg("Rename failed", NULL);
}
static void do_paste(void) {
	const char *p; int i, ok = 0, fail = 0, cancelled = 0; char keep[128] = "";
	if (!clip_n) return;
	if (!clip_cut) { cp_t0 = plat_ms(); cp_last = 0; cp_files = 0; cp_cancel = 0; cp_shown = 0; fs_progress = cp_hook; }
	for (i = 0, p = clipv; i < clip_n; i++, p += strlen(p) + 1) {
		char src[512], k2[128]; const char *base; int r;
		snprintf(src, sizeof src, "%s", p);
		base = strrchr(src, '/') + 1;
		if (fs_short_name(cwd, base, k2)) { fail++; continue; }
		if (clip_cut) {
			int same = !strncmp(cwd, src, strlen(src)) && (!cwd[strlen(src)] || cwd[strlen(src)] == '/');
			r = same ? -7 : fs_move(src, cwd, k2);
		} else r = copy_tree(src, cwd, base, 0);
		if (r == -4) { cancelled = 1; break; }
		if (r) fail++; else { ok++; snprintf(keep, sizeof keep, "%s", k2); }
	}
	fs_progress = NULL;
	if (cp_shown) { prog_close(); cp_shown = 0; }
	if (clip_cut) { free(clipv); clipv = NULL; clip_n = 0; }
	reload(keep[0] ? keep : NULL); show_state();
	if (cancelled) msg("Copy cancelled", NULL);
	else if (fail) { char b[64]; snprintf(b, sizeof b, "Pasted %d, failed %d", ok, fail); msg("%s", b); }
}

/* ---------------------------------------------------------------- help, memory info, checksum */
static const char help_list[] =
"FILE LIST\n"
"Up/Down: move. Hold = keep moving.\n"
"Left/Right or Vol: page.\n"
"1 / 7: first / last item.\n"
"Numpad 2/4/6/8 = arrows, 5 = OK (everywhere except while typing text; there use # to switch to D-pad mode). In a zoomed picture 1/3/7/9 pan diagonally.\n"
"OK: open folder or view a text file.\n"
"Left soft: menu. Right soft: back (exit at top).\n\n"
"SELECT MANY\n"
"Hold OK (about half a second) on a file or folder, or menu > Select multiple. Then OK marks / unmarks (* in front), arrows move. Menu: Copy, Cut, Delete, Select all, Deselect all. After Copy or Cut leave select mode (Right soft = cancel), go to the target folder and use menu > Paste here. All selected items are pasted together.\n\n"
"MENU\n"
"Copy/Cut, then Paste here. Moving is instant, copying copies the data.\n"
"Rename, Delete (folders too, asks first for read-only items), New file/folder.\n"
"Checksum: MD5, SHA-1, SHA-256 or CRC32 of the selected file. It is compared with the hash in the text clipboard, so first copy the hash out of a text file (the viewer, Copy), then run Checksum on the file. 'Auto' picks the algorithm from the length of that hash.\n"
"MEDIA (OK on a picture/video, or menu > Play / show)\nJPG BMP GIF (animated too), AVI/MP4/3GP video without sound.\nLeft/Right: previous/next picture, or -10/+10 s in video (7 / 9 = -/+1 min; 1 / 3 = rewind / fast forward, each tap doubles the speed up to 16x, OK = normal speed; Vol keys, * and # are reserved for volume). Pictures: # zoom in, * zoom out, arrows pan, OK = fit. Up: rotate. Down: bars on/off. OK: pause video. Left soft: menu (properties, system stats). Right soft: close.\nAUDIO (MP3, M4A, AAC, WAV, FLAC, OGG): shows tags, cover, length, bitrate. Sound output does not exist in fpdoom yet, so OK only shows a notice. Left/Right: previous/next track.\n\n"
"SETTINGS (menu > Settings, saved in fpbin/fpfm.cfg)\nDisplay timeout: how long without a key before the screen turns off; the key that wakes it does nothing else.\nText marquee: Off / Slow / Medium / Fast. Long names scroll when highlighted, also the path in the header and the track info in the audio player.\nFont size: Small / Default / Medium / Large for the whole file manager screens (the picture, video and audio players keep their own text).\nWord wrap: default for the viewer and editor.\n"
"System stats: CPU load and clock, RAM use, uptime.\n";
static const char help_text[] =
"VIEWER / EDITOR\n\n"
"CALL KEY = SHIFT\n"
"Hold it + arrows: select text.\n"
"Tap it alone: select mode on/off, then just move the cursor.\n"
"Hold it + a letter key: flip the case of that letter.\n"
"Hold it + Left soft: copy. + Right soft: cut. + OK: paste.\n"
"Nothing selected: copy/cut use the current line.\n\n"
"VOLUME KEYS\n"
"Vol up / Vol down, or * / # in the viewer: page up / page down.\n\n"
"ARROWS\n"
"Hold to repeat, it speeds up. While selecting, the cursor moves one character at a time.\n"
"Viewer (no selection): Left/Right = page, or sideways when word wrap is off.\n\n"
"EDITOR KEYS\n"
"2-9: multi-tap letters. 1: punctuation. 0: space, then 0. *: symbols. #: mode abc / Abc / ABC / 123 / D-pad. In D-pad mode 2/4/6/8 move the cursor, 1/3/7/9 move diagonally, 5 = OK; 0 does nothing (use 123 mode for numbers).\n"
"OK: new line. Right soft: delete (the whole selection if there is one).\n"
"Left soft: menu (find, replace, copy, cut, paste, select all, save, wrap, line ends).\n\n"
"NAME BOXES (rename, new file/folder)\n"
"Same selection keys: call key + arrows selects, or tap the call key then move. With a selection: Left soft = Copy, Right soft = Cut. Call key + OK = paste (the text clipboard is shared with the editor). Copy with nothing selected copies the whole name. Right soft = Del; when the box is empty it turns into Back and leaves without changes.\n\n"
"VIEWER\n"
"1 / 7: top / bottom. 3: find. OK: copy selection, or close. Menu: Find, Edit this file.\n\n"
"FIND AND REPLACE\n"
"FIND (viewer key 3, or Menu > Find): a small box appears with the search bar, < (previous match), > (next match) and the options Case and Word. The box opens in typing mode with the last search selected; type, then press OK to search. The position (2 of 5) is shown in the middle of the soft bar. Move around the box with the D-pad; OK on the bar types, OK or Back leaves the bar. OK on < or > jumps between matches, OK on an option toggles it. The Menu key works in the box except while typing. Back closes the box and keeps the match highlighted. On small screens the box scrolls to follow the selection.\n"
"FIND AND REPLACE (editor): the same box with a second bar and a Replace button. Replace changes only the highlighted match and moves on to the next, so you can go one by one, skip with >, or stop any time with Back. Tick All to change every match at once (one undo step).\n\n"
"UNDO AND REDO (editor)\nDial + Star = undo, Dial + Hash = redo, or Menu > Undo / Redo. Typing, deleting, paste, cut and replace are all undone step by step (typing a word counts as one step; a pause or moving the cursor starts a new step). The last 192 KB of changes are kept; the history is cleared when the file is closed.\n\n"
"SYMBOLS (editor and text boxes): hold key 1 or * to get a grid of its symbols. D-pad moves, OK inserts, Back cancels.\n\nWhile Dial is held the soft keys show the shortcuts: Copy, Paste, Cut.\n\n"
"CLIPBOARD HISTORY\n"
"Menu > Clipboard history (file manager, viewer and editor) lists the last 20 copied texts, newest first. OK moves the selected one to the top, which makes it the text that Paste inserts. Left soft deletes it at once, right soft goes back. Hold OK on an entry to preview it. Copying the same text again just moves it up. When 20 are stored you are asked whether to replace the oldest one; if not, the copy can still be pasted once. If the history memory is full you get a warning.\n\n"
"Files over 128K open with word wrap off, because wrapping huge text is slow. If memory runs out the file is closed and unsaved changes go to NAME.recovered.\n";

static lv_obj_t *hta; static int help_prev;
static void help_open(const char *txt) {
	help_prev = state;
	hta = lv_textarea_create(scr);
	lv_obj_set_pos(hta, 0, ROW_H); lv_obj_set_size(hta, W, H - ROW_H - BAR_H);
	ta_style(hta, 1); lv_obj_set_style_bg_opa(hta, LV_OPA_TRANSP, LV_PART_CURSOR | LV_STATE_FOCUSED); lv_obj_set_style_text_color(hta, lv_color_hex(C_TXT), LV_PART_CURSOR | LV_STATE_FOCUSED);
	lv_textarea_set_text(hta, txt);
	lv_textarea_set_cursor_pos(hta, 0);
	lv_obj_scroll_to_y(hta, 0, LV_ANIM_OFF);
	lv_obj_set_scroll_dir(hta, LV_DIR_VER);
	state = S_HELP;
	lv_obj_set_width(title, W - 4); set_text(title, "Help"); if (titler) set_text(titler, "");
	soft("", "Up/Down", "Back");
}
static void help_close(void) {
	lv_obj_delete(hta); hta = NULL;
	state = help_prev;
	show_state();
}
static void help_key(int k) {
	if (k == K_UP) lv_obj_scroll_by(hta, 0, TROW, LV_ANIM_OFF);
	else if (k == K_DOWN) lv_obj_scroll_by(hta, 0, -TROW, LV_ANIM_OFF);
	else if (k == K_LEFT || k == K_VOLUP) lv_obj_scroll_by(hta, 0, TROW * 10, LV_ANIM_OFF);
	else if (k == K_RIGHT || k == K_VOLDOWN) lv_obj_scroll_by(hta, 0, -TROW * 10, LV_ANIM_OFF);
	else if (k == K_RSOFT || k == K_OK || k == K_LSOFT) help_close();
}
static void meminfo_msg(void) {
	char b[400];
	plat_cpu_freeze(1);
	sysinfo_text(b, sizeof b);
	msg("%s", b);
	plat_cpu_freeze(0);
}

/* checksum */
static char ck_path[512], ck_file[128], ck_hex[80]; static int ck_algo;
static lbox_t ckm; static int ck_id[CK_N + 1], ck_clip_len;
static const char *ck_item(void *c, int i, uint32_t *col) { (void)c; (void)col; return ck_id[i] < 0 ? "Auto (match clipboard)" : ck_name[ck_id[i]]; }
/* first hex token of the text clipboard with a plausible hash length; returns its length (0 if none), lower-cased into out */
static int clip_hash(char *out) {
	size_t i = 0, n = tclip_n;
	while (tclip && i < n) {
		size_t st = i;
		while (i < n && ((tclip[i] >= '0' && tclip[i] <= '9') || ((tclip[i] | 32) >= 'a' && (tclip[i] | 32) <= 'f'))) i++;
		{
			size_t L = i - st;
			int plausible = L == 8 || L == 32 || L == 40 || L == 64;
			if (plausible && (st == 0 || !((tclip[st - 1] | 32) >= 'g' && (tclip[st - 1] | 32) <= 'z')) && (i >= n || !((tclip[i] | 32) >= 'g' && (tclip[i] | 32) <= 'z'))) {
				size_t j; for (j = 0; j < L; j++) out[j] = tclip[st + j] | 32;
				out[L] = 0; return (int)L;
			}
		}
		if (i == st) i++;
	}
	return 0;
}
static void ck_menu_open(const char *path, const char *name) {
	char tmp[80]; int n = 0, k;
	snprintf(ck_path, sizeof ck_path, "%s", path); snprintf(ck_file, sizeof ck_file, "%s", name);
	ck_clip_len = clip_hash(tmp);
	if (ck_clip_len) ck_id[n++] = -1;
	for (k = 0; k < CK_N; k++) ck_id[n++] = k;
	lbox_init(&ckm, scr, POPX, (H - n * ROW_H) / 2 - 10, POPW, n);
	lv_obj_set_style_bg_color(ckm.box, lv_color_hex(C_PANEL), 0);
	lv_obj_set_style_border_width(ckm.box, 1, 0);
	lv_obj_set_style_border_color(ckm.box, lv_color_hex(C_SEL), 0);
	ckm.n = n; ckm.text = ck_item; ckm.sel = 0; ckm.top = 0;
	lbox_draw(&ckm);
	state = S_CKMENU; soft("Select", "", "Cancel");
}
static void ck_run(int algo) {
	FILE *f = fopen(ck_path, "rb"); ck_t c; long total = 0, done = 0, lastui = 0; unsigned char *buf; size_t n;
	char b[96], clip[80]; int cl, cancelled = 0, code, down;
	if (!f) { state = S_LIST; show_state(); msg("Cannot open file", NULL); return; }
	fseek(f, 0, SEEK_END); total = ftell(f); fseek(f, 0, SEEK_SET);
	buf = malloc(32768);
	if (!buf) { fclose(f); state = S_LIST; show_state(); msg("Out of memory", NULL); return; }
	panel_close();
	return_state = S_LIST;
	snprintf(b, sizeof b, "%s of\n%s\n\nWorking... 0%%\nRight soft = cancel", ck_name[algo], ck_file);
	panel_open(b, 0, NULL);
	state = S_MSG; soft("", "", "Cancel");
	lv_timer_handler();
	ck_init(&c, algo);
	while ((n = fread(buf, 1, 32768, f)) > 0) {
		ck_update(&c, buf, n); done += (long)n;
		if (done - lastui >= 131072) {
			lastui = done;
			snprintf(b, sizeof b, "%s of\n%s\n\nWorking... %d%%\nRight soft = cancel", ck_name[algo], ck_file, total ? (int)((long long)done * 100 / total) : 0);
			set_text(panel_lab, b);
			lv_timer_handler();
			while (plat_key(&code, &down)) if (down && code == K_RSOFT) cancelled = 1;
			if (cancelled) break;
		}
	}
	fclose(f); free(buf);
	panel_close();
	if (cancelled) { state = S_LIST; show_state(); msg("Cancelled", NULL); return; }
	ck_final(&c, ck_hex); ck_algo = algo;
	cl = clip_hash(clip);
	{
		char r[400], l1[40], l2[40], l3[40]; const char *verdict; uint32_t bc;
		int w = ck_hexlen[algo];
		snprintf(l1, sizeof l1, "%.24s", ck_hex);
		snprintf(l2, sizeof l2, "%.24s", w > 24 ? ck_hex + 24 : "");
		snprintf(l3, sizeof l3, "%.24s", w > 48 ? ck_hex + 48 : "");
		if (!cl) { verdict = "No hash in clipboard"; bc = 0xc9a227; }
		else if (cl != w) { verdict = "Clipboard hash has a different length"; bc = 0xc9a227; }
		else if (!strcmp(clip, ck_hex)) { verdict = "MATCH: identical to clipboard"; bc = 0x2ecc71; }
		else { verdict = "MISMATCH: differs from clipboard"; bc = 0xff4d4d; }
		snprintf(r, sizeof r, "%s of\n%s\n\n%s\n%s\n%s\n\n%s", ck_name[algo], ck_file, l1, l2, l3, verdict);
		panel_open(r, 0, NULL);
		lv_obj_set_style_border_color(panel, lv_color_hex(bc), 0);
		lv_obj_set_style_border_width(panel, 2, 0);
	}
	state = S_CKRES; soft("Copy", "", "Close");
}
static void ck_key(int k) {
	if (state == S_CKMENU) {
		if (lbox_key(&ckm, k)) return;
		if (k == K_OK || k == K_LSOFT) {
			int id = ck_id[ckm.sel], algo = id;
			if (id < 0) { /* auto: from clipboard hash length */
				algo = ck_clip_len == 32 ? CK_MD5 : ck_clip_len == 40 ? CK_SHA1 : ck_clip_len == 64 ? CK_SHA256 : CK_CRC32;
			}
			lbox_free(&ckm);
			ck_run(algo);
		} else if (k == K_RSOFT) { lbox_free(&ckm); state = S_LIST; show_state(); }
	} else if (state == S_CKRES) {
		if (panel_scroll(k)) return;
		if (k == K_LSOFT) {
			if (!clip_use(ck_hex, strlen(ck_hex))) { free(tclip); tclip = NULL; tclip_n = 0; }
			snprintf(status, sizeof status, "hash copied");
			panel_close(); state = S_LIST; show_state();
			ch_record(tclip, tclip_n, 1);
		} else if (k == K_RSOFT || k == K_OK) { panel_close(); state = S_LIST; show_state(); }
	}
}

/* settings: list of options; each opens a choice list */
static const int to_vals[] = { 0, 15, 30, 60, 120, 300 };
static const char *to_names[] = { "Never", "15 seconds", "30 seconds", "1 minute", "2 minutes", "5 minutes" };
static const char *mq_names[] = { "Off", "Slow", "Medium", "Fast" };
static const char *fs_names[] = { "Small", "Default", "Medium", "Large" };
enum { ST_TIMEOUT, ST_MARQ, ST_FONT, ST_WRAP };
static lbox_t tom, chm; static int to_ret, set_id[6], set_n, ch_kind, ch_n;
static const char *to_label(char *b, size_t n) {
	int t = plat_get_timeout();
	if (!t) snprintf(b, n, "Display timeout: never");
	else if (t < 60) snprintf(b, n, "Display timeout: %d s", t);
	else snprintf(b, n, "Display timeout: %d min", t / 60);
	return b;
}
static const char *set_item(void *c, int i, uint32_t *col) {
	static char b[40]; (void)c; (void)col;
	switch (set_id[i]) {
	case ST_TIMEOUT: return to_label(b, sizeof b);
	case ST_MARQ: snprintf(b, sizeof b, "Text marquee: %s", mq_names[plat_marquee]); return b;
	case ST_FONT: snprintf(b, sizeof b, "Font size: %s", fs_names[font_step]); return b;
	case ST_WRAP: snprintf(b, sizeof b, "Word wrap: %s", wrap_user ? "on" : "off"); return b;
	}
	return "";
}
static int ch_cur(void) {
	int i;
	if (ch_kind == ST_TIMEOUT) { for (i = 0; i < 6; i++) if (to_vals[i] == plat_get_timeout()) return i; return 2; }
	return ch_kind == ST_MARQ ? plat_marquee : font_step;
}
static const char *ch_item(void *c, int i, uint32_t *col) {
	static char b[32]; const char *nm; (void)c; (void)col;
	nm = ch_kind == ST_TIMEOUT ? to_names[i] : ch_kind == ST_MARQ ? mq_names[i] : fs_names[i];
	snprintf(b, sizeof b, "%s %s", ch_cur() == i ? ">" : " ", nm);
	return b;
}
static int fit_rows(int n) { int m = (H - BAR_H - 2 * ROW_H) / ROW_H; return n > m ? m : n; }
static void popup_style(lbox_t *l) {
	lv_obj_set_style_bg_color(l->box, lv_color_hex(C_PANEL), 0);
	lv_obj_set_style_border_width(l->box, 1, 0);
	lv_obj_set_style_border_color(l->box, lv_color_hex(C_SEL), 0);
}
static void set_open(void) {
	int n = 0;
	to_ret = state;
	set_id[n++] = ST_TIMEOUT;
	if (state != S_EDIT && state != S_VIEW) set_id[n++] = ST_MARQ;      /* marquee only acts in the file list */
	set_id[n++] = ST_FONT;
	set_id[n++] = ST_WRAP;
	set_n = n;
	lbox_init(&tom, scr, POPX, (H - n * ROW_H) / 2 - 10, POPW, n);
	popup_style(&tom);
	tom.n = n; tom.text = set_item; tom.sel = 0; tom.top = 0;
	lbox_draw(&tom);
	state = S_TOMENU; soft("Change", "Settings", "Back");
}
static void to_dialog(void) { set_open(); }
static void font_apply(void);
static void ch_open(int kind) {
	ch_kind = kind; ch_n = kind == ST_TIMEOUT ? 6 : 4;
	lbox_init(&chm, scr, POPX + 12, (H - ch_n * ROW_H) / 2 + 4, POPW - 24, ch_n);
	popup_style(&chm);
	chm.n = ch_n; chm.text = ch_item; chm.sel = ch_cur(); chm.top = 0;
	lbox_draw(&chm);
	state = S_CHOICE; soft("Select", "", "Cancel");
}
static void ch_key(int k) {
	if (lbox_key(&chm, k)) return;
	if (k == K_OK || k == K_LSOFT) {
		int v = chm.sel, kind = ch_kind;
		lbox_free(&chm);
		if (kind == ST_TIMEOUT) plat_set_timeout(to_vals[v]);
		else if (kind == ST_MARQ) { plat_marquee = v; mq_off_l = 0; mq_toff = 0; mq_sel = -1; title_draw(); lbox_draw(&flist); }
		cfg_save();
		if (kind == ST_FONT && v != font_step) {
			lbox_free(&tom); state = to_ret;
			font_step = v; cfg_save();
			font_apply();
			set_open();
			return;
		}
		state = S_TOMENU; lbox_draw(&tom); soft("Change", "Settings", "Back");
	} else if (k == K_RSOFT) { lbox_free(&chm); state = S_TOMENU; soft("Change", "Settings", "Back"); }
}
static void to_key(int k) {
	if (lbox_key(&tom, k)) return;
	if (k == K_OK || k == K_LSOFT) {
		int id = set_id[tom.sel];
		if (id == ST_WRAP) {
			wrap_user = !wrap_user; cfg_save();
			if (ta) { wrap = wrap_user; apply_wrap(); }
			lbox_draw(&tom);
		} else ch_open(id);
	} else if (k == K_RSOFT) { lbox_free(&tom); state = to_ret; show_state(); }
}

/* ---------------------------------------------------------------- menu */
/* ---- Clipboard history screen: Delete / Use (move to top and make it the clipboard) / Back */
static lbox_t chl; static int chl_ret;
static const char *chl_text(void *ctx, int i, uint32_t *col) {
	static char b[160]; int cols = POPW / TCW - 1, o, nc; const char *t = ch_t[i]; (void)ctx; (void)col;
	o = snprintf(b, sizeof b, "%d ", i + 1);
	nc = o;                                              /* characters used so far */
	while (*t && *t != '\n' && *t != '\r' && o < (int)sizeof b - 8) {
		int len = 1;                                     /* one UTF-8 character */
		while ((t[len] & 0xC0) == 0x80) len++;
		if (nc >= cols - 1 && t[len] && t[len] != '\n' && t[len] != '\r') { b[o++] = '~'; break; }
		if (*t == '\t') b[o++] = ' '; else { memcpy(b + o, t, len); o += len; }
		t += len; nc++;
	}
	b[o] = 0;
	return b;
}
static void clip_build(int sel) {
	int n = ch_n, r = fit_rows(n);
	lbox_init(&chl, scr, POPX, (H - r * ROW_H) / 2 - 10, POPW, r);
	lv_obj_set_style_bg_color(chl.box, lv_color_hex(C_PANEL), 0);
	lv_obj_set_style_border_width(chl.box, 1, 0);
	lv_obj_set_style_border_color(chl.box, lv_color_hex(C_SEL), 0);
	chl.n = n; chl.text = chl_text; chl.sel = sel < n ? sel : n - 1; chl.top = 0;
	lbox_draw(&chl);
}
static void clip_open(void) {
	if (!ch_n) { msg("Clipboard history is empty", NULL); return; }
	chl_ret = state;
	clip_build(0);
	state = S_CLIP; show_state();
}
static void clip_key(int k) {
	if (lbox_key(&chl, k)) return;
	if (k == K_RSOFT) { lbox_free(&chl); state = chl_ret; show_state(); return; }
	if (k == K_LSOFT) {                                  /* delete, no question asked */
		int i = chl.sel;
		ch_del(i);
		lbox_free(&chl);
		if (i == 0) { if (ch_n) clip_use(ch_t[0], ch_l[0]); else { free(tclip); tclip = NULL; tclip_n = 0; } }
		if (!ch_n) { state = chl_ret; show_state(); return; }
		clip_build(i);
	} else if (k == K_OK) {                              /* move to the top = last copied */
		int i = chl.sel;
		if (i) ch_top(i);
		clip_use(ch_t[0], ch_l[0]);
		lbox_free(&chl);
		clip_build(0);
	}
}


/* ---- long press on a Clipboard history entry: mini viewer */
static void clip_preview(void) {
	static char b[4200]; const char *t = ch_t[chl.sel]; int n = ch_l[chl.sel], k = n < 4000 ? n : 4000;
	if (k < n) while (k > 0 && ((unsigned char)t[k] & 0xC0) == 0x80) k--;
	memcpy(b, t, k); b[k] = 0;
	if (k < n) snprintf(b + k, sizeof b - k, "\n[... %d more bytes]", n - k);
	panel_close();
	panel_open(b, 0, NULL);
	state = S_CLIPV; soft("", "Up/Down", "Back");
}
static void clipv_key(int k) {
	if (panel_scroll(k)) return;
	if (k == K_RSOFT || k == K_OK || k == K_LSOFT) { panel_close(); state = S_CLIP; show_state(); }
}

/* ---- long press on key 1 or *: grid of the symbols of that key */
static void sel_delete(void);
static lv_obj_t *sy_box, *sy_hl, *sy_lab[40]; static const char *sy_set; static int sy_n, sy_cols, sy_rows, sy_sel, sy_cw, sy_ch, sy_ret;
static void sy_place(void) {
	lv_obj_set_pos(sy_hl, 4 + (sy_sel % sy_cols) * sy_cw, 4 + (sy_sel / sy_cols) * sy_ch);
	lv_obj_scroll_to_view(sy_hl, LV_ANIM_OFF);
}
static void sym_open(int code) {
	int i, maxc, bw, bh;
	sy_set = code == K_STAR ? sym_tab : tap_tab[1]; sy_n = (int)strlen(sy_set); if (sy_n > 40) sy_n = 40;
	sy_cw = 2 * TCW + 6; sy_ch = TROW + 6;
	maxc = (W - 24) / sy_cw; if (maxc > 8) maxc = 8;
	sy_rows = (sy_n + maxc - 1) / maxc; sy_cols = (sy_n + sy_rows - 1) / sy_rows;
	bw = sy_cols * sy_cw + 8; bh = sy_rows * sy_ch + 8;
	sy_box = mk_box(scr, (W - bw) / 2, ROW_H + (H - ROW_H - BAR_H - bh) / 2, bw, bh, C_PANEL);
	if (bh > H - ROW_H - BAR_H - 4) { bh = H - ROW_H - BAR_H - 4; lv_obj_set_height(sy_box, bh); }
	if (bw > W - 4) { bw = W - 4; lv_obj_set_width(sy_box, bw); lv_obj_set_x(sy_box, 2); }
	lv_obj_add_flag(sy_box, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scrollbar_mode(sy_box, LV_SCROLLBAR_MODE_OFF);
	lv_obj_set_style_border_width(sy_box, 1, 0);
	lv_obj_set_style_border_color(sy_box, lv_color_hex(C_SEL), 0);
	sy_hl = mk_box(sy_box, 0, 0, sy_cw, sy_ch, C_SEL);
	for (i = 0; i < sy_n; i++) {
		char c[2] = { sy_set[i], 0 };
		sy_lab[i] = mk_label(sy_box, 4 + (i % sy_cols) * sy_cw, 4 + (i / sy_cols) * sy_ch + 3, sy_cw, C_TXT);
		lv_obj_set_style_text_align(sy_lab[i], LV_TEXT_ALIGN_CENTER, 0);
		set_text(sy_lab[i], c);
	}
	sy_sel = 0; sy_place();
	sy_ret = state; state = S_SYMS; soft("Insert", "", "Cancel");
}
static void sym_close(void) { lv_obj_delete(sy_box); sy_box = sy_hl = NULL; state = sy_ret; }
static void sym_key(int k) {
	if (k == K_LEFT && sy_sel > 0) sy_sel--;
	else if (k == K_RIGHT && sy_sel < sy_n - 1) sy_sel++;
	else if (k == K_UP && sy_sel >= sy_cols) sy_sel -= sy_cols;
	else if (k == K_DOWN && sy_sel + sy_cols < sy_n) sy_sel += sy_cols;
	else if (k == K_DOWN && sy_sel / sy_cols < sy_rows - 1) sy_sel = sy_n - 1;
	else if (k == K_RSOFT) { sym_close(); show_state(); if (state == S_INPUT) in_soft(); return; }
	else if (k == K_OK || k == K_LSOFT) {
		int c = (unsigned char)sy_set[sy_sel], ch;
		(void)ch;
		sym_close();
		tap_key = -1;
		if (state == S_EDIT) {
			uint32_t a, b;
			if (!mem_ok(8192)) { show_state(); return; }
			if (sel_range(&a, &b)) sel_delete(); else if (sel_anchor >= 0) sel_clear();
			ta_add(ta, c); ed_dirty = 1; show_state();
		} else if (state == S_INPUT) {
			uint32_t a, b;
			if (sel_range(&a, &b)) in_seldel(); else if (sel_anchor >= 0 && !sel_sticky) sel_clear();
			ta_add(panel_ta, c); in_soft();
		}
		return;
	}
	sy_place();
}

enum { M_OPEN, M_VIEW, M_EDIT, M_NEWFILE, M_NEWDIR, M_COPY, M_CUT, M_PASTE, M_RENAME, M_DELETE, M_INFO, M_EXIT, M_CKSUM, M_MEM, M_HELP, M_PLAY, M_TIMEOUT, M_MULTI, M_SELALL, M_SELNONE, M_ENDSEL, M_CLIPH };
static const char *menu_name[] = { "Open", "View as text", "Edit as text", "New text file", "New folder",
	"Copy", "Cut", "Paste here", "Rename", "Delete", "Properties", "Exit", "Checksum...", "System stats", "Help", "Play / show", "", "Select multiple", "Select all", "Deselect all", "Exit select mode", "Clipboard history" };
static int menu_id[20], menu_n;
static const char *menu_text(void *ctx, int i, uint32_t *col) { static char b[32]; (void)ctx; (void)col; if (menu_id[i] == M_TIMEOUT) return "Settings"; return menu_name[menu_id[i]]; }
static void menu_open(void) {
	fs_ent *e = cur(); int n = 0;
	if (multi) {
		menu_id[n++] = M_COPY; menu_id[n++] = M_CUT; menu_id[n++] = M_DELETE;
		menu_id[n++] = M_SELALL; menu_id[n++] = M_SELNONE; menu_id[n++] = M_ENDSEL; menu_id[n++] = M_HELP;
		goto built;
	}
	if (e && !e->dir && media_kind(e->name)) menu_id[n++] = M_PLAY;
	if (e) menu_id[n++] = e->dir ? M_OPEN : M_VIEW;
	if (e && !e->dir) menu_id[n++] = M_EDIT;
	menu_id[n++] = M_NEWFILE; menu_id[n++] = M_NEWDIR;
	if (e) { menu_id[n++] = M_COPY; menu_id[n++] = M_CUT; }
	if (clip_n) menu_id[n++] = M_PASTE;
	menu_id[n++] = M_CLIPH;
	if (e) menu_id[n++] = M_MULTI;
	if (e) { menu_id[n++] = M_RENAME; menu_id[n++] = M_DELETE; menu_id[n++] = M_INFO; }
	if (e && !e->dir) menu_id[n++] = M_CKSUM;
	menu_id[n++] = M_TIMEOUT; menu_id[n++] = M_MEM; menu_id[n++] = M_HELP;
	menu_id[n++] = M_EXIT;
built:
	menu_n = n;
	lbox_init(&menu, scr, POPX, (H - fit_rows(n) * ROW_H) / 2 - 10, POPW, fit_rows(n));
	lv_obj_set_style_bg_color(menu.box, lv_color_hex(C_PANEL), 0);
	lv_obj_set_style_border_width(menu.box, 1, 0);
	lv_obj_set_style_border_color(menu.box, lv_color_hex(C_SEL), 0);
	menu.n = n; menu.text = menu_text; menu.sel = 0; menu.top = 0;
	lbox_draw(&menu);
	state = S_MENU; show_state();
}
/* put the marked entries (multi-select) or the current one on the file clipboard */
static void clip_set(int cut) {
	size_t need = 1; int i, c = 0; char *w, p[512];
	for (i = 0; i < nent; i++) if (multi ? marks[i] : i == flist.sel) { need += strlen(cwd) + strlen(ents[i].name) + 2; c++; }
	if (!c) return;
	w = malloc(need);
	if (!w) { snprintf(status, sizeof status, "no memory"); return; }
	free(clipv); clipv = w; clip_n = c; clip_cut = cut;
	for (i = 0; i < nent; i++) if (multi ? marks[i] : i == flist.sel) { join(p, sizeof p, cwd, ents[i].name); strcpy(w, p); w += strlen(p) + 1; }
	if (c == 1) snprintf(status, sizeof status, "%s: %s", cut ? "cut" : "copied", ents[flist.sel].name);
	else snprintf(status, sizeof status, "%d %s", c, cut ? "cut" : "copied");
	if (c == 1 && multi) { for (i = 0; i < nent && !marks[i]; i++); snprintf(status, sizeof status, "%s: %s", cut ? "cut" : "copied", ents[i].name); }
	multi = 0; lbox_draw(&flist);
}
static void menu_pick(int id) {
	fs_ent *e = cur(); char p[512];
	lbox_free(&menu); state = S_LIST;
	if (e) join(p, sizeof p, cwd, e->name);
	if (!multi && (id == M_COPY || id == M_CUT) && !e) { show_state(); return; }
	switch (id) {
	case M_OPEN: if (e && e->dir) go_dir(p, NULL); break;
	case M_VIEW: if (e) open_text(e->name, 1); break;
	case M_PLAY: if (e) { show_state(); open_media(e); } break;
	case M_EDIT: if (e) {
		if (fs_readonly(p)) { snprintf(pending_edit, sizeof pending_edit, "%s", e->name); show_state(); ask("File is READ-ONLY. Edit anyway?", do_edit_ro); return; }
		open_text(e->name, 0);
	} break;
	case M_NEWFILE: show_state(); prompt("New text file name:", "new.txt", do_newfile_cb); return;
	case M_NEWDIR: show_state(); prompt("New folder name:", "", do_mkdir_cb); return;
	case M_COPY: clip_set(0); break;
	case M_CUT: clip_set(1); break;
	case M_MULTI: if (e) { multi = 1; marks[flist.sel] = 1; lbox_draw(&flist); } break;
	case M_SELALL: { int i; for (i = 0; i < nent; i++) marks[i] = 1; lbox_draw(&flist); } break;
	case M_SELNONE: { int i; for (i = 0; i < nent; i++) marks[i] = 0; lbox_draw(&flist); } break;
	case M_ENDSEL: multi = 0; lbox_draw(&flist); break;
	case M_PASTE: do_paste(); break;
	case M_CLIPH: show_state(); clip_open(); return;
	case M_RENAME: if (e) { show_state(); prompt("Rename to:", e->name, do_rename_cb); return; } break;
	case M_DELETE: if (multi) {
		int i, ro = 0, c = marked_count(); char q[96];
		if (!c) { show_state(); msg("Nothing selected", NULL); return; }
		for (i = 0; i < nent && !ro; i++) if (marks[i]) { char pp[512]; join(pp, sizeof pp, cwd, ents[i].name); ro = has_ro(pp, 0); }
		snprintf(q, sizeof q, "Delete %d selected items%s?", c, ro ? " (some READ-ONLY)" : "");
		show_state(); ask(q, do_delete); return;
	} else if (e) { snprintf(op_path, sizeof op_path, "%s", p); show_state(); ask(has_ro(p, 0) ? (e->dir ? "Folder has READ-ONLY items. Delete everything anyway?" : "File is READ-ONLY. Delete anyway?") : (e->dir ? "Delete folder and all its contents?" : "Delete this file?"), do_delete); return; } break;
	case M_INFO:
		if (e) { char b[200], sz[24]; fmt_size(sz, sizeof sz, e->size);
			snprintf(b, sizeof b, "%s\n%s\nSize: %s (%u bytes)", e->name, e->dir ? "Folder" : "File", sz, (unsigned)e->size);
			show_state(); msg("%s", b); return; }
		break;
	case M_EXIT: plat_quit(); break;
	case M_TIMEOUT: to_dialog(); return;
	case M_MEM: show_state(); meminfo_msg(); return;
	case M_HELP: help_open(help_list); return;
	case M_CKSUM: if (e) { ck_menu_open(p, e->name); return; } break;
	}
	show_state();
}

/* ---------------------------------------------------------------- screen state -> bars */
static void show_state(void) {
	switch (state) {
	case S_LIST: {
		char b[96] = "";
		fs_ent *e = cur();
		set_title(cwd);
		if (status[0]) { snprintf(b, sizeof b, "%s", status); status[0] = 0; }
		else if (multi) b[0] = 0;
		else if (e && !e->dir) { char sz[16]; fmt_size(sz, sizeof sz, e->size); snprintf(b, sizeof b, "%d/%d %s", flist.sel + 1, nent, sz); }
		else if (multi) snprintf(b, sizeof b, "%d selected", marked_count());
		else if (nent) snprintf(b, sizeof b, "%d/%d", flist.sel + 1, nent);
		else snprintf(b, sizeof b, "(empty)");
		if (multi) { snprintf(b, sizeof b, "%d selected", marked_count()); soft("Menu", b, "Cancel"); }
		else soft("Menu", b, cwd[1] ? "Back" : "Exit");
		break; }
	case S_MENU: soft("Select", "", "Cancel"); break;
	case S_CLIP: soft("Delete", "Use", "Back"); break;
	case S_FIND: fd_end_typing(); fd_sync_strings(); fd_soft(); break;
	case S_VIEW: soft("Menu", "", "Back"); ed_info(); break;
	case S_EDIT: soft("Menu", "", "Del"); ed_info(); break;
	default: break;
	}
}

/* ---------------------------------------------------------------- key handling */
enum { E_SAVE, E_SAVEEXIT, E_EXIT, E_TOP, E_BOTTOM, E_WRAP, E_EOL, E_COPY, E_CUT, E_PASTE, E_SELALL, E_EDIT, E_HELP, E_MEM, E_TIMEOUT, E_FIND, E_REPLACE, E_CLIPH, E_UNDO, E_REDO };
static lbox_t emenu; static int emenu_open, em_id[24];
static const char *em_text(void *c, int i, uint32_t *col) {
	static char b[32]; (void)c; (void)col;
	switch (em_id[i]) {
	case E_SAVE: return "Save";
	case E_SAVEEXIT: return "Save and exit";
	case E_EXIT: return ed_ro ? "Close" : "Exit without saving";
	case E_TOP: return "Go to top";
	case E_BOTTOM: return "Go to bottom";
	case E_WRAP: snprintf(b, sizeof b, "Word wrap: %s", wrap ? "on" : "off"); return b;
	case E_EOL: snprintf(b, sizeof b, "Line ends: %s", eol_name[ed_eol]); return b;
	case E_COPY: return "Copy";
	case E_CUT: return "Cut";
	case E_PASTE: return "Paste";
	case E_SELALL: return "Select all";
	case E_UNDO: return "Undo";
	case E_REDO: return "Redo";
	case E_CLIPH: return "Clipboard history";
	case E_FIND: return "Find";
	case E_REPLACE: return "Find and replace";
	case E_EDIT: return "Edit this file";
	case E_HELP: return "Help";
	case E_MEM: return "System stats";
	case E_TIMEOUT: return "Settings";
	}
	return "";
}
static void apply_wrap(void) {
	lv_obj_t *l = lv_textarea_get_label(ta);
	if (wrap) {
		lv_obj_set_width(l, lv_pct(100));
		lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
		lv_obj_set_scroll_dir(ta, LV_DIR_VER);
		lv_obj_scroll_to_x(ta, 0, LV_ANIM_OFF);
	} else {
		lv_obj_set_width(l, LV_SIZE_CONTENT);
		lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
		lv_obj_set_scroll_dir(ta, LV_DIR_ALL);
	}
}
static void em_open(void) {
	int n = 0;
	if (!ed_ro) em_id[n++] = E_EXIT;
	em_id[n++] = E_COPY;
	if (!ed_ro) { em_id[n++] = E_CUT; if (tclip_n) em_id[n++] = E_PASTE; }
	em_id[n++] = E_CLIPH;
	if (!ed_ro) { em_id[n++] = E_UNDO; em_id[n++] = E_REDO; }
	em_id[n++] = E_SELALL;
	em_id[n++] = E_FIND; if (!ed_ro) em_id[n++] = E_REPLACE;
	if (ed_ro) em_id[n++] = E_EDIT; else { em_id[n++] = E_SAVE; em_id[n++] = E_SAVEEXIT; }
	em_id[n++] = E_TOP; em_id[n++] = E_BOTTOM; em_id[n++] = E_WRAP; if (!ed_ro) em_id[n++] = E_EOL; em_id[n++] = E_TIMEOUT; em_id[n++] = E_MEM; em_id[n++] = E_HELP; if (ed_ro) em_id[n++] = E_EXIT;
	lbox_init(&emenu, scr, POPX, (H - fit_rows(n) * ROW_H) / 2 - 10, POPW, fit_rows(n));
	lv_obj_set_style_bg_color(emenu.box, lv_color_hex(C_PANEL), 0);
	lv_obj_set_style_border_width(emenu.box, 1, 0);
	lv_obj_set_style_border_color(emenu.box, lv_color_hex(C_SEL), 0);
	emenu.n = n; emenu.text = em_text; emenu.sel = em_id[0] == E_EXIT ? 1 : 0; emenu.top = 0;      /* start below 'Exit without saving' */
	emenu_open = 1;
	lbox_draw(&emenu);
	soft("Select", "", "Cancel");
}
static void em_close(void) { if (emenu_open) { lbox_free(&emenu); emenu_open = 0; } show_state(); }

static void ed_goto(int bottom) {
	const char *t = lv_textarea_get_text(ta);
	sel_clear();
	lv_textarea_set_cursor_pos(ta, bottom ? (int)chars_upto(t, strlen(t)) : 0);
}
/* delete the selected text (cursor ends at its start) */
static void sel_delete(void) {
	uint32_t a, b, n;
	if (!sel_range(&a, &b)) { sel_clear(); return; }
	lv_textarea_set_cursor_pos(ta, b);
	{ const char *t = lv_textarea_get_text(ta); size_t bs = byte_of(t, a), be = byte_of(t, b); ud_log(a, t + bs, be - bs, "", 0); }
	for (n = b - a; n; n--) lv_textarea_delete_char(ta);
	sel_clear(); ed_dirty = 1;
}
static void tx_copy(int cut) {
	const char *t = lv_textarea_get_text(ta); uint32_t a, b; size_t bs, be;
	if (!sel_range(&a, &b)) {              /* no selection: the current line */
		size_t bp = byte_of(t, cpos()), ls = bp, le = bp;
		while (ls && t[ls - 1] != '\n') ls--;
		while (t[le] && t[le] != '\n') le++;
		if (t[le] == '\n') le++;
		a = chars_upto(t, ls); b = chars_upto(t, le);
		sel_anchor = (int)a; lv_textarea_set_cursor_pos(ta, b);
	}
	bs = byte_of(t, a); be = byte_of(t, b);
	if (be - bs > 65536) { snprintf(note, sizeof note, "too big"); return; }
	if (!clip_use(t + bs, be - bs)) { snprintf(note, sizeof note, "no memory"); return; }
	if (cut && !ed_ro) { sel_delete(); snprintf(note, sizeof note, "cut %u", (unsigned)(b - a)); }
	else { sel_clear(); lv_textarea_set_cursor_pos(ta, b); snprintf(note, sizeof note, "copied %u", (unsigned)(b - a)); }
	ch_record(tclip, tclip_n, 1);
}
static void tx_paste(void) {
	uint32_t a, b;
	if (ed_ro || !tclip_n) return;
	if (!mem_ok(tclip_n * 2)) return;
	ud_break();
	if (sel_range(&a, &b)) sel_delete(); else sel_clear();
	tap_key = -1;
	ed_ins(tclip);
	ed_dirty = 1;
	snprintf(note, sizeof note, "pasted");
}
static void tx_selall(void) {
	const char *t = lv_textarea_get_text(ta);
	sel_anchor = 0; sel_sticky = 0;
	lv_textarea_set_cursor_pos(ta, (int)chars_upto(t, strlen(t)));
	sel_show();
}
/* ---------------------------------------------------------------- find / find and replace dialog
 * One translucent box over the text (viewer: find only, editor: find and replace).  The D-pad moves
 * between the text bars, the previous / next buttons, the Replace button and the check boxes; OK on a
 * bar types into it (OK or Back on an empty bar returns to moving about); Menu stays available
 * except while typing. */
static int opt_case, opt_word, opt_all;
enum { FI_FIND, FI_PREV, FI_NEXT, FI_REPBAR, FI_REPL, FI_CASE, FI_WORD, FI_ALL };
typedef struct { lv_obj_t *obj, *lab; int id, row, cx; } fd_item_t;
static fd_item_t fd_it[8]; static int fd_n, fd_foc, fd_mode, fd_ret, fd_typing, fd_anchor;
static lv_obj_t *fd_box, *fd_fbar, *fd_rbar, *fd_cnt; static char fd_stat[28];
static int fd_flags(void) { return (opt_case ? TF_CASE : 0) | (opt_word ? TF_WORD : 0); }
static void fd_destroy(void) {
	if (fd_box) lv_obj_delete(fd_box);
	fd_box = fd_fbar = fd_rbar = fd_cnt = NULL; fd_n = 0; fd_typing = 0;
}
static void fd_status(const char *s) {
	snprintf(fd_stat, sizeof fd_stat, "%s", s);
	snprintf(note, sizeof note, "%s", s);
	if (fd_box && state == S_FIND) fd_soft();
}
/* "2 of 5" for the highlighted match, or how many matches there are */
static void fd_count(void) {
	const char *t = lv_textarea_get_text(ta); size_t tl = strlen(t), fl = strlen(find_str); int total, idx; uint32_t a, b; char s[28];
	if (!fl) { fd_status(""); return; }
	if (sel_range(&a, &b)) {
		idx = tf_pos(t, tl, find_str, fl, fd_flags(), byte_of(t, a), &total);
		snprintf(s, sizeof s, total ? "%d of %d" : "no match", idx, total);
	} else {
		total = tf_count(t, tl, find_str, fl, fd_flags());
		snprintf(s, sizeof s, total ? "%d found" : "no match", total);
	}
	fd_status(s);
}
static void ed_hit(long p, size_t fl) {          /* select the match that starts at byte p */
	const char *t = lv_textarea_get_text(ta);
	sel_anchor = (int)chars_upto(t, (size_t)p); sel_sticky = 0;
	lv_textarea_set_cursor_pos(ta, (int)chars_upto(t, (size_t)p + fl));
	sel_show();
	ed_head();
	{ /* keep the match around the middle of the view, so the whole word is visible */
	  lv_obj_t *lab = lv_textarea_get_label(ta); lv_point_t pt; int sx, sy, mx, my, nx, ny, cw = lv_obj_get_content_width(ta), ch = lv_obj_get_content_height(ta);
	  lv_obj_update_layout(ta);
	  lv_label_get_letter_pos(lab, sel_anchor, &pt);
	  sx = lv_obj_get_scroll_x(ta); sy = lv_obj_get_scroll_y(ta);
	  mx = sx + lv_obj_get_scroll_right(ta); my = sy + lv_obj_get_scroll_bottom(ta);
	  nx = pt.x + (int)fl * TCW / 2 - cw / 2; ny = pt.y - ch / 2;
	  if (nx < 0) nx = 0; if (nx > mx) nx = mx; if (ny < 0) ny = 0; if (ny > my) ny = my;
	  lv_obj_scroll_to(ta, nx, ny, LV_ANIM_OFF); }
}
static int ed_find_next(void) {
	const char *t = lv_textarea_get_text(ta); size_t tl = strlen(t), fl = strlen(find_str), from; long p; uint32_t a, b;
	if (!fl) { fd_status("no text"); return 0; }
	from = byte_of(t, cpos());
	if (sel_range(&a, &b)) from = byte_of(t, b);           /* continue after the current selection */
	p = tf_find(t, tl, from, find_str, fl, fd_flags());
	if (p < 0 && from) p = tf_find(t, tl, 0, find_str, fl, fd_flags());      /* wrap around */
	if (p < 0) { fd_status("no match"); return 0; }
	ed_hit(p, fl); fd_count();
	return 1;
}
static int ed_find_prev(void) {
	const char *t = lv_textarea_get_text(ta); size_t tl = strlen(t), fl = strlen(find_str), from; long p; uint32_t a, b;
	if (!fl) { fd_status("no text"); return 0; }
	from = byte_of(t, cpos());
	if (sel_range(&a, &b)) from = byte_of(t, a);
	p = tf_rfind(t, tl, from, find_str, fl, fd_flags());
	if (p < 0) p = tf_rfind(t, tl, tl + 1, find_str, fl, fd_flags());
	if (p < 0) { fd_status("no match"); return 0; }
	ed_hit(p, fl); fd_count();
	return 1;
}
/* replace every match at once (one undo step) */
static void fd_replace_all(void) {
	const char *t = lv_textarea_get_text(ta); size_t tl = strlen(t), fl = strlen(find_str), rl = strlen(repl_str), nl, ol; char *nb, s[28]; int n; long p; uint32_t cur;
	n = tf_count(t, tl, find_str, fl, fd_flags());
	if (!n) { fd_status("no match"); return; }
	nl = tl + (size_t)n * rl - (size_t)n * fl;
	if (nl > MAX_EDIT) { fd_status("too big"); return; }
	if (!mem_ok(nl * 2 + 8192)) return;
	nb = tf_replace(t, tl, find_str, fl, repl_str, rl, fd_flags(), &ol);
	if (!nb) { fd_status("no memory"); return; }
	p = tf_find(t, tl, 0, find_str, fl, fd_flags());
	cur = chars_upto(nb, (size_t)p + rl);
	sel_clear(); ud_break();
	ud_log(0, t, tl, nb, nl);
	lv_textarea_set_text(ta, nb);
	lv_textarea_set_cursor_pos(ta, (int)cur); ud_break();
	free(nb);
	ed_dirty = 1; tap_key = -1;
	snprintf(s, sizeof s, "%d replaced", n);
	fd_status(s);
}
/* replace the highlighted match and move on to the next one */
static void fd_replace(void) {
	const char *t; uint32_t a, b; size_t fl = strlen(find_str), rl = strlen(repl_str), bs, be;
	if (ed_ro || !fl) return;
	if (opt_all) { fd_replace_all(); return; }
	if (!sel_range(&a, &b)) { ed_find_next(); return; }              /* nothing highlighted yet: highlight the first match */
	t = lv_textarea_get_text(ta); bs = byte_of(t, a); be = byte_of(t, b);
	if (be - bs != fl || tf_find(t + bs, fl, 0, find_str, fl, fd_flags() & TF_CASE) != 0) { ed_find_next(); return; }
	if (!mem_ok(rl * 2 + 8192)) return;
	ud_break(); sel_delete(); tap_key = -1;
	ed_ins(repl_str); ed_dirty = 1; ud_break();
	if (!ed_find_next()) fd_status("done");
}
/* ---- building and drawing the box */
static void fd_style(void) {
	int i;
	for (i = 0; i < fd_n; i++) {
		fd_item_t *it = &fd_it[i]; int on = i == fd_foc;
		if (it->id == FI_FIND || it->id == FI_REPBAR) {
			lv_obj_set_style_border_width(it->obj, on ? 2 : 1, 0);
			lv_obj_set_style_border_color(it->obj, lv_color_hex(on ? 0x7fb0ff : 0x39465c), 0);
		} else {
			lv_obj_set_style_bg_color(it->obj, lv_color_hex(on ? C_SEL : 0x39465c), 0);
			lv_obj_set_style_bg_opa(it->obj, on ? LV_OPA_COVER : (it->id <= FI_REPL ? LV_OPA_COVER : LV_OPA_TRANSP), 0);
		}
		if (on) lv_obj_scroll_to_view(it->obj, LV_ANIM_OFF);      /* keep the focused item visible */
	}
}
static void fd_chk_text(int id, char *b, size_t n) {
	int on = id == FI_CASE ? opt_case : id == FI_WORD ? opt_word : opt_all;
	snprintf(b, n, "%s [%c]", id == FI_CASE ? "Case" : id == FI_WORD ? "Word" : "All", on ? 'x' : ' ');
}
static lv_obj_t *fd_bar(int x, int y, int w, int h, const char *init, const char *ph) {
	lv_obj_t *t = lv_textarea_create(fd_box);
	lv_obj_set_pos(t, x, y); lv_obj_set_size(t, w, h);
	lv_textarea_set_one_line(t, true);
	ta_style(t, 0);
	lv_obj_remove_state(t, LV_STATE_FOCUSED);
	lv_obj_set_style_bg_color(t, lv_color_hex(0x0a0d12), 0);
	lv_obj_set_style_pad_all(t, 1, 0);
	lv_obj_set_style_pad_left(t, 3, 0);
	lv_obj_set_style_border_width(t, 1, 0);
	lv_obj_set_style_border_color(t, lv_color_hex(0x39465c), 0);
	lv_textarea_set_text(t, init);
	if (ph) { lv_textarea_set_placeholder_text(t, ph); lv_obj_set_style_text_color(t, lv_color_hex(C_DIM), LV_PART_TEXTAREA_PLACEHOLDER); }
	{ lv_obj_t *l = lv_textarea_get_label(t);
	  lv_obj_set_style_bg_color(l, lv_color_hex(C_SEL), LV_PART_SELECTED);
	  lv_obj_set_style_bg_opa(l, LV_OPA_COVER, LV_PART_SELECTED);
	  lv_obj_set_style_text_color(l, lv_color_hex(0xffffff), LV_PART_SELECTED); }
	return t;
}
static void fd_item(int id, int row, lv_obj_t *obj, lv_obj_t *lab, int cx) {
	fd_item_t *it = &fd_it[fd_n++];
	it->id = id; it->row = row; it->obj = obj; it->lab = lab; it->cx = cx;
}
static void fd_btn(int id, int row, int x, int y, int w, int h, const char *txt) {
	lv_obj_t *o = mk_box(fd_box, x, y, w, h, 0x39465c), *l;
	l = mk_label(o, 0, (h - TCH) / 2, w, 0xffffff);
	lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
	set_text(l, txt);
	fd_item(id, row, o, l, x + w / 2);
}
static void fd_soft(void);
static void fd_place(void);
static void fd_build(int mode) {
	int pad = 4, gap = 4, rh = TCH + 8, bw = TCH + 10, Wd = W - 8, y = pad, gw, barw, x, row = 0, i, last_y;
	int ids[3], nids = 0;
	char b[40];
	fd_destroy(); fd_mode = mode; fd_n = 0;
	fd_box = mk_box(scr, 4, 0, Wd, 20, 0x5a6a85);                      /* colours of the scroll bar, slightly see-through */
	lv_obj_set_style_bg_opa(fd_box, LV_OPA_80, 0);
	lv_obj_set_style_border_width(fd_box, 1, 0);
	lv_obj_set_style_border_color(fd_box, lv_color_hex(C_DIM), 0);
	gw = 2 * bw + gap;
	if (mode && 7 * TCW + 12 > gw) gw = 7 * TCW + 12;
	barw = Wd - 2 * pad - gw - gap - 2;
	fd_fbar = fd_bar(pad, y, barw, rh, find_str, "Find");
	fd_item(FI_FIND, row, fd_fbar, NULL, pad + barw / 2);
	x = Wd - pad - 2 - gw;
	fd_btn(FI_PREV, row, x, y, (gw - gap) / 2, rh, "<");
	fd_btn(FI_NEXT, row, x + (gw - gap) / 2 + gap, y, (gw - gap) / 2, rh, ">");
	y += rh + gap; row++;
	if (mode) {
		fd_rbar = fd_bar(pad, y, barw, rh, repl_str, "Replace with");
		fd_item(FI_REPBAR, row, fd_rbar, NULL, pad + barw / 2);
		fd_btn(FI_REPL, row, x, y, gw, rh, "Replace");
		y += rh + gap; row++;
	}
	ids[nids++] = FI_CASE; ids[nids++] = FI_WORD; if (mode) ids[nids++] = FI_ALL;
	x = pad; last_y = y;
	for (i = 0; i < nids; i++) {
		int w, h = TCH + 6; lv_obj_t *o, *l;
		fd_chk_text(ids[i], b, sizeof b);
		w = (int)strlen(b) * TCW + 8;
		if (x + w > Wd - pad && x > pad) { x = pad; y += h + 2; row++; }
		o = mk_box(fd_box, x, y, w, h, 0x39465c);
		l = mk_label(o, 4, 3, w - 4, 0xffffff);
		set_text(l, b);
		fd_item(ids[i], row, o, l, x + w / 2);
		x += w + gap; last_y = y;
	}
	last_y = y;
	y = last_y + TCH + 6 + pad;
	lv_obj_set_height(fd_box, y + 2);
	if (y + 2 > H - ROW_H - BAR_H - 4) lv_obj_set_height(fd_box, H - ROW_H - BAR_H - 4);      /* taller than the screen: scrolls */
	lv_obj_add_flag(fd_box, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_set_scrollbar_mode(fd_box, LV_SCROLLBAR_MODE_OFF);
	fd_foc = 0;
	fd_style();
}
/* put the box on the side away from the highlighted match, so the match stays visible */
static void fd_place(void) {
	int bh, top, bot, cy = 0, mid;
	lv_point_t pt;
	if (!fd_box) return;
	lv_obj_update_layout(fd_box);
	bh = lv_obj_get_height(fd_box);
	top = ROW_H + 2; bot = H - BAR_H - bh - 2;
	lv_obj_update_layout(ta);
	{ lv_obj_t *lab = lv_textarea_get_label(ta);
	  lv_label_get_letter_pos(lab, lv_textarea_get_cursor_pos(ta), &pt);
	  cy = lv_obj_get_y(ta) + pt.y - lv_obj_get_scroll_y(ta); }
	mid = ROW_H + (H - ROW_H - BAR_H) / 2;
	lv_obj_set_y(fd_box, cy > mid ? top : bot);
}
static void fd_soft(void) {
	const char *c = "";
	if (fd_n) switch (fd_it[fd_foc].id) {
	case FI_FIND: case FI_REPBAR: c = "Type"; break;
	case FI_PREV: case FI_NEXT: c = "Go"; break;
	case FI_REPL: c = opt_all ? "All" : "Replace"; break;
	default: c = "Toggle"; break;
	}
	soft("Menu", fd_stat[0] ? fd_stat : c, "Back");      /* the count / status takes the middle of the soft bar */
}
/* ---- typing into a bar: uses the ordinary text box handling (state S_INPUT) */
static void fd_typed(const char *buf);
static void fd_type(int idx) {
	lv_obj_t *bar = fd_it[idx].obj; const char *t = lv_textarea_get_text(bar);
	fd_foc = idx; fd_style();
	fd_anchor = sel_anchor; fd_typing = 1;
	sel_anchor = -1; sel_sticky = 0;
	panel_ta = bar; return_state = S_FIND; on_input = fd_typed;
	state = S_INPUT; tap_key = -1; tap_mode = 1;
	lv_obj_add_state(bar, LV_STATE_FOCUSED);
	if (t[0]) { sel_anchor = 0; lv_textarea_set_cursor_pos(bar, (int)chars_upto(t, strlen(t))); sel_show(); }
	in_soft();
}
static void fd_end_typing(void) {
	lv_obj_t *bar = panel_ta;
	if (!fd_typing) return;
	fd_typing = 0;
	if (bar) lv_obj_remove_state(bar, LV_STATE_FOCUSED);
	panel_ta = NULL;
	sel_anchor = fd_anchor; sel_sticky = 0;
}
static void fd_sync_strings(void) {
	if (fd_fbar) snprintf(find_str, sizeof find_str, "%s", lv_textarea_get_text(fd_fbar));
	if (fd_rbar) snprintf(repl_str, sizeof repl_str, "%s", lv_textarea_get_text(fd_rbar));
}
static void fd_typed(const char *buf) {                      /* OK in a bar */
	int was_find = fd_it[fd_foc].id == FI_FIND;
	uint32_t a, b; (void)buf;
	state = S_FIND;
	fd_end_typing(); fd_sync_strings();
	if (was_find && find_str[0]) {
		if (sel_range(&a, &b)) { lv_textarea_set_cursor_pos(ta, (int)a); sel_anchor = -1; sel_show(); }   /* search from the start of the old match */
		ed_find_next();
	}
	fd_place(); show_state();
}
static void fd_close(void) {
	fd_destroy();
	state = fd_ret; tap_key = -1;
	show_state();
}
static void fd_open(int mode) {
	if (state != S_FIND) fd_ret = state;
	ud_break();
	if (!fd_box || fd_mode != mode) { fd_stat[0] = 0; fd_build(mode); }
	state = S_FIND;
	fd_place();
	fd_type(FI_FIND);
}
static void do_find(void) { fd_open(0); }
static void do_replace(void) { fd_open(1); }
static void fd_toggle(int id) {
	char b[40];
	if (id == FI_CASE) opt_case = !opt_case; else if (id == FI_WORD) opt_word = !opt_word; else opt_all = !opt_all;
	fd_chk_text(id, b, sizeof b);
	set_text(fd_it[fd_foc].lab, b);
	fd_count();
}
static int fd_move(int k) {
	int i, best = -1, bd = 1 << 30, cur = fd_foc, row = fd_it[cur].row, cx = fd_it[cur].cx;
	if (k == K_LEFT || k == K_RIGHT) {
		int n = cur + (k == K_LEFT ? -1 : 1);
		if (n >= 0 && n < fd_n && fd_it[n].row == row) { fd_foc = n; return 1; }
		return 0;
	}
	row += k == K_UP ? -1 : 1;
	for (i = 0; i < fd_n; i++) if (fd_it[i].row == row) { int d = abs(fd_it[i].cx - cx); if (d < bd) { bd = d; best = i; } }
	if (best < 0) return 0;
	fd_foc = best;
	return 1;
}
static int em_key(int k);
static void fd_key(int k) {
	if (em_key(k)) return;
	if (shift_held && !ed_ro && (k == K_STAR || k == K_HASH)) {      /* Dial+Star = undo, Dial+Hash = redo, as in the editor */
		ud_break(); ed_undo(k == K_HASH); ed_head();
		fd_status(note); note[0] = 0;
		return;
	}
	if (k == K_RSOFT) { fd_close(); return; }
	if (k == K_LSOFT) { em_open(); return; }
	if (k == K_LEFT || k == K_RIGHT || k == K_UP || k == K_DOWN) { fd_move(k); fd_style(); fd_soft(); return; }
	if (k == K_OK) {
		switch (fd_it[fd_foc].id) {
		case FI_FIND: case FI_REPBAR: fd_type(fd_foc); return;
		case FI_PREV: ed_find_prev(); fd_place(); break;
		case FI_NEXT: ed_find_next(); fd_place(); break;
		case FI_REPL: fd_replace(); if (!ta) return; fd_place(); break;
		default: fd_toggle(fd_it[fd_foc].id); break;
		}
		fd_soft();
	}
}
static void exit_discard_yes(void);
static void editor_menu_pick(int idx) {
	int which = em_id[idx];
	em_close(); ud_break();
	switch (which) {
	case E_SAVE: if (ed_save()) { snprintf(note, sizeof note, "saved"); } ed_info(); break;
	case E_SAVEEXIT: if (ed_save()) ed_close(); break;
	case E_EXIT: if (ed_dirty && !ed_ro) ask("Exit and lose the unsaved changes?", exit_discard_yes); else ed_close(); break;
	case E_TOP: ed_goto(0); break;
	case E_BOTTOM: ed_goto(1); break;
	case E_WRAP: wrap = !wrap; wrap_user = wrap; cfg_save(); apply_wrap(); break;
	case E_EOL: ed_eol = (ed_eol + 1) % 3; ed_dirty = 1; ed_info(); break;
	case E_COPY: tx_copy(0); break;
	case E_CUT: tx_copy(1); break;
	case E_PASTE: tx_paste(); break;
	case E_SELALL: tx_selall(); break;
	case E_UNDO: ed_undo(0); ed_info(); return;
	case E_REDO: ed_undo(1); ed_info(); return;
	case E_CLIPH: clip_open(); return;
	case E_FIND: do_find(); return;
	case E_REPLACE: do_replace(); return;
	case E_TIMEOUT: to_dialog(); return;
	case E_MEM: meminfo_msg(); return;
	case E_HELP: help_open(help_text); return;
	case E_EDIT: {
		char path[512];
		resume_pos = (int)cpos();
		snprintf(pending_edit, sizeof pending_edit, "%s", ed_name);
		snprintf(path, sizeof path, "%s", ed_path);
		ed_close();
		if (fs_readonly(path)) { ask("File is READ-ONLY. Edit anyway?", do_edit_ro); return; }
		open_text(pending_edit, 0);
		return; }
	}
	ed_info();
}
static void exit_confirm_yes(void) { /* save and close */ panel_close(); state = S_EDIT; if (ed_save()) ed_close(); }
static void exit_discard_yes(void) { panel_close(); state = S_EDIT; ed_close(); }

/* cursor movement with optional selection (call key held, or select mode toggled by tapping it) */
static int text_nav(int k) {
	int n = 1, i, ext = shift_held || sel_sticky;
	void (*f)(lv_obj_t *) = NULL;
	switch (k) {
	case K_UP: f = lv_textarea_cursor_up; break;
	case K_DOWN: f = lv_textarea_cursor_down; break;
	case K_VOLUP: f = lv_textarea_cursor_up; n = 10; break;
	case K_VOLDOWN: f = lv_textarea_cursor_down; n = 10; break;
	case K_STAR: if (state != S_VIEW) return 0; f = lv_textarea_cursor_up; n = 10; break;      /* viewer: * / # = page up/down, for phones without volume keys */
	case K_HASH: if (state != S_VIEW) return 0; f = lv_textarea_cursor_down; n = 10; break;
	case K_LEFT:
		if (state == S_VIEW && wrap && !ext) { f = lv_textarea_cursor_up; n = 12; } else { f = lv_textarea_cursor_left; n = (state == S_VIEW && !ext) ? 6 : 1; }
		break;
	case K_RIGHT:
		if (state == S_VIEW && wrap && !ext) { f = lv_textarea_cursor_down; n = 12; } else { f = lv_textarea_cursor_right; n = (state == S_VIEW && !ext) ? 6 : 1; }
		break;
	default: return 0;
	}
	tap_key = -1;
	if (ext) { if (sel_anchor < 0) sel_anchor = (int)cpos(); }
	else if (sel_anchor >= 0) sel_clear();
	for (i = 0; i < n; i++) f(ta);
	if (ext) sel_show();
	return 1;
}
/* keys for the menu while it is open; returns 1 if it took the key */
static int em_key(int k) {
	if (!emenu_open) return 0;
	if (lbox_key(&emenu, k)) return 1;
	if (k == K_OK || k == K_LSOFT) editor_menu_pick(emenu.sel);
	else if (k == K_RSOFT) em_close();
	return 1;
}
static void text_key(int k) {
	uint32_t a, b; int ch;
	if (em_key(k)) return;
	if (shift_held && state == S_EDIT && (k == K_STAR || k == K_HASH)) { ud_break(); ed_undo(k == K_HASH); ed_info(); return; }      /* Dial+Star undo, Dial+Hash redo */
	if (shift_held && (k == K_LSOFT || k == K_RSOFT || k == K_OK)) {     /* shift shortcuts */
		if (k == K_LSOFT) tx_copy(0);
		else if (k == K_RSOFT && state == S_EDIT) tx_copy(1);
		else if (k == K_OK && state == S_EDIT) tx_paste();
		ed_info(); return;
	}
	if (text_nav(k)) { ud_break(); ed_info(); return; }
	if (state == S_VIEW) {
		if (k == '1') ed_goto(0);
		else if (k == '7') ed_goto(1);
		else if (k == '3') do_find();
		else if (k == K_LSOFT) em_open();
		else if (k == K_OK) { if (sel_range(&a, &b)) tx_copy(0); else ed_close(); }
		else if (k == K_RSOFT) { if (sel_anchor >= 0) sel_clear(); else ed_close(); }
		if (ta) ed_info();
		return;
	}
	if (k == K_LSOFT) { tap_key = -1; em_open(); return; }
	if (k == K_RSOFT && sel_range(&a, &b)) { sel_delete(); ed_info(); return; }
	if (k == K_OK || k == K_STAR || (k >= '0' && k <= '9')) {
		if (sel_range(&a, &b)) { sel_delete(); tap_key = -1; } else if (sel_anchor >= 0) sel_clear();
	}
	if ((k == K_OK || k == K_STAR || (k >= '0' && k <= '9')) && !mem_ok(8192)) return;
	if (k == K_OK) { tap_key = -1; ed_ins("\n"); ed_dirty = 1; ed_info(); return; }
	if (ta_key(ta, k, &ch)) { if (ch) ed_dirty = 1; ed_info(); }
}


static void open_media(fs_ent *e) {
	char p[512]; int r, k = media_kind(e->name);
	for (;;) {
		join(p, sizeof p, cwd, ents[flist.sel].name);
		k = media_kind(ents[flist.sel].name);
		{ int fs0 = media_frameskip;
		r = k == 1 ? media_image(p, ents[flist.sel].name) : k == 3 ? media_audio(p, ents[flist.sel].name) : media_video(p, ents[flist.sel].name);
		if (fs0 != media_frameskip) cfg_save(); }
		if ((k == 1 || k == 3) && (r == 1 || r == -1)) {      /* previous / next picture or track */
			int j = flist.sel + r;
			while (j >= 0 && j < nent && (ents[j].dir || media_kind(ents[j].name) != k)) j += r;
			if (j >= 0 && j < nent) { flist.sel = j; continue; }
		}
		break;
	}
	lbox_draw(&flist);
	lv_obj_invalidate(lv_screen_active());
	if (r == -2) msg("%s", media_error());
}

static int in_repeat;
/* editor / text entry in D-pad mode: numpad 2 4 6 8 = arrows, 5 = OK (the platform layer does this everywhere else) */
static int dpad_xlate(int k) {
	if (tap_mode != 4 || (state != S_EDIT && state != S_INPUT) || emenu_open) return k;
	switch (k) { case '2': return K_UP; case '4': return K_LEFT; case '6': return K_RIGHT; case '8': return K_DOWN; case '5': return K_OK; }
	return k;
}
static int list_h;
static lv_obj_t *tbar, *sbar; static int bar_y;
static void ui_layout(void) {
	lv_obj_set_size(tbar, W, ROW_H);
	lv_obj_set_pos(title, 2, 1);
	lv_obj_set_width(title, titler && lv_label_get_text(titler)[0] ? W - TRW - 6 : W - 4);
	lv_obj_set_pos(titler, W - TRW - 2, 1); lv_obj_set_width(titler, TRW - 2);
	bar_y = H - BAR_H; list_h = bar_y - ROW_H;
	lv_obj_set_pos(sbar, 0, bar_y); lv_obj_set_size(sbar, W, BAR_H);
	lv_obj_set_pos(softl, 3, (BAR_H - TCH) / 2);
	lv_obj_set_pos(softc, W / 3, (BAR_H - TCH) / 2);
	lv_obj_set_pos(softr, W * 2 / 3, (BAR_H - TCH) / 2);
}
static void flist_make(void) {
	int rows = list_h / TROW;
	if (rows < 1) rows = 1;
	lbox_init2(&flist, scr, 0, ROW_H, W, rows, &tfont, TROW); flist.mq = 0;
	flist.text = file_text; flist.bg = mark_bg;
}
static void font_apply(void) {
	int sel0 = flist.sel, top0 = flist.top, hid = flist.box && lv_obj_has_flag(flist.box, LV_OBJ_FLAG_HIDDEN);
	tfont_build(font_step);
	ui_layout();
	lbox_free(&flist);
	flist_make();
	flist.n = nent; flist.sel = sel0; flist.top = top0;
	if (hid) lv_obj_add_flag(flist.box, LV_OBJ_FLAG_HIDDEN);
	if (ta) { lv_obj_set_pos(ta, 0, ROW_H); lv_obj_set_size(ta, W, H - ROW_H - BAR_H); }
	mq_sel = -1; mq_off_l = 0;
	lv_obj_report_style_change(NULL);
	if (flist.n) lbox_draw(&flist);
	if (state == S_LIST) show_state(); else if (state == S_EDIT || state == S_VIEW) ed_info();
}
/* marquee: scroll the highlighted name and the header path (only in the file list) */
static void marq_tick(uint32_t now) {
	char sz[16]; int hl = 0, ht = 0;
	if (!plat_marquee) return;
	if (state != S_LIST) {                       /* menus and pop-up lists */
		lbox_t *l = mq_lb;
		if (!l || now < mq_t || l->sel >= l->n) return;
		mq_t = now + (uint32_t)marq_period();
		{ int cw = lv_font_get_glyph_width(l->font, 'M', 0); uint32_t c; const char *t = l->text(l->ctx, l->sel, &c);
		  if (cw > 0 && (int)strlen(t) > (l->w - 10) / cw) { l->mq_off++; lbox_row_refresh(l); } }
		return;
	}
	if (flist.sel != mq_sel || strcmp(cwd, mq_cwd)) {
		mq_sel = flist.sel; snprintf(mq_cwd, sizeof mq_cwd, "%s", cwd);
		mq_off_l = 0; mq_toff = 0; mq_t = now + 1200;
		if (nent) lbox_row_refresh(&flist);
		title_draw();
		return;
	}
	if (now < mq_t) return;
	mq_t = now + (uint32_t)marq_period();
	if (nent && (int)strlen(ents[flist.sel].name) > name_avail(flist.sel, sz)) hl = 1;
	if ((int)strlen(title_full) > W / TCW - 1) ht = 1;
	if (hl) { mq_off_l++; lbox_row_refresh(&flist); }
	if (ht) { mq_toff++; title_draw(); }
}
static void handle_key(int k) {
	lastkey = k;
	switch (state) {
	case S_LIST: {
		fs_ent *e = cur();
		if (lbox_key(&flist, k)) { show_state(); break; }
		if (k == K_OK && multi) { if (e) marks[flist.sel] = !marks[flist.sel]; lbox_draw(&flist); show_state(); }
		else if (k == K_RSOFT && multi) { multi = 0; lbox_draw(&flist); show_state(); }
		else if (k == K_OK) {
			if (e && e->dir) { char p[512]; join(p, sizeof p, cwd, e->name); go_dir(p, NULL); show_state(); }
			else if (e && media_kind(e->name)) open_media(e);
			else if (e) open_text(e->name, 1);
		} else if (k == K_LSOFT) menu_open();
		else if (k == K_RSOFT) { if (cwd[1]) { go_up(); show_state(); } else plat_quit(); }
		else { snprintf(status, sizeof status, "key 0x%02x", k); show_state(); }
		break; }
	case S_MENU:
		if (lbox_key(&menu, k)) break;
		if (k == K_OK || k == K_LSOFT) menu_pick(menu_id[menu.sel]);
		else if (k == K_RSOFT) { lbox_free(&menu); state = S_LIST; show_state(); }
		break;
	case S_VIEW: case S_EDIT:
		if (state == S_EDIT && tap_mode == 4 && !emenu_open && k >= '0' && k <= '9' && dpad_xlate(k) == k) {
			/* D-pad mode: 1 3 7 9 = diagonal cursor moves, 0 does nothing */
			if (k == '1' || k == '3' || k == '7' || k == '9') {
				text_key(k == '1' || k == '3' ? K_UP : K_DOWN);
				if (ta) text_key(k == '1' || k == '7' ? K_LEFT : K_RIGHT);
			}
			break;
		}
		text_key(dpad_xlate(k));
		break;
	case S_INPUT: {
		int ch, has_sel, mv; uint32_t a, b;
		k = dpad_xlate(k);
		if (tap_mode == 4 && k >= '0' && k <= '9') break;      /* D-pad mode: other digits do nothing */
		has_sel = sel_range(&a, &b);
		if (shift_held && (k == K_LSOFT || k == K_RSOFT || k == K_OK)) {      /* call key + soft keys: copy / cut / paste */
			if (k == K_LSOFT) in_copy(0); else if (k == K_RSOFT) in_copy(1); else in_paste();
			in_soft(); break;
		}
		if (k == K_RSOFT && !has_sel && !lv_textarea_get_text(panel_ta)[0]) {   /* empty: Back, but never from a held-down repeat */
			if (!in_repeat) panel_done();
			break;
		}
		if (has_sel && k == K_LSOFT) { in_copy(0); in_soft(); break; }
		if (has_sel && k == K_RSOFT) { in_copy(1); in_soft(); break; }
		if (k == K_OK || k == K_LSOFT) {
			char buf[160]; snprintf(buf, sizeof buf, "%s", lv_textarea_get_text(panel_ta));
			on_input(buf);
			break;
		}
		mv = k == K_LEFT || k == K_RIGHT || k == K_UP || k == K_DOWN;
		if (mv) {
			int ext = shift_held || sel_sticky;
			tap_key = -1;
			if (ext) { if (sel_anchor < 0) sel_anchor = (int)cpos(); }
			else if (sel_anchor >= 0) sel_clear();
			if (k == K_LEFT || k == K_UP) lv_textarea_cursor_left(panel_ta); else lv_textarea_cursor_right(panel_ta);
			if (ext) sel_show();
			in_soft(); break;
		}
		if (has_sel && (k == K_STAR || (k >= '0' && k <= '9'))) { in_seldel(); tap_key = -1; }
		else if (k == K_STAR || (k >= '0' && k <= '9')) { if (sel_anchor >= 0 && !sel_sticky) sel_clear(); }
		ta_key(panel_ta, k, &ch);
		in_soft();
		break; }
	case S_CONFIRM:
		if (panel_scroll(k)) break;
		if (k == K_LSOFT || k == K_OK) { void (*f)(void) = on_confirm; on_confirm = NULL; f(); }
		else if (k == K_RSOFT) panel_done();
		break;
	case S_CLIP: clip_key(k); break;
	case S_CLIPV: clipv_key(k); break;
	case S_SYMS: sym_key(k); break;
	case S_FIND: fd_key(k); break;
	case S_HELP: help_key(k); break;
	case S_CKMENU: case S_CKRES: ck_key(k); break;
	case S_TOMENU: to_key(k); break;
	case S_CHOICE: ch_key(k); break;
	case S_MSG:
		if (panel_scroll(k)) break;
		if (k == K_RSOFT || k == K_OK || k == K_LSOFT) panel_done();
		break;
	}
	/* unsaved-changes guard is handled in menu: "Exit without saving" */
	(void)exit_confirm_yes;
}

/* ---------------------------------------------------------------- key events: call key = Shift, auto-repeat */
static int rep_key; static uint32_t rep_next, rep_t0;
static int lp_armed, sym_armed; static uint32_t lp_t0;
#define LP_MS 600
static int rep_ok(int k) {
	k = dpad_xlate(k);
	if (k == K_UP || k == K_DOWN || k == K_LEFT || k == K_RIGHT || k == K_VOLUP || k == K_VOLDOWN || (state == S_VIEW && (k == K_STAR || k == K_HASH))) return 1;
	if (k == K_RSOFT && (state == S_EDIT || state == S_INPUT) && !emenu_open) return 1;
	return 0;
}
/* while the call key is held, the soft keys show the shortcuts it gives: Copy / Paste / Cut */
static void shift_labels(int on) {
	if (emenu_open || (state != S_VIEW && state != S_EDIT && state != S_INPUT)) return;
	if (on) {
		if (state == S_VIEW) soft("Copy", "", "");
		else soft("Copy", "Paste", "Cut");
		lv_obj_set_style_text_color(softl, lv_color_hex(C_DIR), 0);
		lv_obj_set_style_text_color(softc, lv_color_hex(C_DIR), 0);
		lv_obj_set_style_text_color(softr, lv_color_hex(C_DIR), 0);
	} else {
		lv_obj_set_style_text_color(softl, lv_color_hex(0xffffff), 0);
		lv_obj_set_style_text_color(softc, lv_color_hex(C_DIM), 0);
		lv_obj_set_style_text_color(softr, lv_color_hex(0xffffff), 0);
		if (state == S_INPUT) in_soft(); else show_state();
	}
}
static void key_press(int code) {
	if (shift_held) shift_used = 1;
	lastkey = code;
	handle_key(code);
	if (rep_ok(code)) { rep_key = code; rep_t0 = plat_ms(); rep_next = rep_t0 + 450; }
	else rep_key = 0;
}
static void on_key(int code, int down) {
	if (code == K_DIAL) {
		if (down) { shift_held = 1; shift_used = 0; shift_labels(1); }
		else {
			shift_held = 0;
			shift_labels(0);
			/* a lone tap toggles select mode: move the cursor to extend the selection */
			if (!shift_used && (state == S_VIEW || state == S_EDIT || state == S_INPUT) && !emenu_open) {
				if (sel_anchor >= 0 || sel_sticky) sel_clear();
				else { sel_anchor = (int)cpos(); sel_sticky = 1; }
				ed_info();
				if (state == S_INPUT) in_soft();
			}
		}
		return;
	}
	if ((code == '1' || code == K_STAR) && (state == S_EDIT || state == S_INPUT) && !emenu_open && !shift_held
			&& !(code == '1' && tap_mode >= 3)) {      /* symbol keys act on release, so a long press can open the symbol grid */
		if (down) { sym_armed = code; lp_t0 = plat_ms(); return; }
		if (sym_armed == code) { sym_armed = 0; key_press(code); return; }
	}
	if (code == K_OK && (state == S_LIST || state == S_CLIP)) {      /* OK acts on release, so a long press can start multi-select / preview */
		if (down) { lp_armed = 1; lp_t0 = plat_ms(); }
		else if (lp_armed) { lp_armed = 0; handle_key(K_OK); }
		return;
	}
	if (down) key_press(code);
	else if (code == rep_key) rep_key = 0;
}

/* ---------------------------------------------------------------- lvgl glue */
static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
	(void)a; (void)px;
	if (lv_display_flush_is_last(d)) plat_present();
	lv_display_flush_ready(d);
}
static uint32_t tick_cb(void) { return plat_ms(); }

int fm_run(const char *start_dir) {
	uint16_t *fb; int fbw, fbh;
	fb = plat_fb(&fbw, &fbh); W = fbw; H = fbh;
	lv_init();
	lv_tick_set_cb(tick_cb);
	disp = lv_display_create(W, H);
	lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
	lv_display_set_buffers(disp, fb, NULL, W * H * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
	lv_display_set_flush_cb(disp, flush_cb);
	font_prep();
	cfg_load();
	tfont_build(font_step);
	FONT = &tfont;
	scr = lv_screen_active();
	lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
	lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
	lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
	{
		tbar = mk_box(scr, 0, 0, W, ROW_H, C_BAR);
		title = mk_label(tbar, 2, 1, W - 4, 0xffffff);
		titler = mk_label(tbar, W - 100, 1, 98, 0xbcd4ff);
		set_text(titler, "");
		lv_obj_set_style_text_align(titler, LV_TEXT_ALIGN_RIGHT, 0);
		sbar = mk_box(scr, 0, H - BAR_H, W, BAR_H, C_BAR);
		softl = mk_label(sbar, 3, 5, W / 3, 0xffffff);
		softc = mk_label(sbar, W / 3, 5, W / 3, C_DIM);
		lv_obj_set_style_text_align(softc, LV_TEXT_ALIGN_CENTER, 0);
		softr = mk_label(sbar, W * 2 / 3, 5, W / 3 - 3, 0xffffff);
		lv_obj_set_style_text_align(softr, LV_TEXT_ALIGN_RIGHT, 0);
		ui_layout();
	}
	flist_make();
	state = S_LIST;
	if (start_dir && fs_isdir(start_dir)) snprintf(cwd, sizeof cwd, "%s", start_dir);
	reload(NULL);
	show_state();
	for (;;) {
		int code, down, got = 0; uint32_t now;
		for (;;) {
			plat_numpad = (state != S_EDIT && state != S_INPUT) || emenu_open;
			if (!plat_key(&code, &down)) break;
			got = 1; on_key(code, down);
		}
		now = plat_ms();
		marq_tick(now);
		if (sym_armed && now - lp_t0 >= LP_MS) {
			int c = sym_armed; sym_armed = 0; got = 1;
			if (state == S_EDIT || state == S_INPUT) sym_open(c);
		}
		if (lp_armed && state == S_CLIP && now - lp_t0 >= LP_MS) { lp_armed = 0; got = 1; clip_preview(); }
		if (lp_armed && state == S_LIST && now - lp_t0 >= LP_MS) {      /* long press on OK: start multi-select */
			lp_armed = 0; got = 1;
			if (!multi && nent) { multi = 1; marks[flist.sel] = 1; lbox_draw(&flist); show_state(); }
		}
		if (rep_key && !rep_ok(rep_key)) rep_key = 0;
		if (rep_key && now >= rep_next) {      /* auto-repeat while held; speeds up, one step at a time */
			uint32_t held = now - rep_t0; int steps = held < 900 ? 1 : held < 1800 ? 2 : held < 3000 ? 4 : 8, i;
			defer_info = 1;
			in_repeat = 1;
			for (i = 0; i < steps; i++) handle_key(rep_key);
			in_repeat = 0;
			defer_info = 0;
			if (info_pending) { info_pending = 0; ed_info(); }
			got = 1;
			rep_next = now + 50;
		}
		lv_timer_handler();
		if (!got) plat_sleep(10);
	}
	return 0;
}
