#include <string.h>
#include <stdio.h>
#include "gui_ui.h"
const ui_pal ui_dark = { 0x0d1118, 0x171f2d, 0x3b7bff, 0xe9eef7, 0x8b98ae, 0x20314f, 0x131c30, 0xffffff, 0x8b98ae, 0x2a3650, 0x7fa6ff, 0xffffff, 0xc4d6ff, 0xffffff, 0xa9b4c8, 0xd9a441,
	0x131c30, 0x0a0e17, 0xe9eef7, 0x3b7bff, 0x1a2234, 0x3a4a6c, 0x2a3d63, 0x1e2d4b, 0xffffff, 0x5d6a80, 0x2a3144, 0x2b3650, 0x3b465e, 0x44506a, 0x1a2336, 0x5f7399, 150 };
const ui_pal ui_bright = { 0xf1f3f8, 0xffffff, 0x2f6df0, 0x1a2233, 0x66728c, 0x3d80ff, 0x2a62d8, 0xffffff, 0xdbe6ff, 0xd3d9e5, 0x1d4fc0, 0xffffff, 0xdbe6ff, 0x1a2233, 0x7a859c, 0xe0a030,
	0xe6eaf2, 0xd5dbe7, 0x1a2233, 0x2f6df0, 0xffffff, 0xaab6cf, 0x3d80ff, 0x2f6df0, 0x1a2233, 0xaab2c2, 0xdfe4ee, 0xe3e8f1, 0xb9c1d2, 0x8fa0c4, 0xe1e6ef, 0x9aa8c6, 110 };
const ui_pal *ui_p = &ui_dark;
void ui_set_theme(int bright) { ui_p = bright ? &ui_bright : &ui_dark; }

/* fstep: 0 = default for the screen, 1 small (6x13), 2 medium (10x21), 3 large (12x24); the default is the file manager's 8x16 (6x13 on a screen under 200 wide).
   Same fonts as fpfm: no bold, so emphasis is by colour; secondary text is one step smaller. */
void ui_theme_init(ui_theme *t, int w, int h, int row_h, int fstep) {
	int big = w >= 200 && h >= 240, auto_h, st = fstep == 1 ? 0 : fstep == 2 ? 2 : fstep == 3 ? 3 : (w >= 200 ? 1 : 0);
	t->w = w; t->h = h; t->pad = big ? 8 : 5;
	t->f_body = t->f_bold = t->f_title = st; t->f_small = st > 0 ? st - 1 : 0;
	t->hdr_h = gd_font_h(t->f_title) + (big ? 12 : 8);
	t->bar_h = gd_font_h(t->f_body) + (big ? 12 : 8);
	auto_h = big ? 46 : 30;
	{ int need = gd_font_h(t->f_bold) + gd_font_h(t->f_small) + (big ? 16 : 10); if (need > auto_h) auto_h = need; }
	t->row_h = row_h > 0 ? row_h : auto_h;
	t->icon = t->row_h - (big ? 10 : 6);
}

/* Text marquee: the highlighted row scrolls when its text is wider than the box. The program around sets the speed (pixels per
   second, 0 = off) and keeps ui_marq_now / ui_marq_t0 (time of the last key); ui_marq_need tells it that a redraw is wanted soon. */
int ui_marq_speed; uint32_t ui_marq_now, ui_marq_t0; int ui_marq_need;
int gd_text_m(gd_t *g, int font, int x, int y, int maxw, const char *s, uint32_t c, int on) {
	int tw, ov, off, sx0, sy0, sx1, sy1;
	if (!on || !ui_marq_speed || (tw = gd_text_w(font, s)) <= maxw) return gd_text_fit(g, font, x, y, maxw, s, c);
	ov = tw - maxw; ui_marq_need = 1;
	{ uint32_t el = ui_marq_now - ui_marq_t0; uint32_t cyc = (uint32_t)(ov + 24);
	  if (el < 600) off = 0; else { uint32_t px = (el - 600) * (uint32_t)ui_marq_speed / 1000; px %= cyc + (uint32_t)(ui_marq_speed * 6 / 10); off = px > (uint32_t)ov ? ov : (int)px; } }
	sx0 = g->cx0; sy0 = g->cy0; sx1 = g->cx1; sy1 = g->cy1;
	if (x > g->cx0) g->cx0 = x; if (x + maxw < g->cx1) g->cx1 = x + maxw;
	gd_text(g, font, x - off, y, s, c);
	g->cx0 = sx0; g->cy0 = sy0; g->cx1 = sx1; g->cy1 = sy1;
	return maxw;
}
/* centred; scrolls when on and wider than maxw */
int gd_text_mc(gd_t *g, int font, int cx, int y, int maxw, const char *s, uint32_t c, int on) {
	int w = gd_text_w(font, s);
	if (w <= maxw) return gd_text(g, font, cx - w / 2, y, s, c);
	return gd_text_m(g, font, cx - maxw / 2, y, maxw, s, c, on);
}
void ui_clear(gd_t *g) { gd_unclip(g); gd_rect(g, 0, 0, g->w, g->h, UI_BG); }
void ui_header(gd_t *g, const ui_theme *t, const char *title, const char *right) {
	int ty = (t->hdr_h - gd_font_h(t->f_title)) / 2;
	gd_vgrad(g, 0, 0, t->w, t->hdr_h, ui_p->hdr0, ui_p->hdr1);
	gd_rect(g, 0, t->hdr_h - 1, t->w, 1, ui_p->hdr1);
	if (right) { int rw = gd_text_w(t->f_small, right); gd_text(g, t->f_small, t->w - rw - t->pad, (t->hdr_h - gd_font_h(t->f_small)) / 2, right, ui_p->hdr_dim); gd_text_m(g, t->f_title, t->pad, ty, t->w - rw - t->pad * 3, title, ui_p->hdr_txt, 1); }
	else gd_text_m(g, t->f_title, t->pad, ty, t->w - t->pad * 2, title, ui_p->hdr_txt, 1);
}
void ui_softbar(gd_t *g, const ui_theme *t, const char *l, const char *c, const char *r) {
	int y = t->h - t->bar_h, ty = y + (t->bar_h - gd_font_h(t->f_body)) / 2 + 0, cw = c ? t->w / 3 : t->w / 2 - t->pad;
	gd_vgrad(g, 0, y, t->w, t->bar_h, ui_p->bar0, ui_p->bar1);
	gd_rect(g, 0, y, t->w, 1, UI_LINE);
	if (l) gd_text_fit(g, t->f_body, t->pad, ty, cw, l, ui_p->bar_txt);
	if (c) gd_text_c(g, t->f_body, t->w / 2, ty, cw, c, ui_p->bar_acc);
	if (r) { int rw = gd_text_w(t->f_body, r); if (rw > cw) rw = cw; gd_text_fit(g, t->f_body, t->w - t->pad - rw, ty, cw, r, ui_p->bar_txt); }
}
static int view_h(const ui_theme *t) { return t->h - t->hdr_h - t->bar_h; }
static void scrollbar(gd_t *g, const ui_theme *t, int n, int per, int top) {
	int vh = view_h(t) - 4, th, ty;
	if (n <= per) return;
	th = vh * per / n; if (th < 10) th = 10;
	ty = t->hdr_h + 2 + (vh - th) * top / (n - per);
	gd_rrect(g, t->w - 4, t->hdr_h + 2, 3, vh, 1, ui_p->scr_bg);
	gd_rrect(g, t->w - 4, ty, 3, th, 1, ui_p->scr_fg);
}
static void icon_box(gd_t *g, const ui_item *it, int x, int y, int s) {
	if (it->icon) gd_image(g, x, y, s, s, it->icon, it->alpha, it->iw, it->ih);
	else {      /* no icon file: a tile in a colour taken from the name, with its first letter */
		char b[2] = { it->name[0] ? it->name[0] : '?', 0 };
		int f = s >= 40 ? 5 : s >= 28 ? 4 : 3;
		gd_rrect(g, x, y, s, s, s / 6, it->tint ? it->tint : ui_p->tile);
		gd_text(g, f, x + (s - gd_text_w(f, b)) / 2, y + (s - gd_font_h(f)) / 2, b, 0xffffff);
	}
}
void ui_list(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top, int with_sub) {
	int per = view_h(t) / t->row_h, i, x = t->pad, w = t->w - t->pad * 2 - 3;
	gd_clip(g, 0, t->hdr_h, t->w, view_h(t));
	for (i = 0; i < per && top + i < n; i++) {
		const ui_item *m = &it[top + i]; int y = t->hdr_h + 3 + i * t->row_h, h = t->row_h - 3, on = top + i == sel;
		int tx = x + 4 + t->icon + 8, vw = m->ver[0] ? gd_text_w(t->f_small, m->ver) + 6 : 0;
		gd_rrect(g, x, y, w, h, 7, on ? UI_ACC : UI_CARD);
		if (on) gd_rframe(g, x, y, w, h, 7, ui_p->sel_frame); else gd_rframe(g, x, y, w, h, 7, ui_p->line);
		icon_box(g, m, x + 4, y + (h - (t->icon - 4)) / 2, t->icon - 4);
		if (m->ver[0]) gd_text(g, t->f_small, x + w - vw + 2 - 4, y + (h - gd_font_h(t->f_small)) / 2, m->ver, on ? ui_p->on_sel_dim : UI_DIM);
		if (with_sub && m->sub[0] && h >= gd_font_h(t->f_bold) + gd_font_h(t->f_small) + 4) {
			int ny = y + (h - gd_font_h(t->f_bold) - gd_font_h(t->f_small) - 1) / 2;
			gd_text_m(g, t->f_bold, tx, ny, x + w - tx - vw - 4, m->name, on ? ui_p->on_sel : m->proper ? ui_p->name : ui_p->name_part, on);
			gd_text_m(g, t->f_small, tx, ny + gd_font_h(t->f_bold) + 1, x + w - tx - vw - 4, m->sub, on ? ui_p->on_sel_dim : UI_DIM, on);
		} else gd_text_m(g, t->f_bold, tx, y + (h - gd_font_h(t->f_bold)) / 2, x + w - tx - vw - 4, m->name, on ? ui_p->on_sel : m->proper ? ui_p->name : ui_p->name_part, on);
	}
	gd_unclip(g); scrollbar(g, t, n, per, top);
}
void ui_plain_list(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top) {
	int rh = gd_font_h(t->f_body) + 10, per = view_h(t) / rh, i, x = t->pad, w = t->w - t->pad * 2 - 3;
	gd_clip(g, 0, t->hdr_h, t->w, view_h(t));
	for (i = 0; i < per && top + i < n; i++) {
		int y = t->hdr_h + 3 + i * rh, on = top + i == sel, fs = rh - 8;
		gd_rrect(g, x, y, w, rh - 2, 6, on ? UI_ACC : UI_CARD);
		if (!on) gd_rframe(g, x, y, w, rh - 2, 6, ui_p->line);
		if (!it[top + i].dir) {      /* a file: page with a folded corner */
			int px = x + 6, py = y + (rh - 2 - fs) / 2;
			gd_rrect(g, px, py, fs * 3 / 4 + 2, fs, 2, on ? 0xcfe0ff : 0x8fa0c4);
			gd_rect(g, px + 3, py + fs / 3, fs * 3 / 4 - 4, 1, on ? UI_ACC : 0xffffff); gd_rect(g, px + 3, py + fs / 2, fs * 3 / 4 - 4, 1, on ? UI_ACC : 0xffffff);
			gd_text_m(g, t->f_body, x + fs + 12, y + (rh - 2 - gd_font_h(t->f_body)) / 2, w - fs - 18, it[top + i].name, on ? ui_p->on_sel : ui_p->name, on);
			continue;
		}
		gd_rrect(g, x + 5, y + (rh - 2 - fs * 3 / 4) / 2 + fs / 8, fs, fs * 3 / 4, 2, on ? 0xcfe0ff : ui_p->folder);          /* folder symbol */
		gd_rrect(g, x + 5, y + (rh - 2 - fs * 3 / 4) / 2, fs / 2, fs / 4, 2, on ? 0xcfe0ff : ui_p->folder);
		gd_text_m(g, t->f_body, x + fs + 12, y + (rh - 2 - gd_font_h(t->f_body)) / 2, w - fs - 18, it[top + i].name, on ? ui_p->on_sel : ui_p->name, on);
	}
	gd_unclip(g); scrollbar(g, t, n, per, top);
}
void ui_grid(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top, int cols, int rows) {
	int cw = (t->w - 2) / cols, ch = (view_h(t) - 2) / rows, lab = gd_font_h(t->f_small) + 3, isz = ch - lab - 10, i;
	if (isz > cw - 14) isz = cw - 14;
	gd_clip(g, 0, t->hdr_h, t->w, view_h(t));
	for (i = 0; i < cols * rows && (top + i) < n; i++) {
		const ui_item *m = &it[top + i]; int cx = 1 + (i % cols) * cw, cy = t->hdr_h + 2 + (i / cols) * ch, on = top + i == sel;
		gd_rrect(g, cx + 2, cy + 1, cw - 4, ch - 3, 8, on ? UI_ACC : UI_CARD);
		gd_rframe(g, cx + 2, cy + 1, cw - 4, ch - 3, 8, on ? ui_p->sel_frame : ui_p->line);
		icon_box(g, m, cx + (cw - isz) / 2, cy + 5, isz);
		gd_text_mc(g, t->f_small, cx + cw / 2, cy + 6 + isz, cw - 8, m->name, on ? ui_p->on_sel : m->proper ? ui_p->name : ui_p->name_part, on);
	}
	gd_unclip(g);
	{ int per = cols * rows, trows = (n + cols - 1) / cols; if (trows > rows) scrollbar(g, t, trows, rows, top / cols); (void)per; }
}
/* pop-ups can be drawn in two passes: 1 = the box (dim, shadow, frame, title, text), 2 = only the entries or buttons; 0 = everything */
static int pop_pass;
void ui_pass(int p) { pop_pass = p; }
static void dim_screen(gd_t *g) { gd_rect_a(g, 0, 0, g->w, g->h, 0x000000, ui_p->dim_a); }
void ui_popup(gd_t *g, const ui_theme *t, const char *title, const char *const *ent, const int *en, int n, int sel) {
	int small = t->w < 200, rh = gd_font_h(t->f_body) + (small ? 6 : 9), th = gd_font_h(t->f_bold) + (small ? 6 : 10), mw = gd_text_w(t->f_bold, title), i, w, h, x, y, vis, top = 0;
	for (i = 0; i < n; i++) { int tw = gd_text_w(t->f_body, ent[i]); if (tw > mw) mw = tw; }
	w = mw + 36; if (w > t->w - 12) w = t->w - 12; if (w < t->w / 2) w = t->w / 2;
	vis = (t->h - 2 * t->bar_h - 6 - th - 8) / rh; if (vis < 1) vis = 1; if (vis > n) vis = n;
	if (n > vis) { top = sel - vis / 2; if (top < 0) top = 0; if (top > n - vis) top = n - vis; }
	h = th + vis * rh + 8;
	x = (t->w - w) / 2; y = (t->h - h) / 2;
	if (pop_pass != 2) {
	dim_screen(g);
	gd_shadow(g, x, y, w, h, 9, 5);
	gd_rrect(g, x, y, w, h, 9, ui_p->pop_bg);
	gd_rframe(g, x, y, w, h, 9, ui_p->pop_frame);
	gd_clip(g, x, y, w, h);
	gd_vgrad(g, x, y, w, th, ui_p->pop_t0, ui_p->pop_t1);
	gd_rect(g, x, y + th - 1, w, 1, ui_p->pop_frame);
	gd_text_c(g, t->f_bold, x + w / 2, y + 5, w - 12, title, 0xffffff);
	gd_unclip(g);
	}
	if (pop_pass == 1) return;
	gd_clip(g, x, y, w, h);
	for (i = 0; i < vis; i++) {
		int k = top + i, ry = y + th + 4 + i * rh, on = k == sel, ok = !en || en[k];
		if (on) gd_rrect(g, x + 4, ry, w - 8, rh - 1, 6, ok ? UI_ACC : ui_p->pop_off_sel);
		gd_text_m(g, t->f_body, x + 14, ry + (rh - 1 - gd_font_h(t->f_body)) / 2, w - 28, ent[k], !ok ? ui_p->pop_off : on ? 0xffffff : ui_p->pop_txt, on);
	}
	if (n > vis) {      /* more entries than fit: a thin bar on the right */
		int bh = vis * rh, th2 = bh * vis / n; if (th2 < 8) th2 = 8;
		gd_rrect(g, x + w - 5, y + th + 4 + (bh - th2) * top / (n - vis), 3, th2, 1, 0x7a8cb0);
	}
	gd_unclip(g);
}
static int wrap_lines(gd_t *g, int font, int x, int y, int w, const char *s, uint32_t col, int draw) {
	int lines = 0; char ln[120]; int ln_n = 0, lw = 0;
	const char *p = s;
	for (;;) {
		const char *e = p; int ww;
		char word[64]; int wn = 0;
		while (*e && *e != ' ' && *e != '\n' && wn < 62) word[wn++] = *e++;
		word[wn] = 0; ww = gd_text_w(font, word);
		if (ln_n && lw + gd_text_w(font, " ") + ww > w) {
			ln[ln_n] = 0; if (draw) gd_text(g, font, x, y + lines * (gd_font_h(font) + 2), ln, col); lines++; ln_n = 0; lw = 0;
		}
		if (ln_n) { ln[ln_n++] = ' '; lw += gd_text_w(font, " "); }
		memcpy(ln + ln_n, word, wn); ln_n += wn; lw += ww;
		if (*e == '\n') { ln[ln_n] = 0; if (draw) gd_text(g, font, x, y + lines * (gd_font_h(font) + 2), ln, col); lines++; ln_n = 0; lw = 0; }
		if (!*e) break;
		p = e + 1;
	}
	if (ln_n) { ln[ln_n] = 0; if (draw) gd_text(g, font, x, y + lines * (gd_font_h(font) + 2), ln, col); lines++; }
	return lines;
}
void ui_dialog(gd_t *g, const ui_theme *t, const char *title, const char *msg, const char *const *btn, int nb, int sel) {
	int small = t->w < 200, w = t->w - (small ? 8 : 16), th = gd_font_h(t->f_bold) + (small ? 6 : 10), bh = gd_font_h(t->f_body) + (small ? 6 : 10), ml = wrap_lines(g, t->f_body, 0, 0, w - 20, msg, 0, 0);
	int mh = ml * (gd_font_h(t->f_body) + 2), vert = nb > 2 || (t->w < 200 && nb > 1 && t->w < 140), h, x, y, i;
	h = th + mh + 12 + (vert ? nb * (bh + 3) : bh + 3) + 6;
	x = (t->w - w) / 2; y = (t->h - h) / 2; if (y < 2) y = 2;
	if (pop_pass != 2) {
	dim_screen(g);
	gd_shadow(g, x, y, w, h, 9, 5);
	gd_rrect(g, x, y, w, h, 9, ui_p->pop_bg); gd_rframe(g, x, y, w, h, 9, ui_p->pop_frame);
	gd_clip(g, x, y, w, h);
	gd_vgrad(g, x, y, w, th, ui_p->pop_t0, ui_p->pop_t1); gd_rect(g, x, y + th - 1, w, 1, ui_p->pop_frame);
	gd_text_c(g, t->f_bold, x + w / 2, y + 5, w - 12, title, 0xffffff);
	wrap_lines(g, t->f_body, x + 10, y + th + 6, w - 20, msg, ui_p->pop_txt, 1);
	gd_unclip(g);
	}
	if (pop_pass == 1) return;
	gd_clip(g, x, y, w, h);
	for (i = 0; i < nb; i++) {
		int bw = vert ? w - 20 : (w - 20 - (nb - 1) * 6) / nb, bx = vert ? x + 10 : x + 10 + i * (bw + 6), by = vert ? y + th + mh + 12 + i * (bh + 3) : y + th + mh + 12;
		gd_rrect(g, bx, by, bw, bh, 6, i == sel ? UI_ACC : ui_p->btn);
		if (i == sel) gd_rframe(g, bx, by, bw, bh, 6, ui_p->sel_frame);
		gd_text_c(g, t->f_body, bx + bw / 2, by + (bh - gd_font_h(t->f_body)) / 2, bw - 8, btn[i], i == sel ? 0xffffff : ui_p->pop_txt);
	}
	gd_unclip(g);
}
static void sw_draw(gd_t *g, int x, int y, int on, int sel) {          /* switch */
	gd_rrect(g, x, y, 26, 14, 7, on ? UI_GREEN : ui_p->sw_off);
	gd_rrect(g, on ? x + 14 : x + 2, y + 2, 10, 10, 5, 0xffffff);
	(void)sel;
}
void ui_rows(gd_t *g, const ui_theme *t, const ui_row *r, int n, int sel, int top) {
	int rh = gd_font_h(t->f_body) + gd_font_h(t->f_small) + 10, per = view_h(t) / rh, i, x = t->pad, w = t->w - t->pad * 2 - 3;
	gd_clip(g, 0, t->hdr_h, t->w, view_h(t));
	for (i = 0; i < per && top + i < n; i++) {
		const ui_row *q = &r[top + i]; int y = t->hdr_h + 3 + i * rh, on = top + i == sel, vx;
		gd_rrect(g, x, y, w, rh - 3, 7, on ? UI_ACC : UI_CARD);
		if (!on) gd_rframe(g, x, y, w, rh - 3, 7, ui_p->line);
		gd_text_m(g, t->f_bold, x + 8, y + 3, w - 50, q->label, on ? ui_p->on_sel : ui_p->name, on);
		vx = x + 8;
		if (q->kind == 1) sw_draw(g, x + w - 34, y + (rh - 3 - 14) / 2, q->value[0] == '1', on);
		else if (q->kind == 2) gd_text(g, t->f_bold, x + w - 14, y + (rh - 3 - gd_font_h(t->f_bold)) / 2, ">", on ? ui_p->on_sel : UI_DIM);
		if (q->kind != 2 && q->kind != 1) gd_text_m(g, t->f_small, vx, y + 5 + gd_font_h(t->f_bold), w - 16, q->value, on ? ui_p->on_sel_dim : UI_DIM, on);
		else if (q->kind == 1) gd_text_m(g, t->f_small, vx, y + 5 + gd_font_h(t->f_bold), w - 50, q->value[0] == '1' ? "On" : "Off", on ? ui_p->on_sel_dim : UI_DIM, on);
	}
	gd_unclip(g); scrollbar(g, t, n, per, top);
}
/* one line per statistic: label left, value right; top = first visible line, xo = horizontal scroll. The content is as wide as the widest
   "label  value" line (at least the screen), so nothing overlaps; scroll bars show when it does not all fit. */
int ui_stats_per(const ui_theme *t) { return (view_h(t) - 6 - 8) / (gd_font_h(t->f_body) + 6); }
int ui_stats_width(const ui_theme *t, const ui_row *r, int n) {
	int i, w = t->w - t->pad * 2 - 6, cw = gd_text_w(t->f_body, "W");
	for (i = 0; i < n; i++) { int lw = gd_text_w(t->f_body, r[i].label) + gd_text_w(t->f_body, r[i].value) + cw * 2; if (lw > w) w = lw; }
	return w;
}
void ui_stats(gd_t *g, const ui_theme *t, const ui_row *r, int n, int top, int xo) {
	int lh = gd_font_h(t->f_body) + 6, per = ui_stats_per(t), i, x = t->pad + 2 - xo, cwid = ui_stats_width(t, r, n), vh = view_h(t) - 8;
	gd_clip(g, 0, t->hdr_h, t->w - 5, vh + 8);
	for (i = 0; i < per && top + i < n; i++) {
		int y = t->hdr_h + 5 + i * lh, vw = gd_text_w(t->f_body, r[top + i].value);
		gd_text(g, t->f_body, x, y, r[top + i].label, UI_DIM);
		gd_text(g, t->f_body, x + cwid - vw, y, r[top + i].value, UI_TXT);
		gd_rect(g, x, y + lh - 3, cwid, 1, UI_LINE);
	}
	gd_unclip(g); scrollbar(g, t, n, per, top);
	{ int vis = t->w - t->pad * 2 - 6;     /* horizontal bar along the bottom of the view */
	  if (cwid > vis) { int by = t->h - t->bar_h - 6, bl = vis * vis / cwid; if (bl < 12) bl = 12;
		gd_rect(g, t->pad, by + 2, vis, 2, UI_LINE); gd_rect(g, t->pad + (vis - bl) * xo / (cwid - vis), by + 1, bl, 4, UI_ACC); } }
}
void ui_props(gd_t *g, const ui_theme *t, const ui_row *r, int n, int top) {
	int y = t->hdr_h + 6 - top, i, x = t->pad + 2, w = t->w - t->pad * 2 - 6;
	gd_clip(g, 0, t->hdr_h, t->w, view_h(t));
	for (i = 0; i < n; i++) {
		int lines = wrap_lines(g, t->f_body, 0, 0, w, r[i].value, 0, 0);
		gd_text(g, t->f_small, x, y, r[i].label, UI_ACC);
		y += gd_font_h(t->f_small) + 1;
		wrap_lines(g, t->f_body, x, y, w, r[i].value, UI_TXT, 1);
		y += lines * (gd_font_h(t->f_body) + 2) + 6;
		if (i + 1 < n) gd_rect(g, x, y - 3, w, 1, UI_LINE);
	}
	gd_unclip(g);
}
