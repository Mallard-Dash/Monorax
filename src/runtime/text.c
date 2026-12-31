/* text.c: the text type.
 *
 * Making and growing texts, building "...${value}..." piece by piece
 * (numbers, floats, texts, collections, character codes), and the text
 * operators: join, repeat, compare, t[i], t[a:b], rev[t], len, has. */

#include "runtime.h"

/* ---------- text ----------
 *
 * The functions that take a text and a free_... flag free that text when
 * they are done with it, if the flag is 1: the compiler passes 1 for a text
 * it made just for this (a "..." or the result of +), so it needs no
 * cleanup of its own. Texts count characters as bytes. */

/* Make room for `need` characters (and the '\0' after them). */
static void text_reserve(MxColl *t, long long need) {
    if (need > INT_MAX - 1) {
        fatal("a text can't be longer than 2147483646 characters");
    }
    if (need <= t->cap) {
        return;
    }
    long long cap = t->cap < 16 ? 16 : t->cap;
    while (cap < need) {
        cap *= 2;
    }
    if (cap > INT_MAX - 1) {
        cap = INT_MAX - 1;
    }
    t->chars = checked(realloc(t->chars, (size_t)cap + 1));
    if (mx_tracing && t->cap > 0) {
        trace_grew(t, cap);
    }
    t->cap = (int)cap;
    mx_stats.grown++;
}

void text_append(MxColl *t, const char *s, long long n) {
    text_reserve(t, t->len + n);
    memcpy(t->chars + t->len, s, (size_t)n);
    t->len += (int)n;
    t->chars[t->len] = '\0';
}

static void text_pad(MxColl *t, int count, char c) {
    for (int i = 0; i < count; i++) {
        text_append(t, &c, 1);
    }
}

MxColl *text_make(const char *s, long long n) {
    MxColl *t = mx_new(MX_TEXT, 0, 0);
    text_append(t, s, n);
    return t;
}

void drop(MxColl *t, int free_it) {
    if (free_it) {
        mx_free(t);
    }
}

/* One number with the options of ${...}: base 10, 16 or 2, padded to
 * width with spaces or zeros. A negative number shows all its bits in hex
 * and binary: 8 for an i8, 32 for an int, 64 for an i64. bits is minus the
 * width for an unsigned one: only a u64 (-64) can look negative here. */
static void text_add_number(MxColl *t, long long value, int base, int width,
                            int zero_pad, int bits) {
    char digits[80];
    int n;
    if (base == 10) {
        n = bits == -64
            ? snprintf(digits, sizeof digits, zero_pad ? "%0*llu" : "%*llu",
                       width, (unsigned long long)value)
            : snprintf(digits, sizeof digits, zero_pad ? "%0*lld" : "%*lld",
                       width, value);
        text_append(t, digits, n);
        return;
    }
    unsigned long long u = (unsigned long long)value;
    if (bits < 0) {
        bits = -bits;
    }
    if (bits < 64) {
        u &= (1ULL << bits) - 1;
    }
    n = 0;
    do {
        int d = (int)(u % (unsigned)base);
        digits[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        u /= (unsigned)base;
    } while (u != 0);
    text_pad(t, width - n, zero_pad ? '0' : ' ');
    while (n > 0) {
        text_append(t, &digits[--n], 1);
    }
}

/* A collection as text: [1, 2, 3], or [1: 30, 2: 41] for an atlas. */
/* One element (or key) of a collection: an int with the options of
 * ${...}, or a text in quotes, like ["Status", "Exit"]. */
static void text_add_element(MxColl *t, long long x, int is_text, int base,
                             int width, int zero_pad) {
    if (!is_text) {
        text_add_number(t, (int)x, base, width, zero_pad, 32);
        return;
    }
    MxColl *e = (MxColl *)x;
    text_append(t, "\"", 1);
    if (e != NULL) {
        text_append(t, e->chars, e->len);
    }
    text_append(t, "\"", 1);
}

void text_add_collection(MxColl *t, MxColl *c, int reversed, int base,
                                int width, int zero_pad) {
    int n = places(c);
    int added = 0;
    text_append(t, "[", 1);
    for (int i = 0; i < n; i++) {
        int at = reversed ? n - 1 - i : i;
        if (is_dead(c, at)) {
            continue;
        }
        if (added++ > 0) {
            text_append(t, ", ", 2);
        }
        if (c->kind == MX_ATLAS) {
            text_add_element(t, c->keys[at], c->text_keys, base, width, zero_pad);
            text_append(t, ": ", 2);
        }
        if (c->shape) {
            text_add_shape(t, (MxShape *)c->values[at]);
        } else if (c->elem >= MX_ENUM) {
            const char *name = mx_enums[c->elem - MX_ENUM][elem_load(c, at)];
            long long len = (long long)strlen(name);
            for (long long k = len; k < width; k++) {
                text_append(t, " ", 1);
            }
            text_append(t, name, len);
        } else if (elem_is_dec(c)) {
            mx_text_add_dec(t, sf_double((unsigned long long)elem_load(c, at)), width, -1,
                            zero_pad, elem_bits(c));
        } else if (c->elem != MX_I32) {
            text_add_number(t, elem_load(c, at), base, width, zero_pad, elem_bits(c));
        } else {
            text_add_element(t, c->values[at], c->text_values, base, width, zero_pad);
        }
    }
    text_append(t, "]", 1);
}

/* For extern cells (C functions): a text as a C string, and a C string
 * (NULL counts as "") as a new text. */
const char *mx_text_chars(MxColl *t) {
    return t->chars;
}

MxColl *mx_text_from_c(const char *s) {
    return text_make(s != NULL ? s : "", s != NULL ? (long long)strlen(s) : 0);
}

/* "..." in the code: a text with these characters. */
MxColl *mx_text_from(const char *s, int n) {
    return text_make(s, n);
}

/* The pieces of "...${...}...", added one by one to a text being built. */
void mx_text_add(MxColl *t, const char *s, int n) {
    text_append(t, s, n);
}

void mx_text_add_int(MxColl *t, long long value, int base, int width,
                     int zero_pad, int bits) {
    text_add_number(t, value, base, width, zero_pad, bits);
}

/* A float with the options of ${...}: a width, zero padding, and a number of
 * decimals (-1: as many as it takes, see format_dec). bits says which float
 * it is (0: an f64). */
void mx_text_add_dec(MxColl *t, double value, int width, int decimals,
                     int zero_pad, int bits) {
    char digits[400];
    int n;
    if (decimals >= 0 && isfinite(value)) {
        n = snprintf(digits, sizeof digits, "%.*f", decimals, value);
    } else {
        n = format_dec(digits, sizeof digits, value, bits);
    }
    if (n > (int)sizeof digits - 1) {
        n = (int)sizeof digits - 1;
    }
    if (zero_pad && isfinite(value) && n < width) {
        /* the zeros go after the minus sign: -0003.5 */
        int sign = digits[0] == '-';
        text_append(t, digits, sign);
        text_pad(t, width - n, '0');
        text_append(t, digits + sign, n - sign);
        return;
    }
    text_pad(t, width - n, ' ');
    text_append(t, digits, n);
}

void mx_text_add_text(MxColl *t, MxColl *src, int width, int free_src) {
    text_pad(t, width - src->len, ' ');
    text_append(t, src->chars, src->len);
    drop(src, free_src);
}

void mx_text_add_coll(MxColl *t, MxColl *c, int flags, int base, int width,
                      int zero_pad) {
    /* flags: 1 = back to front (rev[c]), 2 = free c afterwards */
    text_add_collection(t, c, flags & 1, base, width, zero_pad);
    drop(c, flags & 2);
}

/* A text of one's own: for a variable, a parameter, a returned value. */
MxColl *mx_text_copy(MxColl *t) {
    return text_make(t->chars, t->len);
}

/* dst = src: dst takes over src's characters; src gets dst's old ones and
 * is freed. dst stays the same text object, so its variable doesn't change
 * address. */
void mx_text_set(MxColl *dst, MxColl *src) {
    char *chars = dst->chars;
    int len = dst->len, cap = dst->cap;
    dst->chars = src->chars;
    dst->len = src->len;
    dst->cap = src->cap;
    src->chars = chars;
    src->len = len;
    src->cap = cap;
    if (mx_tracing) {
        trace_swap(dst, src);
    }
    mx_free(src);
}

/* t = t + more: add to t's own text in place. Its room doubles as it
 * grows, so building a text piece by piece in a loop takes time in
 * proportion to its length, not to its length squared. */
void mx_text_append(MxColl *t, MxColl *more, int free_more) {
    if (more == t) {                    /* t = t + t: copy it first */
        MxColl *copy = text_make(t->chars, t->len);
        text_append(t, copy->chars, copy->len);
        mx_free(copy);
    } else {
        text_append(t, more->chars, more->len);
    }
    drop(more, free_more);
}

/* a + b */
MxColl *mx_text_join(MxColl *a, MxColl *b, int free_a, int free_b) {
    MxColl *t = text_make(a->chars, a->len);
    text_append(t, b->chars, b->len);
    drop(a, free_a);
    drop(b, free_b);
    return t;
}

/* t * count: t that many times ("" for 0 or less), like Python. */
MxColl *mx_text_repeat(MxColl *t, int count, int free_t) {
    MxColl *r = mx_new(MX_TEXT, 0, 0);
    if (count > 0 && t->len > 0) {
        text_reserve(r, (long long)t->len * count);
        for (int i = 0; i < count; i++) {
            text_append(r, t->chars, t->len);
        }
    }
    drop(t, free_t);
    return r;
}

/* Compare character by character, like Python: -1, 0 or 1. */
int mx_text_compare(MxColl *a, MxColl *b, int free_a, int free_b) {
    int n = a->len < b->len ? a->len : b->len;
    int result = memcmp(a->chars, b->chars, (size_t)n);
    if (result == 0) {
        result = a->len - b->len;
    }
    drop(a, free_a);
    drop(b, free_b);
    return (result > 0) - (result < 0);
}

/* route t { "a" { } "b", "c" { } }: which of the route's values t is
 * (0, 1 ...), or -1 for none. The compiler then jumps to that value's
 * arm. A text made for the route is freed here. */
int mx_route_text(MxColl *t, const MxRouteText *values, int count, int free_t) {
    int found = -1;
    for (int i = 0; i < count; i++) {
        if (values[i].len == t->len &&
            (t->len == 0 || memcmp(values[i].chars, t->chars, (size_t)t->len) == 0)) {
            found = i;
            break;
        }
    }
    drop(t, free_t);
    return found;
}

int mx_text_len(MxColl *t, int free_t) {
    int len = t->len;
    drop(t, free_t);
    return len;
}

/* has(t, part): is part somewhere in t? ("" is in every text.) */

int mx_text_has(MxColl *t, MxColl *part, int free_t, int free_part) {
    int found = text_index(t, part, 0) >= 0;
    drop(t, free_t);
    drop(part, free_part);
    return found;
}

/* t[i]: the character at i, as a text. A negative i counts from the end:
 * t[-1] is the last character. */
MxColl *mx_text_at(MxColl *t, int i, int line, int free_t) {
    long long at = i < 0 ? (long long)t->len + i : i;
    if (at < 0 || at >= t->len) {
        if (t->len == 0) {
            runtime_error(line, "index %d is outside the text (it is empty)", i);
        }
        runtime_error(line, "index %d is outside the text (indexes 0 to %d, "
                      "or -%d to -1 from the end)", i, t->len - 1, t->len);
    }
    MxColl *r = text_make(t->chars + at, 1);
    drop(t, free_t);
    return r;
}

/* t[a:b]: the characters from a up to (not including) b, like Python.
 * which says which ends were written (1: a, 2: b); a missing a is the
 * start and a missing b the end. Negative ends count from the end, and
 * ends outside the text move to its edge, so a slice is never an error. */
MxColl *mx_text_slice(MxColl *t, int a, int b, int which, int free_t) {
    long long len = t->len;
    long long from = (which & 1) ? a : 0;
    long long to = (which & 2) ? b : len;
    if (from < 0) from += len;
    if (to < 0) to += len;
    if (from < 0) from = 0;
    if (to > len) to = len;
    MxColl *r = from < to ? text_make(t->chars + from, to - from)
                          : mx_new(MX_TEXT, 0, 0);
    drop(t, free_t);
    return r;
}

/* rev[t]: the characters back to front. */
MxColl *mx_text_rev(MxColl *t, int free_t) {
    MxColl *r = text_make(t->chars, t->len);
    for (int i = 0; i < r->len / 2; i++) {
        char c = r->chars[i];
        r->chars[i] = r->chars[r->len - 1 - i];
        r->chars[r->len - 1 - i] = c;
    }
    drop(t, free_t);
    return r;
}

/* repeat c in t (or rev[t]): like mx_walk, but the element is a
 * one-character text, stored in the loop's own text c. */
int mx_walk_text(MxColl *t, int *pos, MxColl *c, int reversed) {
    if (reversed ? *pos < 0 : *pos >= t->len) {
        return 0;
    }
    if (*pos >= t->len) {
        *pos = t->len - 1;      /* backwards: start at the last one */
        if (*pos < 0) {
            return 0;
        }
    }
    c->len = 0;
    text_append(c, t->chars + *pos, 1);
    *pos += reversed ? -1 : 1;
    return 1;
}

/* ${t|asc}: the codes of t's characters, separated by spaces, with the
 * options of an int: ${"Hi"|asc|x} is "48 69". */
void mx_text_add_codes(MxColl *dst, MxColl *t, int base, int width, int zero_pad,
                       int free_t) {
    for (int i = 0; i < t->len; i++) {
        if (i > 0) {
            text_append(dst, " ", 1);
        }
        text_add_number(dst, (unsigned char)t->chars[i], base, width, zero_pad, 32);
    }
    drop(t, free_t);
}
