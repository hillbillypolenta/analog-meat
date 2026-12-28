/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Decibels are easy in base 2: 1.0 is 6.02 dB. Between emac_begin() and
 * emac_end() only. */
#ifndef LOG2_H
#define LOG2_H
#include <stdint.h>
#include "emac.h"
#define ONE28 (1 << 28)
/* Our 0 dB: 18.06 dB below 2^31, where the stock IN and OUT bars are full. The
 * chain keeps that room, so a hot signal sits near here and not near 2^31.
 * In log2, Q16. */
#define REFERENCE (-(3 << 16))
#define DB(x) ((int32_t)((x) * 10885.2))        /* dB -> log2, Q16 */

/* 2^(v / 65536), Q28; v below 3 * 65536 */
static inline int32_t pow2(int32_t v)
{
    int32_t n = v >> 16, f = (v & 0xffff) << 15;            /* f: Q31 */
    int32_t r = 483620160 + fm(f, 169439356);               /* .2252, .0789 */
    r = 1494434652 + fm(f, r);                              /* .6959 */
    r = ONE28 + (fm(f, r) >> 3);
    return n >= 0 ? r << n : n > -31 ? r >> -n : 0;
}
/* log2(x), Q16, within 0.01 (0.05 dB); the bend after FLEXMODS' GLUE */
static inline int32_t log2q(uint32_t x)
{
    if (!x) return -(32 << 16);
    int32_t n = 31 - __builtin_clz(x);
    int32_t f = ((x << (31 - n)) >> 15) & 0xffff;
    int32_t bend = (int32_t)(((uint32_t)f * (uint32_t)(0x10000 - f)) >> 18);
    return (n << 16) + f + bend + (bend * 21845 >> 16);
}
#endif
