#ifndef PLAT_H
#define PLAT_H
#include <stdint.h>
/* keys (same numbers as the platform keypad codes) */
enum { K_DIAL = 1, K_UP = 4, K_DOWN = 5, K_LEFT = 6, K_RIGHT = 7, K_LSOFT = 8, K_RSOFT = 9, K_OK = 0x0d,
	K_STAR = 0x2a, K_HASH = 0x23, K_VOLUP = 0x24, K_VOLDOWN = 0x25 };
uint16_t *plat_fb(int *w, int *h);
void plat_present(void);
void plat_present_start(void);           /* start the LCD refresh and return */
void plat_present_wait(void);            /* wait until the refresh is done */                 /* send the frame buffer to the LCD and wait */
int plat_key(int *code, int *down);      /* 1 if an event was read */
uint32_t plat_ms(void);
void plat_sleep(int ms);
void plat_quit(void);
void plat_meminfo(uint32_t *total, uint32_t *freeb, uint32_t *largest);
void plat_idle_reset(void);              /* count the user as active (video/animation playing) */
void plat_set_timeout(int sec);          /* display off after sec seconds without a key (0 = never) */
int plat_get_timeout(void);
int plat_cpu_load(void);                 /* CPU busy %, measured from idle (sleep) time, last ~0.5 s window */
int plat_cpu_peak(void);                 /* highest load of the last ~10 s */
void plat_cpu_freeze(int on);            /* keep the last reading while a dialog is open */
void plat_cpu_clock(uint32_t *cpu_hz, uint32_t *ahb_hz, uint32_t *raw);
int plat_audio_available(void);          /* 1 once the platform can output sound (not yet) */
int fm_run(const char *start_dir);
/* numpad 2/4/6/8/5 act as D-pad + OK while plat_numpad is set (fm.c clears it in the text editor / text entry) */
extern int plat_numpad;
static inline int plat_remap(int c) {
	if (!plat_numpad) return c;
	switch (c) { case '2': return K_UP; case '4': return K_LEFT; case '6': return K_RIGHT; case '8': return K_DOWN; case '5': return K_OK; }
	return c;
}
#include <string.h>
extern int plat_marquee;                      /* text marquee: 0 off, 1 slow, 2 medium, 3 fast */
const char *plat_cfg_path(void);              /* settings file next to the binary */
static inline int marq_period(void) { return plat_marquee == 1 ? 450 : plat_marquee == 2 ? 250 : 120; }
/* `cols` characters of s starting at char `off`, wrapping around with a 3-space gap (use when strlen(s) > cols) */
static inline void marq_window(char *out, int cols, const char *s, int off) {
	int n = (int)strlen(s), cyc = n + 3, i;
	for (i = 0; i < cols; i++) { int q = (off + i) % cyc; out[i] = q < n ? s[q] : ' '; }
	out[cols] = 0;
}
#endif
