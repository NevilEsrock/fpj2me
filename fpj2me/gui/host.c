/* PC test harness for the GUI: scripted keys, frames written as PPM files. Not part of the phone build.
   gcc -O1 -w -o /tmp/guihost host.c gui.c guiutil.c gui_ui.c gdraw.c ../../fpfm/fs.c -lz
   FPG_W FPG_H FPG_ROOT FPG_KEYS="d,d,ok,..."  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include <time.h>
#include "gui_env.h"
static int W = 240, H = 320; static uint16_t *fb; static char root[200] = "/tmp/guiroot", dd[220], cfg[220];
static const char *script; static int frame, tms;
uint16_t *genv_fb(int *w, int *h) { if (!fb) { const char *e; if ((e = getenv("FPG_W"))) W = atoi(e); if ((e = getenv("FPG_H"))) H = atoi(e); if ((e = getenv("FPG_ROOT"))) snprintf(root, sizeof root, "%s", e);
	fb = calloc(W * H, 2); script = getenv("FPG_KEYS"); snprintf(dd, sizeof dd, "%s/data/", root); snprintf(cfg, sizeof cfg, "%s/fpjvm.cfg", root); } *w = W; *h = H; return fb; }
#include <time.h>
static double lastt; void genv_present(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts); double t=ts.tv_sec*1000.0+ts.tv_nsec/1e6; if (getenv("FPG_TIME")) fprintf(stderr,"frame draw %.2f ms\n", t-lastt); if (getenv("FPG_NOPPM")) { lastt=t; return; } char n[100]; FILE *f; snprintf(n, sizeof n, "/tmp/guihost_%03d.ppm", frame++); f = fopen(n, "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H);
	for (int i = 0; i < W * H; i++) { int p = fb[i]; fputc((p >> 8 & 0xf8) | (p >> 13), f); fputc((p >> 3 & 0xfc) | (p >> 9 & 3), f); fputc((p << 3 & 0xf8) | (p >> 2 & 7), f); } fclose(f); clock_gettime(CLOCK_MONOTONIC,&ts); lastt=ts.tv_sec*1000.0+ts.tv_nsec/1e6; }
static int pend = -1;
int genv_event(int *key, int *down) {
	static int up_pending, hold; char tok[16]; int n = 0; static const char *p;
	if (hold) { hold = 0; return 0; }
	if (up_pending) { *key = up_pending; *down = 0; up_pending = 0; return 1; }
	if (!p) p = script ? script : "";
	if (!*p) { fprintf(stderr, "script ended\n"); exit(0); }
	while (*p && *p != ',') tok[n++] = *p++; tok[n] = 0; if (*p) p++;
	{ struct { const char *s; int k; } t[] = { {"up",4},{"dn",5},{"lf",6},{"rt",7},{"ls",8},{"rs",9},{"ok",13},{"*",42},{"#",35},{0} }; int i;
	  for (i = 0; t[i].s; i++) if (!strcmp(t[i].s, tok)) break;
	  *key = t[i].s ? t[i].k : tok[0]; }
	if (!strcmp(tok, "w")) { tms += 300; return 0; }
	if (!strcmp(tok, "okl") || !strcmp(tok, "*l") || !strcmp(tok, "1l")) { *key = tok[0] == 'o' ? 13 : tok[0]; *down = 1; up_pending = *key; tms += 700; hold = 1; return 1; }
	*down = 1; up_pending = *key; return 1;
}
int genv_can_alloc(size_t n) { (void)n; return getenv("FPG_LOWMEM") ? 0 : 1; }
uint32_t genv_ms(void) { return tms += 10; }
void genv_sleep(int ms) { tms += ms; }
const char *genv_data_dir(void) { return dd; }
const char *genv_cfg_path(void) { return cfg; }
static void fold(const char *jar, char *folder) { const char *b = strrchr(jar, '/'); char *d; snprintf(folder, 72, "%s", b ? b + 1 : jar); if ((d = strrchr(folder, '.'))) *d = 0; }
void genv_folder_of(const char *jar, char *dir, size_t dn, char *folder) { char f[72]; fold(jar, f); snprintf(dir, dn, "%s%s", dd, f); if (folder) strcpy(folder, f); }
void genv_full_path(const char *jar, char *out, size_t n) { snprintf(out, n, "%s", jar); }
int genv_stats(char l[][48], int max) { int i; for (i = 0; i < 18 && i < max; i++) snprintf(l[i], 48, i == 3 ? "A rather long statistic name: %d K of 99999 K" : "Stat %d: %d K", i, 1000 + i * 37); return i; }
int res_inflate(const uint8_t *in, uint32_t il, uint8_t *out, uint32_t ol) { z_stream z = {0}; inflateInit2(&z, -15); z.next_in = (void *)in; z.avail_in = il; z.next_out = out; z.avail_out = ol; int r = inflate(&z, Z_FINISH); inflateEnd(&z); return r == Z_STREAM_END ? 0 : -1; }
uint8_t *res_jar_read(const char *path, const char *name, uint32_t *len) { char c[600]; FILE *p; uint8_t *b = malloc(300000); snprintf(c, sizeof c, "unzip -p '%s' '%s' 2>/dev/null", path, name); p = popen(c, "r"); *len = fread(b, 1, 300000, p); pclose(p); if (!*len) { free(b); return NULL; } return b; }
int main(void) { const char *j = gui_run(); printf("result: %s\n", j ? j : "(null)"); return 0; }
