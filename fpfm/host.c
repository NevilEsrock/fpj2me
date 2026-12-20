#include <sys/stat.h>
/* PC simulator: renders to PPM frames, keys scripted from argv: "t:code:d|u" like fpjvm's simulator */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "plat.h"
static uint16_t fb[320 * 320]; static uint32_t now;
static int HW = 240, HH = 320;      /* FPFM_W / FPFM_H override the simulated screen size */
static void hsize(void) { const char *w = getenv("FPFM_W"), *h = getenv("FPFM_H"); if (w) HW = atoi(w); if (h) HH = atoi(h); }
static const char *shotdir = "/tmp/fm_shots"; static int shotn;
struct ev { uint32_t t; int code, down; } evs[4096]; static int nev, evi;
uint16_t *plat_fb(int *w, int *h) { hsize(); *w = HW; *h = HH; return fb; }
void plat_present(void) {}
int plat_audio_available(void) { return 0; }
void plat_idle_reset(void) {}
int plat_cpu_load(void) { return 17; }
int plat_cpu_peak(void) { return 64; }
void plat_cpu_freeze(int on) { (void)on; }
void plat_cpu_clock(uint32_t *c, uint32_t *a, uint32_t *r) { *c = 208000000u; *a = 104000000u; *r = 3; }
static int to_sec = 30;
void plat_set_timeout(int s) { to_sec = s; }
int plat_get_timeout(void) { return to_sec; }
void plat_present_start(void) {}
void plat_present_wait(void) {}
uint32_t plat_ms(void) { return now; }
void plat_sleep(int ms) { now += ms; }
void plat_meminfo(uint32_t *t, uint32_t *f, uint32_t *b) { *t = 8u << 20; *f = 6u << 20; *b = 5u << 20; }
void plat_quit(void) { exit(0); }
const char *plat_cfg_path(void) { const char *e = getenv("FPFM_CFG"); return e ? e : "/tmp/fpfm_host.cfg"; }
void shot(void) {
	char p[256]; FILE *f; int i;
	snprintf(p, sizeof p, "%s/%02d.ppm", shotdir, shotn++);
	f = fopen(p, "wb"); fprintf(f, "P6\n%d %d\n255\n", HW, HH);
	for (i = 0; i < HW * HH; i++) { unsigned c = fb[i]; fputc((c >> 11) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f); }
	fclose(f);
}
int plat_key(int *code, int *down) {
	if (evi < nev && evs[evi].t <= now) {
		if (evs[evi].code == -1) { shot(); evi++; return 0; }
		*code = plat_remap(evs[evi].code); *down = evs[evi].down; evi++; return 1;
	}
	if (evi >= nev && now > 100000) exit(0);
	if (evi >= nev) { shot(); exit(0); }
	return 0;
}
int main(int argc, char **argv) {
	/* args: startdir  keyspec...   keyspec = code (down+up) | S (screenshot) ; code decimal or 0x.. or 'c' char */
	uint32_t t = 200; int i;
	mkdir(shotdir, 0755);
	for (i = 2; i < argc; i++) {
		const char *a = argv[i]; int c;
		if (!strcmp(a, "S")) { evs[nev].t = t; evs[nev++].code = -1; t += 100; continue; }
		if (!strncmp(a, "w", 1)) { t += atoi(a + 1); continue; }
		if ((a[0] == 'D' || a[0] == 'U') && a[1]) { evs[nev].t = t; evs[nev].code = (int)strtol(a + 1, 0, 0); evs[nev++].down = a[0] == 'D'; t += 120; continue; }
		c = a[1] ? (int)strtol(a, 0, 0) : a[0];
		evs[nev].t = t; evs[nev].code = c; evs[nev++].down = 1;
		evs[nev].t = t + 20; evs[nev].code = c; evs[nev++].down = 0;
		t += 150;
	}
	return fm_run(argc > 1 ? argv[1] : "/");
}
