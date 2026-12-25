/* Small drawing layer for the fpjvm GUI: rounded boxes, gradients, text in the three built-in font sizes, scaled icons.
   Draws into an RGB565 buffer. No dependencies besides fontdata.h, so the same code runs on the phone and in the PC preview. */
#ifndef GDRAW_H
#define GDRAW_H
#include <stdint.h>
typedef struct { uint16_t *px; int w, h, cx0, cy0, cx1, cy1; } gd_t;   /* cx1 / cy1 exclusive */
/* colours are 0xRRGGBB */
void gd_init(gd_t *g, uint16_t *px, int w, int h);
void gd_clip(gd_t *g, int x, int y, int w, int h);       /* limit drawing to this box (intersected with the screen) */
void gd_unclip(gd_t *g);
void gd_rect(gd_t *g, int x, int y, int w, int h, uint32_t c);
void gd_rect_a(gd_t *g, int x, int y, int w, int h, uint32_t c, int alpha);       /* alpha 0..255 */
void gd_rrect(gd_t *g, int x, int y, int w, int h, int r, uint32_t c);            /* smooth corners */
void gd_rrect_a(gd_t *g, int x, int y, int w, int h, int r, uint32_t c, int alpha);
void gd_rframe(gd_t *g, int x, int y, int w, int h, int r, uint32_t c);          /* 1 px outline */
void gd_vgrad(gd_t *g, int x, int y, int w, int h, uint32_t c0, uint32_t c1);
void gd_shadow(gd_t *g, int x, int y, int w, int h, int r, int spread);          /* soft dark edge under a box */
/* font: 0..2 = small, medium, large; +3 = bold */
int gd_font_h(int font);
int gd_text_w(int font, const char *s);
int gd_text(gd_t *g, int font, int x, int y, const char *s, uint32_t c);          /* y = top of the line; returns the width drawn */
int gd_text_fit(gd_t *g, int font, int x, int y, int maxw, const char *s, uint32_t c);   /* shortened with ... if too wide */
int gd_text_c(gd_t *g, int font, int cx, int y, int maxw, const char *s, uint32_t c);    /* centred on cx */
/* scaled picture (RGB565 + optional 1 byte alpha per pixel) drawn into a box with smooth corners */
void gd_image(gd_t *g, int x, int y, int w, int h, const uint16_t *src, const uint8_t *alpha, int sw, int sh);
uint32_t gd_mix(uint32_t a, uint32_t b, int t);   /* t 0..255 : a -> b */
#endif
