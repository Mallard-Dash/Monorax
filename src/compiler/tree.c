/* tree.c: the syntax tree printout.
 *
 * build/parser file.rax (without -o) prints the tree the parser built,
 * one node per line, indented by depth. */

#include "monorax.h"

static void print_parts(int first, int count, int depth);
static void print_block(int first, int depth);

static void print_expr(int n, int depth) {
    Expr e = nodes[n];
    printf("%*s", depth * 2, "");
    if (e.kind == EXPR_NUMBER && e.type == T_DEC) {
        printf("Number %.17g\n", bits_dec(e.value));
    } else if (e.kind == EXPR_NUMBER) {
        printf(e.type == T_UNUM64 ? "Number %llu\n" : "Number %lld\n", e.value);
    } else if (e.kind == EXPR_CONVERT) {
        printf("Convert to %s\n", type_name(e.type));
        print_expr(e.left, depth + 1);
    } else if (e.kind == EXPR_WRAP) {
        printf("Wrap\n");
        print_expr(e.left, depth + 1);
    } else if (e.kind == EXPR_VARIABLE && is_path((int)e.value)) {
        printf("Field %.*s\n", e.op.len, e.op.start);
    } else if (e.kind == EXPR_VARIABLE) {
        printf("Variable %.*s\n", e.op.len, e.op.start);
    } else if (e.kind == EXPR_NEW) {
        printf("New %.*s\n", e.op.len, e.op.start);
        for (int i = 0; i < e.right; i++) {
            Field f = shapes[SHAPE_ID(e.type)].fields[args[e.left + 2 * i]];
            printf("%*s%.*s:\n", (depth + 1) * 2, "", f.name.len, f.name.start);
            print_expr(args[e.left + 2 * i + 1], depth + 2);
        }
    } else if (e.kind == EXPR_CELL) {
        printf("Cell %.*s\n", e.op.len, e.op.start);
    } else if (e.kind == EXPR_CALL) {
        printf("Call %.*s%s\n", e.op.len, e.op.start, e.value < 0 ? " (a cell value)" : "");
        for (int i = 0; i < e.right; i++) {
            print_expr(args[e.left + i], depth + 1);
        }
    } else if (e.kind == EXPR_LIST) {
        printf("%s\n", e.type == T_LITERAL_PAIRS ? "Pairs" : "List");
        int entries = e.type == T_LITERAL_PAIRS ? 2 * e.right : e.right;
        for (int i = 0; i < entries; i++) {
            print_expr(args[e.left + i], depth + 1);
        }
    } else if (e.kind == EXPR_INDEX) {
        printf("Index %.*s\n", e.op.len, e.op.start);
        print_expr(e.right, depth + 1);
    } else if (e.kind == EXPR_REV) {
        printf("Rev %.*s\n", e.op.len, e.op.start);
    } else if (e.kind == EXPR_TEXT) {
        printf("Text\n");
        print_parts(e.left, e.right, depth + 1);
    } else if (e.kind == EXPR_SLICE) {
        printf("Slice %.*s\n", e.op.len, e.op.start);
        for (int i = 0; i < 2; i++) {
            if (args[e.left + i] >= 0) {
                print_expr(args[e.left + i], depth + 1);
            } else {
                printf("%*s(%s)\n", (depth + 1) * 2, "", i == 0 ? "start" : "end");
            }
        }
    } else if (e.kind == EXPR_TEXTFN) {
        printf("Builtin %.*s\n", e.op.len, e.op.start);
        for (int i = 0; i < e.right; i++) {
            print_expr(args[e.left + i], depth + 1);
        }
    } else if (e.kind == EXPR_SCAN) {
        printf("Scan into %s\n", type_name((Type)e.right));
        if (e.left >= 0) {
            print_expr(e.left, depth + 1);
        }
    } else if (e.kind == EXPR_BUILTIN) {
        printf("Builtin %.*s\n", e.op.len, e.op.start);
        for (int i = 0; i < e.right; i++) {
            print_expr(args[e.left + i], depth + 1);
        }
    } else if (e.kind == EXPR_UNARY) {
        printf("Unary %.*s\n", e.op.len, e.op.start);
        print_expr(e.left, depth + 1);
    } else {
        printf("Binary %.*s\n", e.op.len, e.op.start);
        print_expr(e.left, depth + 1);
        print_expr(e.right, depth + 1);
    }
}

/* The pieces of a "...": plain text, and values with their options. */
static void print_parts(int first, int count, int depth) {
    for (int i = first; i < first + count; i++) {
        Part p = parts[i];
        printf("%*s", depth * 2, "");
        if (p.kind == PART_TEXT) {
            printf("Text ");
            put_asm_string(p.text, p.len, stdout);
            printf("\n");
        } else {
            printf("Value%s%s%s", p.asc ? " asc" : "",
                   p.base == 16 ? " hex" : p.base == 2 ? " bin" : "",
                   p.zero_pad ? " zero-padded" : "");
            if (p.width > 0) {
                printf(" width %d", p.width);
            }
            printf("\n");
            print_expr(p.expr, depth + 1);
        }
    }
}

static void print_stmt(Stmt s, int depth) {
    printf("%*s", depth * 2, "");
    switch (s.kind) {
    case STMT_DECLARE: printf("Declare %s%.*s\n", s.latch ? "latch " : s.hold ? "hold " : "",
                              s.name.len, s.name.start); break;
    case STMT_ASSIGN:  printf("Assign %.*s\n", s.name.len, s.name.start);  break;
    case STMT_RETURN:  printf("Return\n"); break;
    case STMT_IF:      printf("If\n");     break;
    case STMT_CHASE:   printf("Chase\n");  break;
    case STMT_PRINT:   printf("Print\n");  break;
    case STMT_EMIT:    printf("Emit\n");   break;
    case STMT_CALL:    printf("Call statement\n"); break;
    case STMT_REPEAT:  printf("Repeat %.*s\n", s.name.len, s.name.start); break;
    case STMT_DUMP:    printf("Dump %.*s\n", s.name.len, s.name.start); break;
    case STMT_STOP:    printf("Stop\n");   break;
    case STMT_SKIP:    printf("Skip\n");   break;
    case STMT_SET:     printf("Set %.*s\n", s.name.len, s.name.start); break;
    case STMT_EACH:    printf("Repeat %.*s in\n", s.name.len, s.name.start); break;
    case STMT_ROUTE:   printf("Route\n");  break;
    case STMT_ARM:     printf("Arm\n");    break;
    }
    if (s.kind == STMT_SET) {
        printf("%*sIndex\n", (depth + 1) * 2, "");
        print_expr(s.end, depth + 2);
        printf("%*sValue\n", (depth + 1) * 2, "");
        print_expr(s.value, depth + 2);
        return;
    }
    if (s.kind == STMT_EACH) {
        print_expr(s.value, depth + 1);
        printf("%*sDo\n", (depth + 1) * 2, "");
        print_block(s.body, depth + 2);
        return;
    }
    if (s.kind == STMT_ROUTE) {
        print_expr(s.value, depth + 1);
        int item = s.end;
        for (int arm = s.body; arm >= 0; arm = stmts[arm].next) {
            printf("%*sWhen\n", (depth + 1) * 2, "");
            for (; item < s.end + s.by && route_items[item].arm == stmts[arm].var; item++) {
                RouteItem r = route_items[item];
                if (s.type == T_TEXT) {
                    print_expr(r.node, depth + 2);
                } else if (r.lo == r.hi) {
                    printf("%*s%lld\n", (depth + 2) * 2, "", r.lo);
                } else {
                    printf("%*s[%lld..%lld]\n", (depth + 2) * 2, "", r.lo, r.hi);
                }
            }
            printf("%*sDo\n", (depth + 1) * 2, "");
            print_block(stmts[arm].body, depth + 2);
        }
        if (s.else_body >= 0) {
            printf("%*sElse\n", (depth + 1) * 2, "");
            print_block(s.else_body, depth + 2);
        }
        return;
    }
    if (s.kind == STMT_DECLARE && s.end >= 0) {
        printf("%*sSize\n", (depth + 1) * 2, "");
        print_expr(s.end, depth + 2);
        return;
    }

    if (s.kind == STMT_REPEAT) {
        printf("%*sFrom%s\n", (depth + 1) * 2, "", s.open_start ? " (left out)" : "");
        print_expr(s.value, depth + 2);
        printf("%*sTo%s\n", (depth + 1) * 2, "", s.open_end ? " (left out)" : "");
        print_expr(s.end, depth + 2);
        if (s.by >= 0) {
            printf("%*sBy\n", (depth + 1) * 2, "");
            print_expr(s.by, depth + 2);
        }
        printf("%*sDo\n", (depth + 1) * 2, "");
        print_block(s.body, depth + 2);
        return;
    }
    if (s.value >= 0) {
        print_expr(s.value, depth + 1);
    }
    if (s.kind == STMT_IF) {
        printf("%*sThen\n", (depth + 1) * 2, "");
        print_block(s.body, depth + 2);
        if (s.else_body >= 0) {
            printf("%*sElse\n", (depth + 1) * 2, "");
            print_block(s.else_body, depth + 2);
        }
    } else if (s.kind == STMT_CHASE) {
        printf("%*sDo\n", (depth + 1) * 2, "");
        print_block(s.body, depth + 2);
    }
}

static void print_block(int first, int depth) {
    for (int i = first; i >= 0; i = stmts[i].next) {
        print_stmt(stmts[i], depth);
    }
}

void print_tree(void) {
    for (int i = 0; i < func_count; i++) {
        Function f = funcs[i];
        if (f.orbit_start) {
            /* Every file's Orbit declarations, in the order they start. */
            printf("Orbit\n");
            print_block(f.body, 1);
            if (args_used) {
                /* The options are orbit variables (declared above too). */
                printf("Args%s%s\n", args_about ? " " : "", args_about ? args_about : "");
                for (int k = 0; k < option_count; k++) {
                    Option o = options[k];
                    printf("  Option %.*s: %s%s%s%s%s\n", vars[o.var].name.len,
                           vars[o.var].name.start, o.short_name[0] ? "-" : "",
                           o.short_name, o.short_name[0] && o.long_name[0] ? ", " : "",
                           o.long_name[0] ? "--" : "", o.long_name);
                }
                if (args_rest >= 0) {
                    printf("  Rest %.*s\n", vars[args_rest].name.len, vars[args_rest].name.start);
                }
            }
            continue;
        }
        printf("%sFunction %s%s%.*s(", f.external ? "Extern " : "",
               modules[f.module].name, f.module ? "." : "",
               f.name.len, f.name.start);
        for (int p = 0; p < f.param_count; p++) {
            printf("%s%.*s", p > 0 ? ", " : "", f.params[p].len,
                   f.params[p].start);
        }
        printf(")\n");
        if (!f.external) {
            print_block(f.body, 1);
        }
    }
}
