#include <string.h>
#include <stdio.h>
#include "gui_ui.h"

void ui_theme_init(ui_theme *t, int w, int h, int row_h) {
	int big = w >= 200 && h >= 240;
	t->w = w; t->h = h; t->pad = big ? 8 : 5;
	t->f_body = big ? 1 : 0; t->f_bold = big ? 4 : 3; t->f_small = 0; t->f_title = big ? 4 : 3;
	t->hdr_h = gd_font_h(t->f_title) + (big ? 12 : 8);
	t->bar_h = gd_font_h(t->f_small) + (big ? 12 : 8);
	t->row_h = row_h > 0 ? row_h : (big ? 46 : 30);
	t->icon = t->row_h - (big ? 10 : 6);
}
void ui_clear(gd_t *g) { gd_unclip(g); gd_rect(g, 0, 0, g->w, g->h, UI_BG); }
void ui_header(gd_t *g, const ui_theme *t, const char *title, const char *right) {
	int ty = (t->hdr_h - gd_font_h(t->f_title)) / 2;
	gd_vgrad(g, 0, 0, t->w, t->hdr_h, UI_HDR0, UI_HDR1);
	gd_rect(g, 0, t->hdr_h - 1, t->w, 1, UI_LINE);
	if (right) { int rw = gd_text_w(t->f_small, right); gd_text(g, t->f_small, t->w - rw - t->pad, (t->hdr_h - gd_font_h(t->f_small)) / 2, right, UI_DIM); gd_text_fit(g, t->f_title, t->pad, ty, t->w - rw - t->pad * 3, title, UI_TXT); }
	else gd_text_fit(g, t->f_title, t->pad, ty, t->w - t->pad * 2, title, UI_TXT);
}
void ui_softbar(gd_t *g, const ui_theme *t, const char *l, const char *c, const char *r) {
	int y = t->h - t->bar_h, ty = y + (t->bar_h - gd_font_h(t->f_small)) / 2 + 0, cw = t->w / 3;
	gd_vgrad(g, 0, y, t->w, t->bar_h, UI_HDR1, 0x0a0e17);
	gd_rect(g, 0, y, t->w, 1, UI_LINE);
	if (l) gd_text_fit(g, t->f_small, t->pad, ty, cw, l, UI_TXT);
	if (c) gd_text_c(g, t->f_small, t->w / 2, ty, cw, c, UI_ACC);
	if (r) { int rw = gd_text_w(t->f_small, r); if (rw > cw) rw = cw; gd_text_fit(g, t->f_small, t->w - t->pad - rw, ty, cw, r, UI_TXT); }
}
static int view_h(const ui_theme *t) { return t->h - t->hdr_h - t->bar_h; }
static void scrollbar(gd_t *g, const ui_theme *t, int n, int per, int top) {
	int vh = view_h(t) - 4, th, ty;
	if (n <= per) return;
	th = vh * per / n; if (th < 10) th = 10;
	ty = t->hdr_h + 2 + (vh - th) * top / (n - per);
	gd_rrect(g, t->w - 4, t->hdr_h + 2, 3, vh, 1, 0x1a2336);
	gd_rrect(g, t->w - 4, ty, 3, th, 1, 0x5f7399);
}
static void icon_box(gd_t *g, const ui_item *it, int x, int y, int s) {
	if (it->icon) gd_image(g, x, y, s, s, it->icon, NULL, it->iw, it->ih);
	else {      /* no icon file: a tile in a colour taken from the name, with its first letter */
		char b[2] = { it->name[0] ? it->name[0] : '?', 0 };
		int f = s >= 40 ? 5 : s >= 28 ? 4 : 3;
		gd_rrect(g, x, y, s, s, s / 6, it->tint ? it->tint : 0x44506a);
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
		if (on) gd_rframe(g, x, y, w, h, 7, 0x7fa6ff);
		icon_box(g, m, x + 4, y + (h - (t->icon - 4)) / 2, t->icon - 4);
		if (m->ver[0]) gd_text(g, t->f_small, x + w - vw + 2 - 4, y + (h - gd_font_h(t->f_small)) / 2, m->ver, on ? 0xdde8ff : UI_DIM);
		if (with_sub && m->sub[0] && h >= gd_font_h(t->f_bold) + gd_font_h(t->f_small) + 4) {
			int ny = y + (h - gd_font_h(t->f_bold) - gd_font_h(t->f_small) - 1) / 2;
			gd_text_fit(g, t->f_bold, tx, ny, x + w - tx - vw - 4, m->name, m->proper ? 0xffffff : 0xa9b4c8);
			gd_text_fit(g, t->f_small, tx, ny + gd_font_h(t->f_bold) + 1, x + w - tx - vw - 4, m->sub, on ? 0xc4d6ff : UI_DIM);
		} else gd_text_fit(g, t->f_bold, tx, y + (h - gd_font_h(t->f_bold)) / 2, x + w - tx - vw - 4, m->name, m->proper ? 0xffffff : 0xa9b4c8);
	}
	gd_unclip(g); scrollbar(g, t, n, per, top);
}
void ui_plain_list(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top) {
	int rh = gd_font_h(t->f_body) + 10, per = view_h(t) / rh, i, x = t->pad, w = t->w - t->pad * 2 - 3;
	gd_clip(g, 0, t->hdr_h, t->w, view_h(t));
	for (i = 0; i < per && top + i < n; i++) {
		int y = t->hdr_h + 3 + i * rh, on = top + i == sel, fs = rh - 8;
		gd_rrect(g, x, y, w, rh - 2, 6, on ? UI_ACC : UI_CARD);
		gd_rrect(g, x + 5, y + (rh - 2 - fs * 3 / 4) / 2 + fs / 8, fs, fs * 3 / 4, 2, on ? 0xcfe0ff : 0xd9a441);          /* folder symbol */
		gd_rrect(g, x + 5, y + (rh - 2 - fs * 3 / 4) / 2, fs / 2, fs / 4, 2, on ? 0xcfe0ff : 0xd9a441);
		gd_text_fit(g, t->f_body, x + fs + 12, y + (rh - 2 - gd_font_h(t->f_body)) / 2, w - fs - 18, it[top + i].name, 0xffffff);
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
		if (on) gd_rframe(g, cx + 2, cy + 1, cw - 4, ch - 3, 8, 0x7fa6ff);
		icon_box(g, m, cx + (cw - isz) / 2, cy + 5, isz);
		gd_text_c(g, t->f_small, cx + cw / 2, cy + 6 + isz, cw - 8, m->name, m->proper ? 0xffffff : 0xa9b4c8);
	}
	gd_unclip(g);
	{ int per = cols * rows, trows = (n + cols - 1) / cols; if (trows > rows) scrollbar(g, t, trows, rows, top / cols); (void)per; }
}
static void dim_screen(gd_t *g) { gd_rect_a(g, 0, 0, g->w, g->h, 0x000000, 150); }
void ui_popup(gd_t *g, const ui_theme *t, const char *title, const char *const *ent, const int *en, int n, int sel) {
	int small = t->w < 200, rh = gd_font_h(t->f_body) + (small ? 6 : 9), th = gd_font_h(t->f_bold) + (small ? 6 : 10), mw = gd_text_w(t->f_bold, title), i, w, h, x, y, vis, top = 0;
	for (i = 0; i < n; i++) { int tw = gd_text_w(t->f_body, ent[i]); if (tw > mw) mw = tw; }
	w = mw + 36; if (w > t->w - 12) w = t->w - 12; if (w < t->w / 2) w = t->w / 2;
	vis = (t->h - 6 - th - 8) / rh; if (vis > n) vis = n;
	if (n > vis) { top = sel - vis / 2; if (top < 0) top = 0; if (top > n - vis) top = n - vis; }
	h = th + vis * rh + 8;
	x = (t->w - w) / 2; y = (t->h - h) / 2;
	dim_screen(g);
	gd_shadow(g, x, y, w, h, 9, 5);
	gd_rrect(g, x, y, w, h, 9, 0x1a2234);
	gd_rframe(g, x, y, w, h, 9, 0x3a4a6c);
	gd_clip(g, x, y, w, h);
	gd_vgrad(g, x, y, w, th, 0x2a3d63, 0x1e2d4b);
	gd_rect(g, x, y + th - 1, w, 1, 0x3a4a6c);
	gd_text_c(g, t->f_bold, x + w / 2, y + 5, w - 12, title, 0xffffff);
	for (i = 0; i < vis; i++) {
		int k = top + i, ry = y + th + 4 + i * rh, on = k == sel, ok = !en || en[k];
		if (on) gd_rrect(g, x + 4, ry, w - 8, rh - 1, 6, ok ? UI_ACC : 0x2a3144);
		gd_text_fit(g, t->f_body, x + 14, ry + (rh - 1 - gd_font_h(t->f_body)) / 2, w - 28, ent[k], ok ? 0xffffff : 0x5d6a80);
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
	dim_screen(g);
	gd_shadow(g, x, y, w, h, 9, 5);
	gd_rrect(g, x, y, w, h, 9, 0x1a2234); gd_rframe(g, x, y, w, h, 9, 0x3a4a6c);
	gd_clip(g, x, y, w, h);
	gd_vgrad(g, x, y, w, th, 0x2a3d63, 0x1e2d4b); gd_rect(g, x, y + th - 1, w, 1, 0x3a4a6c);
	gd_text_c(g, t->f_bold, x + w / 2, y + 5, w - 12, title, 0xffffff);
	wrap_lines(g, t->f_body, x + 10, y + th + 6, w - 20, msg, UI_TXT, 1);
	for (i = 0; i < nb; i++) {
		int bw = vert ? w - 20 : (w - 20 - (nb - 1) * 6) / nb, bx = vert ? x + 10 : x + 10 + i * (bw + 6), by = vert ? y + th + mh + 12 + i * (bh + 3) : y + th + mh + 12;
		gd_rrect(g, bx, by, bw, bh, 6, i == sel ? UI_ACC : 0x2b3650);
		if (i == sel) gd_rframe(g, bx, by, bw, bh, 6, 0x7fa6ff);
		gd_text_c(g, t->f_body, bx + bw / 2, by + (bh - gd_font_h(t->f_body)) / 2, bw - 8, btn[i], 0xffffff);
	}
	gd_unclip(g);
}
static void sw_draw(gd_t *g, int x, int y, int on, int sel) {          /* switch */
	gd_rrect(g, x, y, 26, 14, 7, on ? UI_GREEN : 0x3b465e);
	gd_rrect(g, on ? x + 14 : x + 2, y + 2, 10, 10, 5, 0xffffff);
	(void)sel;
}
void ui_rows(gd_t *g, const ui_theme *t, const ui_row *r, int n, int sel, int top) {
	int rh = gd_font_h(t->f_body) + gd_font_h(t->f_small) + 10, per = view_h(t) / rh, i, x = t->pad, w = t->w - t->pad * 2 - 3;
	gd_clip(g, 0, t->hdr_h, t->w, view_h(t));
	for (i = 0; i < per && top + i < n; i++) {
		const ui_row *q = &r[top + i]; int y = t->hdr_h + 3 + i * rh, on = top + i == sel, vx;
		gd_rrect(g, x, y, w, rh - 3, 7, on ? UI_ACC : UI_CARD);
		gd_text_fit(g, t->f_bold, x + 8, y + 3, w - 50, q->label, 0xffffff);
		vx = x + 8;
		if (q->kind == 1) sw_draw(g, x + w - 34, y + (rh - 3 - 14) / 2, q->value[0] == '1', on);
		else if (q->kind == 2) gd_text(g, t->f_bold, x + w - 14, y + (rh - 3 - gd_font_h(t->f_bold)) / 2, ">", on ? 0xffffff : UI_DIM);
		if (q->kind != 2 && q->kind != 1) gd_text_fit(g, t->f_small, vx, y + 5 + gd_font_h(t->f_bold), w - 16, q->value, on ? 0xc4d6ff : UI_DIM);
		else if (q->kind == 1) gd_text_fit(g, t->f_small, vx, y + 5 + gd_font_h(t->f_bold), w - 50, q->value[0] == '1' ? "On" : "Off", on ? 0xc4d6ff : UI_DIM);
	}
	gd_unclip(g); scrollbar(g, t, n, per, top);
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
