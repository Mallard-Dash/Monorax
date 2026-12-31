/* io.c: printing and reading.
 *
 * Showing a float (format_dec, like Python's repr), print for texts,
 * collections and floats, scan into a text, int or float, and the float
 * operators that need C's math library (% and **). */

#include "runtime.h"

/* ---------- float: decimal numbers ----------
 *
 * A float is a C double. It is shown like Python shows a float: with as few
 * digits as it takes to give back exactly the same number (0.1 is 0.1,
 * not 0.1000000000000000055511151231257827), always with a dot (2.0), and
 * with an exponent when it is very big or small (1e+16, 1e-05).
 *
 * bits says which float it is (0: an f64). An f32, f16 or f8 needs fewer
 * digits to be told apart from its neighbours: the f32 nearest to 0.1 is
 * shown as 0.1. A whole number is shown exactly (65504.0). */
static int reads_back(const char *text, double d, int bits) {
    double read = strtod(text, NULL);
    if (is_small_float(bits) && !round_small_float(read, bits, &read)) {
        return 0;
    }
    return read == d;
}

int format_dec(char *buf, size_t size, double d, int bits) {
    if (isnan(d)) {
        return snprintf(buf, size, "nan");
    }
    if (isinf(d)) {
        return snprintf(buf, size, d < 0 ? "-inf" : "inf");
    }
    /* The fewest significant digits that read back as d. */
    if (is_small_float(bits) && fabs(d) < 1e15 && d == floor(d)) {
        bits = 0;
    }
    char tmp[64];
    int digits = 1;
    for (; digits < 17; digits++) {
        snprintf(tmp, sizeof tmp, "%.*e", digits - 1, d);
        if (reads_back(tmp, d, bits)) {
            break;
        }
    }
    snprintf(tmp, sizeof tmp, "%.*e", digits - 1, d);
    int exponent = atoi(strchr(tmp, 'e') + 1);
    if (exponent < -4 || exponent >= 16) {
        return snprintf(buf, size, "%s", tmp);
    }
    int after_dot = digits - 1 - exponent;
    int n = snprintf(buf, size, "%.*f", after_dot > 0 ? after_dot : 0, d);
    if (after_dot <= 0) {
        n += snprintf(buf + n, size - (size_t)n, ".0");
    }
    return n;
}

/* print(d) and emit(d), without the line break (the compiler adds it). */
void mx_print_dec(double value, int bits) {
    char digits[400];
    format_dec(digits, sizeof digits, value, bits);
    fputs(digits, stdout);
}

/* d % e and d ** e. */
double mx_dec_mod(double a, double b) {
    return fmod(a, b);
}

double mx_dec_pow(double a, double b) {
    return pow(a, b);
}

/* ---------- printing ---------- */

/* print(t) and emit(t) for a text, without the line break (the compiler
 * adds it for print). */
void mx_text_print(MxColl *t, int free_t) {
    if (mx_tracing) {
        trace_pause();
    }
    fwrite(t->chars, 1, (size_t)t->len, stdout);
    drop(t, free_t);
}

/* The end of an emit: no line break, so on a terminal (where C waits for
 * one) send what was written now. To a file or a pipe C's buffer stays:
 * many small emits then cost no system call each. */
void mx_emit_end(void) {
    static int terminal = -1;
    if (terminal < 0) {
        terminal = isatty(1);
    }
    if (terminal) {
        fflush(stdout);
    }
}

/* Print a collection: [1, 2, 3], or [1: 30, 2: 41] for an atlas. The
 * options apply to every number. With free_after, the collection was a
 * cell's result that nothing else uses, so it is freed. */
void mx_print(MxColl *c, int reversed, int base, int width, int zero_pad,
              int free_after) {
    if (mx_tracing) {
        trace_pause();
    }
    MxColl *t = mx_new(MX_TEXT, 0, 0);
    text_add_collection(t, c, reversed, base, width, zero_pad);
    fwrite(t->chars, 1, (size_t)t->len, stdout);
    mx_free(t);
    if (free_after) {
        mx_free(c);
    }
}

/* ---------- scan: reading input ----------
 *
 * scan(x) or scan(prompt, x) reads one line. It gives 1 when it stored a
 * value in x, and 0 when it didn't: at the end of the input, or (for a
 * int) when the line isn't a whole number that fits in 32 bits. Then x
 * keeps its old value. Whatever was printed before is shown first. */

/* Show the prompt (without a line break), then read one line without its
 * line break. NULL at the end of the input. */
static char *read_line(MxColl *prompt, int free_prompt, long long *len) {
    if (prompt != NULL) {
        fwrite(prompt->chars, 1, (size_t)prompt->len, stdout);
        drop(prompt, free_prompt);
    }
    fflush(stdout);
    mx_keys_stop();                 /* a line is typed with echo (keys.rax) */
    char *line = NULL;
    size_t room = 0;
    ssize_t n = getline(&line, &room, stdin);
    if (n < 0) {
        free(line);
        return NULL;
    }
    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) {
        line[--n] = '\0';
    }
    *len = n;
    return line;
}

int mx_scan_text(MxColl *dst, MxColl *prompt, int free_prompt) {
    long long len;
    char *line = read_line(prompt, free_prompt, &len);
    if (line == NULL) {
        return 0;
    }
    mx_text_set(dst, text_make(line, len));
    free(line);
    return 1;
}

/* scan into an int of `bits` bits. An i8, i16 or int is stored in
 * the 4 bytes an int takes (sign-extended), an i64 in 8. bits is minus the
 * width for an unsigned one; a u32 is stored in 8 bytes too. */
int mx_scan_int(void *dst, MxColl *prompt, int free_prompt, int bits) {
    long long len;
    char *line = read_line(prompt, free_prompt, &len);
    if (line == NULL) {
        return 0;
    }
    long long value;
    int ok = parse_int(line, len, bits, &value);
    free(line);
    if (ok && int_in_8_bytes(bits)) {
        memcpy(dst, &value, sizeof value);
    } else if (ok) {
        int small = (int)value;
        memcpy(dst, &small, sizeof small);
    }
    return ok;
}

/* scan into a float: an f8, f16 or f32 gets the nearest number it holds,
 * and a number too big for it isn't stored. */
int mx_scan_dec(double *dst, MxColl *prompt, int free_prompt, int bits) {
    long long len;
    char *line = read_line(prompt, free_prompt, &len);
    if (line == NULL) {
        return 0;
    }
    double value;
    int ok = parse_dec(line, len, &value) &&
             (!is_small_float(bits) || round_small_float(value, bits, &value));
    free(line);
    if (ok) {
        *dst = value;
    }
    return ok;
}
