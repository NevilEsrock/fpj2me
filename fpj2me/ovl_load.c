/* Loader of the GUI overlay (SD build): the GUI is not part of fpjvm.bin but of fpjvm_gui.bin, read into RAM only for -gui and given back when a game
   starts (unless Keep GUI in RAM). The file is made by ovl_tool.py; see its header for the layout. gui_run() etc. below stand in for the GUI's own
   functions of the same names, so main.c is the same for the builds that have the GUI linked in. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* names for the main program's division routines, used by the overlay's stubs (gui/ovl_entry.c) */
__asm__(".global ovl_uidiv\n.set ovl_uidiv, __aeabi_uidiv\n.global ovl_uidivmod\n.set ovl_uidivmod, __aeabi_uidivmod\n"
        ".global ovl_idiv\n.set ovl_idiv, __aeabi_idiv\n.global ovl_idivmod\n.set ovl_idivmod, __aeabi_idivmod\n");
extern const struct ovl_tab_s { unsigned n, noff; const void *a[]; } ovl_tab;
#define ovl_imports (ovl_tab.a)
#define ovl_imports_n (ovl_tab.n)       /* generated: main-program symbols the overlay uses */
extern void clean_invalidate_dcache(void); extern void invalidate_icache(void);
#define OVL_FILE "/fpbin/fpjvm_gui.bin"

struct gui_ovl_api { uint32_t magic; const char *(*run)(void); int (*keeps)(void); const char *(*suspended)(const char *); void (*arena_set)(void *, size_t); };
#include <stdarg.h>
extern int fp_gui_err; char fp_gui_errmsg[160];   /* the message; main() prints it (on the SD build libc's printf goes nowhere, only main.c's goes to the console) */
static int ovl_err(const char *fmt, ...) { va_list ap; int n; va_start(ap, fmt); n = vsnprintf(fp_gui_errmsg, sizeof fp_gui_errmsg, fmt, ap); va_end(ap); return n; }
#define printf ovl_err
       /* (main.c) set when the overlay could not be loaded: main() shows the console for a moment */
static uint8_t *ovl_blk; static const struct gui_ovl_api *ovl_api;

static void ovl_free(void) { free(ovl_blk); ovl_blk = NULL; ovl_api = NULL; }

/* adds `add` to the words at the listed offsets (read from f in pieces) */
static int ovl_fix(FILE *f, uint8_t *img, uint32_t n, uint32_t add, uint32_t img_size) {
	uint32_t buf[128], i = 0;
	while (i < n) {
		uint32_t k = n - i < 128 ? n - i : 128, j;
		if (fread(buf, 4, k, f) != k) return 0;
		for (j = 0; j < k; j++) { uint32_t o = buf[j]; if ((o & 3) || o + 4 > img_size) return 0; *(uint32_t *)(img + o) += add; }
		i += k;
	}
	return 1;
}

static int ovl_load(void) {
	FILE *f; uint32_t h[8], i, exp, diff, size, bss, n_int, n_ext, n_imp, ent; uint8_t *blk; size_t tot;
	if (ovl_api) return 1;
	f = fopen(OVL_FILE, "rb");
	if (!f) { printf("GUI overlay not found:\n%s\nPut it next to fpjvm.bin\n", OVL_FILE); fp_gui_err = 1; return 0; }
	if (fread(h, 4, 8, f) != 8 || h[0] != 0x4f475046u || h[1] != 1) { printf("GUI overlay: not a valid file\n%s\n", OVL_FILE); fp_gui_err = 1; fclose(f); return 0; }
	size = h[2]; bss = h[3]; n_int = h[4]; n_ext = h[5]; n_imp = h[6]; ent = h[7];
	if (n_imp != ovl_imports_n) { printf("GUI overlay is from another build\nof fpjvm.bin (%u/%u imports).\nUse fpjvm_gui.bin from the same zip\n", (unsigned)n_imp, ovl_imports_n); fp_gui_err = 1; fclose(f); return 0; }
	/* it was linked against this program's addresses: check them (all must be shifted by the same amount, the load difference) */
	diff = 0;
	for (i = 0; i < n_imp; i++) {
		if (fread(&exp, 4, 1, f) != 1) { printf("GUI overlay is damaged:\n%s\n", OVL_FILE); fp_gui_err = 1; fclose(f); return 0; }
		if (i == 0) diff = (uint32_t)ovl_imports[0] - exp;
		else if ((uint32_t)ovl_imports[i] - exp != diff) { printf("GUI overlay is from another build\nof fpjvm.bin (symbol %u).\nUse fpjvm_gui.bin from the same zip\n", i); fp_gui_err = 1; fclose(f); return 0; }
	}
	tot = (size_t)size + bss + 8;
	blk = malloc(tot);
	if (!blk) { printf("GUI overlay: not enough RAM\n(needs %u KB)\n", (unsigned)(tot >> 10)); fp_gui_err = 1; fclose(f); return 0; }
	{ uint8_t *img = (uint8_t *)(((uintptr_t)blk + 7) & ~(uintptr_t)7);
	  if (fread(img, 1, size, f) != size) goto bad;
	  memset(img + size, 0, bss);
	  if (!ovl_fix(f, img, n_int, (uint32_t)(uintptr_t)img, size)) goto bad;     /* the overlay's own addresses (it was linked at 0) */
	  if (!ovl_fix(f, img, n_ext, diff, size)) goto bad;                           /* the main program's addresses */
	  fclose(f);
	  clean_invalidate_dcache(); invalidate_icache();                              /* the code was written as data */
	  ovl_blk = blk; ovl_api = (const struct gui_ovl_api *)(img + ent);
	  if (ovl_api->magic != 0x4f475046u) { printf("GUI overlay: bad entry table\n"); fp_gui_err = 1; ovl_free(); return 0; } }
	return 1;
bad:
	printf("GUI overlay is damaged:\n%s\n", OVL_FILE); fp_gui_err = 1; fclose(f); free(blk); return 0;
}

const char *gui_run(void) {
	static char jar[220]; const char *r;
	if (!ovl_load()) return NULL;
	r = ovl_api->run();
	if (r) { snprintf(jar, sizeof jar, "%s", r); r = jar; }
	if (!ovl_api->keeps()) ovl_free();                 /* the game gets the RAM back unless Keep GUI in RAM */
	return r;
}
int gui_keeps(void) { return ovl_api ? ovl_api->keeps() : 0; }
const char *gui_suspended(const char *jar) {
	static char nj[220]; const char *r;
	if (!ovl_load()) return NULL;
	r = ovl_api->suspended(jar);
	if (r) { snprintf(nj, sizeof nj, "%s", r); r = nj; }
	return r;
}
void gui_arena_set(void *p, size_t n) { if (ovl_api) ovl_api->arena_set(p, n); }
