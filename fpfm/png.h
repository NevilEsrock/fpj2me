#ifndef PNG_H
#define PNG_H
#include <stddef.h>
#include <stdint.h>
/* Decodes a PNG (all colour types and bit depths, interlaced too) into RGB565, reduced by an integer factor so that the longest
 * side is <= maxdim and the result fits in `budget` bytes. `data` is modified (IDAT chunks are joined in place).
 * fw/fh = size of the original image. Returns 0 ok, -1 out of memory, -2 unsupported or damaged. */
int png_decode(uint8_t *data, size_t n, int maxdim, size_t budget, uint16_t **out, int *w, int *h, int *fw, int *fh);
#endif
