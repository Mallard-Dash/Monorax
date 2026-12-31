/* numbers.c: the number types.
 *
 * Every number type (i8 ... i64, u8 ... u64, f8 ... f64) in one table, with
 * how it is worked out, how wide it is stored and how a collection packs
 * it; what fits in each; and the constants written in the program, which
 * are checked (and rounded, for the small floats) while compiling. */

#include "monorax.h"

/* A number type has two sides. `type` is what math uses: 32 bits (T_NUM),
 * 64 bits (T_NUM64), 64 bits without a sign (T_UNUM64) or a double
 * (T_DEC). `bits` says how it is stored: an int's width, minus that for an
 * unsigned one, and a code for the small floats (smallfloat.h); 0 is f64.
 * So a u8 is worked out as an i32, which holds all its values, and must
 * be 0 to 255 when it is stored. The place in this table is its element
 * code, for collections: the runtime's MX_I32 ... MX_F64. */
static const struct { const char *word; Type type; int bits; } NUMBERS[] = {
    { "i32", T_NUM, 32 },    { "i8", T_NUM, 8 },        { "i16", T_NUM, 16 },
    { "i64", T_NUM64, 64 },  { "u8", T_NUM, -8 },       { "u16", T_NUM, -16 },
    { "u32", T_NUM64, -32 }, { "u64", T_UNUM64, -64 },  { "f8", T_DEC, BITS_F8 },
    { "f16", T_DEC, BITS_F16 }, { "f32", T_DEC, BITS_F32 }, { "f64", T_DEC, 0 }
};

#define NUMBER_COUNT ((int)(sizeof NUMBERS / sizeof NUMBERS[0]))

/* Is it the word of a number type? Gives 1, and its type and width. */
int number_word(Token t, Type *type, int *bits) {
    for (int i = 0; i < NUMBER_COUNT && t.type == TOK_KEYWORD; i++) {
        if (is_text(t, NUMBERS[i].word)) {
            *type = NUMBERS[i].type;
            *bits = NUMBERS[i].bits;
            return 1;
        }
    }
    return 0;
}

int is_number_word(Token t) {
    Type type;
    int bits;
    return number_word(t, &type, &bits);
}

/* The width of a number whose type is all that is known. */
int default_bits(Type type) {
    return type == T_NUM64 ? 64 : type == T_UNUM64 ? -64 : type == T_DEC ? 0 : 32;
}

/* A number type's name, from its type and width: u8, f16 ... or flag. */
const char *number_name(Type type, int bits) {
    if (type == T_NUM && bits == 1) {
        return "flag";
    }
    for (int i = 0; i < NUMBER_COUNT; i++) {
        if (NUMBERS[i].type == type && NUMBERS[i].bits == bits) {
            return NUMBERS[i].word;
        }
    }
    return type_name(type);
}

/* ---------- elements of collections ---------- */

/* The bits to add to a collection's type for elements of this type. */
Type elem_flags(Type type, int bits) {
    for (int i = 0; i < NUMBER_COUNT; i++) {
        if (NUMBERS[i].type == type && NUMBERS[i].bits == bits) {
            return ELEM_BITS(i);
        }
    }
    return 0;
}

/* What one number of collection type t is: its type, its width, its name.
 * An enum's value (once lowered) is an i32 that always fits. */
Type elem_number(Type t) {
    return ELEM_CODE(t) < NUMBER_COUNT ? NUMBERS[ELEM_CODE(t)].type : T_NUM;
}

int elem_bits(Type t) {
    return ELEM_CODE(t) < NUMBER_COUNT ? NUMBERS[ELEM_CODE(t)].bits : 32;
}

const char *elem_name(Type t) {
    return ELEM_CODE(t) < NUMBER_COUNT ? NUMBERS[ELEM_CODE(t)].word : enum_name(t);
}

/* ---------- constants ---------- */

/* A float number is kept in Expr.value as the 64 bits of its double. */
long long dec_bits(double d) {
    return (long long)sf_bits(d);
}

double bits_dec(long long b) {
    return sf_double((unsigned long long)b);
}

/* The smallest and biggest number an int of this width holds. */
static long long min_of(int bits) {
    if (bits == 1 || bits < 0) {
        return 0;                       /* a flag, or unsigned */
    }
    return bits >= 64 ? LLONG_MIN : -(1LL << (bits - 1));
}

static unsigned long long max_of(int bits) {
    if (bits == 1) {
        return 1;
    }
    if (bits < 0) {
        return bits == -64 ? ULLONG_MAX : (1ULL << -bits) - 1;
    }
    return bits >= 64 ? LLONG_MAX : (1ULL << (bits - 1)) - 1;
}

/* Node n is a whole number written in the code: ERROR 4 when an int of
 * `bits` bits can't hold it. */
void need_int_range(int bits, int n) {
    Expr e = nodes[n];
    int negative = e.type != T_UNUM64 && e.value < 0;
    if (negative ? e.value >= min_of(bits) : (unsigned long long)e.value <= max_of(bits)) {
        return;
    }
    char expected[160];
    if (bits == 1) {
        snprintf(expected, sizeof expected, "0 or 1 (a flag holds 0 or 1)");
    } else if (bits == 32) {
        snprintf(expected, sizeof expected, "a number that fits in 32 bits "
                 "(%lld to %llu; i64 holds bigger ones)", min_of(bits), max_of(bits));
    } else {
        snprintf(expected, sizeof expected, "a number that fits in %c%d "
                 "(%lld to %llu)", bits < 0 ? 'u' : 'i', abs(bits), min_of(bits),
                 max_of(bits));
    }
    static char got[32];                /* the number, with its sign */
    snprintf(got, sizeof got, e.type == T_UNUM64 ? "%llu" : "%lld", e.value);
    fail_text(4, expected, got, (int)strlen(got), e.op.line);
}

/* Node n, a number written in the code that goes into a u32, u64, f8, f16
 * or f32, becomes a number of exactly that type: 0.1 in an f32 is the f32
 * nearest to 0.1, also where a latch's name stands for it. */
void settle_number(Type type, int bits, int n) {
    Expr *e = &nodes[n];
    if (type != T_DEC) {
        e->type = type;
        e->bits = bits;
        return;
    }
    double v = e->type == T_DEC ? bits_dec(e->value)
             : e->type == T_UNUM64 ? (double)(unsigned long long)e->value : (double)e->value;
    if (!round_small_float(v, bits, &v)) {
        char expected[120], got[40];
        snprintf(expected, sizeof expected, "a number that fits in %s (at most %s)",
                 number_name(type, bits), bits == BITS_F8 ? "448.0"
                 : bits == BITS_F16 ? "65504.0" : "3.4028235e+38");
        snprintf(got, sizeof got, "%.17g", v);
        fail_text(4, expected, got, (int)strlen(got), e->op.line);
    }
    e->type = T_DEC;
    e->value = dec_bits(v);
    e->bits = bits;
}

/* An operator on two numbers written in the code when one is a u64: works
 * it out in *out. Gives 0 when that is left for the program (dividing by
 * 0). Comparisons look at the real values, so -1 < x holds for every u64. */
int fold_unsigned(Token op, Expr a, Expr b, long long *out) {
    int a_neg = a.type != T_UNUM64 && a.value < 0, b_neg = b.type != T_UNUM64 && b.value < 0;
    unsigned long long x = (unsigned long long)a.value, y = (unsigned long long)b.value, r = 0;
    int order = a_neg != b_neg ? (a_neg ? -1 : 1) : (x > y) - (x < y);
    if (is_text(op, "==")) { *out = order == 0; return 1; }
    if (is_text(op, "!=")) { *out = order != 0; return 1; }
    if (is_text(op, "<"))  { *out = order < 0; return 1; }
    if (is_text(op, ">"))  { *out = order > 0; return 1; }
    if (is_text(op, "<=")) { *out = order <= 0; return 1; }
    if (is_text(op, ">=")) { *out = order >= 0; return 1; }
    if (is_text(op, "&&")) { *out = x != 0 && y != 0; return 1; }
    if (is_text(op, "||")) { *out = x != 0 || y != 0; return 1; }
    if (is_text(op, "&"))  { *out = (long long)(x & y); return 1; }
    if (is_text(op, "|"))  { *out = (long long)(x | y); return 1; }
    if (is_text(op, "^"))  { *out = (long long)(x ^ y); return 1; }
    if (is_text(op, "<<")) { *out = y >= 64 ? 0 : (long long)(x << y); return 1; }
    if (is_text(op, ">>")) { *out = y >= 64 ? 0 : (long long)(x >> y); return 1; }
    int over = 0;
    if (is_text(op, "+")) {
        over = __builtin_add_overflow(x, y, &r);
    } else if (is_text(op, "-")) {
        over = __builtin_sub_overflow(x, y, &r);
    } else if (is_text(op, "*")) {
        over = __builtin_mul_overflow(x, y, &r);
    } else if ((is_text(op, "/") || is_text(op, "%")) && y != 0) {
        r = is_text(op, "/") ? x / y : x % y;
    } else {
        return 0;                       /* / 0 and **: the program does it */
    }
    if (over && wrap_depth == 0) {
        fail(4, "a result that fits in u64 (it is outside 0 to 18446744073709551615)", op);
    }
    *out = (long long)r;
    return 1;
}
