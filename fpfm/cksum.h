#ifndef CKSUM_H
#define CKSUM_H
#include <stdint.h>
#include <stddef.h>
enum { CK_MD5, CK_SHA1, CK_SHA256, CK_CRC32, CK_N };
extern const char *ck_name[CK_N];
extern const int ck_hexlen[CK_N];
typedef struct { int algo; uint32_t h[8]; uint64_t len; uint8_t buf[64]; uint32_t crc; } ck_t;
void ck_init(ck_t *c, int algo);
void ck_update(ck_t *c, const void *data, size_t n);
void ck_final(ck_t *c, char *hex);   /* lower-case hex, >= 65 bytes */
#endif
