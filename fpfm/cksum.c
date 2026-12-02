#include <string.h>
#include "cksum.h"
const char *ck_name[CK_N] = { "MD5", "SHA-1", "SHA-256", "CRC32" };
const int ck_hexlen[CK_N] = { 32, 40, 64, 8 };

#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static uint32_t crc_tab[256]; static int crc_ready;
static void crc_prep(void) {
	uint32_t i, j, c;
	for (i = 0; i < 256; i++) { c = i; for (j = 0; j < 8; j++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; crc_tab[i] = c; }
	crc_ready = 1;
}

static const uint32_t md5_k[64] = {
	0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
	0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
	0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
	0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
	0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
	0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
	0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
	0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391 };
static const uint8_t md5_s[64] = { 7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22, 5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
	4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23, 6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21 };
static const uint32_t sha256_k[64] = {
	0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
	0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
	0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
	0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
	0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
	0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
	0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
	0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };

static void md5_block(uint32_t *h, const uint8_t *p) {
	uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3], f, g, t; int i;
	for (i = 0; i < 16; i++) w[i] = p[i*4] | p[i*4+1] << 8 | p[i*4+2] << 16 | (uint32_t)p[i*4+3] << 24;
	for (i = 0; i < 64; i++) {
		if (i < 16) { f = (b & c) | (~b & d); g = i; }
		else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
		else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
		else { f = c ^ (b | ~d); g = (7 * i) & 15; }
		t = d; d = c; c = b;
		b = b + ROL(a + f + md5_k[i] + w[g], md5_s[i]);
		a = t;
	}
	h[0] += a; h[1] += b; h[2] += c; h[3] += d;
}
static void sha1_block(uint32_t *h, const uint8_t *p) {
	uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f, k, t; int i;
	for (i = 0; i < 16; i++) w[i] = (uint32_t)p[i*4] << 24 | p[i*4+1] << 16 | p[i*4+2] << 8 | p[i*4+3];
	for (i = 16; i < 80; i++) w[i] = ROL(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
	for (i = 0; i < 80; i++) {
		if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; }
		else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
		else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
		else { f = b ^ c ^ d; k = 0xca62c1d6; }
		t = ROL(a, 5) + f + e + k + w[i]; e = d; d = c; c = ROL(b, 30); b = a; a = t;
	}
	h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}
static void sha256_block(uint32_t *h, const uint8_t *p) {
	uint32_t w[64], v[8], t1, t2; int i;
	for (i = 0; i < 16; i++) w[i] = (uint32_t)p[i*4] << 24 | p[i*4+1] << 16 | p[i*4+2] << 8 | p[i*4+3];
	for (i = 16; i < 64; i++) {
		uint32_t s0 = ROR(w[i-15], 7) ^ ROR(w[i-15], 18) ^ (w[i-15] >> 3);
		uint32_t s1 = ROR(w[i-2], 17) ^ ROR(w[i-2], 19) ^ (w[i-2] >> 10);
		w[i] = w[i-16] + s0 + w[i-7] + s1;
	}
	for (i = 0; i < 8; i++) v[i] = h[i];
	for (i = 0; i < 64; i++) {
		t1 = v[7] + (ROR(v[4], 6) ^ ROR(v[4], 11) ^ ROR(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + sha256_k[i] + w[i];
		t2 = (ROR(v[0], 2) ^ ROR(v[0], 13) ^ ROR(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
		v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + t1; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = t1 + t2;
	}
	for (i = 0; i < 8; i++) h[i] += v[i];
}
static void block(ck_t *c, const uint8_t *p) {
	if (c->algo == CK_MD5) md5_block(c->h, p);
	else if (c->algo == CK_SHA1) sha1_block(c->h, p);
	else sha256_block(c->h, p);
}
void ck_init(ck_t *c, int algo) {
	memset(c, 0, sizeof *c); c->algo = algo;
	if (algo == CK_MD5) { c->h[0] = 0x67452301; c->h[1] = 0xefcdab89; c->h[2] = 0x98badcfe; c->h[3] = 0x10325476; }
	else if (algo == CK_SHA1) { c->h[0] = 0x67452301; c->h[1] = 0xefcdab89; c->h[2] = 0x98badcfe; c->h[3] = 0x10325476; c->h[4] = 0xc3d2e1f0; }
	else if (algo == CK_SHA256) {
		static const uint32_t i256[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
		memcpy(c->h, i256, 32);
	} else { if (!crc_ready) crc_prep(); c->crc = 0xffffffffu; }
}
void ck_update(ck_t *c, const void *data, size_t n) {
	const uint8_t *p = data;
	if (c->algo == CK_CRC32) { uint32_t r = c->crc; while (n--) r = crc_tab[(r ^ *p++) & 255] ^ (r >> 8); c->crc = r; return; }
	{
		size_t fill = (size_t)(c->len & 63);
		c->len += n;
		if (fill) {
			size_t k = 64 - fill; if (k > n) k = n;
			memcpy(c->buf + fill, p, k); p += k; n -= k;
			if (fill + k == 64) block(c, c->buf); else return;
		}
		while (n >= 64) { block(c, p); p += 64; n -= 64; }
		if (n) memcpy(c->buf, p, n);
	}
}
void ck_final(ck_t *c, char *hex) {
	static const char dg[] = "0123456789abcdef";
	uint8_t out[32]; int i, nb = 0;
	if (c->algo == CK_CRC32) {
		uint32_t r = ~c->crc;
		for (i = 0; i < 4; i++) out[i] = r >> (24 - 8 * i);
		nb = 4;
	} else {
		uint64_t bits = c->len * 8; uint8_t pad[72]; size_t padn = 56 - (size_t)(c->len & 63);
		if (padn == 0) padn = 64;
		if (((size_t)(c->len & 63)) > 55) padn = 120 - (size_t)(c->len & 63);
		memset(pad, 0, sizeof pad); pad[0] = 0x80;
		for (i = 0; i < 8; i++) pad[padn + i] = c->algo == CK_MD5 ? bits >> (8 * i) : bits >> (56 - 8 * i);
		{ uint64_t keep = c->len; ck_update(c, pad, padn + 8); c->len = keep; }
		nb = c->algo == CK_MD5 ? 16 : c->algo == CK_SHA1 ? 20 : 32;
		for (i = 0; i < nb; i++) {
			uint32_t w = c->h[i / 4];
			out[i] = c->algo == CK_MD5 ? w >> (8 * (i & 3)) : w >> (24 - 8 * (i & 3));
		}
	}
	for (i = 0; i < nb; i++) { hex[i * 2] = dg[out[i] >> 4]; hex[i * 2 + 1] = dg[out[i] & 15]; }
	hex[nb * 2] = 0;
}
