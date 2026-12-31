/* numbers.c: the number types with a size of their own.
 *
 * Rounding to f8, f16 and f32 (the rules are in smallfloat.h), f64 to u64,
 * and how a collection packs its numbers: a trail(u8) keeps 1 byte per
 * element, a trail(f16) 2, and so on (elem_size, elem_load, elem_store). A
 * collection of i32s keeps each one in a 64-bit place, as it always did. */

#include "runtime.h"

/* A number's type as a program writes it, for messages. */
const char *number_name(int bits) {
    switch (bits) {
    case 8: return "i8";
    case 16: return "i16";
    case 32: return "i32";
    case 64: return "i64";
    case -8: return "u8";
    case -16: return "u16";
    case -32: return "u32";
    case -64: return "u64";
    case BITS_F8: return "f8";
    case BITS_F16: return "f16";
    case BITS_F32: return "f32";
    default: return "f64";
    }
}

/* Storing v in an f8, f16 or f32: v rounded to it, or a runtime error. */
double mx_round_dec(double v, int bits, int line) {
    double rounded;
    if (!round_small_float(v, bits, &rounded)) {
        char shown[400];
        format_dec(shown, sizeof shown, v, 0);
        runtime_error(line, "%s doesn't fit an %s (it holds at most %s)", shown,
                      number_name(bits), bits == BITS_F8 ? "448.0"
                      : bits == BITS_F16 ? "65504.0" : "3.4028235e+38");
    }
    return rounded;
}

/* u64(d): drops the decimals, rounding toward zero. */
unsigned long long mx_dec_to_u64(double d, int line) {
    if (!(d > -1.0 && d < 18446744073709551616.0)) {
        char shown[400];
        format_dec(shown, sizeof shown, d, 0);
        runtime_error(line, "%s doesn't fit a u64 (0 to 18446744073709551615)", shown);
    }
    return d < 0 ? 0 : (unsigned long long)d;
}

/* ---------- enums ---------- */

/* The names of every enum's values, which main sets before anything else
 * (gen_enum_data in compiler/parse_enum.c): mx_enums[2][1] is the name of
 * value 1 of enum 2. A value itself is just its number. */
const char *const *const *mx_enums;

/* The name of an enum's value, for print and ${...}. */
MxColl *mx_enum_text(int id, int value) {
    const char *name = mx_enums[id][value];
    return text_make(name, (long long)strlen(name));
}

/* ---------- packed elements ---------- */

/* What a collection's elements are (MxColl.elem). The same numbers as the
 * compiler's element codes (NUMBERS in compiler/numbers.c). */
static const struct { signed char size; short bits; } ELEMS[] = {
    [MX_I32] = { 8, 32 },   [MX_I8] = { 1, 8 },     [MX_I16] = { 2, 16 },
    [MX_I64] = { 8, 64 },   [MX_U8] = { 1, -8 },    [MX_U16] = { 2, -16 },
    [MX_U32] = { 4, -32 },  [MX_U64] = { 8, -64 },  [MX_F8] = { 1, BITS_F8 },
    [MX_F16] = { 2, BITS_F16 }, [MX_F32] = { 4, BITS_F32 }, [MX_F64] = { 8, 0 }
};

int elem_size(const MxColl *c) {
    return c->elem >= MX_ENUM ? 1 : ELEMS[c->elem].size;
}

/* The width code of an element: 8 ... 64, -8 ... -64, or a float's. */
int elem_bits(const MxColl *c) {
    return c->elem >= MX_ENUM ? -8 : ELEMS[c->elem].bits;
}

int elem_is_dec(const MxColl *c) {
    return c->elem >= MX_F8 && c->elem <= MX_F64;
}

/* An f8 or f16 as the bits it is kept in, and back. v is one of the
 * format's own numbers already (mx_round_dec), so nothing is lost. */
static unsigned pack_float(double v, int bits) {
    int fraction = bits == BITS_F8 ? 3 : 10, bias = bits == BITS_F8 ? 7 : 15;
    unsigned top = bits == BITS_F8 ? 0x80 : 0x8000;
    unsigned nan = bits == BITS_F8 ? 0x7f : 0x7e00;
    unsigned long long b = sf_bits(v);
    unsigned sign = b >> 63 ? top : 0;
    if (isnan(v)) {
        return sign | nan;
    }
    if (isinf(v)) {
        return sign | 0x7c00;
    }
    int exponent = (int)(b >> 52 & 0x7ff) - 1023;
    if (exponent < 1 - bias) {          /* 0, or a number below the smallest exponent */
        double step = sf_double((unsigned long long)(1 - bias - fraction + 1023) << 52);
        return sign | (unsigned)(fabs(v) / step);
    }
    return sign | (unsigned)(exponent + bias) << fraction |
           (unsigned)(b >> (52 - fraction) & ((1u << fraction) - 1));
}

static double unpack_float(unsigned p, int bits) {
    int fraction = bits == BITS_F8 ? 3 : 10, bias = bits == BITS_F8 ? 7 : 15;
    unsigned top = bits == BITS_F8 ? 0x80 : 0x8000;
    unsigned long long sign = p & top ? 1ULL << 63 : 0;
    p &= top - 1;
    if (bits == BITS_F8 ? p == 0x7f : p > 0x7c00) {
        return sf_double(sign | 0x7ff8000000000000ULL);
    }
    if (bits == BITS_F16 && p == 0x7c00) {
        return sf_double(sign | 0x7ff0000000000000ULL);
    }
    unsigned exponent = p >> fraction;
    unsigned long long part = p & ((1u << fraction) - 1);
    if (exponent == 0) {
        double step = sf_double((unsigned long long)(1 - bias - fraction + 1023) << 52);
        double v = (double)part * step;
        return sign ? -v : v;
    }
    return sf_double(sign | (unsigned long long)(exponent - (unsigned)bias + 1023) << 52 |
                     part << (52 - fraction));
}

/* Element i of c as 64 bits: an int (sign- or zero-extended), a float's
 * double, or the address of a text or shape. */
long long elem_load(const MxColl *c, int i) {
    const void *v = c->values;
    switch (c->elem >= MX_ENUM ? MX_U8 : c->elem) {
    case MX_I8:  return ((const signed char *)v)[i];
    case MX_I16: return ((const short *)v)[i];
    case MX_U8:  return ((const unsigned char *)v)[i];
    case MX_U16: return ((const unsigned short *)v)[i];
    case MX_U32: return ((const unsigned *)v)[i];
    case MX_F8:  return (long long)sf_bits(unpack_float(((const unsigned char *)v)[i], BITS_F8));
    case MX_F16: return (long long)sf_bits(unpack_float(((const unsigned short *)v)[i], BITS_F16));
    case MX_F32: return (long long)sf_bits(((const float *)v)[i]);
    default:     return c->values[i];
    }
}

/* c's element i becomes x, 64 bits as elem_load gives them. */
void elem_store(MxColl *c, int i, long long x) {
    void *v = c->values;
    switch (c->elem >= MX_ENUM ? MX_U8 : c->elem) {
    case MX_I8: case MX_U8:   ((unsigned char *)v)[i] = (unsigned char)x; break;
    case MX_I16: case MX_U16: ((unsigned short *)v)[i] = (unsigned short)x; break;
    case MX_U32: ((unsigned *)v)[i] = (unsigned)x; break;
    case MX_F8:  ((unsigned char *)v)[i] =
                     (unsigned char)pack_float(sf_double((unsigned long long)x), BITS_F8); break;
    case MX_F16: ((unsigned short *)v)[i] =
                     (unsigned short)pack_float(sf_double((unsigned long long)x), BITS_F16); break;
    case MX_F32: ((float *)v)[i] = (float)sf_double((unsigned long long)x); break;
    default:     c->values[i] = x;
    }
}

/* Two numbers of a collection, as elem_load gives them. */
int same_number(const MxColl *c, long long a, long long b) {
    if (elem_is_dec(c)) {
        return sf_double((unsigned long long)a) == sf_double((unsigned long long)b);
    }
    return c->elem == MX_I32 ? (int)a == (int)b : a == b;
}

/* repeat x in c for numbers that aren't i32s: like mx_walk, with x's
 * whole 8 bytes in *item. Only for an array or trail: an atlas goes
 * through its keys. */
int mx_walk_number(MxColl *c, int *pos, long long *item, int reversed) {
    if (reversed && *pos >= c->len) {
        *pos = c->len - 1;
    }
    if (*pos < 0 || *pos >= c->len) {
        return 0;
    }
    *item = elem_load(c, *pos);
    *pos += reversed ? -1 : 1;
    return 1;
}
