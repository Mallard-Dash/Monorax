/* textfn.c: the text functions.
 *
 * upper, lower, strip, find, count, startswith, replace, ord, chr, the is*
 * tests, i32(t) and f64(t), and reading numbers out of text (parse_int,
 * parse_dec), which scan uses too. Like Python's str methods. */

#include "runtime.h"

/* Does an int of this width take 8 bytes in a variable? (See smallfloat.h
 * for the width codes: -32 is u32.) */
int int_in_8_bytes(int bits) {
    return bits == 64 || bits == -64 || bits == -32;
}

/* The same as parse_int, for a u8 ... u64. */
static int parse_unsigned(const char *s, int bits, long long *out) {
    if (!isdigit((unsigned char)s[0]) && !(s[0] == '+' && isdigit((unsigned char)s[1]))) {
        return 0;                       /* strtoull would take a minus */
    }
    char *end;
    errno = 0;
    unsigned long long value = strtoull(s, &end, 10);
    unsigned long long max = bits == -64 ? ULLONG_MAX : (1ULL << -bits) - 1;
    if (errno != 0 || value > max) {
        return 0;
    }
    while (isspace((unsigned char)*end)) {
        end++;
    }
    if (*end != '\0') {
        return 0;
    }
    *out = (long long)value;
    return 1;
}

/* A whole number that fits in `bits` bits (8, 16, 32 or 64), with spaces
 * around it allowed, as Python's int() takes it: " -42 " is -42. Gives 1
 * and stores it in *out, or gives 0 (and leaves *out alone). */
int parse_int(const char *s, long long len, int bits, long long *out) {
    if ((long long)strlen(s) != len) {
        return 0;                       /* a '\0' inside the text */
    }
    while (isspace((unsigned char)*s)) {
        s++;
    }
    if (bits < 0) {
        return parse_unsigned(s, bits, out);
    }
    if (!isdigit((unsigned char)s[0]) && !(s[0] == '-' || s[0] == '+')) {
        return 0;                       /* strtoll would skip more spaces */
    }
    char *end;
    errno = 0;
    long long value = strtoll(s, &end, 10);
    long long min = bits >= 64 ? LLONG_MIN : -(1LL << (bits - 1));
    long long max = bits >= 64 ? LLONG_MAX : (1LL << (bits - 1)) - 1;
    int ok = end != s && errno == 0 && value >= min && value <= max;
    while (isspace((unsigned char)*end)) {
        end++;
    }
    ok = ok && *end == '\0';
    if (ok) {
        *out = value;
    }
    return ok;
}

static int parse_num(const char *s, long long len, int *out) {
    long long value;
    if (!parse_int(s, len, 32, &value)) {
        return 0;
    }
    *out = (int)value;
    return 1;
}

/* A decimal number, as Python's float() takes it: " 2.5 ", "-3", "1e3".
 * Only digits, one sign, a dot and an exponent: not "inf", "nan" or hex,
 * which C's strtod would also take. */
int parse_dec(const char *s, long long len, double *out) {
    if ((long long)strlen(s) != len) {
        return 0;
    }
    while (isspace((unsigned char)*s)) {
        s++;
    }
    int digits = 0;
    for (const char *c = s; *c != '\0' && !isspace((unsigned char)*c); c++) {
        if (isdigit((unsigned char)*c)) {
            digits++;
        } else if (!strchr("+-.eE", *c)) {
            return 0;
        }
    }
    if (digits == 0) {
        return 0;
    }
    char *end;
    double value = strtod(s, &end);
    if (end == s) {
        return 0;
    }
    while (isspace((unsigned char)*end)) {
        end++;
    }
    if (*end != '\0') {
        return 0;
    }
    *out = value;
    return 1;
}

/* ---------- more for text: upper, find, replace, ord, i32(t) ... ----------
 *
 * Like Python's str methods, written as functions: upper(t) is Python's
 * t.upper(). Each takes its arguments, then flags (bit i set: argument i
 * is a temporary text, free it when done), then the line, for errors.
 * Letters are a-z and A-Z: a character is a byte, as everywhere in text. */

#define FREE_ARGS(a, b, c)                          \
    do {                                            \
        drop((MxColl *)(a), flags & 1);             \
        drop((MxColl *)(b), (flags >> 1) & 1);      \
        drop((MxColl *)(c), (flags >> 2) & 1);      \
    } while (0)

/* A copy of t with the letters from..from+25 moved by `shift`: a-z up to
 * A-Z for upper, A-Z down to a-z for lower. */
static MxColl *text_case_copy(MxColl *t, char from, int shift, int flags) {
    MxColl *r = text_make(t->chars, t->len);
    for (int i = 0; i < r->len; i++) {
        if ((unsigned char)(r->chars[i] - from) < 26) {
            r->chars[i] = (char)(r->chars[i] + shift);
        }
    }
    FREE_ARGS(t, NULL, NULL);
    return r;
}

MxColl *mx_text_upper(MxColl *t, int flags, int line) {
    (void)line;
    return text_case_copy(t, 'a', 'A' - 'a', flags);
}

MxColl *mx_text_lower(MxColl *t, int flags, int line) {
    (void)line;
    return text_case_copy(t, 'A', 'a' - 'A', flags);
}

/* strip: without the spaces (and tabs, line breaks) at both ends; lstrip
 * only at the start (left), rstrip only at the end (right). */
static MxColl *text_strip(MxColl *t, int left, int right, int flags) {
    int from = 0, to = t->len;
    while (left && from < to && isspace((unsigned char)t->chars[from])) {
        from++;
    }
    while (right && to > from && isspace((unsigned char)t->chars[to - 1])) {
        to--;
    }
    MxColl *r = text_make(t->chars + from, to - from);
    FREE_ARGS(t, NULL, NULL);
    return r;
}

MxColl *mx_text_strip(MxColl *t, int flags, int line) {
    (void)line;
    return text_strip(t, 1, 1, flags);
}

MxColl *mx_text_lstrip(MxColl *t, int flags, int line) {
    (void)line;
    return text_strip(t, 1, 0, flags);
}

MxColl *mx_text_rstrip(MxColl *t, int flags, int line) {
    (void)line;
    return text_strip(t, 0, 1, flags);
}

/* Where part first is in t, from position `from` on, or -1. glibc's
 * memmem uses a fast search (two-way), like Python's own. */
int text_index(MxColl *t, MxColl *part, int from) {
    if (from > t->len) {
        return -1;
    }
    const char *at = memmem(t->chars + from, (size_t)(t->len - from),
                            part->chars, (size_t)part->len);
    return at == NULL ? -1 : (int)(at - t->chars);
}

/* find(t, part): the position of the first part in t, or -1. */
int mx_text_find(MxColl *t, MxColl *part, int flags, int line) {
    (void)line;
    int at = text_index(t, part, 0);
    FREE_ARGS(t, part, NULL);
    return at;
}

/* count(t, part): how many times part is in t, not overlapping. Like
 * Python, "" is counted between every two characters and at both ends. */
int mx_text_count(MxColl *t, MxColl *part, int flags, int line) {
    (void)line;
    int n = 0;
    if (part->len == 0) {
        n = t->len + 1;
    } else {
        for (int at = text_index(t, part, 0); at >= 0;
             at = text_index(t, part, at + part->len)) {
            n++;
        }
    }
    FREE_ARGS(t, part, NULL);
    return n;
}

int mx_text_startswith(MxColl *t, MxColl *part, int flags, int line) {
    (void)line;
    int yes = part->len <= t->len && memcmp(t->chars, part->chars, (size_t)part->len) == 0;
    FREE_ARGS(t, part, NULL);
    return yes;
}

int mx_text_endswith(MxColl *t, MxColl *part, int flags, int line) {
    (void)line;
    int yes = part->len <= t->len &&
              memcmp(t->chars + t->len - part->len, part->chars, (size_t)part->len) == 0;
    FREE_ARGS(t, part, NULL);
    return yes;
}

/* replace(t, old, new): every old in t (not overlapping) becomes new. Like
 * Python, an empty old puts new between every two characters and at both
 * ends. */
MxColl *mx_text_replace(MxColl *t, MxColl *old, MxColl *new_part, int flags, int line) {
    (void)line;
    MxColl *r = mx_new(MX_TEXT, 0, 0);
    if (old->len == 0) {
        for (int i = 0; i < t->len; i++) {
            text_append(r, new_part->chars, new_part->len);
            text_append(r, t->chars + i, 1);
        }
        text_append(r, new_part->chars, new_part->len);
    } else {
        int done = 0;
        for (int at = text_index(t, old, 0); at >= 0; at = text_index(t, old, done)) {
            text_append(r, t->chars + done, at - done);
            text_append(r, new_part->chars, new_part->len);
            done = at + old->len;
        }
        text_append(r, t->chars + done, t->len - done);
    }
    FREE_ARGS(t, old, new_part);
    return r;
}

/* ord(c): the code of a one-character text: ord("A") is 65. */
int mx_text_ord(MxColl *t, int flags, int line) {
    if (t->len != 1) {
        runtime_error(line, "ord needs a text of 1 character, not %d", t->len);
    }
    int code = (unsigned char)t->chars[0];
    FREE_ARGS(t, NULL, NULL);
    return code;
}

/* chr(n): the one-character text with code n (0 to 255): chr(65) is "A". */
MxColl *mx_text_chr(int code, int flags, int line) {
    (void)flags;
    if (code < 0 || code > 255) {
        runtime_error(line, "chr needs a code from 0 to 255, not %d", code);
    }
    char c = (char)code;
    return text_make(&c, 1);
}

/* isdigit(t) and the others: 1 if t isn't empty and every character is
 * one, like Python. isupper / islower: t has a letter and no letter of the
 * other case. */
static int text_all(MxColl *t, int (*test)(int), int flags) {
    int yes = t->len > 0;
    for (int i = 0; i < t->len && yes; i++) {
        unsigned char c = (unsigned char)t->chars[i];
        yes = c < 128 && test(c);
    }
    FREE_ARGS(t, NULL, NULL);
    return yes;
}

static int text_case(MxColl *t, int upper, int flags) {
    int letters = 0, wrong = 0;
    for (int i = 0; i < t->len; i++) {
        unsigned char c = (unsigned char)t->chars[i];
        if (c < 128 && isalpha(c)) {
            letters++;
            wrong += upper ? islower(c) != 0 : isupper(c) != 0;
        }
    }
    FREE_ARGS(t, NULL, NULL);
    return letters > 0 && wrong == 0;
}

int mx_text_isdigit(MxColl *t, int flags, int line) { (void)line; return text_all(t, isdigit, flags); }
int mx_text_isalpha(MxColl *t, int flags, int line) { (void)line; return text_all(t, isalpha, flags); }
int mx_text_isalnum(MxColl *t, int flags, int line) { (void)line; return text_all(t, isalnum, flags); }
int mx_text_isspace(MxColl *t, int flags, int line) { (void)line; return text_all(t, isspace, flags); }
int mx_text_isupper(MxColl *t, int flags, int line) { (void)line; return text_case(t, 1, flags); }
int mx_text_islower(MxColl *t, int flags, int line) { (void)line; return text_case(t, 0, flags); }

/* isnum(t): would i32(t) work? */
int mx_text_isnum(MxColl *t, int flags, int line) {
    (void)line;
    int value;
    int yes = parse_num(t->chars, t->len, &value);
    FREE_ARGS(t, NULL, NULL);
    return yes;
}

/* i8(t) ... i64(t): the whole number in t, like Python's int(t): spaces
 * around it are fine; anything else, or a number that doesn't fit in the
 * type, is a runtime error (for i32, check first with isnum). */
static long long text_int(MxColl *t, int bits, int flags, int line) {
    long long value;
    if (!parse_int(t->chars, t->len, bits, &value)) {
        runtime_error(line, "can't turn \"%.*s%s\" into a%s %s (a whole number "
                      "%sthat fits in %d bits)", t->len > 30 ? 30 : (int)t->len,
                      t->chars, t->len > 30 ? "..." : "", bits < 0 ? "" : "n",
                      number_name(bits), bits < 0 ? "from 0 up " : "", abs(bits));
    }
    FREE_ARGS(t, NULL, NULL);
    return value;
}

int mx_text_i8(MxColl *t, int flags, int line) { return (int)text_int(t, 8, flags, line); }
int mx_text_i16(MxColl *t, int flags, int line) { return (int)text_int(t, 16, flags, line); }
int mx_text_i32(MxColl *t, int flags, int line) { return (int)text_int(t, 32, flags, line); }
long long mx_text_i64(MxColl *t, int flags, int line) { return text_int(t, 64, flags, line); }

int mx_text_u8(MxColl *t, int flags, int line) { return (int)text_int(t, -8, flags, line); }
int mx_text_u16(MxColl *t, int flags, int line) { return (int)text_int(t, -16, flags, line); }
long long mx_text_u32(MxColl *t, int flags, int line) { return text_int(t, -32, flags, line); }
unsigned long long mx_text_u64(MxColl *t, int flags, int line) {
    return (unsigned long long)text_int(t, -64, flags, line);
}

/* f64(t) and the smaller floats: the decimal number in t, like Python's
 * float(t). */
static double text_dec(MxColl *t, int bits, int flags, int line) {
    double value;
    if (!parse_dec(t->chars, t->len, &value)) {
        runtime_error(line, "can't turn \"%.*s%s\" into an %s (a number like "
                      "3.14)", t->len > 30 ? 30 : t->len, t->chars,
                      t->len > 30 ? "..." : "", number_name(bits));
    }
    FREE_ARGS(t, NULL, NULL);
    return is_small_float(bits) ? mx_round_dec(value, bits, line) : value;
}

double mx_text_f8(MxColl *t, int flags, int line) { return text_dec(t, BITS_F8, flags, line); }
double mx_text_f16(MxColl *t, int flags, int line) { return text_dec(t, BITS_F16, flags, line); }
double mx_text_f32(MxColl *t, int flags, int line) { return text_dec(t, BITS_F32, flags, line); }
double mx_text_f64(MxColl *t, int flags, int line) { return text_dec(t, 0, flags, line); }
