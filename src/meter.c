/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Loudness and spectrum for the Analog Heat +FX, the measuring part. Written for
 * this project, after ITU-R BS.1770 and EBU R 128 for loudness.
 *
 * The audio interrupt only copies each block, as it goes to the outputs after
 * VOLUME and OUTPUT GAIN, into a ring (meter_hooks.s). All the rest runs in the main task's
 * idle loop, so it only takes time nobody else wants; if that ever falls behind
 * by a whole ring, blocks are skipped and counted, and the sound is not touched.
 *
 * Loudness: K-weighting, power per 0.1 s, momentary over 0.4 s, short-term over
 * 3 s, integrated with the two gates (-70 LUFS, and 10 LU below the mean) from a
 * histogram in steps of 0.1 LU, so it can run for days.
 * Spectrum: two FFTs of 1024 with a Hann window, one of the sound and one of it
 * at 3 kHz for what lies below 600 Hz. Left goes in as the real part and right
 * as the imaginary one: |Z(k)|^2 + |Z(-k)|^2 is then twice the power of both. */
#include <stdint.h>
#include "emac.h"
#include "log2.h"
#include "meter.h"
#include "meter_tables.h"

enum { BLOCKS = 128, N = 1024, SLOW = 8,        /* the ring, in blocks; the FFT; 48 / 6 kHz */
       BINS = 800, LOWEST = -700 };             /* the histogram: tenths of a LU */
/* A band's figure for a sine at 0 dB in both channels. */
#define BAND_ONE 1166045
#define LU(x) ((int32_t)((x) * 1088.52))        /* tenths of a dB -> log2, Q16 */

struct band {                                   /* as in geq.c, for geq_band() */
    int32_t now[5], a1, a2, a3, mem[2][2], live;
};
#ifdef __m68k__
void geq_band(int32_t *audio, struct band *b, const int32_t *step);
void limit_peaks(const int32_t *x, int32_t *peak);
#else
void geq_band(int32_t *audio, struct band *b, const int32_t *step)
{
    (void)step;
    for (int32_t ch = 0; ch < 2; ch++) {
        int32_t *p = audio + ch, l1 = b->mem[ch][0], l2 = b->mem[ch][1];
        for (int32_t n = 0; n < 32; n++, p += 2) {
            int32_t v = *p, u = v - l2;
            int32_t v1 = fm2(b->a1, l1, b->a2, u), v2 = l2 + fm2(b->a2, l1, b->a3, u);
            l1 = 2 * v1 - l1;
            l2 = 2 * v2 - l2;
            *p = fm3(b->now[2], v, b->now[3], v1, b->now[4], v2) * 8;
        }
        b->mem[ch][0] = l1; b->mem[ch][1] = l2;
    }
}
void limit_peaks(const int32_t *x, int32_t *peak);      /* from limit.c */
#endif

volatile struct meter meter;
volatile int32_t meter_spectrum, meter_reset = 1;
int32_t meter_ring[BLOCKS][64];                 /* meter_hooks.s fills it */
volatile uint32_t meter_in;                     /* blocks put in */
static uint32_t out;                            /* blocks taken out */

static struct band shelf = K_SHELF, highpass = K_HIGHPASS;
static int32_t line[14 + 64];                   /* the block and 7 frames before it */
static uint64_t power, tenth[30];               /* of this 0.1 s; of the last 30 */
static int32_t blocks, tenths, most;            /* most: the highest true peak, Q31 */
static uint32_t histogram[BINS], ranged[BINS];  /* of the momentary and the short-term loudness */
static int32_t both, left, right;
static int32_t fast[2 * N], slow[2 * N];        /* the last N frames, and at 3 kHz */
static int32_t fast_at, slow_at, fresh, turn;
static int32_t z[2 * N];                        /* the FFT's */

/* ---- loudness --------------------------------------------------------------- */
/* Block sums of squares are in units of 2^-37 for samples of full scale 1; the
 * mean is over the 4800 frames of 0.1 s; our 0 dB is 3 below 2^31, see block(). */
#define POWER_ONE ((int32_t)((37 + 12.228819) * 32768) + REFERENCE - K_OFFSET / 2)

/* log2 of a power, halved, so that it counts as an amplitude */
static int32_t half_log(uint64_t p)
{
    int32_t up = 0;
    if (!p) return METER_NONE;
    while (p >> 32) { p >>= 1; up++; }
    return (log2q((uint32_t)p) + (up << 16)) / 2;
}
/* 32 x 32 -> 64 bits: there is no such instruction, nor a library here */
static uint64_t times(uint32_t a, uint32_t b)
{
    uint32_t al = a & 0xffff, ah = a >> 16, bl = b & 0xffff, bh = b >> 16;
    return ((uint64_t)(ah * bh) << 32) + ((uint64_t)(ah * bl) << 16) + ((uint64_t)(al * bh) << 16) + al * bl;
}
#define OF_4 65536                                          /* log2(n) / 2 */
#define OF_30 160790
static int32_t loudness(uint64_t p, int32_t of)             /* of a sum over some tenths */
{
    int32_t l = half_log(p) - of - POWER_ONE;
    return l < METER_NONE ? METER_NONE : l;
}
static uint64_t squares(const int32_t *x)
{
    int32_t most = 0;
    uint64_t sum = 0;
    for (int32_t i = 0; i < 64; i++) most |= x[i] < 0 ? ~x[i] : x[i];
    int32_t up = most < 1 << 20 ? 9 : 4;                    /* quiet: finer */
    for (int32_t i = 0; i < 64; i += 2) {
        int32_t a = x[i] * (1 << up), b = x[i + 1] * (1 << up);
        sum += (uint32_t)fm2(a, a, b, b);
    }
    return up == 9 ? sum : sum << 10;
}

/* The mean of what is louder than `gate` (a bin), as log2 */
static int32_t gated(const uint32_t *histogram, int32_t gate)
{
    uint64_t sum = 0;
    uint32_t count = 0;
    for (int32_t i = gate; i < BINS; i++)
        if (histogram[i]) {
            sum += times(histogram[i], pow2(2 * (LU(1) * (i - BINS) + LU(.5))));
            count += histogram[i];
        }
    return count ? half_log(sum) - log2q(count) / 2 - (14 << 16) + LU(BINS + LOWEST) : METER_NONE;
}
static int32_t bin(int32_t level) { return (level - LU(LOWEST)) / LU(1); }
static void note(uint32_t *histogram, int32_t level)
{
    if (level < LU(LOWEST)) return;
    int32_t b = bin(level);
    histogram[b < BINS ? b : BINS - 1]++;
}

/* EBU Tech 3342: from the 10th to the 95th percentile of the short-term
 * loudness, leaving out what is 20 LU below its mean */
static int32_t range(void)
{
    int32_t mean = gated(ranged, 0), gate, low, high;
    uint32_t count = 0, sum;
    if (mean <= METER_NONE) return 0;
    gate = bin(mean - LU(200));
    if (gate < 0) gate = 0;
    for (int32_t i = gate; i < BINS; i++) count += ranged[i];
    if (!count) return 0;
    for (low = gate, sum = ranged[low]; sum * 10 <= count - 1; ) sum += ranged[++low];
    for (high = BINS - 1, sum = ranged[high]; sum * 20 <= count - 1; ) sum += ranged[--high];
    return (high - low) * LU(100) / 100;
}

static void restart(void)
{
    for (int32_t i = 0; i < BINS; i++) histogram[i] = ranged[i] = 0;
    for (int32_t i = 0; i < 30; i++) tenth[i] = 0;
    for (int32_t i = 0; i < METER_HISTORY; i++) meter.history[i] = METER_NONE >> 8;
    power = 0;
    blocks = tenths = most = meter.seconds = 0;
    meter.momentary = meter.shortterm = meter.integrated = meter.loudest = METER_NONE;
    meter.range = 0;
    meter_reset = 0;
}

static void tenth_done(void)
{
    uint64_t p = 0;
    tenth[tenths % 30] = power;
    power = 0;
    tenths++;
    for (int32_t i = 1; i <= 4; i++) p += tenth[(tenths + 30 - i) % 30];
    meter.momentary = loudness(p, OF_4);
    if (tenths >= 4) note(histogram, meter.momentary);
    p = 0;
    for (int32_t i = 0; i < 30; i++) p += tenth[i];
    meter.shortterm = loudness(p, OF_30);
    if (tenths >= 30) note(ranged, meter.shortterm);
    if (tenths % 10 == 0) {
        int32_t mean = gated(histogram, 0);
        if (mean > METER_NONE) {
            int32_t gate = bin(mean - LU(100));
            meter.integrated = gated(histogram, gate < 0 ? 0 : gate);
        }
        meter.range = range();
        meter.history[meter.seconds % METER_HISTORY] = meter.shortterm >> 8;
        meter.seconds++;
        if (tenths == 30 * 65536) tenths = 30;
    }
}

/* ---- spectrum --------------------------------------------------------------- */
/* The last 32 frames -> 4 at 6 kHz -> 2 at 3 kHz */
static void decimate(const int32_t *x)
{
    static int32_t old[2 * (32 + 32)], half[2 * (22 + 4)];
    for (int32_t i = 0; i < 44; i++) half[i] = half[8 + i];
    for (int32_t i = 0; i < 64; i++) { old[i] = old[64 + i]; old[64 + i] = x[i] >> 1; }
    for (int32_t f = 0; f < 32; f += SLOW)
        for (int32_t ch = 0; ch < 2; ch++) {
            const int32_t *a = old + 2 * (f + SLOW) + ch, *b = a + 62;
            int32_t sum = 0;
            for (int32_t t = 0; t < 16; t += 2, a += 4, b -= 4)
                sum += fm2(meter_taps[t], a[0] + b[0], meter_taps[t + 1], a[2] + b[-2]);
            half[44 + f / 4 + ch] = sum;
        }
    for (int32_t f = 0; f < 2; f++)
        for (int32_t ch = 0; ch < 2; ch++) {
            const int32_t *a = half + 4 * f + ch, *b = a + 46;
            int32_t sum = 0;
            for (int32_t t = 0; t < 12; t += 2, a += 4, b -= 4)
                sum += 2 * fm2(meter_taps2[t], a[0] + b[0], meter_taps2[t + 1], a[2] + b[-2]);
            slow[slow_at++] = sum;
        }
    if (slow_at == 2 * N) slow_at = 0;
}

#ifdef __m68k__
void meter_twist(int32_t *a, const int32_t *w, int32_t count, int32_t stride);  /* meter_fft.s */
#else
static void meter_twist(int32_t *a, const int32_t *w, int32_t count, int32_t stride)
{
    int32_t *b = a + 2 * count;
    for (; count; count--, a += 2, b += 2, w += stride / 4) {
        int32_t x = emac_out((int64_t)w[0] * b[0] - (int64_t)w[1] * b[1]), y = fm2(w[1], b[0], w[0], b[1]);
        int32_t r = a[0] >> 1, i = a[1] >> 1;
        a[0] = r + x; a[1] = i + y;
        b[0] = r - x; b[1] = i - y;
    }
}
#endif
/* In place, halved at each stage, so the result is the sum over N. */
static void fft(void)
{
    for (int32_t *p = z; p < z + 2 * N; p += 8) {           /* the first two stages need no products */
        int32_t ar = p[0] >> 2, ai = p[1] >> 2, br = p[2] >> 2, bi = p[3] >> 2;
        int32_t cr = p[4] >> 2, ci = p[5] >> 2, dr = p[6] >> 2, di = p[7] >> 2;
        int32_t sr = ar + br, si = ai + bi, tr = cr + dr, ti = ci + di;
        ar -= br; ai -= bi; cr -= dr; ci -= di;
        p[0] = sr + tr; p[1] = si + ti;
        p[4] = sr - tr; p[5] = si - ti;
        p[2] = ar + ci; p[3] = ai - cr;                     /* times -j */
        p[6] = ar - ci; p[7] = ai + cr;
    }
    for (int32_t half = 4; half < N; half *= 2)
        for (int32_t *p = z; p < z + 2 * N; p += 4 * half)
            meter_twist(p, meter_turn, half, 4 * N / half);
}

static void spectrum(const int32_t *from, int32_t at, uint32_t which)
{
    for (int32_t i = 0, to = 0; i < N; i++) {
        int32_t l = from[at], r = from[at + 1], bit = N;
        fmx1(meter_window[i < N / 2 ? i : N - i], l, r, l, r);
        z[to] = l >> 1;
        z[to + 1] = r >> 1;
        at = at == 2 * N - 2 ? 0 : at + 2;
        while (to & bit) { to ^= bit; bit >>= 1; }          /* counts up with the bits reversed */
        to |= bit;
    }
    fft();
    for (int32_t b = 0; b < METER_BANDS; b++) {
        uint32_t lo = meter_bars[2 * b], hi = meter_bars[2 * b + 1];
        if ((lo & 0x80000000) != which) continue;
        lo &= 0x7fffffff; hi &= 0x7fffffff;
        lo += 128; hi += 128;                               /* bin k reaches from k - 1/2 to k + 1/2 */
        uint64_t sum = 0;
        for (uint32_t k = lo >> 8; k <= hi >> 8 && k < N / 2; k++) {
            uint32_t weight = 256, m = N - k;
            int32_t a = z[2 * k] * 8, c = z[2 * k + 1] * 8, d = z[2 * m] * 8, e = z[2 * m + 1] * 8;
            if (k == lo >> 8) weight -= lo & 255;
            if (k == hi >> 8) weight -= 256 - (hi & 255);
            uint32_t p = (uint32_t)fm2(a, a, c, c) + (uint32_t)fm2(d, d, e, e);
            sum += weight == 256 ? (uint64_t)p << 8 : times(p, weight);
        }
        meter.band[b] = half_log(sum) - BAND_ONE;
    }
    if (!which) meter.spectra++;
}

/* ---- the idle loop ------------------------------------------------------------ */
static void block(const int32_t *sound)
{
    int32_t x[64], k[64], peaks[8], high = 0, top = 0;

    /* Full scale becomes the 0 dB of our effects (REFERENCE), which leaves room
     * for peaks above it between the samples. The sound has 24 bits: none lost. */
    for (int32_t i = 0; i < 64; i++) x[i] = sound[i] >> 3;

    for (int32_t i = 0; i < 14; i++) line[i] = line[64 + i];
    for (int32_t i = 0; i < 64; i += 2) {
        int32_t a = x[i], b = x[i + 1];
        line[14 + i] = a; line[15 + i] = b;
        k[i] = a >> 6; k[i + 1] = b >> 6;
        a = a < 0 ? ~a : a;
        b = b < 0 ? ~b : b;
        if (a > high) high = a;
        if (b > high) high = b;
    }
    /* Between the samples it is seldom more than 6 dB louder, so quieter blocks
     * need no closer look. */
    if (high > most >> 1) {
        limit_peaks(line, peaks);
        for (int32_t i = 0; i < 8; i++) if (peaks[i] > top) top = peaks[i];
        if (top > most) {
            most = top;
            meter.loudest = log2q(top) - (31 << 16) - REFERENCE;
        }
    }

    int32_t sb = 0, sl = 0, sr = 0;
    for (int32_t i = 0; i < 64; i += 8) {                   /* every fourth frame is enough */
        int32_t a = k[i] * 4, b = k[i + 1] * 4;
        sb += fm(a, b); sl += fm(a, a); sr += fm(b, b);
    }
    both += (sb - both) >> 8;                               /* 0.17 s */
    left += (sl - left) >> 8;
    right += (sr - right) >> 8;
    meter.both = both; meter.left = left; meter.right = right;

    geq_band(k, &shelf, 0);
    geq_band(k, &highpass, 0);
    power += squares(k);
    if (++blocks == 150) { blocks = 0; tenth_done(); }

    if (!meter_spectrum) { fresh = 0; return; }
    for (int32_t i = 0; i < 64; i++) fast[fast_at + i] = x[i];
    fast_at = fast_at == 2 * N - 64 ? 0 : fast_at + 64;
    decimate(x);
    if (++fresh >= 75) {                                    /* 20 times a second */
        fresh = 0;
        spectrum(fast, fast_at, 0);
        turn = !turn;
        if (turn) spectrum(slow, slow_at, 0x80000000);
    }
}

/* Call it again and again. Measures one block if there is one. */
void meter_run(void)
{
    uint32_t in = meter_in;
    if (in == out) return;
    uint32_t mode = emac_begin();
    if (meter_reset) restart();
    if (in - out > BLOCKS - 8) {
        meter.lost += in - out - 1;
        out = in - 1;
    }
    block(meter_ring[out % BLOCKS]);
    out++;
    emac_end(mode);
}
