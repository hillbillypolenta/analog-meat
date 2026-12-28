/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fractional multiply-accumulate on the ColdFire's EMAC, after FLEXMODS'
 * mods/common/fmul.h (https://github.com/ceredmeat/FLEXMODS).
 *
 *   fm(a, x) = a x / 2^31
 *
 * Use it between emac_begin() and emac_end(): fractional, saturating and
 * rounding while we run, then back to the mode the OS had. On a PC the same
 * sums are done in 64 bits, for the tests. */
#ifndef EMAC_H
#define EMAC_H
#include <stdint.h>
#ifdef __m68k__
static inline uint32_t emac_begin(void)
{
    uint32_t old, a, b, c;
    __asm__ volatile("move.l %%macsr,%0\n\tmove.l #0xb0,%%macsr\n\t"
                     "movclr.l %%acc0,%1\n\tmovclr.l %%acc1,%2\n\t"
                     "movclr.l %%acc2,%3"
                     : "=d"(old), "=d"(a), "=d"(b), "=d"(c) :: "cc");
    return old;
}
static inline void emac_end(uint32_t old)
{
    __asm__ volatile("move.l %0,%%macsr" :: "d"(old) : "cc");
}
static inline int32_t fm(int32_t a, int32_t x)
{
    int32_t r;
    __asm__ volatile("mac.l %1,%2,%%acc0\n\tmovclr.l %%acc0,%0"
                     : "=d"(r) : "r"(a), "r"(x) : "cc");
    return r;
}
static inline int32_t fm2(int32_t a, int32_t x, int32_t b, int32_t y)     /* a x + b y */
{
    int32_t r;
    __asm__ volatile("mac.l %1,%2,%%acc0\n\tmac.l %3,%4,%%acc0\n\tmovclr.l %%acc0,%0"
                     : "=d"(r) : "r"(a), "r"(x), "r"(b), "r"(y) : "cc");
    return r;
}
/* Two channels side by side, so that neither waits for the other's result:
 *   fmx1: r0 = a x0, r1 = a x1
 *   fmxx: r0 = a0 x0, r1 = a1 x1
 *   fm22: r0 = a x + b y, r1 = c z + d w
 *   fmx3: r0 = a x0 + b y0 + c z0, r1 = a x1 + b y1 + c z1 */
#define fmx1(a, x0, x1, r0, r1) \
    __asm__ volatile("mac.l %2,%3,%%acc0\n\tmac.l %2,%4,%%acc1\n\t" \
                     "movclr.l %%acc0,%0\n\tmovclr.l %%acc1,%1" \
                     : "=&d"(r0), "=&d"(r1) : "r"(a), "r"(x0), "r"(x1) : "cc")
#define fmxx(a0, x0, a1, x1, r0, r1) \
    __asm__ volatile("mac.l %2,%3,%%acc0\n\tmac.l %4,%5,%%acc1\n\t" \
                     "movclr.l %%acc0,%0\n\tmovclr.l %%acc1,%1" \
                     : "=&d"(r0), "=&d"(r1) : "r"(a0), "r"(x0), "r"(a1), "r"(x1) : "cc")
#define fm22(a, x, b, y, c, z, d, w, r0, r1) \
    __asm__ volatile("mac.l %2,%3,%%acc0\n\tmac.l %6,%7,%%acc1\n\t" \
                     "mac.l %4,%5,%%acc0\n\tmac.l %8,%9,%%acc1\n\t" \
                     "movclr.l %%acc0,%0\n\tmovclr.l %%acc1,%1" \
                     : "=&d"(r0), "=&d"(r1) : "r"(a), "r"(x), "r"(b), "r"(y), \
                       "r"(c), "r"(z), "r"(d), "r"(w) : "cc")
#define fmx3(a, b, c, x0, y0, z0, x1, y1, z1, r0, r1) \
    __asm__ volatile("mac.l %2,%5,%%acc0\n\tmac.l %2,%8,%%acc1\n\t" \
                     "mac.l %3,%6,%%acc0\n\tmac.l %3,%9,%%acc1\n\t" \
                     "mac.l %4,%7,%%acc0\n\tmac.l %4,%10,%%acc1\n\t" \
                     "movclr.l %%acc0,%0\n\tmovclr.l %%acc1,%1" \
                     : "=&d"(r0), "=&d"(r1) : "r"(a), "r"(b), "r"(c), "r"(x0), "r"(y0), \
                       "r"(z0), "r"(x1), "r"(y1), "r"(z1) : "cc")
#else
static inline uint32_t emac_begin(void) { return 0; }
static inline void emac_end(uint32_t old) { (void)old; }
static inline int32_t emac_out(int64_t s)
{
    s = (s + (1LL << 30)) >> 31;
    return s > INT32_MAX ? INT32_MAX : s < INT32_MIN ? INT32_MIN : (int32_t)s;
}
static inline int32_t fm(int32_t a, int32_t x) { return emac_out((int64_t)a * x); }
static inline int32_t fm2(int32_t a, int32_t x, int32_t b, int32_t y)
{
    return emac_out((int64_t)a * x + (int64_t)b * y);
}
static inline int32_t fm3(int32_t a, int32_t x, int32_t b, int32_t y, int32_t c, int32_t z)
{
    return emac_out((int64_t)a * x + (int64_t)b * y + (int64_t)c * z);
}
#define PAIR(s0, s1, r0, r1) do { int32_t s0_ = (s0), s1_ = (s1); r0 = s0_; r1 = s1_; } while (0)
#define fm22(a, x, b, y, c, z, d, w, r0, r1) PAIR(fm2(a, x, b, y), fm2(c, z, d, w), r0, r1)
#define fmx1(a, x0, x1, r0, r1) PAIR(fm(a, x0), fm(a, x1), r0, r1)
#define fmxx(a0, x0, a1, x1, r0, r1) PAIR(fm(a0, x0), fm(a1, x1), r0, r1)
#define fmx3(a, b, c, x0, y0, z0, x1, y1, z1, r0, r1) \
    PAIR(fm3(a, x0, b, y0, c, z0), fm3(a, x1, b, y1, c, z1), r0, r1)
#endif
#endif
