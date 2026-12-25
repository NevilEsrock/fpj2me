/* Look and feel of the fpjvm GUI: screens built from gdraw.c. Used by the phone program and the PC preview. */
#ifndef GUI_UI_H
#define GUI_UI_H
#include "gdraw.h"
typedef struct { char name[48]; char sub[56]; char ver[12]; int proper; const uint16_t *icon; int iw, ih; uint32_t tint; } ui_item;
typedef struct {            /* sizes derived from the screen */
	int w, h, pad, f_body, f_bold, f_small, f_title, hdr_h, bar_h, row_h, icon;
} ui_theme;
enum { UI_BG = 0x0d1118, UI_CARD = 0x171f2d, UI_CARD2 = 0x1d2738, UI_ACC = 0x3b7bff, UI_ACC2 = 0x2457d6, UI_TXT = 0xe9eef7,
       UI_DIM = 0x8b98ae, UI_HDR0 = 0x20314f, UI_HDR1 = 0x131c30, UI_RED = 0xe5534b, UI_GREEN = 0x3fb950, UI_LINE = 0x2a3650 };
void ui_theme_init(ui_theme *t, int w, int h, int row_h);
void ui_clear(gd_t *g);
void ui_header(gd_t *g, const ui_theme *t, const char *title, const char *right);
void ui_softbar(gd_t *g, const ui_theme *t, const char *l, const char *c, const char *r);
void ui_list(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top, int with_sub);
void ui_grid(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top, int cols, int rows);
void ui_plain_list(gd_t *g, const ui_theme *t, const ui_item *it, int n, int sel, int top);     /* folder view */
/* pop-up menu over the dimmed screen */
void ui_popup(gd_t *g, const ui_theme *t, const char *title, const char *const *ent, const int *enabled, int n, int sel);
void ui_dialog(gd_t *g, const ui_theme *t, const char *title, const char *msg, const char *const *btn, int nb, int sel);
/* settings / config rows: label, value, kind 0 = text value, 1 = switch (value "1"/"0"), 2 = action arrow */
typedef struct { const char *label, *value; int kind; } ui_row;
void ui_rows(gd_t *g, const ui_theme *t, const ui_row *r, int n, int sel, int top);
void ui_props(gd_t *g, const ui_theme *t, const ui_row *r, int n, int top);
#endif
