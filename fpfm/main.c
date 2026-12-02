#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "syscode.h"
#include "plat.h"

static uint16_t *fb_mem, *fb; static int fw, fh;
uint16_t *plat_fb(int *w, int *h) { *w = fw; *h = fh; return fb; }
/* sys_wait_refresh() spins forever when no refresh was started, so the state is tracked here: wait only if one is running */
static int refresh_busy;
void plat_present_wait(void) { if (refresh_busy) { sys_wait_refresh(); refresh_busy = 0; } }
void plat_present_start(void) { plat_present_wait(); sys_start_refresh(); refresh_busy = 1; }
void plat_present(void) { plat_present_start(); plat_present_wait(); }
uint32_t plat_ms(void) { return sys_timer_ms(); }
/* CPU load = share of wall time not spent in plat_sleep (idle waiting). 500 ms windows, the last 20 kept (10 s). */
static uint32_t sl_total, ld_t0, ld_s0; static int ld_val, ld_ring[20], ld_n;
static void cpu_tick(void) {
	uint32_t now = sys_timer_ms(), el = now - ld_t0;
	if (el >= 500) {
		uint32_t sl = sl_total - ld_s0; int v;
		if (sl > el) sl = el;
		v = (int)(100 - sl * 100 / el);
		ld_val = v; ld_ring[ld_n++ % 20] = v + 1;      /* +1: 0 means empty slot */
		ld_t0 = now; ld_s0 = sl_total;
	}
}
void plat_sleep(int ms) { uint32_t t = sys_timer_ms(); sys_wait_ms(ms); sl_total += sys_timer_ms() - t; cpu_tick(); }
int plat_cpu_load(void) { cpu_tick(); return ld_val; }
int plat_cpu_peak(void) { int i, p = ld_val; cpu_tick(); for (i = 0; i < 20; i++) if (ld_ring[i] - 1 > p) p = ld_ring[i] - 1; return p; }
void plat_cpu_freeze(int on) { (void)on; }
extern int _chip;
void plat_cpu_clock(uint32_t *cpu, uint32_t *ahb, uint32_t *raw) {
	/* same decoding as the platform's get_cpu_freq()/get_ahb_freq() */
	uint32_t t, addr = 0x8b00004c, r, f;
	if (_chip >= 2) { t = 10u | 80u << 8 | 96u << 16 | 120u << 24; if (_chip == 3) t = 10u | 80u << 8 | 40u << 16 | 60u << 24, addr -= 0xc; }
	else t = 10u | 40u << 8 | 80u << 16 | 80u << 24;
	r = *(volatile uint32_t *)addr; *raw = r;
	f = (t >> (r & 3) * 8 & 0xff) * 2600000u;
	*cpu = f;
	if (_chip == 3) *ahb = (*(volatile uint32_t *)0x8b000040 & 4) ? f >> 1 : f;
	else if (*(volatile uint32_t *)0x8b00004c & 4) *ahb = 104000000u;
	else *ahb = f >> 1;
}
void plat_quit(void) { exit(0); }
const char *plat_cfg_path(void) { return "/fpbin/fpfm.cfg"; }
static uint32_t idle_t0; static int to_sec = 30, dark, swallow_code = -1;
int plat_audio_available(void) { return 0; }
void plat_idle_reset(void) { idle_t0 = sys_timer_ms(); }
void plat_set_timeout(int s) { to_sec = s; idle_t0 = sys_timer_ms(); }
int plat_get_timeout(void) { return to_sec; }
int plat_key(int *code, int *down) {
	int key, t = sys_event(&key);
	if (t == EVENT_KEYDOWN || t == EVENT_KEYUP) {
		int c = key & 0x7fff, d = t == EVENT_KEYDOWN;
		idle_t0 = sys_timer_ms();
		if (dark) { dark = 0; sys_brightness(sys_data.brightness); swallow_code = d ? c : -1; return 0; }  /* the waking key does nothing else */
		if (!d && c == swallow_code) { swallow_code = -1; return 0; }
		*code = plat_remap(c); *down = d; return 1;
	}
	if (t == EVENT_QUIT) plat_quit();
	if (to_sec && !dark && sys_timer_ms() - idle_t0 > (uint32_t)to_sec * 1000u) { dark = 1; sys_brightness(0); }
	return 0;
}

struct _mchunk { struct _mchunk *prev; intptr_t size; };
struct _mfree { struct _mfree *next, *prev; };
extern struct _mchunk *_heap;
extern struct _mfree *_mfree0;
void plat_meminfo(uint32_t *total, uint32_t *freeb, uint32_t *largest) {
	struct _mchunk *c; struct _mfree *f; uint32_t t = 0, fr = 0, big = 0;
	for (c = _heap; c; ) {
		intptr_t sz = c->size;
		if (sz < 0) { if (sz == -(intptr_t)sizeof(void*)) break; t += (uint32_t)-sz; c = (struct _mchunk*)((char*)c - sz); }
		else { t += (uint32_t)sz; c = (struct _mchunk*)((char*)c + sz); }
	}
	for (f = _mfree0; f; f = f->next) {
		uint32_t sz = (uint32_t)(((struct _mchunk*)f - 1)->size);
		fr += sz; if (sz > big) big = sz;
	}
	*total = t; *freeb = fr; *largest = big;
}

int main(int argc, char **argv) {
	const char *dir = "/";
	int i, key;
	for (i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--dir")) dir = argv[i + 1];
	sys_data.display.w2 = sys_data.display.w1; sys_data.display.h2 = sys_data.display.h1;
	fw = sys_data.display.w2; fh = sys_data.display.h2;
	if (fw <= 0 || fh <= 0 || fw > 1024 || fh > 1024) return 3;
	fb_mem = malloc(fw * fh * 2 + 31);
	if (!fb_mem) return 1;
	fb = (uint16_t*)(((intptr_t)fb_mem + 31) & ~31);
	memset(fb, 0, fw * fh * 2);
	sys_framebuffer(fb);
	sys_start();
	while (sys_event(&key) != EVENT_END);
	return fm_run(dir);
}
