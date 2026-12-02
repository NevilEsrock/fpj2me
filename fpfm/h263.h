/* H.263 baseline + MPEG-4 part 2 (simple profile, I/P VOPs) decoder */
#ifndef H263_H
#define H263_H
#include <stdint.h>
#include <stddef.h>

typedef struct h263 h263_t;

h263_t *h263_new(void);
void h263_free(h263_t *d);
/* feed MPEG-4 decoder config (VOL header, e.g. from esds); 0 ok */
int h263_config(h263_t *d, const uint8_t *data, size_t n);
/* decode one frame: 0 = new frame, 1 = not coded (repeat previous), <0 error */
int h263_decode(h263_t *d, const uint8_t *data, size_t n);
int h263_size(h263_t *d, int *w, int *h);          /* 0 if known */
void h263_planes(h263_t *d, const uint8_t **y, const uint8_t **u, const uint8_t **v,
                 int *ys, int *uvs);
int h263_is_key(h263_t *d);
extern const char *h263_err;
#endif
