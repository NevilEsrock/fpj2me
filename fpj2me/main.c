/* fpjvm phone front-end: platform hooks, config file, RAM sizing, display pacing. */
#ifndef LIBC_SDIO
#define LIBC_SDIO 0
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "syscode.h"
#include "vm.h"
#include "fontdata.h"

/* ------------------------------------------------------------ platform */
static uint64_t pause_off;
static int fp_loop;         /* 1 while the GUI loop is on: the end of a game goes back to the GUI instead of ending the program */
static const char *fp_next_jar;   /* a game picked in the GUI while another one was suspended */
static char fp_cur_jar[220];     /* jar of the running game (only set when started by the GUI) */
static int fp_terminate;    /* set by Terminate / power key: really leave the program */
static unsigned vm_jb[10];   /* setjmp buffer of main() (fp_setjmp in jz_asm.s) */
extern const char *fp_call_on_stack(const char *(*fn)(const char *), const char *arg, void *stack_top);
extern int fp_setjmp(unsigned *buf) __attribute__((returns_twice)); extern void fp_longjmp(unsigned *buf, int val);
uint64_t plat_time_ms(void) {
	static uint32_t last; static uint32_t hi;
	uint32_t t = sys_timer_ms();
	if (t < last) hi++;
	last = t;
	return ((uint64_t)hi << 32 | t) - pause_off;      /* time spent in the pause menu does not count for the game */
}
static void console_put(const char *buf, int n);
static int con_gfx; static void con_draw(void);
#if LIBC_SDIO >= 3
#include <stdarg.h>
/* On SD boot libc's stdout goes nowhere, so route messages to the on-screen console. */
static int con_printf(const char *fmt, ...) {
	char b[160]; va_list ap; int n;
	va_start(ap, fmt); n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
	if (n > (int)sizeof b - 1) n = sizeof b - 1;
	if (n > 0) console_put(b, n);
	return n;
}
#define printf con_printf
#define fflush(x) ((void)0)
#endif
void plat_write(int fd, const char *buf, int n) {
#if LIBC_SDIO >= 3
	(void)fd;
	console_put(buf, n);
#else
	fwrite(buf, 1, n, fd == 2 ? stderr : stdout);
#endif
}
static void wait_key_sd(void);
void plat_exit(int code) { if (code) { con_gfx = 0; con_draw(); } jz_report(); jz_shutdown(); fflush(stdout); fflush(stderr); if (code) wait_key_sd(); if (fp_loop && !fp_terminate) { con_gfx = 0; printf("T1 game left, jumping back\n"); fflush(stdout); fp_longjmp(vm_jb, 1); } exit(code); }
extern unsigned pf_idle_ms, pf_idle_n; unsigned pf_yh_n[34], pf_yh_ms[34], pf_idle_tid_ms[16]; extern unsigned pf_wake_tid;
uint64_t plat_time_ms(void);
/* CPU load = share of wall time not spent waiting (the VM frame limiter / the GUI's key wait); 500 ms windows, the last 20 kept */
static uint32_t cl_idle, cl_t0, cl_s0; static int cl_val, cl_ring[20], cl_n;
static void cpu_tick(void) {
	uint32_t now = (uint32_t)plat_time_ms(), el = now - cl_t0;
	if (el >= 500) { uint32_t sl = cl_idle - cl_s0; if (sl > el) sl = el; cl_val = (int)(100 - sl * 100 / el); cl_ring[cl_n++ % 20] = cl_val + 1; cl_t0 = now; cl_s0 = cl_idle; }
}
void plat_yield_ms(uint32_t ms) { uint64_t t = plat_time_ms(); sys_wait_ms(ms); unsigned d = (unsigned)(plat_time_ms() - t); cl_idle += d; cpu_tick(); pf_idle_ms += d; pf_idle_n++; unsigned b = ms > 32 ? 33 : ms; pf_yh_n[b]++; pf_yh_ms[b] += d; pf_idle_tid_ms[pf_wake_tid & 15] += d; }

/* ------------------------------------------------------------ config */
#if LIBC_SDIO >= 3
/* Absolute paths: the menu usually starts us with "--dir games/j2me". */
#define DEF_CFG "/fpbin/fpjvm.cfg"
#define DEF_CP "/fpbin/fpjvm_rt.jar"
#define DEF_DATA "/fpbin/"
#else
#define DEF_CFG "fpjvm.cfg"
#define DEF_CP "fpjvm_rt.jar"
#define DEF_DATA ""
#endif

static struct cfg {
	char lcd_res[24], midlet_res[24], scale[16], fps[16], jazelle[8], jz_excl[80], cp[200], data_dir[96], app_props[200];
	char dir[8], dir_keys[8], swap_file[64], lcd_cmds[96];
	int data_folders, vsync, fps_log, heap_kb, meta_kb, tstack_kb, reserve_kb, swap, swap_kb;
} cfg = { .lcd_res = "auto", .midlet_res = "auto", .scale = "fit", .fps = "auto", .jazelle = "auto",
	.cp = DEF_CP, .data_dir = DEF_DATA, .dir = "0", .dir_keys = "auto", .swap_file = DEF_DATA "fpjvm.swp",
	.data_folders = 1, .vsync = 1, .reserve_kb = 384, .swap = 0, .swap_kb = 2048 };

static const char default_cfg[] =
"# fpjvm settings. Edit by hand; lines starting with # are comments.\n"
"# Delete this file to get a fresh one.\n"
"\n"
"# Physical LCD size: auto (detected from the phone) or WxH, e.g. 240x320.\n"
"# Use WxH for a non-standard panel. Smaller than the detected size is centred.\n"
"lcd_resolution = auto\n"
"\n"
"# Screen size games see (their Canvas). auto = same as the LCD.\n"
"# Common J2ME sizes: 128x128 128x160 176x208 176x220 240x320 320x240 360x640\n"
"midlet_resolution = auto\n"
"\n"
"# How the game screen is mapped to the LCD: none | fit | integer | stretch\n"
"scale = fit\n"
"\n"
"\n"
"# Draw direction (software). The LCD receives the picture in the order it is stored. The platform's --rotate\n"
"# makes that order run across the panel's own scan ('cross refresh'). With the platform NOT rotating\n"
"# (launcher line without --rotate, i.e. $@0) fpjvm can store the picture turned instead, so it is sent in\n"
"# the panel's own scan order: 0 = normal (top to bottom), 90 = right to left, 180 = bottom to top,\n"
"# 270 = left to right. 90 looks like --rotate 1 would, 270 like --rotate 3 (landscape, e.g. 320x240).\n"
"# Never touches the LCD. If the platform already rotates, the turn is added to it (use 0 then).\n"
"draw_direction = 0\n"
"# Rotate the keypad directions with it: auto | 0 | 90 | 180 | 270\n"
"draw_direction_keys = auto\n"
"\n"
"# Frame limiter: auto = LCD refresh rate (measured), a number = frames per\n"
"# second, 0 = unlimited. Never useful above the LCD refresh rate.\n"
"fps_limit = auto\n"
"\n"
"# 1 = wait for the LCD to finish drawing before a game may draw again.\n"
"vsync = 1\n"
"\n"
"# Raw commands sent to the LCD controller at start (experiments, e.g. frame-rate tuning), hex,\n"
"# ';' separated, command first then data bytes, e.g.  e8,12  . Leave empty normally.\n"
"lcd_commands = \n"
"\n"
"# Swap file (default off). 1 = when Java memory runs out, game pictures that were loaded from\n"
"# the jar are written to swap_file on the card and read back when drawn. Lets big games run in\n"
"# less RAM; costs a short stutter when a swapped picture is needed again and writes to the card.\n"
"swap = 0\n"
"swap_file = " DEF_DATA "fpjvm.swp\n"
"# Largest size the swap file may grow to (KB).\n"
"swap_kb = 4096\n"
"\n"
"# 1 = print the real frame rate every 5 seconds (USB console only).\n"
"fps_log = 0\n"
"\n"
"# Memory in KB. auto = use everything the phone has left.\n"
"heap_kb = auto\n"
"meta_kb = auto\n"
"thread_stack_kb = auto\n"
"# RAM left free for the system (file buffers, USB/SD drivers).\n"
"reserve_kb = 384\n"
"\n"
"# ARM Jazelle hardware bytecode acceleration: auto | on (= full: whole methods, calls and returns in hardware) | loops (only hot loops) | off\n"
"jazelle = auto\n"
"# Opcodes (hex, comma separated, ranges allowed) the hardware must not run, e.g. e0-e1,78-7c. Empty = none.\n"
"jazelle_exclude = \n"
"\n# Extra MIDlet properties (what a .jad file would provide), separated by ';', e.g.  HAS-BLOOD=1;MIDlet-Name=Foo\n"
"# A game.jad file next to game.jar is also read automatically (its values win over the jar's manifest).\n"
"app_properties = \n"
"\n"
"# Where the Java runtime and games are read from (separate several with ;).\n"
"classpath = " DEF_CP "\n"
"\n"
"# Folder where games keep their saved data.\n"
"data_dir = " DEF_DATA "\n"
"\n"
"# 1 = every game gets its own sub-folder inside data_dir (named after the game's .jar file).\n"
"# On the SD card the folders are created automatically (long names are supported).\n"
"# On USB the PC program cannot create folders: create the folder by hand, or the files are\n"
"# kept in data_dir with the game name as a file-name prefix instead.\n"
"data_folders = 1\n"
"# keys 1/3/7/9 = diagonal moves (UP+LEFT, UP+RIGHT, DOWN+LEFT, DOWN+RIGHT); 0 = keep them as number keys\n"
"diagonal_keys = 0\n"
"\n# Debug: 1 = pressing # saves the last drawn polygons to polydump.txt (in the data folder).\n"
"dump_poly = 0\n"
"\n# ---- Speed options (all off by default). Each one makes 3D faster by making it a little less exact. ----\n"
"# 3D games (M3G, e.g. racing games): draw the 3D at 1/N of the screen size, then enlarge it. 0 or 1 = off, 2 = half size (about 3x faster\n"
"# drawing, blocky picture), 3, 4 = smaller still. The 2D menus and text on top stay sharp.\n"
"m3g_res_div = 0\n"
"# 3D games (M3G): skip triangles smaller than N pixels (try 2 to 6). Far-away details may disappear.\n"
"m3g_skip_tiny = 0\n"
"# 3D games (M3G): cheaper textures. 1 = flat-looking textures are drawn without perspective correction (mild), 2 = more (textures start\n"
"# to swim on big near polygons), 3 = never perspective correct. 0 = off.\n"
"m3g_affine = 0\n"
"# Old Nokia 3D games (com.nokia.mid.m3d, e.g. 96x65 3D): these games use 16.16 integers. By default they stay integers all the way\n"
"# (fast, like the original phones; polygon edges can differ by a fraction of a pixel from float). 1 = convert everything to float\n"
"# (more accurate; slow on phones without an FPU like the SC6531, fine on faster chips).\n"
"m3d_all_float = 0\n";

extern int gfx_diag_keys, gfx_dump_poly, m3g_res_div, m3g_skip_tiny, m3g_affine, m3d_all_float;
static void set_str(char *d, size_t n, const char *s) {
	size_t l = strlen(s);
	if (l >= n) l = n - 1;
	memcpy(d, s, l); d[l] = 0;
}
static int num_or_auto(const char *v) { return strcmp(v, "auto") ? atoi(v) : 0; }

static int cfg_game;        /* 1 while reading a game's own APP.CFG */
/* options that make no sense for one game (they decide where things are found or how the hardware is set up) */
static int global_only_key(const char *k) {
	static const char *const g[] = { "classpath", "data_dir", "data_folders", "swap", "swap_file", "swap_kb", "lcd_resolution", "lcd_commands", 0 };
	for (int i = 0; g[i]; i++) if (!strcmp(k, g[i])) return 1;
	return 0;
}
static void cfg_apply(const char *k, const char *v) {
	if (!strncmp(k, "gui_", 4)) return;               /* settings of the optional GUI, not for the VM */
	if (cfg_game && global_only_key(k)) { printf("APP.CFG: '%s' is not allowed here\n", k); return; }
	if (!strcmp(k, "lcd_resolution")) set_str(cfg.lcd_res, sizeof cfg.lcd_res, v);
	else if (!strcmp(k, "midlet_resolution")) set_str(cfg.midlet_res, sizeof cfg.midlet_res, v);
	else if (!strcmp(k, "scale")) set_str(cfg.scale, sizeof cfg.scale, v);
	else if (!strcmp(k, "fps_limit")) set_str(cfg.fps, sizeof cfg.fps, v);
	else if (!strcmp(k, "jazelle")) set_str(cfg.jazelle, sizeof cfg.jazelle, v);
	else if (!strcmp(k, "jazelle_exclude")) set_str(cfg.jz_excl, sizeof cfg.jz_excl, v);
	else if (!strcmp(k, "app_properties")) set_str(cfg.app_props, sizeof cfg.app_props, v);
	else if (!strcmp(k, "classpath")) set_str(cfg.cp, sizeof cfg.cp, v);
	else if (!strcmp(k, "data_dir")) set_str(cfg.data_dir, sizeof cfg.data_dir, v);
	else if (!strcmp(k, "data_folders")) cfg.data_folders = atoi(v);
	else if (!strcmp(k, "diagonal_keys")) gfx_diag_keys = atoi(v);
	else if (!strcmp(k, "dump_poly")) gfx_dump_poly = atoi(v);
	else if (!strcmp(k, "m3g_res_div")) m3g_res_div = atoi(v);
	else if (!strcmp(k, "m3g_skip_tiny")) m3g_skip_tiny = atoi(v);
	else if (!strcmp(k, "m3g_affine")) m3g_affine = atoi(v);
	else if (!strcmp(k, "m3d_all_float")) m3d_all_float = atoi(v);
	else if (!strcmp(k, "draw_direction")) set_str(cfg.dir, sizeof cfg.dir, v);
	else if (!strcmp(k, "draw_direction_keys")) set_str(cfg.dir_keys, sizeof cfg.dir_keys, v);
	else if (!strcmp(k, "rotate") || !strcmp(k, "rotate_mode") || !strcmp(k, "rotate_keys")) (void)0;   /* old options, ignored */
	else if (!strcmp(k, "lcd_commands")) set_str(cfg.lcd_cmds, sizeof cfg.lcd_cmds, v);
	else if (!strcmp(k, "swap")) cfg.swap = atoi(v);
	else if (!strcmp(k, "swap_file")) set_str(cfg.swap_file, sizeof cfg.swap_file, v);
	else if (!strcmp(k, "swap_kb")) cfg.swap_kb = atoi(v);
	else if (!strcmp(k, "vsync")) cfg.vsync = atoi(v);
	else if (!strcmp(k, "fps_log")) cfg.fps_log = atoi(v);
	else if (!strcmp(k, "heap_kb")) cfg.heap_kb = num_or_auto(v);
	else if (!strcmp(k, "meta_kb")) cfg.meta_kb = num_or_auto(v);
	else if (!strcmp(k, "thread_stack_kb")) cfg.tstack_kb = num_or_auto(v);
	else if (!strcmp(k, "reserve_kb")) cfg.reserve_kb = atoi(v);
	else printf("fpjvm.cfg: unknown key '%s'\n", k);
}

extern int swap_on; extern char swap_path[96]; extern uint32_t swap_cap; extern void swap_setup(void);
static int cfg_missing;
static void cfg_create(const char *path) {
	FILE *f = fopen(path, "wb");
	if (f) { fwrite(default_cfg, 1, sizeof default_cfg - 1, f); fclose(f); printf("created %s\n", path); }
	else printf("no %s (using defaults)\n", path);
	fflush(stdout);
}
static void cfg_load(const char *path) {
	FILE *f = fopen(path, "rb");
	char *buf, *p, *end; long n;
	if (!f) { if (!cfg_game) cfg_missing = 1; return; }
	buf = malloc(8193); n = buf ? fread(buf, 1, 8192, f) : 0; fclose(f);
	if (!buf) return;
	buf[n] = 0;
	for (p = buf; *p; p = end) {
		char *k, *v, *e;
		end = p; while (*end && *end != '\n') end++;
		if (*end) *end++ = 0;
		e = strchr(p, '#'); if (e) *e = 0;
		v = strchr(p, '='); if (!v) continue;
		*v++ = 0; k = p;
		while (*k == ' ' || *k == '\t') k++;
		e = k + strlen(k); while (e > k && (e[-1] <= ' ')) *--e = 0;
		while (*v == ' ' || *v == '\t') v++;
		e = v + strlen(v); while (e > v && (e[-1] <= ' ')) *--e = 0;
		if (*k) cfg_apply(k, v);
	}
	free(buf);
}

static int parse_res(const char *s, int *w, int *h) {
	char *e; long a = strtol(s, &e, 10), b;
	if (e == s || (*e != 'x' && *e != 'X')) return 0;
	b = strtol(e + 1, &e, 10);
	if (a < 16 || b < 16 || a > 1024 || b > 1024) return 0;
	*w = a; *h = b; return 1;
}

/* ------------------------------------------------------------ display */
static uint16_t *framebuf; static void *framebuf_mem;
static unsigned lcd_w, lcd_h;
static uint32_t refresh_milli;  /* LCD refresh rate in mHz */
static uint32_t period_us, deadline_us;
static int refresh_busy;
static char con_lines[24][41]; static int con_n, con_col;
static int con_gfx;          /* the midlet has started drawing: log lines no longer pop up over it */
static int con_view;         /* console currently shown (key combination) */
static uint16_t *con_buf; static void *con_mem;
static void con_draw(void);
static void con_toggle(void);
static void pause_menu(void);

static uint32_t now_us(void) { return sys_timer_ms() * 1000u; }

static uint32_t measure_refresh(void) {
	uint32_t t0, t1, n = 0;
	sys_start_refresh(); sys_wait_refresh();
	t0 = sys_timer_ms();
	do { sys_start_refresh(); sys_wait_refresh(); n++; t1 = sys_timer_ms(); } while (n < 12 || t1 - t0 < 250);
	return (uint32_t)((uint64_t)n * 1000000u / (t1 - t0));
}

extern void sys_lcd_write(int cmd, const uint8_t *d, unsigned n);
extern int gfx_soft_rot;
extern int gfx_present_buf(uint16_t *src, int sw, int sh);
static int key_turn;
/* Extra key turn, same tables as the platform's --rotate (sys_getkeymap): arrows 4..7 and digits 1..9. */
static int key_remap(int a) {
	static const unsigned char tab[4][13] = {
		{ "\004\005\006\007123456789" }, { "\007\006\004\005369258147" },
		{ "\005\004\007\006987654321" }, { "\006\007\005\004741852963" } };
	if (!key_turn) return a;
	if (a >= 4 && a <= 7) return tab[key_turn][a - 4];
	if (a >= 0x31 && a <= 0x39) return tab[key_turn][4 + a - 0x31];
	return a;
}
static int dir_q(const char *v) { int n = atoi(v); if (n >= 90) n /= 90; return n & 3; }
/* draw_direction: the picture is stored turned in the framebuffer, in software. The LCD and the platform
   rotation are never touched. 90 looks like the platform's --rotate 1 would, 270 like --rotate 3. */
static void apply_direction(void) {
	unsigned q = dir_q(cfg.dir);
	if (!q) return;
	gfx_soft_rot = (4 - q) & 3;
	key_turn = strcmp(cfg.dir_keys, "auto") ? dir_q(cfg.dir_keys) : q;   /* turned here, the platform key table is not touched */
	printf("draw direction %u (keys turned %u)\n", q * 90, key_turn);
}
static void lcd_send_cmds(const char *s) {
	while (*s) {
		uint8_t b[33]; int n = 0, cmd = -1; char *e;
		while (*s == ' ' || *s == ';') s++;
		if (!*s) break;
		for (;;) {
			unsigned long v = strtoul(s, &e, 16);
			if (e == s) break;
			if (cmd < 0) cmd = (int)v; else if (n < 32) b[n++] = (uint8_t)v;
			s = e; while (*s == ' ') s++;
			if (*s == ',') s++; else break;
		}
		if (cmd < 0) { s++; continue; }
		sys_lcd_write(cmd, b, n);
		printf("lcd cmd %02x + %d bytes\n", cmd, n);
	}
}
extern int gfx_midlet_w, gfx_midlet_h;
static void draw_test(void) {
	static uint16_t pat[160 * 120];
	int x, y, f; uint32_t t0 = sys_timer_ms();
	gfx_midlet_w = (gfx_soft_rot & 1) ? lcd_h : lcd_w; gfx_midlet_h = (gfx_soft_rot & 1) ? lcd_w : lcd_h;
	printf("draw test: LCD %ux%u, soft %d\n", lcd_w, lcd_h, gfx_soft_rot); fflush(stdout);
	for (f = 0; sys_timer_ms() - t0 < 8000; f++) {
		for (y = 0; y < 120; y++) for (x = 0; x < 160; x++) {
			uint16_t c = 0x0000;
			if (x < 20 && y < 20) c = 0xf800;               /* top-left red */
			else if (x >= 140 && y < 20) c = 0x07e0;        /* top-right green */
			else if (x < 20 && y >= 100) c = 0x001f;        /* bottom-left blue */
			else if (x == 0 || y == 0 || x == 159 || y == 119) c = 0xffff;
			else if (x == (f * 3) % 160) c = 0xffe0;
			pat[y * 160 + x] = c;
		}
		while (gfx_present_buf(pat, 160, 120) > 0) sys_wait_ms(1);
	}
}
static int started;
static void gfx_pace(void) {
	if (!strcmp(cfg.fps, "auto")) period_us = refresh_milli ? 1000000000u / refresh_milli : 0;
	else { int f = atoi(cfg.fps); period_us = f > 0 ? 1000000u / f : 0; }
	deadline_us = now_us();
}
static int gfx_init(void) {
	struct sys_display *d = &sys_data.display;
	int w, h;
	if (strcmp(cfg.lcd_res, "auto") && parse_res(cfg.lcd_res, &w, &h)) {
		d->w2 = w; d->h2 = h;   /* custom panel size */
	} else { d->w2 = d->w1; d->h2 = d->h1; }
	lcd_w = d->w2; lcd_h = d->h2;
	if (framebuf_mem) { if (refresh_busy) { sys_wait_refresh(); refresh_busy = 0; } free(framebuf_mem); framebuf_mem = NULL; }
	framebuf_mem = malloc(lcd_w * lcd_h * 2 + 31);
	if (!framebuf_mem) return 0;
	framebuf = (uint16_t*)(((intptr_t)framebuf_mem + 31) & ~31);
	memset(framebuf, 0, lcd_w * lcd_h * 2);
	sys_framebuffer(framebuf);
	if (!started) { sys_start(); started = 1; }
	if (!refresh_milli) refresh_milli = measure_refresh();
	gfx_pace();
	if (con_n || con_col) con_draw();
	return 1;
}

extern int gfx_midlet_w, gfx_midlet_h, gfx_scale_mode, gfx_fps_log;
extern const char *fs_dir;

/* hooks used by lcdui.c */
uint16_t *plat_fb(int *w, int *h) { *w = lcd_w; *h = lcd_h; return framebuf; }
int plat_ready(void) {
	if (period_us) {
		uint32_t t = now_us();
		if ((int32_t)(deadline_us - t) > 0) { uint32_t ms = (deadline_us - t) / 1000; return ms ? (int)ms : 1; }
	}
	if (refresh_busy && cfg.vsync) { sys_wait_refresh(); refresh_busy = 0; }
	return 0;
}
int plat_flip(void) {
	uint32_t t = now_us();
	con_gfx = 1;
	if (refresh_busy) { sys_wait_refresh(); refresh_busy = 0; }
	deadline_us += period_us;
	if ((int32_t)(t - deadline_us) > (int32_t)(period_us * 2)) deadline_us = t;
	sys_start_refresh();
	refresh_busy = 1;
	return 0;
}
int plat_key_poll(int *code, int *down) {
	int key, type = sys_event(&key);
	if (type == EVENT_KEYDOWN || type == EVENT_KEYUP) {
		/* dial + power: the power key has no code of its own, it only sets bit 15 on the key pressed while it is held */
		if (type == EVENT_KEYDOWN && key == (0x01 | 0x8000)) { pause_menu(); return 0; }
	}
	if (type == EVENT_KEYDOWN || type == EVENT_KEYUP) { *code = key_remap(key & 0x7fff); *down = type == EVENT_KEYDOWN; return 1; }
	if (type == EVENT_QUIT) { fp_terminate = 1; plat_exit(0); }
	return 0;
}

/* Used by the frame-limiter test and non-game screens. */
void gfx_present(void) {
	while (plat_ready() > 0) sys_wait_ms(1);
	plat_flip();
	if (cfg.vsync) { sys_wait_refresh(); refresh_busy = 0; }
}

/* Tiny on-screen text console (SD boot has no USB console to read errors from). */
static void con_draw(void) {
	const FontData *f = &fp_fonts[0]; int y, i, lh = f->height + 1, rows = lcd_h / lh;
	uint16_t *fb = con_view && con_buf ? con_buf : framebuf;
	if (!fb) return;
	memset(fb, 0, lcd_w * lcd_h * 2);
	if (rows > 24) rows = 24;
	for (i = 0; i < rows && i <= con_n; i++) {
		const char *s; int x = 2, k;
		int idx = con_n - (rows - 1) + i; if (con_n < rows) idx = i;
		if (idx < 0 || idx > con_n) continue;
		s = con_lines[idx % 24]; y = i * lh;
		for (k = 0; s[k]; k++) {
			unsigned ch = (unsigned char)s[k]; const Glyph *g; int r, c, bs;
			if (ch < 32 || ch > 255) ch = '?';
			g = &f->g[ch - 32]; bs = (g->w + 7) >> 3;
			for (r = 0; r < g->h; r++) for (c = 0; c < g->w; c++) {
				int xx = x + g->xo + c, yy = y + g->yo + r;
				if (xx >= 0 && xx < (int)lcd_w && yy >= 0 && yy < (int)lcd_h && (f->bits[g->off + r * bs + (c >> 3)] & (0x80 >> (c & 7))))
					fb[yy * lcd_w + xx] = 0xffff;
			}
			x += g->adv;
		}
	}
	if (refresh_busy) { sys_wait_refresh(); refresh_busy = 0; }
	sys_start_refresh(); sys_wait_refresh();
}
static void console_put(const char *buf, int n) {
	int i, dirty = 0;
	for (i = 0; i < n; i++) {
		char c = buf[i];
		if (c == '\n') { con_n++; con_col = 0; con_lines[con_n % 24][0] = 0; dirty = 1; }
		else if (c >= 32 && con_col < 40) { con_lines[con_n % 24][con_col++] = c; con_lines[con_n % 24][con_col] = 0; }
	}
	if (dirty && (!con_gfx || con_view)) con_draw();
}
/* Power + left soft + right soft toggles between the game picture and the boot console. */
static void con_toggle(void) {
	if (!con_view) {
		if (!framebuf) return;
		if (!plat_can_alloc((size_t)lcd_w * lcd_h * 2 + 31 + 16384)) return;     /* the phone's malloc aborts instead of failing */
		con_mem = malloc(lcd_w * lcd_h * 2 + 31);
		if (!con_mem) return;
		con_buf = (uint16_t*)(((intptr_t)con_mem + 31) & ~31);
		con_view = 1;
		sys_framebuffer(con_buf);      /* show the console buffer first: con_draw refreshes the screen */
		con_draw();
	} else {
		con_view = 0;
		sys_framebuffer(framebuf);
		if (refresh_busy) { sys_wait_refresh(); refresh_busy = 0; }
		sys_start_refresh(); sys_wait_refresh();
		free(con_mem); con_mem = NULL; con_buf = NULL;
	}
}


/* ------------------------------------------------------------ pause menu
 * Dial + Power while a game runs: the game stops (this function does not return until Resume) and a small menu
 * is drawn over the picture. Only a few KB of code, no GUI is loaded. The pixels under the menu are kept in a
 * small buffer and put back afterwards. */
int fp_gui_err;             /* the GUI overlay could not be loaded (see ovl_load.c) */
int fp_gui_mode;            /* 1 when started with -gui: Exit to Menu works */
int fp_gui_retained;        /* 1 when the GUI is kept in RAM: Suspend works */
int fp_exit_to_gui;         /* set by Exit to Menu, read by the caller of the VM */
#define PM_RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
static int pm_lw, pm_lh, pm_rot; static const FontData *pm_f;
static void pm_xy(int lx, int ly, int *px, int *py) {      /* picture position -> LCD buffer position (see present_core2) */
	int pw = (int)lcd_w, ph = (int)lcd_h;
	switch (pm_rot) {
	case 1: *px = pw - 1 - ly; *py = lx; break;
	case 2: *px = pw - 1 - lx; *py = ph - 1 - ly; break;
	case 3: *px = ly; *py = ph - 1 - lx; break;
	default: *px = lx; *py = ly;
	}
}
static int pm_clx0 = -1, pm_clx1 = 1 << 30;      /* horizontal clip (picture columns) for text that scrolls sideways */
static void pm_fill(int x, int y, int w, int h, uint16_t c) {
	for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
		int px, py, lx = x + i, ly = y + j;
		if (lx < pm_clx0 || lx > pm_clx1 || ly < 0 || ly < 0 || lx >= pm_lw || ly >= pm_lh) continue;
		pm_xy(lx, ly, &px, &py); framebuf[py * lcd_w + px] = c;
	}
}
static int pm_tw(const char *s) { int w = 0; for (; *s; s++) { unsigned ch = (unsigned char)*s; if (ch < 32) ch = '?'; w += pm_f->g[ch - 32].adv; } return w; }
static void pm_text(int x, int y, const char *s, uint16_t col) {
	for (; *s; s++) {
		unsigned ch = (unsigned char)*s; const Glyph *g; int r, c, bs;
		if (ch < 32) ch = '?';
		g = &pm_f->g[ch - 32]; bs = (g->w + 7) >> 3;
		for (r = 0; r < g->h; r++) for (c = 0; c < g->w; c++)
			if (pm_f->bits[g->off + r * bs + (c >> 3)] & (0x80 >> (c & 7))) pm_fill(x + g->xo + c, y + g->yo + r - pm_f->ascent, 1, 1, col);
		x += g->adv;
	}
}
static int pm_wait_key(void) {      /* raw key code of the next key press */
	int key;
	for (;;) {
		int t = sys_event(&key);
		if (t == EVENT_KEYDOWN) return key;
		if (t == EVENT_QUIT) { fp_terminate = 1; plat_exit(0); }
		if (t == EVENT_END) sys_wait_ms(20);
	}
}
static void pm_show(void) {
	if (refresh_busy) { sys_wait_refresh(); refresh_busy = 0; }
	sys_start_refresh(); sys_wait_refresh();
}
static void pm_box(int x, int y, int w, int h, const char *title) {
	pm_fill(x, y, w, h, PM_RGB(90, 106, 133));
	pm_fill(x + 1, y + 1, w - 2, h - 2, PM_RGB(18, 24, 36));
	pm_fill(x + 1, y + 1, w - 2, pm_f->height + 4, PM_RGB(30, 42, 66));
	pm_text(x + (w - pm_tw(title)) / 2, y + 3 + pm_f->ascent, title, PM_RGB(230, 236, 245));
}
extern size_t heap_free_bytes(void), heap_total_bytes(void);
static size_t largest_block(void);
int genv_stats(char l[][48], int max);
/* the same statistics as the GUI's page, in the pause box: Up/Down (2/8) scroll a line, Left/Right (4/6 turned the same way) scroll sideways, any other key goes back */
static void pm_stats(int bx, int by, int bw, int bh) {
	char l[28][48]; const char *lab[28], *val[28]; int n, i, top = 0, xo = 0, lh = pm_f->height + 3, hdr = pm_f->height + 6, ftr = pm_f->height + 6, key;
	const uint16_t bg = PM_RGB(18, 24, 36), dim = PM_RGB(150, 170, 200), fr = PM_RGB(90, 106, 133);
	for (;;) {
		int per = (bh - hdr - ftr) / lh, vis = bw - 14, cwid, w;
		n = genv_stats(l, 28);
		for (i = 0; i < n; i++) { char *c = strchr(l[i], ':'); if (c) { *c = 0; lab[i] = l[i]; val[i] = c + 1 + (c[1] == ' '); } else { lab[i] = l[i]; val[i] = ""; } }
		cwid = vis; for (i = 0; i < n; i++) { w = pm_tw(lab[i]) + pm_tw(val[i]) + 2 * pm_tw("W"); if (w > cwid) cwid = w; }
		if (per < 1) per = 1;
		if (top > n - per) top = n - per; if (top < 0) top = 0;
		if (xo > cwid - vis) xo = cwid - vis; if (xo < 0) xo = 0;
		pm_box(bx, by, bw, bh, "System stats");
		pm_clx0 = bx + 7; pm_clx1 = bx + bw - 8;
		for (i = 0; i < per && top + i < n; i++) {
			int ty = by + hdr + i * lh + pm_f->ascent;
			pm_text(bx + 7 - xo, ty, lab[top + i], dim);
			pm_text(bx + 7 - xo + cwid - pm_tw(val[top + i]), ty, val[top + i], 0xffff);
		}
		pm_clx0 = -1; pm_clx1 = 1 << 30;
		pm_fill(bx, by + hdr, 6, bh - hdr, bg); pm_fill(bx + bw - 6, by + hdr, 6, bh - hdr, bg);     /* the box edge hides what scrolled out */
		pm_fill(bx, by + hdr, 1, bh - hdr, fr); pm_fill(bx + bw - 1, by + hdr, 1, bh - hdr, fr); pm_fill(bx, by + bh - 1, bw, 1, fr);
		pm_fill(bx + 1, by + bh - ftr, bw - 2, ftr - 1, bg);
		if (n > per) { int th = (bh - hdr - ftr) * per / n, ty = by + hdr + (bh - hdr - ftr - th) * top / (n - per); if (th < 4) th = 4; pm_fill(bx + bw - 4, ty, 2, th, fr); }
		if (cwid > vis) { int tl = vis * vis / cwid, tx = bx + 7 + (vis - tl) * xo / (cwid - vis); if (tl < 6) tl = 6; pm_fill(bx + 7, by + bh - ftr + 1, vis, 1, bg); pm_fill(tx, by + bh - ftr, tl, 2, fr); }
		pm_text(bx + 7, by + bh - pm_f->height + pm_f->ascent - 3, "Arrows: scroll  other: back", dim);
		pm_show();
		key = key_remap(pm_wait_key() & 0x7fff);
		if (key == 0x05 || key == '8') top++; else if (key == 0x04 || key == '2') top--;
		else if (key == 0x07 || key == '6') xo += pm_tw("W") * 2; else if (key == 0x06 || key == '4') xo -= pm_tw("W") * 2;
		else return;
	}
}
static void pause_menu(void) {
	static const char *const names[6] = { "Resume", "Suspend", "Console log", "System stats", "Exit to Menu", "Terminate" };
	int en[6] = { 1, fp_gui_retained, 1, 1, fp_gui_mode, 1 };
	int i, sel = 0, bx, by, bw, bh, lh, nx, ny, px0, py0, px1, py1, x, y; uint32_t t0; uint16_t *save = NULL; size_t sn;
	if (!framebuf || con_view) return;
	pm_rot = gfx_soft_rot & 3; pm_lw = pm_rot & 1 ? (int)lcd_h : (int)lcd_w; pm_lh = pm_rot & 1 ? (int)lcd_w : (int)lcd_h;
	pm_f = &fp_fonts[(lcd_w >= 200 && lcd_h >= 200) ? 1 : 0];
	lh = pm_f->height + 4;
	bw = 0; for (i = 0; i < 6; i++) { int w = pm_tw(names[i]); if (w > bw) bw = w; }
	bw += 24; { int sw = pm_tw("LCD 240x320, game 240x320") + 14; if (sw > bw) bw = sw; }
	if (bw > pm_lw - 4) bw = pm_lw - 4;
	bh = pm_f->height + 8 + 6 * lh + 6;
	if (bh < pm_f->height + 8 + 5 * (pm_f->height + 3) + pm_f->height + 8) bh = pm_f->height + 8 + 5 * (pm_f->height + 3) + pm_f->height + 8;
	if (bh > pm_lh - 2) bh = pm_lh - 2;
	bx = (pm_lw - bw) / 2; by = (pm_lh - bh) / 2;
	/* keep the pixels under the box (as stored in the LCD buffer, whatever the turn) */
	{ int ax, ay, bx2, by2; pm_xy(bx, by, &ax, &ay); pm_xy(bx + bw - 1, by + bh - 1, &bx2, &by2);
	  px0 = ax < bx2 ? ax : bx2; px1 = ax < bx2 ? bx2 : ax; py0 = ay < by2 ? ay : by2; py1 = ay < by2 ? by2 : ay; }
	sn = (size_t)(px1 - px0 + 1) * (size_t)(py1 - py0 + 1) * 2;
	/* too little RAM to keep the pixels under the box: the menu still opens (the game repaints what is under it when it carries on) */
	if (plat_can_alloc(sn + 4096)) save = malloc(sn); else printf("pause menu: no memory to keep the picture\n");
	if (save) for (y = py0; y <= py1; y++) memcpy(save + (size_t)(y - py0) * (px1 - px0 + 1), framebuf + y * lcd_w + px0, (size_t)(px1 - px0 + 1) * 2);
	t0 = sys_timer_ms();
	for (;;) {
		int key, k;
		pm_box(bx, by, bw, bh, "Paused");
		for (i = 0; i < 6; i++) {
			int iy = by + pm_f->height + 8 + i * lh;
			uint16_t col = en[i] ? 0xffff : PM_RGB(100, 108, 120);
			if (i == sel) pm_fill(bx + 3, iy, bw - 6, lh - 1, en[i] ? PM_RGB(45, 108, 223) : PM_RGB(40, 48, 62));
			pm_text(bx + 12, iy + 2 + pm_f->ascent, names[i], col);
		}
		pm_show();
		key = pm_wait_key(); k = key_remap(key & 0x7fff);
		if (key == (0x01 | 0x8000) || k == 0x09) break;                         /* Dial+Power again, or Right soft: resume */
		if (k == '0') break;                                                     /* 0: resume */
		if (k == '4') k = 0x04; else if (k == '6') k = 0x05;                   /* number keys: 2/4 up, 8/6 down, 5 = OK */
		else if (k == '2') k = 0x04; else if (k == '8') k = 0x05; else if (k == '5') k = 0x0d;
		if (k == 0x04) { do sel = (sel + 5) % 6; while (0); }
		else if (k == 0x05) sel = (sel + 1) % 6;
		else if (k == 0x0d || k == 0x08) {
			if (!en[sel]) continue;
			if (sel == 0) break;
			if (sel == 2) {        /* the boot console, full screen */
				con_toggle();
				if (con_view) { pm_wait_key(); con_toggle(); }
				else { pm_box(bx, by, bw, bh, "Console log"); pm_text(bx + 8, by + pm_f->height + 12 + pm_f->ascent, "Not enough memory", 0xffff); pm_show(); pm_wait_key(); }
			}
			if (sel == 1) {   /* Suspend: the GUI (kept in RAM) over the frozen game; Resume brings the picture back */
				extern const char *gui_suspended(const char *jar);
				size_t fn = (size_t)lcd_w * lcd_h * 2, ss = 40960, an = 2 * fn + ss + 32768; uint16_t *fsave = NULL; char *stk = NULL;
				uint8_t *ar; const char *nj; int kt = key_turn;
				/* RAM for the GUI: first a block of the Java heap (pictures are swapped out to make room when swap is on), else what the reserve has left */
				{ extern uint8_t *heap_borrow(uint32_t bytes); extern void gui_arena_set(void *p, size_t n);
				  ar = heap_borrow((uint32_t)an);
				  if (ar) { fsave = (uint16_t *)ar; stk = (char *)ar + fn; gui_arena_set(ar + fn + ss, an - fn - ss); printf("suspend: %u KB borrowed from the Java heap\n", (unsigned)(an >> 10)); }
				  else if (plat_can_alloc(fn + ss + 8192 + 98304 + 8192)) { fsave = malloc(fn); stk = malloc(ss); } }
				if (!fsave || !stk) {
					if (!ar) { free(fsave); free(stk); }
					pm_box(bx, by, bw, bh, "Suspend");
					{ char nb[48]; pm_text(bx + 8, by + pm_f->height + 12 + pm_f->ascent, "Not enough memory", 0xffff);
					  snprintf(nb, sizeof nb, "free %u KB, needs %u KB", (unsigned)(largest_block() >> 10), (unsigned)((fn + ss + 8192 + 98304 + 8192) >> 10));
					  pm_text(bx + 8, by + pm_f->height + 12 + pm_f->ascent + lh, nb, 0xffff);
					  pm_text(bx + 8, by + pm_f->height + 12 + pm_f->ascent + 2 * lh, "(reserve_kb, or swap = 1)", 0xffff); }
					pm_show(); pm_wait_key(); continue;
				}
				if (save) for (y = py0; y <= py1; y++) memcpy(framebuf + y * lcd_w + px0, save + (size_t)(y - py0) * (px1 - px0 + 1), (size_t)(px1 - px0 + 1) * 2);
				memcpy(fsave, framebuf, fn);
				key_turn = 0;
				memset(stk, 0xA5, ss);     /* the GUI gets a stack of its own: the phone's is 36 KB and already deep here */
				nj = fp_call_on_stack(gui_suspended, fp_cur_jar, stk + ss);
				{ size_t u = 0; while (u < ss && (unsigned char)stk[u] == 0xA5) u++; printf("suspended GUI used %u bytes of stack\n", (unsigned)(ss - u)); }
				{ extern void gui_arena_set(void *p, size_t n); gui_arena_set(NULL, 0); }
				key_turn = kt;
				if (nj) { fp_next_jar = nj; if (!ar) { free(fsave); free(stk); } free(save); plat_exit(0); }   /* another game: main() resets the VM and starts it */
				memcpy(framebuf, fsave, fn); if (!ar) { free(fsave); free(stk); }
				pm_show();
				pause_off += sys_timer_ms() - t0;
				return;
			}
			if (sel == 3) pm_stats(bx, by, bw, bh);
			if (sel == 5) {
				pm_box(bx, by, bw, bh, "Terminate?");
				pm_text(bx + 8, by + pm_f->height + 12 + pm_f->ascent, "Stops the game and", 0xffff);
				pm_text(bx + 8, by + pm_f->height + 12 + pm_f->ascent + lh, "the whole program.", 0xffff);
				pm_text(bx + 8, by + bh - pm_f->height - 2 + pm_f->ascent - 2, "OK: yes   other: no", PM_RGB(150, 170, 200));
				pm_show();
				{ int k = key_remap(pm_wait_key() & 0x7fff); if (k == 0x0d || k == '5') { free(save); fp_terminate = 1; plat_exit(0); } }
			}
			if (sel == 4 && fp_gui_mode) { fp_exit_to_gui = 1; free(save); plat_exit(0); }   /* back to the GUI: main() resets the VM */
		}
	}
	if (save) for (y = py0; y <= py1; y++) memcpy(framebuf + y * lcd_w + px0, save + (size_t)(y - py0) * (px1 - px0 + 1), (size_t)(px1 - px0 + 1) * 2);
	free(save);
	pm_show();
	pause_off += sys_timer_ms() - t0;
	(void)nx; (void)ny; (void)x; (void)px1;
}

static void gfx_selftest(void) {
	unsigned x, y, frame, n = 0; uint32_t t0, t1;
	printf("LCD %ux%u, refresh %u.%03u Hz, limiter %u us, vsync %d\n", lcd_w, lcd_h,
		(unsigned)(refresh_milli / 1000), (unsigned)(refresh_milli % 1000), (unsigned)period_us, cfg.vsync);
	fflush(stdout);
	t0 = sys_timer_ms();
	for (frame = 0; sys_timer_ms() - t0 < 4000; frame++, n++) {
		for (y = 0; y < lcd_h; y++)
			for (x = 0; x < lcd_w; x++)
				framebuf[y * lcd_w + x] = ((x + frame * 3) & 32) ? 0xffe0 : (y < lcd_h / 2 ? 0x001f : 0xf800);
		gfx_present();
	}
	t1 = sys_timer_ms() - t0;
	printf("%u frames in %u ms = %u.%02u fps (render work included)\n", n, (unsigned)t1,
		(unsigned)(n * 1000 / t1), (unsigned)(n * 100000 / t1 % 100));
}

/* ------------------------------------------------------------ memory */
/* The phone's malloc() aborts when it runs out, so never probe with it.
 * Walk the allocator's free list instead (layout from libc/malloc.h). */
struct _mchunk_ { void *prev; intptr_t size; };
struct _mfree_ { struct _mfree_ *next, *prev; };
extern struct _mfree_ *_mfree0;
static size_t largest_block(void) {
	struct _mfree_ *f; intptr_t best = 0;
	for (f = _mfree0; f; f = f->next) {
		intptr_t sz = ((struct _mchunk_*)f)[-1].size;
		if (sz > best) best = sz;
	}
	best -= 256;  /* header/alignment slack */
	return best > 0 ? (size_t)best : 0;
}

int plat_can_alloc(size_t n) { return largest_block() >= n + 4096; }

static int has_rt(const char *p) {
	for (; *p; p++) if (!strncmp(p, "fpjvm_rt.jar", 12)) return 1;
	return 0;
}

extern const char *fs_dir, *fs_prefix;
extern int fs_83;
void fs_short83(const char *in, char *out);
#if LIBC_SDIO >= 3
int fat_mkdir(const char *name);
#endif

void fs_longname(const char *in, char *out);
#if LIBC_SDIO >= 3
/* Create data_dir and any missing parent folders (long names are fine). */
static void make_dirs(const char *path) {
	char tmp[100]; size_t l = strlen(path), i;
	if (l >= sizeof tmp) return;
	memcpy(tmp, path, l + 1);
	while (l > 1 && (tmp[l - 1] == '/' || tmp[l - 1] == '\\')) tmp[--l] = 0;
	for (i = 1; i <= l; i++) {
		if (tmp[i] == '/' || tmp[i] == '\\' || !tmp[i]) {
			char c = tmp[i]; tmp[i] = 0;
			if (i > 1) fat_mkdir(tmp);
			tmp[i] = c;
		}
	}
}

#endif

/* The data folder of a game: data_dir + a name made from the jar's file name. folder gets the plain name. */
void game_dir_path(const char *jar, char *dir, size_t dn, char *folder) {
	char base[64], old[16]; const char *b = jar, *p; size_t n;
	for (p = jar; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
	n = strlen(b);
	if (n > 4 && !strcmp(b + n - 4, ".jar")) n -= 4;
	if (n >= sizeof base) n = sizeof base - 1;
	memcpy(base, b, n); base[n] = 0;
	fs_short83(base, old);
	fs_longname(base, folder);
	snprintf(dir, dn, "%s%s", cfg.data_dir, folder);
#if LIBC_SDIO >= 3
	{ /* a folder made by an older version (8.3 name) keeps being used if the long one doesn't exist yet */
		char od[200], probe[220]; snprintf(od, sizeof od, "%s%s/APP.TXT", cfg.data_dir, old);
		snprintf(probe, sizeof probe, "%s/APP.TXT", dir);
		if (strcmp(old, folder)) {
			FILE *t = fopen(probe, "rb");
			if (t) fclose(t);
			else if ((t = fopen(od, "rb"))) { fclose(t); snprintf(dir, dn, "%s%s", cfg.data_dir, old); }
		}
	}
#endif
}

/* The jar's full path, as stored in APP.TXT: a name without folder gets the folder the platform was started in (--dir). */
void full_jar_path(const char *jar, char *out, size_t n) {
#if LIBC_SDIO >= 3
	if (jar[0] != '/' && jar[0] != '\\') {
		const char *c = sys_data.cwd; size_t cl = strlen(c);
		snprintf(out, n, "%s%s%s", c, (cl && c[cl - 1] == '/') ? "" : "/", jar);
		return;
	}
#endif
	snprintf(out, n, "%s", jar);
}

/* The game's own settings (APP.CFG in its data folder) win over fpjvm.cfg and the launcher's parameters. */
static void game_cfg_load(const char *jar) {
	char dir[200], folder[72], path[230];
	if (!jar || !cfg.data_folders || strlen(cfg.data_dir) > 100) return;
#if LIBC_SDIO >= 3
	fs_83 = 1;
#endif
	fs_dir = cfg.data_dir;
	game_dir_path(jar, dir, sizeof dir, folder);
	snprintf(path, sizeof path, "%s/APP.CFG", dir);
	{ FILE *t = fopen(path, "rb"); if (!t) return; fclose(t); }
	printf("game config: %s\n", path);
	cfg_game = 1; cfg_load(path); cfg_game = 0;
}

/* Pick the folder (or file-name prefix) where this game keeps its saved data. */
static void setup_data_dir(const char *jar) {
	static char dir[200], pre[72];
	char folder[72], probe[220], full[200]; FILE *f;
	size_t dl = strlen(cfg.data_dir);
#if LIBC_SDIO >= 3
	fs_83 = 1;   /* FAT card: long names for new data, 8.3 names of older versions still found */
	make_dirs(cfg.data_dir);
#endif
	fs_dir = cfg.data_dir;
	if (!jar || !cfg.data_folders || dl > 100) return;
	game_dir_path(jar, dir, sizeof dir, folder);
#if LIBC_SDIO >= 3
	fat_mkdir(dir);
#endif
	strcat(dir, "/");
	snprintf(probe, sizeof probe, "%sAPP.TXT", dir);
	full_jar_path(jar, full, sizeof full);
	f = fopen(probe, "wb");
	if (f) {
		fwrite(full, 1, strlen(full), f);
		fclose(f);
		fs_dir = dir;
	} else {
		snprintf(pre, sizeof pre, "%s_", folder);
		fs_prefix = pre;
	}
}

extern int jz_probe(const char *path);
static const char *cfgpath_cur;
/* ------------------------------------------------------------ GUI front-end (only used with -gui)
 * The GUI program (gui/gui.c) sees the platform only through these functions. */
#include "gui/gui_env.h"
uint16_t *genv_fb(int *w, int *h) { *w = lcd_w; *h = lcd_h; return framebuf; }
void genv_present(void) {
	if (refresh_busy) { sys_wait_refresh(); refresh_busy = 0; }
	sys_start_refresh(); sys_wait_refresh();
}
int genv_event(int *key, int *down) {
	int k, type = sys_event(&k);
	if (type == EVENT_KEYDOWN || type == EVENT_KEYUP) { *key = key_remap(k & 0x7fff); *down = type == EVENT_KEYDOWN; return 1; }
	if (type == EVENT_QUIT) { fp_terminate = 1; plat_exit(0); }
	return 0;
}
int genv_can_alloc(size_t n) { return plat_can_alloc(n); }
uint32_t genv_ms(void) { return sys_timer_ms(); }
void genv_sleep(int ms) { uint32_t t = (uint32_t)plat_time_ms(); sys_wait_ms(ms); cl_idle += (uint32_t)plat_time_ms() - t; cpu_tick(); }
const char *genv_data_dir(void) { return cfg.data_dir; }
const char *genv_cfg_path(void) { return cfgpath_cur; }
void genv_folder_of(const char *jar, char *dir, size_t dn, char *folder) { game_dir_path(jar, dir, dn, folder); }
void genv_full_path(const char *jar, char *out, size_t n) { full_jar_path(jar, out, n); }
extern struct _mchunk_ *_heap; extern int _chip;
int genv_stats(char l[][48], int max) {
	int n = 0, i, peak; uint32_t tot = 0, fr = 0, big = 0, cpu, ahb, raw, up = (uint32_t)(plat_time_ms() / 1000);
	struct _mchunk_ *c; struct _mfree_ *f;
	extern int swap_on; extern uint32_t swap_cap;
#define L(...) do { if (n < max) snprintf(l[n++], 48, __VA_ARGS__); } while (0)
	cpu_tick(); peak = cl_val; for (i = 0; i < 20; i++) if (cl_ring[i] - 1 > peak) peak = cl_ring[i] - 1;
	for (c = _heap; c; ) {
		intptr_t sz = c->size;
		if (sz < 0) { if (sz == -(intptr_t)sizeof(void*)) break; tot += (uint32_t)-sz; c = (struct _mchunk_*)((char*)c - sz); }
		else { tot += (uint32_t)sz; c = (struct _mchunk_*)((char*)c + sz); }
	}
	for (f = _mfree0; f; f = f->next) { uint32_t sz = (uint32_t)(((struct _mchunk_*)f)[-1].size); fr += sz; if (sz > big) big = sz; }
	{ uint32_t t, addr = 0x8b00004c, r, fq;     /* same decoding as the platform's get_cpu_freq()/get_ahb_freq() */
	  if (_chip >= 2) { t = 10u | 80u << 8 | 96u << 16 | 120u << 24; if (_chip == 3) t = 10u | 80u << 8 | 40u << 16 | 60u << 24, addr -= 0xc; }
	  else t = 10u | 40u << 8 | 80u << 16 | 80u << 24;
	  r = *(volatile uint32_t *)addr; raw = r; fq = (t >> (r & 3) * 8 & 0xff) * 2600000u; cpu = fq;
	  if (_chip == 3) ahb = (*(volatile uint32_t *)0x8b000040 & 4) ? fq >> 1 : fq;
	  else if (*(volatile uint32_t *)0x8b00004c & 4) ahb = 104000000u; else ahb = fq >> 1; }
	L("CPU load: %d%% (peak %d%%)", cl_val, peak);
	L("CPU clock: %u MHz", (unsigned)(cpu / 1000000));
	L("Bus clock: %u MHz", (unsigned)(ahb / 1000000));
	L("Clock reg: 0x%x", (unsigned)raw);
	L("RAM total: %u K", (unsigned)(tot >> 10));
	L("RAM used: %u K", (unsigned)((tot - fr) >> 10));
	L("RAM free: %u K", (unsigned)(fr >> 10));
	L("Largest block: %u K", (unsigned)(big >> 10));
	L("Java heap: %u of %u K free", (unsigned)(heap_free_bytes() >> 10), (unsigned)(heap_total_bytes() >> 10));
	{ extern size_t mem_meta_used(void), mem_meta_total(void); L("Metadata: %u of %u K", (unsigned)(mem_meta_used() >> 10), (unsigned)(mem_meta_total() >> 10)); }
	L("Reserve: %d K", cfg.reserve_kb);
	L("Swap: %s", swap_on ? "on" : "off");
	if (swap_on) L("Swap limit: %u K", (unsigned)(swap_cap >> 10));
	L("Jazelle: %s", cfg.jazelle);
	L("LCD: %ux%u", lcd_w, lcd_h);
	if (gfx_midlet_w > 0) L("Game screen: %dx%d", gfx_midlet_w, gfx_midlet_h);
	L("Uptime: %u:%02u:%02u", (unsigned)(up / 3600), (unsigned)(up / 60 % 60), (unsigned)(up % 60));
#undef L
	return n;
}


static int fpjvm_main(int argc, char **argv) {
	const char *cfgpath = DEF_CFG, *cp = NULL, *jar = NULL, *midx = "1";
	int i = 1, gui = 0, selftest = 0, jzprobe = 0, drawtest = 0, benchrun = 0, benchkb = -1; const char *jad_given = NULL;
	size_t avail, meta, heap, reserve;
	char cname[300], cpbuf[300]; Class *mc; Method *mm; Class *sa; ref_t arr; int nargs;
	const char *ov_k[16], *ov_v[16]; int nov = 0;
	const char *mainargs[3]; int nmain = 0; static char propbuf[3600];

	for (; i < argc && argv[i][0] == '-'; i++) {
		if (!strcmp(argv[i], "-cfg") && i + 1 < argc) cfgpath = argv[++i];
		else if (!strcmp(argv[i], "-cp") && i + 1 < argc) cp = argv[++i];
		else if (!strcmp(argv[i], "-jar") && i + 1 < argc) {
			jar = argv[++i];
			if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') midx = argv[++i];
		}
		else if (!strcmp(argv[i], "-bench")) { benchrun = 1; if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') benchkb = atoi(argv[++i]); }
		else if (!strcmp(argv[i], "-gfxtest")) selftest = 1;
		else if (!strcmp(argv[i], "-gui")) gui = 1;
		else if (!strcmp(argv[i], "-jzprobe")) jzprobe = 1;
		else if (!strcmp(argv[i], "-drawtest")) drawtest = 1;
		else if (i + 1 < argc && nov < 16) {   /* -name value: any config key, for this run only */
			const char *n = argv[i] + 1; if (*n == '-') n++;
			if (!strcmp(n, "midlet_res")) n = "midlet_resolution";
			else if (!strcmp(n, "mr")) n = "midlet_resolution";
			else if (!strcmp(n, "dd")) n = "draw_direction";
			else if (!strcmp(n, "lcd_res")) n = "lcd_resolution";
			else if (!strcmp(n, "fps")) n = "fps_limit";
			ov_k[nov] = n; ov_v[nov++] = argv[++i];
		}
		else { printf("unknown option %s\n", argv[i]); return 2; }
	}
#if LIBC_SDIO >= 3
	if (!gfx_init()) return 1;          /* native size first, so every message is visible */
	printf("fpjvm starting\n");
#endif
	cfgpath_cur = cfgpath;
	cfg_load(cfgpath);
	for (int q = 0; q < nov; q++) { cfg_apply(ov_k[q], ov_v[q]); printf("option: %s = %s\n", ov_k[q], ov_v[q]); }
	if (jar) {   /* a .jad given instead of the jar: use its MIDlet-Jar-URL (file name part), next to the .jad */
		size_t jl = strlen(jar);
		if (jl > 4 && (!strcmp(jar + jl - 4, ".jad") || !strcmp(jar + jl - 4, ".JAD"))) {
			FILE *jf = fopen(jar, "rb");
			static char jbuf[2049], jnew[200];
			if (jf) {
				size_t n = fread(jbuf, 1, 2048, jf); fclose(jf); jbuf[n] = 0;
				const char *u = NULL; for (const char *q = jbuf; *q; q++) if (!memcmp(q, "MIDlet-Jar-URL:", 15)) { u = q; break; }
				if (u) {
					u += 15; while (*u == ' ') u++;
					const char *e = u; while (*e && *e != '\r' && *e != '\n') e++;
					const char *b = e; while (b > u && b[-1] != '/') b--;
					size_t dl = jl; while (dl > 0 && jar[dl - 1] != '/' && jar[dl - 1] != '\\') dl--;
					if (dl + (size_t)(e - b) < sizeof jnew - 1) {
						memcpy(jnew, jar, dl); memcpy(jnew + dl, b, e - b); jnew[dl + (e - b)] = 0;
						jad_given = jar; jar = jnew;
						printf("JAD %s -> jar %s\n", jad_given, jar);
					}
				} else printf("no MIDlet-Jar-URL in %s\n", jar);
			} else printf("cannot open %s\n", jar);
		}
	}
	if (gui) {   /* the optional front-end: pick a game, then carry on as if it had been given with -jar */
		extern const char *gui_run(void); extern int gui_keeps(void);
		if (!framebuf && !gfx_init()) return 1;
		fp_loop = 1;
		if (fp_next_jar) { jar = fp_next_jar; fp_next_jar = NULL; }   /* chosen over a suspended game: the GUI is still in RAM */
		else { printf("T6 gui_run\n"); fflush(stdout); jar = gui_run(); }
		if (!jar) {
			if (fp_gui_err) { extern char fp_gui_errmsg[]; printf("%s", fp_gui_errmsg); con_gfx = 0; if (con_view) con_toggle(); con_draw(); sys_wait_ms(2500); }     /* the overlay could not be loaded: leave its message on screen for a moment */
			return 0;
		}
		fp_gui_mode = 1; fp_gui_retained = gui_keeps(); set_str(fp_cur_jar, sizeof fp_cur_jar, jar);
		cfg_load(cfgpath);      /* the GUI may have changed fpjvm.cfg */
		for (int q = 0; q < nov; q++) cfg_apply(ov_k[q], ov_v[q]);
	}
	game_cfg_load(jar);
	apply_direction();
	if (cfg.lcd_cmds[0]) lcd_send_cmds(cfg.lcd_cmds);
	swap_on = cfg.swap; set_str(swap_path, sizeof swap_path, cfg.swap_file); swap_cap = (uint32_t)cfg.swap_kb * 1024; swap_setup();
	if (cp) set_str(cfg.cp, sizeof cfg.cp, cp);
	if (!has_rt(cfg.cp)) {   /* old config files: always keep the runtime library */
		snprintf(cpbuf, sizeof cpbuf, "%s;%s", DEF_CP, cfg.cp);
		set_str(cfg.cp, sizeof cfg.cp, cpbuf);
	}
	if (jar) {
		snprintf(cpbuf, sizeof cpbuf, "%s;%s", cfg.cp, jar);
		set_str(cfg.cp, sizeof cfg.cp, cpbuf);
	}
	setup_data_dir(jar); gfx_fps_log = cfg.fps_log;

	if (jar || selftest || drawtest || LIBC_SDIO >= 3) {
		int w, h;
		if (LIBC_SDIO >= 3) {
			gfx_pace();
			if ((strcmp(cfg.lcd_res, "auto") && parse_res(cfg.lcd_res, &w, &h) && ((unsigned)w != lcd_w || (unsigned)h != lcd_h))) {
				if (!gfx_init()) { printf("no memory for framebuffer\n"); return 1; }
			}
		} else if (!gfx_init()) { printf("no memory for framebuffer\n"); return 1; }
	}
	if (cfg_missing) cfg_create(cfgpath);
	if (benchrun) { extern void fp_bench(int); fp_bench(benchkb >= 0 ? benchkb : cfg.swap_kb); return 0; }
	if (selftest) { gfx_selftest(); return 0; }
	if (drawtest) { draw_test(); return 0; }
	if (jzprobe) {
		int jr = jz_probe(DEF_DATA "jzprobe.txt");
#if LIBC_SDIO >= 3
		wait_key_sd();
#endif
		return jr;
	}
	if (jar) {
		int w, h;
		gfx_midlet_w = (gfx_soft_rot & 1) ? lcd_h : lcd_w; gfx_midlet_h = (gfx_soft_rot & 1) ? lcd_w : lcd_h;
		{ extern int gfx_lcd_w, gfx_lcd_h; gfx_lcd_w = gfx_midlet_w; gfx_lcd_h = gfx_midlet_h; }
		if (strcmp(cfg.midlet_res, "auto") && parse_res(cfg.midlet_res, &w, &h)) { gfx_midlet_w = w; gfx_midlet_h = h; }
		gfx_scale_mode = !strcmp(cfg.scale, "none") ? 0 : !strcmp(cfg.scale, "integer") ? 2 : !strcmp(cfg.scale, "stretch") ? 3 : 1;
		mainargs[nmain++] = midx;
		{ /* properties: <game>.jad next to the jar, then app_properties from the config */
			size_t jl = strlen(jar), pl = 0; char jp[200];
			if (jad_given) { FILE *jf = fopen(jad_given, "rb"); if (jf) { pl = fread(propbuf, 1, 3000, jf); fclose(jf); printf("JAD: %s (%u bytes)\n", jad_given, (unsigned)pl); } }
			else if (jl > 4 && jl < sizeof jp - 1 && !strcmp(jar + jl - 4, ".jar")) {
				for (int t = 0; t < 2; t++) {
					memcpy(jp, jar, jl - 3); memcpy(jp + jl - 3, t ? "JAD" : "jad", 4);
					FILE *jf = fopen(jp, "rb");
					if (jf) { pl = fread(propbuf, 1, 3000, jf); fclose(jf); printf("JAD: %s (%u bytes)\n", jp, (unsigned)pl); break; }
				}
			}
			propbuf[pl++] = '\n';
			for (const char *q = cfg.app_props; *q && pl < sizeof propbuf - 2; q++) propbuf[pl++] = *q == ';' ? '\n' : *q;
			propbuf[pl] = 0;
			if (pl > 1) mainargs[nmain++] = propbuf;
		}
	}

	reserve = (size_t)cfg.reserve_kb * 1024;
	avail = largest_block();
	printf("RAM: largest free block %u KB\n", (unsigned)(avail >> 10)); fflush(stdout);
	if (avail < reserve + (256u << 10)) { printf("not enough memory\n"); return 1; }
	avail -= reserve;
	vm.classpath = cfg.cp;
	res_init(cfg.cp);
	vm.thread_stack_words = cfg.tstack_kb ? cfg.tstack_kb * 256 : (avail > (4u << 20) ? 4096 : 1024);
	if (cfg.meta_kb) meta = (size_t)cfg.meta_kb << 10;
	else {
		/* metadata = what the VM itself needs (GC bitmaps, mark and VM stacks, a few thread stacks) + room for the classes in the jars:
		   about 1.7x the game's class bytes, and half of the runtime library's (only part of it gets loaded); no upper limit. If a game
		   still needs more, the VM takes it from the top of the heap. */
		uint32_t cb_rt, cb_app; res_class_bytes(&cb_rt, &cb_app);
		size_t bm = (((avail >> 3) + 31) / 32) * 4 * 2;
		meta = bm + 8192 * 4 + 16 * 1024 * 4 + (size_t)vm.thread_stack_words * 4 * 6 + (size_t)cb_app / 10 * 17 + cb_rt / 2 + (32u << 10);
		if (meta < (256u << 10)) meta = 256u << 10;
		printf("metadata sized from the jars: app classes %u KB, runtime classes %u KB\n", (unsigned)(cb_app >> 10), (unsigned)(cb_rt >> 10));
	}
	if (cfg.heap_kb) heap = (size_t)cfg.heap_kb << 10;
	else heap = avail - meta - 64;
	if (meta + heap > avail) { printf("heap_kb/meta_kb too large (max %u KB)\n", (unsigned)(avail >> 10)); return 1; }
	printf("heap %u KB, metadata %u KB\n", (unsigned)(heap >> 10), (unsigned)(meta >> 10)); fflush(stdout);

	mem_init(meta, heap, 16 * 1024);
	natives_init();
	if (strcmp(cfg.jazelle, "off")) {
		int jzm = !strcmp(cfg.jazelle, "loops") ? 1 : 2;
		printf("Jazelle hardware: %s (%s)\n", jz_init(jzm) ? "on" : "not available", jzm == 2 ? "full" : "loops only");
		if (cfg.jz_excl[0]) { jz_exclude(cfg.jz_excl); printf("Jazelle excluded opcodes: %s\n", cfg.jz_excl); }
	}
	else printf("Jazelle hardware: off\n");
	if (jar) snprintf(cname, sizeof cname, "javax/microedition/midlet/Launcher");
	else {
		if (i >= argc) { printf("usage: fpjvm [-cfg file] [-cp dirs] [-jar game.jar [n]] [-gfxtest] [MainClass args]\n"); return 2; }
		snprintf(cname, sizeof cname, "%s", argv[i]);
	}
	for (char *p = cname; *p; p++) if (*p == '.') *p = '/';
	mc = class_load(cname);
	if (!mc) { printf("Error: cannot load class %s (classpath %s)\n", cname, cfg.cp); return 1; }
	mm = class_find_method(mc, "main", "([Ljava/lang/String;)V");
	if (!mm) { printf("Error: no main method in %s\n", cname); return 1; }
	nargs = jar ? nmain : argc - i - 1;
	sa = class_array_by_name("[Ljava/lang/String;");
	arr = heap_alloc(sa, nargs);
	root_push(&arr);
	for (int k = 0; k < nargs; k++) { ref_t s = str_new_utf8(jar ? mainargs[k] : argv[i + 1 + k]); OW(arr)[2 + k] = s; }
	root_pop(1);
	i = vm_run_main(mc, mm, arr);
	fflush(stdout);
	if (fp_loop) plat_exit(i);        /* GUI loop: back to the GUI */
	return i;
}

#if LIBC_SDIO >= 3
static void wait_key_sd(void) {
	uint32_t t0 = sys_timer_ms(); int key;
	printf("(press any key)\n"); fflush(stdout);
	while (sys_event(&key) != EVENT_END);
	while (sys_timer_ms() - t0 < 60000) {
		int t = sys_event(&key);
		if (t == EVENT_KEYDOWN) break;
		if (t == EVENT_END) sys_wait_ms(20);
	}
}
#else
static void wait_key_sd(void) {}
#endif

#if defined(DIAG) && DIAG
/* Boot diagnostics: DIAG=1 paints the screen red, DIAG=2 also tests the SD card files. */
static void diag_fill(uint16_t c) {
	unsigned i, n = lcd_w * lcd_h;
	for (i = 0; i < n; i++) framebuf[i] = c;
	sys_start_refresh(); sys_wait_refresh();
}

int main(int argc, char **argv) {
	struct sys_display *d = &sys_data.display;
	uint32_t t0; FILE *f; (void)argc; (void)argv;
	lcd_w = d->w2 = d->w1; lcd_h = d->h2 = d->h1;
	framebuf_mem = malloc(lcd_w * lcd_h * 2 + 31);
	framebuf = (uint16_t*)(((intptr_t)framebuf_mem + 31) & ~31);
	sys_framebuffer(framebuf);
	sys_start();
	diag_fill(0xf800);                       /* red: program started, display works */
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
#if DIAG >= 2
	f = fopen("/fpbin/config.txt", "rb");
	diag_fill(f ? 0x07e0 : 0x001f);          /* green: config.txt opened, blue: not found */
	if (f) fclose(f);
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
	f = fopen("/fpbin/fpjvm_rt.jar", "rb");
	diag_fill(f ? 0x07e0 : 0x001f);          /* same for the runtime jar */
	if (f) fclose(f);
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
	f = fopen("/games/j2me/asphalt6.jar", "rb");
	diag_fill(f ? 0x07e0 : 0x001f);          /* and the game */
	if (f) fclose(f);
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
	f = fopen("/fpbin/fpjvm.cfg", "wb");
	diag_fill(f ? 0xffe0 : 0xf81f);          /* yellow: can create files, magenta: cannot */
	if (f) { fwrite("test\n", 1, 5, f); fclose(f); }
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
#endif
	diag_fill(0xffff);                       /* white: finished */
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
	return 0;
}
#else
/* ------------------------------------------------------------ resetting the VM for another game (GUI loop) */
extern char __vmdata_start[], __vmdata_end[], __vmbss_start[], __vmbss_end[];
extern void mem_shutdown(void), res_shutdown(void), lcdui_shutdown(void), m3g_shutdown(void);
static char *vm_snap; static struct cfg cfg_pristine; static int have_pristine;
static void vm_snapshot(void) {
	size_t n = (size_t)(__vmdata_end - __vmdata_start);
	if (n && !vm_snap) { vm_snap = malloc(n); if (vm_snap) memcpy(vm_snap, __vmdata_start, n); }
	if (!have_pristine) { cfg_pristine = cfg; have_pristine = 1; }
}
/* the game is over: give back what the VM holds and put every variable of the VM modules back to its start-up value */
static void vm_reset(void) {
	printf("reset: begin\n"); mem_shutdown(); printf("reset: mem\n"); res_shutdown(); printf("reset: res\n"); lcdui_shutdown(); m3g_shutdown(); printf("reset: files\n");
	if (vm_snap) memcpy(__vmdata_start, vm_snap, (size_t)(__vmdata_end - __vmdata_start));
	memset(__vmbss_start, 0, (size_t)(__vmbss_end - __vmbss_start));
	cfg = cfg_pristine; cfg_game = 0; cfg_missing = 0; key_turn = 0; con_gfx = 0; con_view = 0; fp_exit_to_gui = 0;
	if (refresh_busy) { sys_wait_refresh(); refresh_busy = 0; }
	printf("reset: done\n");
}
int main(int argc, char **argv) {
	int rc;
#if LIBC_SDIO >= 3
	if (argc < 2) {
		printf("fpjvm: no game given.\nUse a menu line like:\n|Game| fpbin/fpjvm.bin $@0 fpjvm -jar /games/j2me/game.jar\n");
		fflush(stdout); wait_key_sd(); return 2;
	}
#endif
	vm_snapshot();
	for (;;) {
		if (!fp_setjmp(vm_jb)) { rc = fpjvm_main(argc, argv); break; }
		printf("T2 back in main\n"); fflush(stdout);
		vm_reset();       /* back from a game started by the GUI: reset, then the GUI is loaded again */
	}
	if (rc) wait_key_sd();
	return rc;
}
#endif
