/* types.c: types and variables.
 *
 * Reading a type (num(8) ... num(64), dec, text, collections), the type
 * checks the parser runs while it builds the tree (need_num, need_fit,
 * need_fit_bits ...), and the variables in scope: their slots, and how
 * often each is used (which decides what goes in a register). */

#include "monorax.h"

/* ---------- parse functions ---------- */

/*   type = "num" [ "(" ("8" | "16" | "32" | "64") ")" ] | "dec"
 *        | "array" | "trail" | "atlas" | "text"
 * *bits gets a num's width (32 for a bare num), else 0. */
Type parse_type(int *bits) {
    *bits = 0;
    if (is_text(peek(), "dec") && peek().type == TOK_KEYWORD) {
        advance();
        if (is_text(peek(), "(") && peek_at(1).type == TOK_NUMBER) {
            fail(3, "a name (dec has no size: it is always 64 bits)", peek());
        }
        return T_DEC;
    }
    if (is_text(peek(), "array") && peek().type == TOK_KEYWORD) {
        advance();
        return T_ARRAY;
    }
    if (is_text(peek(), "trail") && peek().type == TOK_KEYWORD) {
        advance();
        return T_TRAIL;
    }
    if (is_text(peek(), "atlas") && peek().type == TOK_KEYWORD) {
        advance();
        return T_ATLAS;
    }
    if (is_text(peek(), "text") && peek().type == TOK_KEYWORD) {
        advance();
        return T_TEXT;
    }
    expect_keyword("num");
    /* "(" is only the start of a size like (32) when a number follows it.
     * In "cell num () {" the name is missing, and the "(" belongs to the
     * parameter list, so leave it for parse_function to report. */
    *bits = 32;
    if (is_text(peek(), "(") && peek_at(1).type == TOK_NUMBER) {
        advance();
        static const char *SIZES[] = { "8", "16", "32", "64" };
        int found = 0;
        for (int i = 0; i < 4; i++) {
            if (is_text(peek(), SIZES[i])) {
                *bits = atoi(SIZES[i]);
                found = 1;
            }
        }
        if (!found) {
            fail(3, "8, 16, 32 or 64 bits", peek());
        }
        advance();
        expect_symbol(")");
    }
    return *bits == 64 ? T_NUM64 : T_NUM;
}

/* The smallest and biggest number a num of this width holds. */
static long long min_of(int bits) {
    return bits >= 64 ? LLONG_MIN : -(1LL << (bits - 1));
}

static long long max_of(int bits) {
    return bits >= 64 ? LLONG_MAX : (1LL << (bits - 1)) - 1;
}

/* A dec number is kept in Expr.value as the 64 bits of its double. */
long long dec_bits(double d) {
    long long b;
    memcpy(&b, &d, sizeof b);
    return b;
}

double bits_dec(long long b) {
    double d;
    memcpy(&d, &b, sizeof d);
    return d;
}

/* Which variable has this name? Returns its index, or -1 if none. */
int find_var(Token name) {
    for (int i = 0; i < var_count; i++) {
        if (vars[i].name.len == name.len &&
            strncmp(vars[i].name.start, name.start, name.len) == 0) {
            return i;
        }
    }
    return -1;
}

/* ---------- which variables go in registers ----------
 *
 * While a cell is parsed, every use of a num variable's slot is counted,
 * weighted by how deep in loops it is (8 times per loop), since that is
 * where the time goes. At the end of the cell the most used slots get the
 * registers %ebx, %r12d ... %r15d (see choose_registers and gen_*), which
 * are much faster than memory. A slot can't be in a register when it ever
 * holds something other than a num (a collection's or text's address), or
 * when its address is passed to the runtime (scan(x), repeat x in t).
 *
 * loop_depth: how many chase / repeat loops the parser is inside right
 * now. It weighs the counts, and stop and skip need it to be more than 0. */
int loop_depth;

void use_slot(int v, long long times) {
    long long weight = times;
    for (int i = 0; i < loop_depth && i < 6; i++) {
        weight *= 8;
    }
    slot_uses[v] += weight;
}

void ban_slot(int v) {
    slot_banned[v] = 1;
}

/* Add a variable in the next free slot and return the slot. */
int add_var(Token name, Type type, int borrowed) {
    vars[var_count].name = name;
    vars[var_count].type = type;
    vars[var_count].bits = type == T_NUM64 ? 64 : 32;
    vars[var_count].borrowed = borrowed;
    if (type != T_NUM) {
        slot_banned[var_count] = 1;
    }
    if (++var_count > max_vars) {
        max_vars = var_count;
    }
    return var_count - 1;
}

/* ---------- type checks ---------- */

/* The node must give a num. If not, say what it is instead:
 * "Expected a num (t is a trail), Got t". */
void need_num(int n) {
    Expr e = nodes[n];
    if (is_int(e.type)) {
        return;
    }
    char expected[160];
    if (e.type == T_DEC && e.kind == EXPR_VARIABLE) {
        snprintf(expected, sizeof expected, "a num (%.*s is a dec; num(%.*s) "
                 "drops the decimals)", e.op.len, e.op.start, e.op.len, e.op.start);
    } else if (e.type == T_DEC) {
        snprintf(expected, sizeof expected, "a num (this gives a dec; num(...) "
                 "drops the decimals)");
    } else if (e.kind == EXPR_VARIABLE) {
        snprintf(expected, sizeof expected, "a num (%.*s is a%s %s)",
                 e.op.len, e.op.start, e.type == T_ARRAY || e.type == T_ATLAS
                 ? "n" : "", type_name(e.type));
    } else if (e.kind == EXPR_LIST) {
        snprintf(expected, sizeof expected,
                 "a num ([...] can only be stored in an array, trail or atlas)");
    } else {
        snprintf(expected, sizeof expected, "a num (this gives a%s %s)",
                 e.type == T_ARRAY || e.type == T_ATLAS ? "n" : "",
                 type_name(e.type));
    }
    fail(28, expected, e.op);
}

void need_number(int n) {
    if (nodes[n].type != T_DEC) {
        need_num(n);
    }
}

/* Can a value of node n be stored in a variable of type target? An array
 * and a trail hold the same kind of elements, so either can be made from
 * the other (as a copy). A num takes a num of any width (keeping the bits
 * that fit), a dec takes any number. */
static int fits(Type target, int n) {
    Type t = nodes[n].type;
    switch (target) {
    case T_NUM: case T_NUM64:
        return is_int(t);
    case T_DEC:
        return is_number(t);
    case T_ARRAY: case T_TRAIL:
        return t == T_ARRAY || t == T_TRAIL || t == T_LITERAL_LIST ||
               t == T_LITERAL_EMPTY;
    case T_ATLAS:
        return t == T_ATLAS || t == T_LITERAL_PAIRS || t == T_LITERAL_EMPTY;
    case T_TEXT:
        return t == T_TEXT;
    default:
        return 0;
    }
}

void need_fit(Type target, int n) {
    if (fits(target, n)) {
        return;
    }
    if (is_int(target)) {
        need_num(n);
    }
    if (target == T_DEC) {
        need_number(n);
    }
    char expected[128];
    Type t = nodes[n].type;
    if (target == T_TEXT && t == T_NUM) {
        fail(28, "a text (put a num into text with \"${...}\", like \"${n}\")",
             nodes[n].op);
    }
    if (t == T_LITERAL_PAIRS) {
        snprintf(expected, sizeof expected,
                 "a value for a%s %s (key: value pairs are only for an atlas)",
                 target == T_ARRAY ? "n" : "", type_name(target));
    } else if (t == T_LITERAL_LIST && target == T_ATLAS) {
        snprintf(expected, sizeof expected,
                 "key: value pairs for an atlas, like [1: 30, 2: 41]");
    } else {
        snprintf(expected, sizeof expected, "a value for a%s %s (this is a%s %s)",
                 target == T_ARRAY || target == T_ATLAS ? "n" : "",
                 type_name(target),
                 t == T_ARRAY || t == T_ATLAS ? "n" : "", type_name(t));
    }
    fail(28, expected, nodes[n].op);
}

/* need_fit for a num of `bits` bits: a number written in the code must
 * also fit in it, so num(8) x = 300 is an error instead of wrapping
 * around to 44. (A value worked out while the program runs wraps.) */
void need_fit_bits(Type target, int bits, int n) {
    need_fit(target, n);
    Expr e = nodes[n];
    if (!is_int(target) || e.kind != EXPR_NUMBER || e.type == T_DEC) {
        return;
    }
    if (e.value < min_of(bits) || e.value > max_of(bits)) {
        char expected[160];
        if (bits == 32) {
            snprintf(expected, sizeof expected, "a number that fits in 32 bits "
                     "(%lld to %lld; num(64) holds bigger ones)", min_of(bits), max_of(bits));
        } else {
            snprintf(expected, sizeof expected, "a number that fits in num(%d) "
                     "(%lld to %lld)", bits, min_of(bits), max_of(bits));
        }
        static char got[32];        /* the number, with its sign */
        snprintf(got, sizeof got, "%lld", e.value);
        fail_text(4, expected, got, (int)strlen(got), e.op.line);
    }
}

/* The node must be a collection variable (not a [...] or a call), because
 * it will be shared or changed: the argument of push, a collection passed
 * to a cell, and so on. */
void need_collection_var(int n, const char *what) {
    Expr e = nodes[n];
    if (e.kind == EXPR_VARIABLE && is_collection(e.type)) {
        return;
    }
    char expected[128];
    snprintf(expected, sizeof expected, "%s", what);
    fail(28, expected, e.op);
}

/* print and ${...} take a num or a collection, but not a [...] (there is
 * nothing to print it from: store it in a variable first). */
void need_printable(int n) {
    Type t = nodes[n].type;
    if (t == T_LITERAL_LIST || t == T_LITERAL_PAIRS || t == T_LITERAL_EMPTY) {
        fail(28, "a num or a collection variable (store the [...] in a "
             "variable first)", nodes[n].op);
    }
}

/* A slot for a value the program needs but the user can't name. Its name
 * is empty, so find_var never finds it. */
int new_hidden_var(void) {
    Token none = { TOK_NAME, "", 0, 0 };
    return add_var(none, T_NUM, 0);
}
