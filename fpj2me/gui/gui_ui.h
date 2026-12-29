/* Look and feel of the fpjvm GUI: screens built from gdraw.c. Used by the phone program and the PC preview. */
#ifndef GUI_UI_H
#define GUI_UI_H
#include "gdraw.h"
typedef struct { char name[48]; char sub[56]; char ver[12]; int proper, dir; const uint16_t *icon; const uint8_t *alpha; int iw, ih; uint32_t tint; } ui_item;
typedef struct {            /* sizes derived from the screen */
	int w, h, pad, f_body, f_bold, f_small, f_title, hdr_h, bar_h, row_h, icon;
} ui_theme;
/* colour set; two are built in: dark and bright */
typedef struct {
	uint32_t bg, card, acc, txt, dim, hdr0, hdr1, hdr_txt, hdr_dim, line, sel_frame, on_sel, on_sel_dim, name, name_part, folder,
	         bar0, bar1, bar_txt, bar_acc, pop_bg, pop_frame, pop_t0, pop_t1, pop_txt, pop_off, pop_off_sel, btn, sw_off, tile, scr_bg, scr_fg, dim_a;
} ui_pal;
extern const ui_pal ui_dark, ui_bright, *ui_p;
void ui_set_theme(int bright);
#define UI_BG (ui_p->bg)
#define UI_CARD (ui_p->card)
#define UI_ACC (ui_p->acc)
#define UI_TXT (ui_p->txt)
#define UI_DIM (ui_p->dim)
#define UI_LINE (ui_p->line)
#define UI_GREEN 0x3fb950
#define UI_RED 0xe5534b
void ui_theme_init(ui_theme *t, int w, int h, int row_h, int fstep);
extern int ui_marq_speed; extern uint32_t ui_marq_now, ui_marq_t0; extern int ui_marq_need;
int gd_text_mc(gd_t *g, int font, int cx, int y, int maxw, const char *s, uint32_t c, int on);
int gd_text_m(gd_t *g, int font, int x, int y, int maxw, const char *s, uint32_t c, int on);   /* like gd_text_fit, scrolls when on and wider */
void ui_clear(gd_t *g);
void ui_header(gd_t *g, const ui_theme *t, const char *title, const char *right);
void ui_softbar(gd_t *g, const ui_theme *t, const char *l, const char *c, const char *r);
void ui_list(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top, int with_sub);
void ui_grid(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top, int cols, int rows);
void ui_plain_list(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top);     /* folder view */
/* pop-up menu over the dimmed screen */
void ui_pass(int p);   /* pop-ups in two passes: 1 = box only, 2 = entries/buttons only, 0 = both */
void ui_popup(gd_t *g, const ui_theme *t, const char *title, const char *const *ent, const int *enabled, int n, int sel);
void ui_dialog(gd_t *g, const ui_theme *t, const char *title, const char *msg, const char *const *btn, int nb, int sel);
/* settings / config rows: label, value, kind 0 = text value, 1 = switch (value "1"/"0"), 2 = action arrow */
typedef struct { const char *label, *value; int kind; } ui_row;
void ui_stats(gd_t *g, const ui_theme *t, const ui_row *r, int n, int top, int xo);
int ui_stats_width(const ui_theme *t, const ui_row *r, int n);
int ui_stats_per(const ui_theme *t);
void ui_rows(gd_t *g, const ui_theme *t, const ui_row *r, int n, int sel, int top);
void ui_props(gd_t *g, const ui_theme *t, const ui_row *r, int n, int top);
#endif
