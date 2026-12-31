/* parse_cellvalue.c: cells as values.
 *
 *   cell f64 slope(cell f64(f64) f, f64 x) {     a parameter that holds a cell
 *       return (f(x + 0.001) - f(x)) / 0.001     called like a cell
 *   }
 *   print(slope(square, 2.0))                    a cell passed by its name
 *   cell f64(f64) g = math.sin                   also a fetched or extern cell
 *
 * A cell type is written `cell <result>(<param types>)` (parse_cell_type).
 * Its signature (what it takes and gives) is kept once in sigs[], so two
 * cell types are the same type exactly when they take and give the same.
 * A cell's name used as a value is an EXPR_CELL (parse_cell_ref); a call
 * through a variable is an EXPR_CALL with value -(v + 1) (parse_value_call).
 *
 * For now a cell value takes at most 6 parameters and no texts (a text
 * parameter is lent or copied depending on the cell, which a caller that
 * doesn't know the cell can't tell), and it can't be kept in a shape, a
 * collection or Args, or go to an extern cell (ERROR 36). The code is in
 * gen_call.c (gen_value_call, and wrappers for extern cells). */

#include "monorax.h"

Signature sigs[MAX_SIGS];
int sig_count = 0;

static Type cell_type(Signature s, Token at) {
    for (int i = 0; i < sig_count; i++) {
        Signature *o = &sigs[i];
        int same = o->result == s.result && o->result_bits == s.result_bits &&
                   o->count == s.count;
        for (int k = 0; same && k < s.count; k++) {
            same = o->params[k] == s.params[k] && o->bits[k] == s.bits[k];
        }
        if (same) {
            return T_CELL | CELL_BITS(i);
        }
    }
    if (sig_count == MAX_SIGS) {
        fail(36, "at most 127 different cell types in a program", at);
    }
    sigs[sig_count] = s;
    return T_CELL | CELL_BITS(sig_count++);
}

/* What a cell value may take (result: give). */
static void need_value_part(Type t, Token at, int result) {
    if (!result && t == T_TEXT) {
        fail(36, "a parameter that isn't a text (a cell value can't take a "
             "text yet; take a trail(text) or a shape holding it)", at);
    }
    if (BASE(t) == T_SCROLL) {
        fail(36, "a type for a cell value (a scroll can only be a cell's "
             "variable or parameter)", at);
    }
}

/* After "cell": <result> "(" [ type { "," type } ] ")". */
Type parse_cell_type(void) {
    Token at = peek();
    Signature s;
    memset(&s, 0, sizeof s);
    s.result = parse_type(&s.result_bits);
    need_value_part(s.result, at, 1);
    expect_symbol("(");
    while (!(peek().type == TOK_SYMBOL && is_text(peek(), ")"))) {
        if (s.count == MAX_VALUE_PARAMS) {
            fail(36, "at most 6 parameters for a cell value", peek());
        }
        Token param_at = peek();
        int bits;
        Type t = parse_type(&bits);
        need_value_part(t, param_at, 0);
        s.params[s.count] = t;
        s.bits[s.count++] = bits;
        if (!(peek().type == TOK_SYMBOL && is_text(peek(), ","))) {
            break;
        }
        advance();
    }
    expect_symbol(")");
    return cell_type(s, at);
}

/* Cell f's name used as a value: an EXPR_CELL of its cell type. */
int parse_cell_ref(int f, Token name) {
    Function *fn = &funcs[f];
    Signature s;
    memset(&s, 0, sizeof s);
    s.result = fn->type;
    s.result_bits = fn->bits;
    s.count = fn->param_count;
    if (fn->param_count > MAX_VALUE_PARAMS) {
        fail(36, "a cell with at most 6 parameters (only those can be passed "
             "as a value)", name);
    }
    for (int i = 0; i < fn->param_count; i++) {
        if (fn->param_types[i] == T_TEXT) {
            fail(36, "a cell without text parameters (only those can be passed "
                 "as a value, for now)", name);
        }
        s.params[i] = fn->param_types[i];
        s.bits[i] = fn->param_bits[i];
    }
    if (fn->external && fn->type == T_TEXT) {
        fail(36, "an extern cell that gives a number (one that gives a text "
             "can't be passed as a value, for now)", name);
    }
    if (fn->external) {
        fn->as_value = 1;           /* it needs a wrapper (gen_value_wrappers) */
    }
    Expr e = { EXPR_CELL, f, name, 0, 0, cell_type(s, name), 0 };
    return new_node(e);
}

/* name(args) where name is a variable holding a cell. */
int parse_value_call(Token name, int var) {
    int id = CELL_ID(vars[var].type);
    Signature s = sigs[id];
    int count;
    int start = parse_arguments(&count);
    if (count != s.count) {
        wrong_count(name, s.count, count);
    }
    for (int i = 0; i < count; i++) {
        Type want = s.params[i];
        int arg = args[start + i];
        if (is_number(want)) {
            need_fit_bits(want, s.bits[i], arg);
        } else if (BASE(want) == T_CELL || IS_ENUM(want)) {
            need_fit(want, arg);
        } else {
            need_shared_arg(want, arg);
        }
    }
    Expr e = { EXPR_CALL, -(var + 1), name, start, count, s.result, id };
    return new_node(e);
}

/* Where a cell value can't go: ERROR 36. */
void need_no_cell(Type t, Token at, const char *expected) {
    if (BASE(t) != T_CELL) {
        return;
    }
    char text[300];
    snprintf(text, sizeof text, "%s (a cell value can be a variable, a "
             "parameter or a cell's result, for now)", expected);
    fail(36, text, at);
}

/* A call's result width (for an int), for a direct and a value call. */
int call_bits(Expr e) {
    return e.value >= 0 ? funcs[e.value].bits : sigs[e.bits].result_bits;
}

/* The variable a call goes through, or -1 for a call to a named cell. */
int call_var(Expr e) {
    return e.kind == EXPR_CALL && e.value < 0 ? (int)(-e.value - 1) : -1;
}
