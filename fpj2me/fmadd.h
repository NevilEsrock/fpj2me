/* fmadd.h - combined float multiply-add for CPUs without an FPU (ARM926).
 *
 * fm_madd(a, b, c): result is bit-identical to the Java/IEEE two-step
 *   (float)(a*b) + c   (product rounded to float, then added, rounded again),
 * but the operands are unpacked once, the intermediate product is never
 * packed or normalised as a float, and there are no library calls.
 *
 * fm_fma(a, b, c): true fused multiply-add (a*b+c with one rounding).
 * Differs from Java in the last bit in about 1 of 3 random cases.
 * Only for experiments / measurements.
 *
 * Both work on raw float bit patterns (uint32_t).  Zero, denormal, Inf, NaN,
 * exact cancellation and overflow/underflow take the slow path (plain float
 * operations), so special values behave exactly as before.
 */
#ifndef FMADD_H
#define FMADD_H
#include <stdint.h>

static inline int fm_clz64(uint64_t x) {
	uint32_t hi = (uint32_t)(x >> 32);
	return hi ? __builtin_clz(hi) : 32 + __builtin_clz((uint32_t)x);
}

static inline uint32_t fm_slow(uint32_t a, uint32_t b, uint32_t c) {
	union { uint32_t u; float f; } x, y, z;
	volatile float p;
	x.u = a; y.u = b; z.u = c;
	p = x.f * y.f;
	x.f = p + z.f;
	return x.u;
}

/* round the 64-bit magnitude R to 24 bits.  e = (biased exponent of the
   frame's reference bit) - ref + 23; the result exponent is e + (top bit - 23). */
static inline uint32_t fm_pack(uint32_t sign, uint64_t R, int e) {
	int t = 63 - fm_clz64(R);
	int sh = t - 23;
	uint64_t m;
	e += sh;
	if (sh > 0) {
		uint64_t rem = R & ((1ull << sh) - 1), half = 1ull << (sh - 1);
		m = R >> sh;
		if (rem > half || (rem == half && (m & 1))) {
			m++;
			if (m >> 24) { m >>= 1; e++; }
		}
	} else m = R << -sh;
	if ((unsigned)(e - 1) > 253) return 0xFFFFFFFFu; /* caller falls back */
	return sign << 31 | (uint32_t)e << 23 | ((uint32_t)m & 0x7FFFFF);
}

/* align + add the significands: X (exp ex) and Y (exp ey), 64-bit frames,
   signs sx, sy.  Returns magnitude in *R, result sign in *s, and the
   exponent of the frame's reference bit in *e. */
static inline int fm_add(uint64_t X, int ex, uint32_t sx,
		uint64_t Y, int ey, uint32_t sy,
		uint64_t *R, uint32_t *s, int *e) {
	int d;
	if (ex < ey) { uint64_t t = X; X = Y; Y = t;
		int te = ex; ex = ey; ey = te; uint32_t ts = sx; sx = sy; sy = ts; }
	d = ex - ey;
	if (d >= 63) Y = 1;
	else if (d) Y = (Y >> d) | ((Y & ((1ull << d) - 1)) != 0);
	if (sx == sy) { *R = X + Y; *s = sx; }
	else if (X >= Y) { *R = X - Y; *s = sx; }
	else { *R = Y - X; *s = sy; }
	*e = ex;
	return *R != 0;
}

/* bit-identical to float two-step */
static inline uint32_t fm_madd(uint32_t a, uint32_t b, uint32_t c) {
	uint32_t ea = a >> 23 & 255, eb = b >> 23 & 255, ec = c >> 23 & 255;
	uint32_t ma, mb, mc, pm, rem;
	uint64_t P, R;
	int pe, sh, e;
	uint32_t s;
	if (ea - 1 > 253 || eb - 1 > 253 || ec - 1 > 253) return fm_slow(a, b, c);
	ma = (a & 0x7FFFFF) | 0x800000;
	mb = (b & 0x7FFFFF) | 0x800000;
	mc = (c & 0x7FFFFF) | 0x800000;
	P = (uint64_t)ma * mb;           /* exact, 2^46 <= P < 2^48 */
	pe = ea + eb - 127;
	sh = 23;
	if (P >> 47) { sh = 24; pe++; }
	pm = (uint32_t)(P >> sh);
	rem = (uint32_t)P & ((1u << sh) - 1);
	if (rem > 1u << (sh - 1) || (rem == 1u << (sh - 1) && (pm & 1))) {
		pm++;
		if (pm >> 24) { pm >>= 1; pe++; }
	}
	if ((unsigned)(pe - 1) > 253) return fm_slow(a, b, c);
	if (!fm_add((uint64_t)pm << 32, pe, (a ^ b) >> 31,
			(uint64_t)mc << 32, ec, c >> 31, &R, &s, &e))
		return fm_slow(a, b, c);
	/* frame bit 55 <-> exponent e */
	{
		uint32_t r = fm_pack(s, R, e - 32);
		return r == 0xFFFFFFFFu ? fm_slow(a, b, c) : r;
	}
}

/* true fused multiply-add */
static inline uint32_t fm_fma(uint32_t a, uint32_t b, uint32_t c) {
	uint32_t ea = a >> 23 & 255, eb = b >> 23 & 255, ec = c >> 23 & 255;
	uint64_t P, R;
	int E, e;
	uint32_t s, r;
	if (ea - 1 > 253 || eb - 1 > 253 || ec - 1 > 253) return fm_slow(a, b, c);
	P = (uint64_t)((a & 0x7FFFFF) | 0x800000) * ((b & 0x7FFFFF) | 0x800000);
	E = ea + eb - 127;
	/* P<<14: bit 60 <-> 2^(E-127);  mc<<37: bit 60 <-> 2^(ec-127) */
	if (!fm_add(P << 14, E, (a ^ b) >> 31,
			(uint64_t)((c & 0x7FFFFF) | 0x800000) << 37, ec, c >> 31,
			&R, &s, &e))
		return fm_slow(a, b, c);
	r = fm_pack(s, R, e - 37);
	return r == 0xFFFFFFFFu ? fm_slow(a, b, c) : r;
}
#endif
