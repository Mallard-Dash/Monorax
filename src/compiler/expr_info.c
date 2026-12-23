/* expr_info.c: questions about an expression, asked before its code is
 * written (and by the parser).
 *
 * Does it use a variable (mentions), scan into one (scans_into), read an
 * orbit variable (reads_global), or call something that may change one
 * (has_call)? The code generator uses the answers to keep the order of
 * evaluation safe (left_first) and to pick faster code only when it gives
 * the same result (t = t + x in place, x = x + 1 in place). */

#include "monorax.h"

/* Do variables a and b share a place? A field (path) shares its
 * shape's: e.x with e, and with e.y (to be safe). */
static int same_place(int a, int b) {
    return a == b || ((is_path(a) || is_path(b)) && root_of(a) == root_of(b));
}

static int uses(int n, int var, int only_scans);

/* The keys of a path's elements (t[i].x reads i). */
static int path_uses(int v, int var, int only_scans) {
    if (!is_path(v)) {
        return 0;
    }
    for (int i = 0; i < vars[v].step_count; i++) {
        if (uses(steps[vars[v].step + 3 * i + 1], var, only_scans)) {
            return 1;
        }
    }
    return 0;
}

/* Does expression n use variable var anywhere? With only_scans, does it
 * scan into var (scan(var) or scan(prompt, var)), the one way an
 * expression can change a variable? */
static int uses(int n, int var, int only_scans) {
    if (n < 0) {
        return 0;
    }
    Expr e = nodes[n];
    int direct = !only_scans;           /* a plain read counts */
    switch (e.kind) {
    case EXPR_VARIABLE:
        return (direct && same_place((int)e.value, var)) ||
               path_uses((int)e.value, var, only_scans);
    case EXPR_NEW:
        for (int i = 0; i < e.right; i++) {
            if (uses(args[e.left + 2 * i + 1], var, only_scans)) {
                return 1;
            }
        }
        return 0;
    case EXPR_INDEX:
        return (direct && same_place(e.left, var)) || path_uses(e.left, var, only_scans) ||
               uses(e.right, var, only_scans);
    case EXPR_REV:
        return (direct && same_place(e.left, var)) || path_uses(e.left, var, only_scans);
    case EXPR_SLICE:
        return (direct && same_place((int)e.value, var)) ||
               path_uses((int)e.value, var, only_scans) ||
               uses(args[e.left], var, only_scans) ||
               uses(args[e.left + 1], var, only_scans);
    case EXPR_SCAN:
        return same_place((int)e.value, var) || uses(e.left, var, only_scans);
    case EXPR_UNARY: case EXPR_CONVERT: case EXPR_WRAP:
        return uses(e.left, var, only_scans);
    case EXPR_BINARY:
        return uses(e.left, var, only_scans) || uses(e.right, var, only_scans);
    case EXPR_CALL: case EXPR_BUILTIN: case EXPR_LIST: case EXPR_TEXTFN: {
        if (direct && call_var(e) >= 0 && same_place(call_var(e), var)) {
            return 1;                   /* f(x) reads the cell variable f */
        }
        int count = e.type == T_LITERAL_PAIRS ? 2 * e.right : e.right;
        for (int i = 0; i < count; i++) {
            if (uses(args[e.left + i], var, only_scans)) {
                return 1;
            }
        }
        return 0;
    }
    case EXPR_TEXT:
        for (int i = e.left; i < e.left + e.right; i++) {
            if (parts[i].kind == PART_VALUE && uses(parts[i].expr, var, only_scans)) {
                return 1;
            }
        }
        return 0;
    default:
        return 0;
    }
}

int mentions(int n, int var) {
    return uses(n, var, 0);
}

int scans_into(int n, int var) {
    return uses(n, var, 1);
}

/* Does test() hold for expression n or any expression inside it? */
static int any_part(int n, int (*test)(Expr e)) {
    if (n < 0) {
        return 0;
    }
    Expr e = nodes[n];
    if (test(e)) {
        return 1;
    }
    switch (e.kind) {
    case EXPR_NEW:
        for (int i = 0; i < e.right; i++) {
            if (any_part(args[e.left + 2 * i + 1], test)) {
                return 1;
            }
        }
        return 0;
    case EXPR_INDEX:
        return any_part(e.right, test);
    case EXPR_SLICE:
        return any_part(args[e.left], test) || any_part(args[e.left + 1], test);
    case EXPR_SCAN: case EXPR_UNARY: case EXPR_CONVERT: case EXPR_WRAP:
        return any_part(e.left, test);
    case EXPR_BINARY:
        return any_part(e.left, test) || any_part(e.right, test);
    case EXPR_CALL: case EXPR_BUILTIN: case EXPR_LIST: case EXPR_TEXTFN: {
        int count = e.type == T_LITERAL_PAIRS ? 2 * e.right : e.right;
        for (int i = 0; i < count; i++) {
            if (any_part(args[e.left + i], test)) {
                return 1;
            }
        }
        return 0;
    }
    case EXPR_TEXT:
        for (int i = e.left; i < e.left + e.right; i++) {
            if (parts[i].kind == PART_VALUE && any_part(parts[i].expr, test)) {
                return 1;
            }
        }
        return 0;
    default:
        return 0;
    }
}

static int is_global_read(Expr e) {
    switch (e.kind) {
    case EXPR_VARIABLE:
        return is_global(root_of((int)e.value));
    case EXPR_INDEX: case EXPR_REV:
        return is_global(root_of(e.left));
    case EXPR_SLICE: case EXPR_SCAN:
        return is_global(root_of((int)e.value));
    default:
        return 0;
    }
}

/* Something that may change a variable while it runs: a call (the cell
 * may change an orbit variable), scan, push or pull. */
static int is_change(Expr e) {
    return e.kind == EXPR_CALL || e.kind == EXPR_SCAN ||
           (e.kind == EXPR_BUILTIN && (e.value == B_PUSH || e.value == B_PULL));
}

int reads_global(int n) {
    return any_part(n, is_global_read);
}

int has_call(int n) {
    return any_part(n, is_change);
}

/* The failsafe for orbit variables: the code computes the right side of
 * an operator first when that is faster, which is the same as left first
 * as long as the right side can't change what the left side reads. A call
 * can change an orbit variable, so when the left side reads one and the
 * right side calls something, the left side must go first, as written. */
int left_first(int left, int right) {
    return reads_global(left) && has_call(right);
}
