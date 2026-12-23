/* fold.c: working out constants while parsing, and wrap(...).
 *
 * An operator on numbers written in the code (60 * 60) is worked out now,
 * so the program just has 3600. The rules are the same as when the
 * program runs: 32 or 64 bits, division rounding toward zero, and a
 * result that doesn't fit is an error (ERROR 4 here, a runtime error in
 * the program) unless it is inside wrap(...), where it wraps around. A
 * division by 0 is left for the program, which stops with a runtime error
 * on the right line. Decimals are left for the program too. */

#include "monorax.h"

/* Keep the lowest `bits` bits (32 or 64) of v, as a signed number. */
long long wrap_bits(unsigned long long v, int bits) {
    return bits == 32 ? (long long)(int)(unsigned)v : (long long)v;
}

/* base ** exponent, as the code for ** computes it (see gen_expr).
 * Multiplying in 64 bits and keeping the lowest 32 at the end gives the
 * same as wrapping after every step. */
static long long power(long long base, long long exponent, int bits) {
    if (exponent < 0) {
        if (base == 1) return 1;
        if (base == -1) return (exponent & 1) ? -1 : 1;
        return 0;
    }
    unsigned long long result = 1, b = (unsigned long long)base;
    unsigned long long e = (unsigned long long)exponent;
    while (e > 0) {
        if (e & 1) result *= b;
        b *= b;
        e >>= 1;
    }
    return wrap_bits(result, bits);
}

/* The exact base ** exponent in *out, or 1 when it doesn't fit 64 bits. */
static int power_overflows(long long base, long long exponent, long long *out) {
    if (exponent < 0 || base == 0 || base == 1 || base == -1) {
        *out = power(base, exponent, 64);   /* small: 0, 1 or -1 */
        return 0;
    }
    long long result = 1;                   /* |base| >= 2: at most 63 rounds */
    for (long long i = 0; i < exponent; i++) {
        if (__builtin_mul_overflow(result, base, &result)) {
            return 1;
        }
    }
    *out = result;
    return 0;
}

/* How many wrap(...) the parser is inside: there, constants wrap around. */
int wrap_depth = 0;

/* A constant result that doesn't fit its num would wrap around without a
 * word (10 ** 12 in a num is -727379968), so it is ERROR 4 instead; the
 * running program checks the same (gen_overflow_check). Shifts and the bit
 * operators are about bits: they wrap. */
void need_no_overflow(Token op, long long a, long long b, int bits) {
    if (wrap_depth > 0) {
        return;                             /* wrap(...): wanted */
    }
    long long exact = 0;
    int over;
    if (is_text(op, "+")) {
        over = __builtin_add_overflow(a, b, &exact);
    } else if (is_text(op, "-")) {
        over = __builtin_sub_overflow(a, b, &exact);
    } else if (is_text(op, "*")) {
        over = __builtin_mul_overflow(a, b, &exact);
    } else if (is_text(op, "/")) {
        over = b == -1 && a == LLONG_MIN;   /* the one division that grows */
        exact = b == 0 || over ? 0 : a / b;
    } else if (is_text(op, "**")) {
        over = power_overflows(a, b, &exact);
    } else {
        return;
    }
    char expected[200];
    if (!over && bits == 32 && (exact < INT_MIN || exact > INT_MAX)) {
        /* Written out, a number past 32 bits is a num(64). */
        snprintf(expected, sizeof expected, "a result that fits a num (it is %lld, "
                 "outside -2147483648 to 2147483647; the math is done in 32 bits, so "
                 "for a num(64) write %lld)", exact, exact);
        fail(4, expected, op);
    }
    if (over) {
        snprintf(expected, sizeof expected, "a result that fits a %s (it is "
                 "outside %s)", bits == 32 ? "num" : "num(64)",
                 bits == 32 ? "-2147483648 to 2147483647"
                            : "-9223372036854775808 to 9223372036854775807");
        fail(4, expected, op);
    }
}

/* Gives 1 and the value in *out when op can be worked out now, with
 * numbers of `bits` bits (32 or 64). */
int fold(Token op, long long a, long long b, int bits, long long *out) {
    unsigned long long ua = (unsigned long long)a, ub = (unsigned long long)b;
    if (is_text(op, "+"))  { *out = wrap_bits(ua + ub, bits); return 1; }
    if (is_text(op, "-"))  { *out = wrap_bits(ua - ub, bits); return 1; }
    if (is_text(op, "*"))  { *out = wrap_bits(ua * ub, bits); return 1; }
    if (is_text(op, "/") || is_text(op, "%")) {
        if (b == 0) {
            return 0;                       /* a runtime error */
        }
        if (b == -1) {
            *out = is_text(op, "/") ? wrap_bits(0 - ua, bits) : 0;
        } else {
            *out = is_text(op, "/") ? a / b : a % b;
        }
        return 1;
    }
    if (is_text(op, "**")) { *out = power(a, b, bits); return 1; }
    if (is_text(op, "&"))  { *out = a & b; return 1; }
    if (is_text(op, "|"))  { *out = a | b; return 1; }
    if (is_text(op, "^"))  { *out = a ^ b; return 1; }
    if (is_text(op, "<<") || is_text(op, ">>")) {
        /* b is 0 or more (new_binary checks). Shifting by the width or
         * more shifts every bit out: << gives 0, >> keeps only the sign. */
        int left = is_text(op, "<<");
        if (b >= bits) {
            *out = left ? 0 : (a < 0 ? -1 : 0);
        } else {
            *out = left ? wrap_bits(ua << b, bits) : a >> b;
        }
        return 1;
    }
    if (is_text(op, "==")) { *out = a == b; return 1; }
    if (is_text(op, "!=")) { *out = a != b; return 1; }
    if (is_text(op, "<"))  { *out = a < b; return 1; }
    if (is_text(op, ">"))  { *out = a > b; return 1; }
    if (is_text(op, "<=")) { *out = a <= b; return 1; }
    if (is_text(op, ">=")) { *out = a >= b; return 1; }
    if (is_text(op, "&&")) { *out = a != 0 && b != 0; return 1; }
    if (is_text(op, "||")) { *out = a != 0 || b != 0; return 1; }
    return 0;
}

/* wrap(e): e is worked out with whole numbers that wrap around instead of
 * stopping the program (hashes, random numbers, checksums), and its value
 * may be stored in a smaller num, keeping the bits that fit. Everything
 * written inside the ( ) wraps; cells it calls don't. Constants inside
 * are folded with wrapping (wrap(2147483647 + 1) is -2147483648), and the
 * EXPR_WRAP node stays around them too, so num(8) b = wrap(-129) is 127
 * instead of ERROR 4. */
int parse_wrap(Token name) {
    expect_symbol("(");
    wrap_depth++;
    int value = parse_expr();
    wrap_depth--;
    expect_symbol(")");
    if (nodes[value].type == T_DEC) {
        fail(28, "a whole number in wrap(...) (a dec doesn't wrap around)",
             nodes[value].op);
    }
    need_num(value);
    Expr e = { EXPR_WRAP, 0, name, value, 0, nodes[value].type, 0 };
    return new_node(e);
}
