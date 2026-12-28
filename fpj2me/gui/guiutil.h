#ifndef GUIUTIL_H
#define GUIUTIL_H
#include <stdint.h>
#include <stddef.h>
/* MANIFEST.MF text: value of a header (continuation lines joined). 1 if found. */
int mf_get(const char *mf, const char *key, char *out, int n);
/* field k (0 based) of "MIDlet-1: Name, icon, Class" style values, trimmed */
int mf_field(const char *val, int k, char *out, int n);
/* small PNG (not interlaced) scaled to size x size: RGB565 plus alpha. 1 on success */
int png_icon(const uint8_t *d, uint32_t n, int size, uint16_t *px, uint8_t *al);
/* simple "key = value" files (fpjvm.cfg, APP.CFG) */
typedef void (*gcfg_cb)(void *ctx, const char *key, const char *val);
int gcfg_get(const char *path, const char *key, char *out, int n);
int gcfg_set(const char *path, const char *key, const char *val);     /* replaces the line or appends one; creates the file */
int gcfg_unset(const char *path, const char *key);
int gcfg_each(const char *path, gcfg_cb cb, void *ctx);
extern uint8_t *res_jar_read(const char *path, const char *name, uint32_t *len);
int res_inflate(const uint8_t *in, uint32_t inlen, uint8_t *out, uint32_t outlen);
/* allocation that fails (NULL) instead of killing the program when RAM is short (the GUI can run over a suspended game) */
void *gui_malloc(size_t n);
void *gui_calloc(size_t n, size_t m);
void gui_free(void *p);
void *gui_tmp(size_t n);
void gui_arena_set(void *p, size_t n);   /* lend a block for the big buffers (NULL to stop) */
#endif
