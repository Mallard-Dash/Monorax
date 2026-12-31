/* smallfloat.h: the decimal numbers smaller than an f64: f8, f16 and f32.
 *
 * Math is always done with f64s (C doubles). A value that is stored in a
 * smaller one is rounded to the nearest number it can hold (halfway: to
 * the one whose last bit is 0), and one that is too big doesn't fit. The
 * compiler rounds the constants in a program with this and the runtime the
 * values worked out while it runs, so both give the same.
 *
 *          bits: sign, exponent, fraction   biggest number     digits
 *   f8     1 + 4 + 3 (E4M3, no infinity)    448                1 to 2
 *   f16    1 + 5 + 10 (IEEE half)           65504              3 to 4
 *   f32    1 + 8 + 23 (IEEE single)         3.4028235e+38      7 to 8 */

#ifndef MONORAX_SMALLFLOAT_H
#define MONORAX_SMALLFLOAT_H

#include <string.h>

/* The width codes for them. An int's width is its number of bits (minus
 * that for an unsigned one: -8 is u8), and an f64's is 0. */
enum { BITS_F8 = 208, BITS_F16 = 216, BITS_F32 = 232 };

static inline unsigned long long sf_bits(double d) {
    unsigned long long b;
    memcpy(&b, &d, sizeof b);
    return b;
}

static inline double sf_double(unsigned long long b) {
    double d;
    memcpy(&d, &b, sizeof d);
    return d;
}

static inline int is_small_float(int bits) {
    return bits == BITS_F8 || bits == BITS_F16 || bits == BITS_F32;
}

/* v rounded to a number of the format `bits`, in *out. Gives 0 (and
 * leaves *out alone) when v is too big for it. Infinity stays infinity,
 * except in an f8, which has none; "not a number" stays that. */
static inline int round_small_float(double v, int bits, double *out) {
    const unsigned long long EXPONENT = 0x7ff0000000000000ULL;
    unsigned long long size = sf_bits(v) & 0x7fffffffffffffffULL;
    if (size > EXPONENT || size == 0) {
        *out = v;                       /* not a number, 0 or -0 */
        return 1;
    }
    if (size == EXPONENT) {
        if (bits == BITS_F8) {
            return 0;
        }
        *out = v;
        return 1;
    }
    if (bits == BITS_F32) {
        float f = (float)v;
        if ((sf_bits((double)f) & EXPONENT) == EXPONENT) {
            return 0;
        }
        *out = (double)f;
        return 1;
    }
    int fraction = bits == BITS_F8 ? 3 : 10;        /* bits after the dot  */
    int lowest = bits == BITS_F8 ? -6 : -14;        /* smallest exponent   */
    double max = bits == BITS_F8 ? 448.0 : 65504.0;
    int exponent = (int)(size >> 52) - 1023;
    if (exponent < lowest) {
        exponent = lowest;                          /* spaced evenly to 0  */
    }
    if (exponent > 20) {
        return 0;
    }
    /* The distance between two numbers here is step = 2 ** (exponent -
     * fraction). Adding and taking away 1.5 * 2 ** 52 rounds v / step to a
     * whole number, halfway to an even one. */
    double step = sf_double((unsigned long long)(exponent - fraction + 1023) << 52);
    volatile double shifted = v / step + 6755399441055744.0;
    double rounded = (shifted - 6755399441055744.0) * step;
    if (rounded > max || rounded < -max) {
        return 0;
    }
    if (rounded == 0 && sf_bits(v) >> 63) {
        rounded = -0.0;
    }
    *out = rounded;
    return 1;
}

#endif
