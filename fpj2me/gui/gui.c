/* fpjvm GUI: list of the installed MIDlets (the game data folders), launcher, per-game settings.
   Started with -gui; never loaded otherwise. Draws with gdraw.c / gui_ui.c into the LCD buffer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gui_env.h"
#include "gui_ui.h"
#include "guiutil.h"
#include "../../fpfm/fs.h"
#define malloc(n) gui_malloc(n)
#define calloc(n, m) gui_calloc(n, m)
#define free(p) gui_free(p)

enum { K_DIAL = 1, K_UP = 4, K_DOWN = 5, K_LEFT = 6, K_RIGHT = 7, K_LSOFT = 8, K_RSOFT = 9, K_OK = 0x0d, K_STAR = 0x2a, K_HASH = 0x23, KEY_LONG = 0x100 };

/* ------------------------------------------------------------------ options */
enum { T_BOOL, T_NUM, T_ENUM, T_TEXT };
typedef struct { const char *key, *label; int type; const char *choices; int lo, hi; const char *def; int per_game; } gopt;
static const gopt jvm_opts[] = {
	{ "midlet_resolution", "Game screen size", T_TEXT, "auto|128x128|128x160|176x208|176x220|240x320|320x240|360x640", 0, 0, "auto", 1 },
	{ "scale", "Scaling", T_ENUM, "none|fit|integer|stretch", 0, 0, "fit", 1 },
	{ "draw_direction", "Draw direction", T_ENUM, "0|90|180|270", 0, 0, "0", 1 },
	{ "draw_direction_keys", "Turn keys with it", T_ENUM, "auto|0|90|180|270", 0, 0, "auto", 1 },
	{ "fps_limit", "Frame limit", T_TEXT, "auto|0|15|20|25|30|60", 0, 0, "auto", 1 },
	{ "vsync", "Wait for the LCD", T_BOOL, NULL, 0, 1, "1", 1 },
	{ "diagonal_keys", "Diagonal keys", T_BOOL, NULL, 0, 1, "0", 1 },
	{ "heap_kb", "Java heap (KB)", T_TEXT, "auto|512|1024|2048|3072|4096|6144", 0, 0, "auto", 1 },
	{ "meta_kb", "Class memory (KB)", T_TEXT, "auto|256|512|1024|2048", 0, 0, "auto", 1 },
	{ "thread_stack_kb", "Thread stacks (KB)", T_TEXT, "auto|16|32|64|128", 0, 0, "auto", 1 },
	{ "reserve_kb", "Free RAM kept (KB)", T_NUM, NULL, 0, 4096, "384", 1 },
	{ "jazelle", "Jazelle", T_ENUM, "auto|on|loops|off", 0, 0, "auto", 1 },
	{ "jazelle_exclude", "Jazelle exclude", T_TEXT, "", 0, 0, "", 1 },
	{ "m3g_res_div", "3D resolution divider", T_NUM, NULL, 1, 4, "1", 1 },
	{ "m3g_skip_tiny", "3D skip tiny triangles", T_NUM, NULL, 0, 16, "0", 1 },
	{ "m3g_affine", "3D affine textures", T_BOOL, NULL, 0, 1, "0", 1 },
	{ "m3d_all_float", "3D all float", T_BOOL, NULL, 0, 1, "0", 1 },
	{ "app_properties", "Extra properties", T_TEXT, "", 0, 0, "", 1 },
	{ "dump_poly", "Dump 3D (key 0)", T_BOOL, NULL, 0, 1, "0", 1 },
	{ "fps_log", "Log frame rate", T_BOOL, NULL, 0, 1, "0", 1 },
	{ "swap", "Swap file", T_BOOL, NULL, 0, 1, "0", 0 },
	{ "swap_kb", "Swap size (KB)", T_NUM, NULL, 0, 65536, "4096", 0 },
	{ "lcd_resolution", "LCD size", T_TEXT, "auto|128x128|128x160|176x220|240x320|320x240", 0, 0, "auto", 0 },
	{ 0 }
};
enum { V_ALL, V_LIST, V_GRID };      /* GUI option shown in: every view / list view / grid view */
typedef struct { gopt o; int view; } guiopt;
static const guiopt gui_opts[] = {
	{ { "gui_theme", "Theme", T_ENUM, "dark|bright", 0, 0, "dark", 0 }, V_ALL },
	{ { "gui_sort", "Sort by", T_ENUM, "name|folder", 0, 0, "name", 0 }, V_ALL },
	{ { "gui_font", "Font size", T_ENUM, "default|small|medium|large", 0, 0, "default", 0 }, V_ALL },
	{ { "gui_marquee", "Text marquee", T_ENUM, "off|slow|medium|fast", 0, 0, "medium", 0 }, V_ALL },
	{ { "gui_row_h", "Row height", T_NUM, NULL, 24, 90, "0", 0 }, V_LIST },
	{ { "gui_show_jar", "Show jar name", T_BOOL, NULL, 0, 1, "1", 0 }, V_LIST },
	{ { "gui_grid_cols", "Grid columns", T_NUM, NULL, 1, 6, "3", 0 }, V_GRID },
	{ { "gui_grid_rows", "Grid rows", T_NUM, NULL, 1, 6, "3", 0 }, V_GRID },
	{ { "gui_keep", "Keep GUI in memory", T_BOOL, NULL, 0, 1, "0", 0 }, V_ALL },
	{ { 0 } }
};
static const gopt *find_opt(const char *key) {
	for (const gopt *o = jvm_opts; o->key; o++) if (!strcmp(o->key, key)) return o;
	for (const guiopt *o = gui_opts; o->o.key; o++) if (!strcmp(o->o.key, key)) return &o->o;
	return NULL;
}

/* ------------------------------------------------------------------ state */
typedef struct {
	ui_item it; char folder[72]; char jar[200]; int has_mf, has_path, order; uint16_t *icon; uint8_t *ialpha; int isz;
} content;
static gd_t g; static ui_theme th; static int W, H;
static content *ct; static int nct, sel, top;
static int s_view, s_cols, s_rows, s_row_h, s_show_jar, s_sort, s_keep;
static char data_dir[120], cfgp[200], jar_out[220], last_dir[200] = "/";
static int numpad = 1;

static void present(void) { genv_present(); }
static int s_get(const char *k, char *out, int n) { if (gcfg_get(genv_cfg_path(), k, out, n)) return 1; return 0; }
static int s_int(const char *k, int def) { char b[24]; return s_get(k, b, sizeof b) ? atoi(b) : def; }
static void load_settings(void) {
	char b[24];
	ui_set_theme(s_get("gui_theme", b, sizeof b) && !strcmp(b, "bright"));
	s_view = s_get("gui_view", b, sizeof b) ? (!strcmp(b, "grid") ? 1 : !strcmp(b, "folder") ? 2 : 0) : 0;
	s_cols = s_int("gui_grid_cols", W >= 200 ? 3 : 2); s_rows = s_int("gui_grid_rows", W >= 200 ? 3 : 2);
	s_row_h = s_int("gui_row_h", 0); s_show_jar = s_int("gui_show_jar", 1);
	s_keep = s_int("gui_keep", 0);
	s_sort = s_get("gui_sort", b, sizeof b) && !strcmp(b, "folder");
	if (s_cols < 1) s_cols = 1; if (s_cols > 6) s_cols = 6; if (s_rows < 1) s_rows = 1; if (s_rows > 6) s_rows = 6;
	if (s_get("gui_last_dir", last_dir, sizeof last_dir) == 0) strcpy(last_dir, "/");
	{ int fs = 0; if (s_get("gui_font", b, sizeof b)) fs = !strcmp(b, "small") ? 1 : !strcmp(b, "medium") ? 2 : !strcmp(b, "large") ? 3 : 0;
	  ui_marq_speed = 60; if (s_get("gui_marquee", b, sizeof b)) ui_marq_speed = !strcmp(b, "off") ? 0 : !strcmp(b, "slow") ? 30 : !strcmp(b, "fast") ? 110 : 60;
	  ui_theme_init(&th, W, H, s_row_h, fs); }
}

/* ------------------------------------------------------------------ keys */
static int remap(int k) {
	if (numpad) switch (k) { case '2': return K_UP; case '4': return K_LEFT; case '6': return K_RIGHT; case '8': return K_DOWN; case '5': return K_OK; }
	return k;
}
/* Next key press. Arrow keys repeat while held; OK held for half a second comes back with KEY_LONG. */
static int (*idle_fn)(void);     /* set while the main screen waits for a key: loads one icon at a time when nothing is pressed */
static int symkeys;      /* text entry: 1 and * act on release so that a long press can open the symbol grid */
static int get_key(void) {
	static int held, lk, lks, repeating; static uint32_t next_rep, lk_t, last_in;
	static uint32_t tick_t; static int fresh;
	if (held && fresh && !repeating) next_rep = genv_ms() + 350;     /* the first delay counts from after the redraw (not after a marquee tick) */
	fresh = 0;    /* the delay before repeating counts from after the redraw */
	for (;;) {
		int key, down; uint32_t now = genv_ms();
		if (genv_event(&key, &down)) {
			key = remap(key & 0x7fff); last_in = now;     /* (the marquee is restarted only where a key is returned, so that ignored events such as releases leave it running) */
			if (down) {
				if (key == K_OK || (symkeys && (key == '1' || key == K_STAR))) { if (!lk) { lk = key; lks = 1; lk_t = now; } held = 0; }
				else if (key == held) { /* the same key again without a release: not a new press */ }
				else { held = key; repeating = 0; next_rep = now + 380; fresh = 1; ui_marq_t0 = ui_marq_now = now; ui_marq_need = 0; return key; }
			} else {
				if (lk && key == lk) { int w = lks; lk = 0; lks = 0; if (w == 1) { ui_marq_t0 = ui_marq_now = now; ui_marq_need = 0; return key; } continue; }   /* released: a short press, unless the long press was already returned */
				if (key == held) held = 0;
			}
			continue;
		}
		if (lk && lks == 1 && now - lk_t >= (lk == K_OK ? 500u : 600u)) { lks = 2; ui_marq_t0 = ui_marq_now = now; ui_marq_need = 0; return lk | KEY_LONG; }
		if (held >= K_UP && held <= K_RIGHT && now >= next_rep) { next_rep = now + 20; repeating = 1; ui_marq_t0 = ui_marq_now = now; ui_marq_need = 0; return held; }
		if (ui_marq_need && ui_marq_speed && now - tick_t >= 70) { tick_t = now; ui_marq_now = now; ui_marq_need = 0; return 0; }    /* marquee: redraw */
		if (idle_fn && !held && !lk && now - last_in >= 60 && idle_fn()) return 0;
		genv_sleep(8);
	}
}

/* ------------------------------------------------------------------ helpers */
static void sc_screen(void) { uint16_t *fb = genv_fb(&W, &H); gd_init(&g, fb, W, H); }
static const char *base_name(const char *p) { const char *b = p; for (; *p; p++) if (*p == '/' || *p == '\\') b = p + 1; return b; }
static void set_str(char *d, size_t n, const char *s) { snprintf(d, n, "%s", s); }
static char *slurp_file(const char *path, uint32_t *len, uint32_t max) {
	FILE *f = fopen(path, "rb"); char *b; long n;
	if (!f) return NULL;
	fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
	if (n < 0 || (uint32_t)n > max) { fclose(f); return NULL; }
	b = malloc(n + 1); if (!b) { fclose(f); return NULL; }
	n = (long)fread(b, 1, n, f); fclose(f); b[n] = 0; if (len) *len = (uint32_t)n; return b;
}
static void join(char *out, size_t n, const char *a, const char *b) { size_t l = strlen(a); snprintf(out, n, "%s%s%s", a, (l && a[l - 1] == '/') ? "" : "/", b); }
static void trim_slash(char *s) { size_t l = strlen(s); while (l > 1 && s[l - 1] == '/') s[--l] = 0; }
static int cmp_ci(const char *a, const char *b) {
	for (;; a++, b++) { int x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y || !x) return x - y; }
}

/* ------------------------------------------------------------------ modal widgets */
typedef void (*bg_fn)(void);
static void draw_main(void);
/* pop-up list; returns the chosen entry, -1 on Back. */
/* The screen behind a pop-up is drawn once and kept as a picture, so moving in the pop-up only redraws the pop-up. */
static uint16_t *snap_take(bg_fn bg) {
	uint16_t *p = NULL;
	{ if (bg) bg(); p = (p = gui_tmp((size_t)W * H * 2)) ? p : (genv_can_alloc((size_t)W * H * 2 + 98304) ? malloc((size_t)W * H * 2) : NULL); if (p) memcpy(p, g.px, (size_t)W * H * 2); }
	return p;
}
static void snap_show(uint16_t *p, bg_fn bg) { if (p) memcpy(g.px, p, (size_t)W * H * 2); else if (bg) bg(); else ui_clear(&g); }
static int choose(bg_fn bg, const char *title, const char *const *ent, const int *en, int n, int sel0) {
	int s = sel0, res = -2, ps = 0; uint16_t *sn = snap_take(bg);
	if (sn) {      /* the box itself (dimming, shadow, frame, title) is drawn once too; each key only redraws the entries */
		ui_pass(1); ui_popup(&g, &th, title, ent, en, n, s); ui_pass(0); ui_softbar(&g, &th, "Select", NULL, "Back");
		memcpy(sn, g.px, (size_t)W * H * 2); ps = 2;
	}
	for (;;) {
		int k;
		snap_show(sn, bg);
		ui_pass(ps); ui_popup(&g, &th, title, ent, en, n, s); ui_pass(0); if (!sn) ui_softbar(&g, &th, "Select", NULL, "Back"); present();
		k = get_key();
		if (k == K_UP) s = (s + n - 1) % n;
		else if (k == K_DOWN) s = (s + 1) % n;
		else if (k == K_OK || k == K_LSOFT || k == (K_OK | KEY_LONG)) { if (!en || en[s]) { res = s; break; } }
		else if (k == K_RSOFT) { res = -1; break; }
	}
	free(sn); return res;
}
/* message with buttons; returns the pressed button or -1 on Back */
static int dialog(bg_fn bg, const char *title, const char *msg, const char *const *btn, int nb, int sel0) {
	int s = sel0, res = -2, ps = 0; uint16_t *sn = snap_take(bg);
	if (sn) {
		ui_pass(1); ui_dialog(&g, &th, title, msg, btn, nb, s); ui_pass(0); ui_softbar(&g, &th, "Select", NULL, "Back");
		memcpy(sn, g.px, (size_t)W * H * 2); ps = 2;
	}
	for (;;) {
		int k;
		snap_show(sn, bg);
		ui_pass(ps); ui_dialog(&g, &th, title, msg, btn, nb, s); ui_pass(0); if (!sn) ui_softbar(&g, &th, "Select", NULL, "Back"); present();
		k = get_key();
		if (k == K_UP || k == K_LEFT) s = (s + nb - 1) % nb;
		else if (k == K_DOWN || k == K_RIGHT) s = (s + 1) % nb;
		else if (k == K_OK || k == K_LSOFT) { res = s; break; }
		else if (k == K_RSOFT) { res = -1; break; }
	}
	free(sn); return res;
}
static void message(bg_fn bg, const char *title, const char *msg) { static const char *const b[] = { "OK" }; dialog(bg, title, msg, b, 1, 0); }
static char susp_name[64];      /* set while a game is suspended: the GUI is shown on top of it */
/* While a game is paused the GUI lives in what the game left free; file work needs some room (libc aborts the whole program when it runs out). */
static int low_ram(void) {
	if (!susp_name[0] || genv_can_alloc(98304)) return 0;
	message(NULL, "Not enough RAM", "The paused game leaves too little memory for this. Resume and exit the game first, or raise reserve_kb in fpjvm.cfg.");
	return 1;
}
static int confirm(bg_fn bg, const char *title, const char *msg, const char *yes) { const char *b[2]; b[0] = yes; b[1] = "Cancel"; return dialog(bg, title, msg, b, 2, 1) == 0; }

/* Text entry with the phone keypad, like the file manager: 2-9 multi-tap letters, 1 punctuation, 0 space then 0,
   * symbol cycle, # mode (abc / Abc / ABC / 123); a long press on 1 or * opens a grid of symbols. */
static const char *const keytab[10] = { " 0", ".,'?!-1@:/_", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9" };
static const char *const sym_tab = "@#$%&*()+-=/\\:;\"<>[]{}_~^|`!?.,'";
static const char *const mode_nm[] = { "abc", "Abc", "ABC", "123" };
/* grid of symbols; returns the chosen character, 0 on Back */
static int sym_grid(const char *set, bg_fn bg) {
	int n = (int)strlen(set), cw = gd_text_w(th.f_body, "W") + 10, ch = gd_font_h(th.f_body) + 8, cols, rows, s = 0, bw, bh, bx, by, i;
	cols = (W - 24) / cw; if (cols > 8) cols = 8; if (cols < 1) cols = 1;
	rows = (n + cols - 1) / cols; cols = (n + rows - 1) / rows;
	bw = cols * cw + 8; bh = rows * ch + 8; bx = (W - bw) / 2; by = th.hdr_h + (H - th.hdr_h - th.bar_h - bh) / 2; if (by < th.hdr_h) by = th.hdr_h;
	for (;;) {
		int k;
		if (bg) bg(); else ui_clear(&g);
		gd_rrect(&g, bx, by, bw, bh, 7, UI_CARD); gd_rframe(&g, bx, by, bw, bh, 7, UI_ACC);
		for (i = 0; i < n; i++) {
			char c[2]; int x = bx + 4 + (i % cols) * cw, y = by + 4 + (i / cols) * ch; c[0] = set[i]; c[1] = 0;
			if (i == s) gd_rrect(&g, x, y, cw, ch, 5, UI_ACC);
			gd_text_c(&g, th.f_body, x + cw / 2, y + 4, cw, c, UI_TXT);
		}
		ui_softbar(&g, &th, "Insert", NULL, "Cancel"); present();
		k = get_key();
		if (k == K_LEFT && s > 0) s--; else if (k == K_RIGHT && s < n - 1) s++;
		else if (k == K_UP && s >= cols) s -= cols; else if (k == K_DOWN && s + cols < n) s += cols;
		else if (k == K_DOWN && s / cols < rows - 1) s = n - 1;
		else if (k == K_OK || k == K_LSOFT || k == (K_OK | KEY_LONG)) return (unsigned char)set[s];
		else if (k == K_RSOFT) return 0;
	}
}
static int text_entry(const char *title, char *buf, int n, bg_fn bg) {
	char t[160]; int len, mode = 0, last = -1, cyc = 0, upper = 0; uint32_t last_t = 0;
	snprintf(t, sizeof t, "%s", buf); len = (int)strlen(t);
	numpad = 0; symkeys = 1;
	for (;;) {
		int k; char line[170];
		if (bg) bg(); else ui_clear(&g);
		ui_header(&g, &th, title, mode_nm[mode]);
		gd_rrect(&g, 6, th.hdr_h + 8, W - 12, gd_font_h(th.f_body) * 3 + 14, 7, UI_CARD);
		gd_rframe(&g, 6, th.hdr_h + 8, W - 12, gd_font_h(th.f_body) * 3 + 14, 7, UI_ACC);
		snprintf(line, sizeof line, "%s_", t);
		{ int fw = W - 24, ln = 0, y = th.hdr_h + 14; const char *p = line;      /* wrap over three lines */
		  while (*p && ln < 3) { int m = 0, w = 0; char seg[100];
			while (p[m] && m < 98 && w + 8 <= fw) { seg[m] = p[m]; m++; seg[m] = 0; w = gd_text_w(th.f_body, seg); }
			if (w > fw && m > 1) m--;
			seg[m] = 0; gd_text(&g, th.f_body, 12, y + ln * gd_font_h(th.f_body), seg, UI_TXT); p += m; ln++; } }
		ui_softbar(&g, &th, "Cancel", "OK", "Del"); present();
		k = get_key();
		if (k == K_OK) { snprintf(buf, n, "%s", t); numpad = 1; symkeys = 0; return 1; }
		if (k == K_LSOFT) { numpad = 1; symkeys = 0; return 0; }
		if (k == K_RSOFT) { if (len > 0) t[--len] = 0; last = -1; }
		else if (k == K_HASH) { mode = (mode + 1) % 4; last = -1; }
		else if (k == (K_STAR | KEY_LONG) || k == ('1' | KEY_LONG)) {
			int c = sym_grid(k == (K_STAR | KEY_LONG) ? sym_tab : keytab[1], bg); last = -1;
			if (c && len < (int)sizeof t - 2 && len < n - 1) { t[len++] = (char)c; t[len] = 0; }
		}
		else if (k == K_STAR || (k >= '0' && k <= '9')) {
			const char *set = k == K_STAR ? sym_tab : keytab[k - '0']; int sl = (int)strlen(set), id = k == K_STAR ? 100 : k - '0'; uint32_t now = genv_ms(); char c;
			if (mode == 3 && k != K_STAR) { if (len < (int)sizeof t - 2 && len < n - 1) { t[len++] = (char)k; t[len] = 0; } last = -1; continue; }
			if (last == id && now - last_t < 900 && len > 0) { cyc = (cyc + 1) % sl; len--; }
			else { char pc = len ? t[len - 1] : 0; cyc = 0; last = id;
				upper = mode == 2 || (mode == 1 && (!pc || pc == ' ' || pc == '.' || pc == '!' || pc == '?')); }
			c = set[cyc]; if (upper && c >= 'a' && c <= 'z') c -= 32;
			if (len < (int)sizeof t - 2 && len < n - 1) { t[len++] = c; t[len] = 0; }
			last_t = now;
		}
		else if (k == K_LEFT || k == K_RIGHT || k == K_UP || k == K_DOWN) last = -1;
	}
}
static int num_entry(const char *title, int *val, int lo, int hi, bg_fn bg) {
	int v = *val, fresh = 1;
	for (;;) {
		int k; char b[24];
		if (bg) bg(); else ui_clear(&g);
		ui_header(&g, &th, title, NULL);
		snprintf(b, sizeof b, "%d", v);
		gd_rrect(&g, 20, th.hdr_h + 20, W - 40, gd_font_h(th.f_title) + 18, 9, UI_CARD); gd_rframe(&g, 20, th.hdr_h + 20, W - 40, gd_font_h(th.f_title) + 18, 9, UI_ACC);
		gd_text_c(&g, th.f_title, W / 2, th.hdr_h + 29, W - 50, b, UI_TXT);
		{ char r[40]; snprintf(r, sizeof r, "%d ... %d", lo, hi); gd_text_c(&g, th.f_small, W / 2, th.hdr_h + 32 + gd_font_h(th.f_title) + 12, W - 20, r, UI_DIM); }
		gd_text_c(&g, th.f_small, W / 2, th.hdr_h + 52 + gd_font_h(th.f_title) + gd_font_h(th.f_small), W - 10, "Up/Down +-1   Left/Right +-10", UI_DIM);
		ui_softbar(&g, &th, "Cancel", "OK", "Del"); present();
		k = get_key();
		if (k == K_OK || k == (K_OK | KEY_LONG)) { *val = v; return 1; }
		if (k == K_LSOFT) return 0;
		if (k == K_UP) v++; else if (k == K_DOWN) v--; else if (k == K_RIGHT) v += 10; else if (k == K_LEFT) v -= 10;
		else if (k == K_RSOFT) v /= 10;
		else if (k >= '0' && k <= '9') { v = fresh ? k - '0' : v * 10 + (k - '0'); fresh = 0; if (v > hi) v = hi; continue; }
		fresh = 0;
		if (v < lo) v = lo; if (v > hi) v = hi;
	}
}

/* edit one option value (text in/out); returns 1 if changed */
static int edit_opt(const gopt *o, char *val, int n, bg_fn bg) {
	if (o->type == T_BOOL) { val[0] = val[0] == '1' ? '0' : '1'; val[1] = 0; return 1; }
	if (o->type == T_NUM) { int v = atoi(val); if (!num_entry(o->label, &v, o->lo, o->hi, bg)) return 0; snprintf(val, n, "%d", v); return 1; }
	{
		const char *ent[24]; char sp[220]; int ne = 0, i, c;
		if (o->choices && o->choices[0]) {
			snprintf(sp, sizeof sp, "%s", o->choices);
			for (char *p = sp; *p && ne < 22;) { ent[ne++] = p; while (*p && *p != '|') p++; if (*p) *p++ = 0; }
			if (o->type == T_TEXT) ent[ne++] = "Other...";
			for (i = 0; i < ne; i++) if (!strcmp(ent[i], val)) break;
			c = choose(bg, o->label, ent, NULL, ne, i < ne ? i : 0);
			if (c < 0) return 0;
			if (o->type == T_ENUM || c < ne - 1) { snprintf(val, n, "%s", ent[c]); return 1; }
		}
		{ char t[160]; snprintf(t, sizeof t, "%s", val); if (!text_entry(o->label, t, sizeof t, bg)) return 0; snprintf(val, n, "%s", t); return 1; }
	}
}

/* ------------------------------------------------------------------ contents */
static void free_icons(void) { for (int i = 0; i < nct; i++) { free(ct[i].icon); free(ct[i].ialpha); ct[i].icon = NULL; ct[i].ialpha = NULL; ct[i].it.icon = NULL; } }
static int cmp_ct(const void *a, const void *b) {
	const content *x = a, *y = b;
	if (x->it.proper != y->it.proper) return y->it.proper - x->it.proper;
	if (!x->it.proper || s_sort) return cmp_ci(x->folder, y->folder);
	{ int r = cmp_ci(x->it.name, y->it.name); return r ? r : cmp_ci(x->folder, y->folder); }
}
static const uint32_t tints[] = { 0x2f7de1, 0xe0662f, 0x2fa86a, 0xc0392b, 0x16a085, 0xf39c12, 0x8e44ad, 0x2c82c9 };
static void scan(void) {
	if (susp_name[0] && nct && !genv_can_alloc(98304)) return;      /* paused game: keep the list we have */
	fs_ent *ent = NULL; int n = 0, i; char dd[130];
	free_icons(); free(ct); ct = NULL; nct = 0;
	snprintf(dd, sizeof dd, "%s", data_dir); trim_slash(dd);
	if (fs_list(dd, &ent, &n) != 0) return;
	ct = calloc(n ? n : 1, sizeof(content));
	if (!ct) { free(ent); return; }
	for (i = 0; i < n; i++) {
		content *c; char p[260]; char *mf, *at; uint32_t l;
		if (!ent[i].dir) continue;
		c = &ct[nct++];
		set_str(c->folder, sizeof c->folder, ent[i].name); set_str(c->it.name, sizeof c->it.name, ent[i].name);
		join(p, sizeof p, dd, ent[i].name); { char q[300]; join(q, sizeof q, p, "APP.TXT"); at = slurp_file(q, &l, 400);
			if (at) { char *e = at + strlen(at); while (e > at && e[-1] <= ' ') *--e = 0; set_str(c->jar, sizeof c->jar, at); c->has_path = at[0] == '/'; free(at); } }
		{ char q[300]; join(q, sizeof q, p, "MANIFEST.MF"); mf = slurp_file(q, &l, 16384); }
		if (mf) {
			char v[64];
			c->has_mf = 1;
			if (mf_get(mf, "MIDlet-Name", v, sizeof v) && v[0]) set_str(c->it.name, sizeof c->it.name, v);
			else if (mf_get(mf, "MIDlet-1", v, sizeof v)) { char nm[48]; if (mf_field(v, 0, nm, sizeof nm)) set_str(c->it.name, sizeof c->it.name, nm); }
			if (mf_get(mf, "MIDlet-Version", v, sizeof v)) set_str(c->it.ver, sizeof c->it.ver, v);
			free(mf);
		}
		c->it.proper = c->has_mf && c->has_path;
		if (c->jar[0]) set_str(c->it.sub, sizeof c->it.sub, base_name(c->jar));
		c->it.tint = tints[(unsigned char)c->it.name[0] % 8];
	}
	free(ent);
	qsort(ct, nct, sizeof(content), cmp_ct);
	if (sel >= nct) sel = nct ? nct - 1 : 0;
}
/* load the icon pictures of the entries on screen (a few at a time, others are dropped) */
static int icon_first, icon_count, icon_size;
static void icon_window(int first, int count, int size) {       /* which icons may stay in memory; frees the others */
	icon_first = first; icon_count = count; icon_size = size;
	for (int i = 0; i < nct; i++) {
		content *c = &ct[i];
		int want = size > 8 && i >= first - count && i < first + 2 * count && c->it.proper;     /* the screen and one screen either side stay loaded */
		if (c->icon && (!want || c->isz != size)) { free(c->icon); free(c->ialpha); c->icon = NULL; c->ialpha = NULL; c->it.icon = NULL; c->isz = 0; }
	}
}
/* loads the next missing icon of the window; 1 when the picture changed */
static int load_one_icon(void) {
	int size = icon_size;
	if (s_view == 2 || size <= 8) return 0;
	for (int pass = 0; pass < 3; pass++)      /* the visible rows first, then the next screen, then the previous one */
	for (int i = pass == 0 ? icon_first : pass == 1 ? icon_first + icon_count : icon_first - icon_count; i < (pass == 0 ? icon_first : pass == 1 ? icon_first + icon_count : icon_first - icon_count) + icon_count && i < nct; i++) {
		content *c; if (i < 0) continue; c = &ct[i];
		if (!c->it.proper || c->icon || c->isz == -size) continue;
		{ char p[300], q[300]; uint32_t l; uint8_t *d;
		  snprintf(p, sizeof p, "%s", data_dir); trim_slash(p); join(q, sizeof q, p, c->folder); join(p, sizeof p, q, "icon.png");
		  d = (uint8_t *)slurp_file(p, &l, 200000);
		  c->isz = -size;                      /* tried; do not try again for this size */
		  if (d) {
			uint16_t *px = malloc(size * size * 2); uint8_t *al = malloc(size * size);
			if (px && al && png_icon(d, l, size, px, al)) { c->icon = px; c->ialpha = al; c->isz = size; c->it.icon = px; c->it.iw = c->it.ih = size; c->it.alpha = al; free(d); return 1; }
			free(px); free(al); free(d);
		  } }
		return 0;      /* one file per idle call */
	}
	return 0;
}

/* ------------------------------------------------------------------ main screen */
static void view_geometry(int *per, int *icon) {
	if (s_view == 0) { *per = (H - th.hdr_h - th.bar_h) / th.row_h; *icon = th.icon - 4; }
	else if (s_view == 1) { *per = s_cols * s_rows; { int ch = (H - th.hdr_h - th.bar_h - 2) / s_rows, cw = (W - 2) / s_cols, isz = ch - gd_font_h(th.f_small) - 13; if (isz > cw - 14) isz = cw - 14; *icon = isz; } }
	else { *per = (H - th.hdr_h - th.bar_h) / (gd_font_h(th.f_body) + 10); *icon = 0; }
	if (*per < 1) *per = 1;
}
static ui_item *items_view;
static void fix_top(void) {
	int per, ic; view_geometry(&per, &ic);
	if (s_view == 1) {
		int row = sel / s_cols, trow = top / s_cols;
		if (row < trow) trow = row; if (row >= trow + s_rows) trow = row - s_rows + 1;
		top = trow * s_cols;
	} else { if (sel < top) top = sel; if (sel >= top + per) top = sel - per + 1; }
	if (top < 0) top = 0;
}
static int items_n = -1;
static void sync_items(void) {
	if (items_n != nct) { free(items_view); items_view = malloc((nct ? nct : 1) * sizeof(ui_item)); items_n = nct; }
	for (int i = 0; i < nct; i++) items_view[i] = ct[i].it;
}
static void draw_main(void) {
	char cnt[24]; int per, ic;
	fix_top(); view_geometry(&per, &ic);
	icon_window(top, per + 1, s_view == 2 ? 0 : ic);
	sync_items();
	snprintf(cnt, sizeof cnt, "%d midlets", nct);
	if (susp_name[0]) snprintf(cnt, sizeof cnt, "paused: %s", susp_name);
	ui_clear(&g);
	ui_header(&g, &th, s_view == 2 ? "FPJVM  folders" : "FPJVM", cnt);
	if (!nct) { gd_text_c(&g, th.f_body, W / 2, H / 2 - 20, W - 20, "No midlets yet", UI_TXT); gd_text_c(&g, th.f_small, W / 2, H / 2, W - 20, "Menu > New MIDlet", UI_DIM); }
	else if (s_view == 0) ui_list(&g, &th, items_view, nct, sel, top, s_show_jar);
	else if (s_view == 1) ui_grid(&g, &th, items_view, nct, sel, top, s_cols, s_rows);
	else ui_plain_list(&g, &th, items_view, nct, sel, top);
	ui_softbar(&g, &th, "Menu", nct ? "Run" : NULL, susp_name[0] ? "Resume" : "Exit");
}
static void redraw_bg(void) { draw_main(); }

/* ------------------------------------------------------------------ before first run */
/* Makes the game data folder of a jar (name, APP.TXT with the full path, MANIFEST.MF, icon). Returns 1 on success. */
static int before_first_run(const char *jar, char *folder_out, size_t fn) {
	char dir[220], folder[72], full[220], p[300]; uint8_t *mf; uint32_t l; char dd[130];
	snprintf(dd, sizeof dd, "%s", data_dir); trim_slash(dd);
	if (!fs_isdir(dd)) fs_mkdir(dd);
	genv_folder_of(jar, dir, sizeof dir, folder);
	trim_slash(dir);
	if (!fs_isdir(dir) && fs_mkdir(dir) != 0) return 0;
	genv_full_path(jar, full, sizeof full);
	join(p, sizeof p, dir, "APP.TXT");
	{ FILE *f = fopen(p, "wb"); if (!f) return 0; fwrite(full, 1, strlen(full), f); fclose(f); }
	mf = res_jar_read(jar, "META-INF/MANIFEST.MF", &l);
	if (mf) {
		char v[160], icon[100];
		join(p, sizeof p, dir, "MANIFEST.MF");
		{ FILE *f = fopen(p, "wb"); if (f) { fwrite(mf, 1, l, f); fclose(f); } }
		icon[0] = 0;
		if (mf_get((char *)mf, "MIDlet-Icon", v, sizeof v)) snprintf(icon, sizeof icon, "%s", v);
		else if (mf_get((char *)mf, "MIDlet-1", v, sizeof v)) mf_field(v, 1, icon, sizeof icon);
		if (icon[0]) {
			const char *nm = icon[0] == '/' ? icon + 1 : icon; uint32_t il; uint8_t *id = res_jar_read(jar, nm, &il);
			if (id) { join(p, sizeof p, dir, "icon.png"); { FILE *f = fopen(p, "wb"); if (f) { fwrite(id, 1, il, f); fclose(f); } } free(id); }
		}
		free(mf);
	}
	fs_sync();
	if (folder_out) snprintf(folder_out, fn, "%s", folder);
	return 1;
}

/* ------------------------------------------------------------------ browsing for a jar */
static int cmp_ent(const void *a, const void *b) { const fs_ent *x = a, *y = b; if (x->dir != y->dir) return y->dir - x->dir; return cmp_ci(x->name, y->name); }
static void bg_blank(void) { ui_clear(&g); }
static char last_pick[72];     /* the jar chosen last: pre-selected when the browser opens again (e.g. after Back in the next dialog) */
static int browse(char *out, int n, const char *title) {
	char dir[200], want[72]; int s = 0, tp = 0;
	snprintf(want, sizeof want, "%s", last_pick);
	snprintf(dir, sizeof dir, "%s", last_dir); if (!fs_isdir(dir)) strcpy(dir, "/");
	for (;;) {
		fs_ent *ent = NULL; int ne = 0, i, cnt = 0, per, k; ui_item *it;
		if (fs_list(dir, &ent, &ne) != 0) { strcpy(dir, "/"); if (fs_list(dir, &ent, &ne) != 0) return 0; }
		qsort(ent, ne, sizeof(fs_ent), cmp_ent);
		it = calloc(ne + 2, sizeof(ui_item));
		if (strcmp(dir, "/")) { snprintf(it[cnt].name, 48, ".."); it[cnt].dir = 1; cnt++; }
		for (i = 0; i < ne; i++) {
			size_t l = strlen(ent[i].name);
			if (!ent[i].dir && !(l > 4 && !cmp_ci(ent[i].name + l - 4, ".jar"))) continue;
			snprintf(it[cnt].name, 48, "%s", ent[i].name); it[cnt].dir = ent[i].dir; it[cnt].proper = 1; cnt++;
		}
		per = (H - th.hdr_h - th.bar_h) / (gd_font_h(th.f_body) + 10); if (per < 1) per = 1;
		s = 0; tp = 0;
		for (i = 0; i < cnt; i++) if (want[0] && !strcmp(it[i].name, want)) { s = i; tp = s >= per ? s - per / 2 : 0; break; }
		want[0] = 0;
		for (;;) {
			ui_clear(&g); ui_header(&g, &th, title, strlen(dir) > 14 ? base_name(dir) : dir);
			ui_plain_list(&g, &th, it, cnt, s, tp);
			ui_softbar(&g, &th, "Select", NULL, strcmp(dir, "/") ? "Back" : "Cancel"); present();
			k = get_key();
			if (k == K_UP && s > 0) s--; else if (k == K_DOWN && s < cnt - 1) s++;
			else if (k == K_LEFT) s = s > per ? s - per : 0; else if (k == K_RIGHT) s = s + per < cnt ? s + per : cnt - 1;
			else if (k == K_RSOFT) {
				char *sl;
				if (!strcmp(dir, "/")) { free(it); free(ent); return 0; }
				sl = strrchr(dir, '/'); snprintf(want, sizeof want, "%s", sl + 1);     /* up one folder, on the folder just left */
				if (sl == dir) dir[1] = 0; else *sl = 0;
				break;
			}
			else if (k == K_OK || k == K_LSOFT) {
				if (!cnt) continue;
				if (it[s].dir) {
					if (!strcmp(it[s].name, "..")) { char *sl = strrchr(dir, '/'); snprintf(want, sizeof want, "%s", sl + 1); if (sl == dir) dir[1] = 0; else *sl = 0; }
					else { char t[220]; join(t, sizeof t, dir, it[s].name); snprintf(dir, sizeof dir, "%s", t); }
					break;
				}
				{ char t[260]; join(t, sizeof t, dir, it[s].name); snprintf(out, n, "%s", t); }
				snprintf(last_pick, sizeof last_pick, "%s", it[s].name); snprintf(last_dir, sizeof last_dir, "%s", dir); gcfg_set(genv_cfg_path(), "gui_last_dir", dir);
				free(it); free(ent); return 1;
			}
			if (s < tp) tp = s; if (s >= tp + per) tp = s - per + 1;
		}
		free(it); free(ent);
	}
}

/* ------------------------------------------------------------------ settings screens */
static void eff_value(const gopt *o, char *v, int n) { if (!s_get(o->key, v, n)) snprintf(v, n, "%s", o->def); }
static int opts_screen(const char *title, int gui_part) {
	int s = 0, tp = 0, n = 0, dirty = 1;
	ui_row rows[24]; char vals[24][64]; const gopt *os[24];      /* built once (reading the config file for each entry is slow), again after a change */
	for (;;) {
		int per, k;
		if (dirty) { n = 0; dirty = 0;
		if (gui_part) {
			const char *vn[] = { "List view", "Grid view", "Folder view" };
			rows[n].label = "View type"; snprintf(vals[n], 64, "%s", vn[s_view]); rows[n].value = vals[n]; rows[n].kind = 0; os[n] = NULL; n++;
			for (const guiopt *go = gui_opts; go->o.key && n < 23; go++) {
				if ((go->view == V_LIST && s_view != 0) || (go->view == V_GRID && s_view != 1)) continue;
				if (go->view == V_LIST && s_view == 2) continue;
				eff_value(&go->o, vals[n], 64);
				if (!strcmp(go->o.key, "gui_row_h") && atoi(vals[n]) == 0) snprintf(vals[n], 64, "auto");
				rows[n].label = go->o.label; rows[n].value = vals[n]; rows[n].kind = go->o.type == T_BOOL; os[n] = &go->o; n++;
			}
		} else for (const gopt *o = jvm_opts; o->key && n < 24; o++) {
			eff_value(o, vals[n], 64); rows[n].label = o->label; rows[n].value = vals[n]; rows[n].kind = o->type == T_BOOL; os[n] = o; n++;
		}
		}
		per = (H - th.hdr_h - th.bar_h) / (gd_font_h(th.f_body) + gd_font_h(th.f_small) + 10); if (per < 1) per = 1;
		if (s >= n) s = n - 1; if (s < tp) tp = s; if (s >= tp + per) tp = s - per + 1;
		ui_clear(&g); ui_header(&g, &th, title, NULL); ui_rows(&g, &th, rows, n, s, tp); ui_softbar(&g, &th, "Change", NULL, "Back"); present();
		k = get_key();
		if (k == K_UP && s > 0) s--; else if (k == K_DOWN && s < n - 1) s++;
		else if (k == K_RSOFT) return 0;
		else if (k == K_OK || k == K_LSOFT) {
			if (gui_part && s == 0) {
				const char *e[] = { "List view", "Grid view", "Folder view" }; int c = choose(NULL, "View type", e, NULL, 3, s_view);
				if (c >= 0) { s_view = c; gcfg_set(genv_cfg_path(), "gui_view", c == 1 ? "grid" : c == 2 ? "folder" : "list"); top = 0; dirty = 1; }
			} else {
				char v[96]; snprintf(v, sizeof v, "%s", vals[s]);
				if (!strcmp(vals[s], "auto") && os[s] && !strcmp(os[s]->key, "gui_row_h")) strcpy(v, "0");
				if (edit_opt(os[s], v, sizeof v, NULL)) {
					gcfg_set(genv_cfg_path(), os[s]->key, v);
					load_settings(); if (gui_part && !strcmp(os[s]->key, "gui_sort")) { scan(); }
					dirty = 1;
				}
			}
		}
	}
}
static void stats_page(void) {
	char ln[28][48]; ui_row rows[28]; char lab[28][24], val[28][32]; int n, i, top = 0, xo = 0, per, k, cwid, vis, step;
	for (;;) {
		n = genv_stats(ln, 28);      /* read again on every redraw: the CPU load and the free RAM change */
		for (i = 0; i < n; i++) { char *c = strchr(ln[i], ':'); if (c) { *c = 0; snprintf(lab[i], 24, "%s", ln[i]); snprintf(val[i], 32, "%s", c + 1 + (c[1] == ' ')); } else { snprintf(lab[i], 24, "%s", ln[i]); val[i][0] = 0; } rows[i].label = lab[i]; rows[i].value = val[i]; rows[i].kind = 0; }
		per = ui_stats_per(&th); cwid = ui_stats_width(&th, rows, n); vis = W - th.pad * 2 - 6; step = gd_text_w(th.f_body, "W") * 3;
		if (top > n - per) top = n - per; if (top < 0) top = 0;
		if (xo > cwid - vis) xo = cwid - vis; if (xo < 0) xo = 0;
		ui_clear(&g); ui_header(&g, &th, "System stats", NULL); ui_stats(&g, &th, rows, n, top, xo); ui_softbar(&g, &th, "Refresh", NULL, "Back"); present();
		k = get_key();
		if (k == K_RSOFT) return;
		if (k == K_DOWN) top++; else if (k == K_UP) top--;
		else if (k == K_RIGHT) xo += step; else if (k == K_LEFT) xo -= step;
		else if (k == '8') top += per - 1; else if (k == '2') top -= per - 1;       /* 2 / 8: a page up / down */
	}
}

/* ------------------------------------------------------------------ per game config */
#define MAXC 32
typedef struct { char key[32], val[64]; } cfgent;
typedef struct { cfgent *e; int n; } cfgset;
static void cfg_collect(void *ctx, const char *k, const char *v) { cfgset *s = ctx; if (s->n < MAXC) { set_str(s->e[s->n].key, 32, k); set_str(s->e[s->n].val, 64, v); s->n++; } }
static void content_dir(const content *c, char *out, size_t n) { char dd[130]; snprintf(dd, sizeof dd, "%s", data_dir); trim_slash(dd); join(out, n, dd, c->folder); }
static int cs_find(const cfgset *s, const char *k) { for (int i = 0; i < s->n; i++) if (!strcmp(s->e[i].key, k)) return i; return -1; }
static const char *opt_label(const char *k) { const gopt *o = find_opt(k); return o ? o->label : k; }

/* multi-select of per game options not yet in the list; 1 when the user went on with Left soft */
static int add_config(cfgset *cs) {
	const gopt *cand[32]; char vals[32][4]; ui_row rows[32]; int n = 0, s = 0, tp = 0, per, k;
	for (const gopt *o = jvm_opts; o->key && n < 32; o++) if (o->per_game && cs_find(cs, o->key) < 0) { cand[n] = o; strcpy(vals[n], "0"); rows[n].label = o->label; rows[n].value = vals[n]; rows[n].kind = 1; n++; }
	if (!n) { message(redraw_bg, "Add config", "Every option is already in the list."); return 0; }
	per = (H - th.hdr_h - th.bar_h) / (gd_font_h(th.f_body) + gd_font_h(th.f_small) + 10); if (per < 1) per = 1;
	for (;;) {
		if (s < tp) tp = s; if (s >= tp + per) tp = s - per + 1;
		ui_clear(&g); ui_header(&g, &th, "Add config", "mark"); ui_rows(&g, &th, rows, n, s, tp); ui_softbar(&g, &th, "Add", "Mark", "Back"); present();
		k = get_key();
		if (k == K_UP && s > 0) s--; else if (k == K_DOWN && s < n - 1) s++;
		else if (k == K_OK) vals[s][0] = vals[s][0] == '1' ? '0' : '1';
		else if (k == K_RSOFT) return 0;
		else if (k == K_LSOFT) {
			int i, any = 0;
			for (i = 0; i < n; i++) if (vals[i][0] == '1' && cs->n < MAXC) { set_str(cs->e[cs->n].key, 32, cand[i]->key); set_str(cs->e[cs->n].val, 64, cand[i]->def); cs->n++; any = 1; }
			return any;
		}
	}
}
/* Editor for APP.CFG of one content. */
static int midlet_config(content *c) {
	char dir[300], path[320]; cfgent ents[MAXC], orig[MAXC]; cfgset cs = { ents, 0 }, os = { orig, 0 };
	int s = 0, tp = 0, changed = 0, k, per;
	content_dir(c, dir, sizeof dir); join(path, sizeof path, dir, "APP.CFG");
	gcfg_each(path, cfg_collect, &cs);
	os.n = cs.n; memcpy(orig, ents, sizeof(cfgent) * cs.n);
	per = (H - th.hdr_h - th.bar_h) / (gd_font_h(th.f_body) + gd_font_h(th.f_small) + 10); if (per < 1) per = 1;
	for (;;) {
		ui_row rows[MAXC + 1]; int n = cs.n, i;
		for (i = 0; i < n; i++) { rows[i].label = opt_label(ents[i].key); rows[i].value = ents[i].val; { const gopt *o = find_opt(ents[i].key); rows[i].kind = o && o->type == T_BOOL; } }
		rows[n].label = "Add config"; rows[n].value = ""; rows[n].kind = 2; n++;
		if (s >= n) s = n - 1; if (s < tp) tp = s; if (s >= tp + per) tp = s - per + 1;
		ui_clear(&g); ui_header(&g, &th, c->it.name, "config"); ui_rows(&g, &th, rows, n, s, tp); ui_softbar(&g, &th, "Save", s < cs.n ? "Edit" : "Add", "Back"); present();
		k = get_key();
		if (k == K_UP && s > 0) s--; else if (k == K_DOWN && s < n - 1) s++;
		else if (k == K_OK) {
			if (s == cs.n) { if (add_config(&cs)) changed = 1; }
			else { const gopt *o = find_opt(ents[s].key); if (o && edit_opt(o, ents[s].val, 64, NULL)) changed = 1; }
		} else if (k == (K_OK | KEY_LONG) && s < cs.n) {
			const char *m[] = { "Remove", "Cancel" };
			if (choose(NULL, opt_label(ents[s].key), m, NULL, 2, 0) == 0) { memmove(&ents[s], &ents[s + 1], sizeof(cfgent) * (cs.n - s - 1)); cs.n--; changed = 1; }
		} else if (k == K_LSOFT) {
			if (s == cs.n && 0) continue;
			for (i = 0; i < os.n; i++) if (cs_find(&cs, orig[i].key) < 0) gcfg_unset(path, orig[i].key);
			for (i = 0; i < cs.n; i++) gcfg_set(path, ents[i].key, ents[i].val);
			fs_sync(); message(NULL, "Saved", "Applies to this game only."); return 1;
		} else if (k == K_RSOFT) {
			if (!changed || confirm(NULL, "Discard changes?", "The changes were not saved.", "Discard")) return 0;
		}
	}
}

/* ------------------------------------------------------------------ content actions */
static int rm_tree(const char *p) {
	fs_ent *e = NULL; int n = 0, i, bad = 0;
	if (fs_list(p, &e, &n) == 0) {
		for (i = 0; i < n; i++) { char q[300]; join(q, sizeof q, p, e[i].name); if (e[i].dir) bad |= rm_tree(q); else if (fs_remove(q)) bad |= fs_remove_force(q); }
		free(e);
	}
	if (fs_remove(p)) bad |= fs_remove_force(p) != 0;
	return bad;
}
static void properties(content *c) {
	char dir[300], p[320], *mf, v[96]; ui_row rows[12]; char vals[12][96]; const char *lab[12]; int n = 0, tp = 0, k;
	content_dir(c, dir, sizeof dir); join(p, sizeof p, dir, "MANIFEST.MF");
	mf = slurp_file(p, NULL, 16384);
#define ADD(l, s) do { lab[n] = l; set_str(vals[n], 96, s); rows[n].label = lab[n]; rows[n].value = vals[n]; rows[n].kind = 0; n++; } while (0)
	ADD("Name", c->it.name);
	if (mf) {
		if (mf_get(mf, "MIDlet-Vendor", v, sizeof v)) ADD("Vendor", v);
		if (mf_get(mf, "MIDlet-Version", v, sizeof v)) ADD("Version", v);
		if (mf_get(mf, "MIDlet-Description", v, sizeof v)) ADD("Description", v);
		if (mf_get(mf, "MIDlet-1", v, sizeof v)) { char cl[64]; if (mf_field(v, 2, cl, sizeof cl)) ADD("Main class", cl); }
		if (mf_get(mf, "MicroEdition-Profile", v, sizeof v)) ADD("Profile", v);
		if (mf_get(mf, "MicroEdition-Configuration", v, sizeof v)) ADD("Configuration", v);
		free(mf);
	}
	ADD("Jar", c->jar[0] ? c->jar : "(not known)");
	ADD("Data folder", c->folder);
#undef ADD
	for (;;) { ui_clear(&g); ui_header(&g, &th, "Properties", NULL); ui_props(&g, &th, rows, n, tp); ui_softbar(&g, &th, NULL, NULL, "Back"); present();
		k = get_key(); if (k == K_RSOFT || k == K_OK) return; if (k == K_DOWN) tp += 16; else if (k == K_UP && tp > 0) tp -= 16; }
}
static void refresh_data(content *c) {
	char jar[220], dir[220], folder[72];
	if (!browse(jar, sizeof jar, "Pick the jar")) return;
	genv_folder_of(jar, dir, sizeof dir, folder);
	if (strcmp(folder, c->folder)) { message(redraw_bg, "Not the same jar", "The jar name does not match this content's folder. Nothing was changed."); return; }
	if (before_first_run(jar, NULL, 0)) message(NULL, "Done", "MIDlet data refreshed."); else message(NULL, "Failed", "Could not write the data.");
	scan();
}
/* Returns 1 when the content should run (jar_out is set). */
static int run_content(content *c) {
	if (!c->has_path || c->jar[0] != '/' || !fs_exists(c->jar)) {
		message(redraw_bg, "Jar not found", c->has_path ? "The jar is not at the saved path. Use 'Refresh MIDlet data' to point to it." : "The full jar path is not saved. Use 'Refresh MIDlet data' first.");
		return 0;
	}
	if (susp_name[0] && !confirm(redraw_bg, "Start another game?", "The paused game is closed.", "Start")) return 0;
	set_str(jar_out, sizeof jar_out, c->jar); return 1;
}
static int content_menu(void) {
	static const char *const m[] = { "Run", "Delete", "MIDlet config", "Properties", "Refresh MIDlet data" };
	int en[5], c, last = 0;
	content *t;
	if (!nct) return 0;
	for (;;) {
		t = &ct[sel];
		en[0] = en[1] = en[3] = en[4] = 1; en[2] = 1;      /* config also for partial contents: the data folder exists, so APP.CFG can be written there */
		if (s_view == 2) { en[0] = en[2] = en[3] = 0; en[4] = 0; }
		c = choose(redraw_bg, t->it.name, m, en, 5, last);
		if (c < 0) return 0;
		last = c;
		if (c == 0) return run_content(t);
		if (c >= 1 && low_ram()) continue;
		if (c == 1) {
			if (confirm(redraw_bg, "Delete content?", "The whole data folder is deleted, saved games too.", "Delete")) {
				char d[300]; content_dir(t, d, sizeof d);
				if (rm_tree(d)) message(redraw_bg, "Delete", "Some files could not be removed.");
				fs_sync(); scan(); return 0;
			}
		} else if (c == 2) midlet_config(t);       /* back from these goes back to this menu */
		else if (c == 3) properties(t);
		else if (c == 4) refresh_data(t);
	}
}

/* ------------------------------------------------------------------ main menu */
static int new_midlet(void) {
	char jar[220], folder[72]; static const char *const b[] = { "Run", "Configure and Run", "Back" }; int c, i;
	for (;;) {
		if (!browse(jar, sizeof jar, "New MIDlet")) return 0;
		for (;;) {
			c = dialog(redraw_bg, "New MIDlet", base_name(jar), b, 3, 0);
			if (c < 0 || c == 2) break;          /* Back: the file browser again, on the same file */
			if (susp_name[0] && !confirm(redraw_bg, "Start another game?", "The paused game is closed.", "Start")) continue;
			if (!before_first_run(jar, folder, sizeof folder)) { message(redraw_bg, "Failed", "Could not make the data folder."); return 0; }
			scan();
			for (i = 0; i < nct; i++) if (!strcmp(ct[i].folder, folder)) { sel = i; break; }
			if (c == 1 && i < nct && !midlet_config(&ct[i])) continue;   /* Back from the config: not saved, nothing runs */
			{ char full[220]; genv_full_path(jar, full, sizeof full); set_str(jar_out, sizeof jar_out, full); }
			return 1;
		}
	}
}
static int main_menu(void) {      /* 1 = a game was chosen to run; Back always goes one step back, not all the way to the contents */
	static const char *const m[] = { "New MIDlet", "Refresh Contents", "Configurations", "View type", "System Stats" };
	int last = 0;
	for (;;) {
		int c = choose(redraw_bg, "Menu", m, NULL, 5, last);
		if (c < 0) return 0;
		last = c;
		if ((c == 0 || c == 2) && low_ram()) continue;
		if (c == 0) { if (new_midlet()) return 1; }
		else if (c == 1) { scan(); return 0; }
		else if (c == 2) {
			static const char *const q[] = { "JVM", "GUI" }; int d, dl = 0;
			for (;;) {
				d = choose(redraw_bg, "Configurations", q, NULL, 2, dl);
				if (d < 0) break;
				dl = d; opts_screen(d ? "GUI settings" : "JVM settings", d); load_settings(); scan();
			}
		} else if (c == 3) {
			const char *e[] = { "List view", "Grid view", "Folder view" }; int d = choose(redraw_bg, "View type", e, NULL, 3, s_view);
			if (d >= 0) { s_view = d; gcfg_set(genv_cfg_path(), "gui_view", d == 1 ? "grid" : d == 2 ? "folder" : "list"); top = 0; return 0; }
		} else if (c == 4) stats_page();
	}
}

/* ------------------------------------------------------------------ entry */
static const char *gui_loop(int suspended) {
	int k, per, ic;
	sc_screen();
	snprintf(data_dir, sizeof data_dir, "%s", genv_data_dir());
	load_settings(); if (!suspended || !nct) scan();
	for (;;) {
		draw_main(); present();
		idle_fn = load_one_icon; k = get_key(); idle_fn = NULL;
		if (!k) continue;       /* an icon arrived: draw again */
		view_geometry(&per, &ic);
		if (k == K_UP) { if (s_view == 1) { if (sel >= s_cols) sel -= s_cols; } else if (sel > 0) sel--; }
		else if (k == K_DOWN) { if (s_view == 1) { if (sel + s_cols < nct) sel += s_cols; else if (sel < nct - 1 && sel / s_cols < (nct - 1) / s_cols) sel = nct - 1; } else if (sel < nct - 1) sel++; }
		else if (k == K_LEFT) { if (s_view == 1) { if (sel > 0) sel--; } else sel = sel > per ? sel - per : 0; }
		else if (k == K_RIGHT) { if (s_view == 1) { if (sel < nct - 1) sel++; } else sel = sel + per < nct ? sel + per : (nct ? nct - 1 : 0); }
		else if (k == K_RSOFT) { if (suspended) return NULL; if (confirm(redraw_bg, "Exit", "Leave FPJVM?", "Exit")) return NULL; }
		else if (k == K_LSOFT) { if (main_menu()) return jar_out; }
		else if (k == K_OK && nct && s_view != 2) { if (run_content(&ct[sel])) return jar_out; }
		else if (k == K_OK && nct) { char d[300]; content_dir(&ct[sel], d, sizeof d); (void)d; if (ct[sel].it.proper && run_content(&ct[sel])) return jar_out; }
		else if (k == (K_OK | KEY_LONG)) { if (content_menu()) return jar_out; }
	}
}

/* everything the GUI holds in memory goes back before a game starts (the game gets the same memory as without the GUI) */
int gui_keeps(void) { return s_keep; }
static void gui_release(void) {
	free_icons(); free(ct); ct = NULL; nct = 0; free(items_view); items_view = NULL; items_n = -1; icon_count = 0;
}
const char *gui_run(void) {
	const char *r = gui_loop(0);
	if (!s_keep || !r) gui_release();
	return r;
}
/* The GUI on top of a suspended game: returns NULL to resume it, or the jar of another game to start (the suspended one is closed). */
const char *gui_suspended(const char *jar) {
	const char *r; int i;
	susp_name[0] = 0;
	if (jar) { const char *b = base_name(jar); set_str(susp_name, sizeof susp_name, b);
		for (i = 0; i < nct; i++) if (!strcmp(ct[i].jar, jar)) { set_str(susp_name, sizeof susp_name, ct[i].it.name); break; } }
	if (!susp_name[0]) strcpy(susp_name, "game");
	r = gui_loop(1);
	susp_name[0] = 0;
	free_icons(); icon_count = 0;     /* what the GUI took from the paused game's reserve goes back before it carries on */
	return r;
}
