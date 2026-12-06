/* gen_expr.c: code for expressions.
 *
 * gen_expr leaves a value in %eax (num), %rax (num(64), or the address of
 * a text or collection) or %xmm0 (dec). Also the code for text (gen_text).
 * Calls and the collection built-ins are in gen_call.c. */

#include "monorax.h"

/* Two texts: left in %rdi, right in %rsi, their flags in %edx and %ecx. */
static void gen_two_texts(int left, int right, FILE *out) {
    int free_left;
    if (nodes[left].kind == EXPR_VARIABLE && left_first(left, right)) {
        /* g + f() with g an orbit text: f may change g, so take a copy
         * of g first (a text variable keeps its address when it changes). */
        gen_text_owned(left, out);
        free_left = 1;
    } else {
        free_left = gen_text(left, out);
    }
    fprintf(out, "    pushq %%rax\n");
    push_depth++;
    int free_right = gen_text(right, out);
    fprintf(out, "    movq %%rax, %%rsi\n");
    fprintf(out, "    popq %%rdi\n");
    push_depth--;
    fprintf(out, "    movl $%d, %%edx\n", free_left);
    fprintf(out, "    movl $%d, %%ecx\n", free_right);
}

/* "plain ${value|options} plain": made empty, kept in a hidden slot while
 * the values are computed (they may call cells), and added to piece by
 * piece. */
static void gen_text_value(Expr e, FILE *out) {
    int hidden = slot(e.value);
    if (e.right == 1 && parts[e.left].kind == PART_TEXT) {
        fprintf(out, "    leaq .Ltext_%d(%%rip), %%rdi\n", e.left);
        fprintf(out, "    movl $%d, %%esi\n", parts[e.left].len);
        gen_runtime_call("mx_text_from", out);
        return;
    }
    fprintf(out, "    movl $%d, %%edi\n", T_TEXT);
    fprintf(out, "    movl $0, %%esi\n");
    fprintf(out, "    movl $0, %%edx\n");
    gen_runtime_call("mx_new", out);
    fprintf(out, "    movq %%rax, %d(%%rbp)\n", hidden);
    for (int i = e.left; i < e.left + e.right; i++) {
        Part p = parts[i];
        if (p.kind == PART_TEXT) {
            fprintf(out, "    movq %d(%%rbp), %%rdi\n", hidden);
            fprintf(out, "    leaq .Ltext_%d(%%rip), %%rsi\n", i);
            fprintf(out, "    movl $%d, %%edx\n", p.len);
            gen_runtime_call("mx_text_add", out);
            continue;
        }
        Expr v = nodes[p.expr];
        if (v.type == T_TEXT && p.asc) {
            /* ${t|asc}: the characters' codes */
            int free_it = gen_text(p.expr, out);
            fprintf(out, "    movq %%rax, %%rsi\n");
            fprintf(out, "    movq %d(%%rbp), %%rdi\n", hidden);
            fprintf(out, "    movl $%d, %%edx\n", p.base);
            fprintf(out, "    movl $%d, %%ecx\n", p.width);
            fprintf(out, "    movl $%d, %%r8d\n", p.zero_pad);
            fprintf(out, "    movl $%d, %%r9d\n", free_it);
            gen_runtime_call("mx_text_add_codes", out);
        } else if (v.type == T_TEXT) {
            int free_it = gen_text(p.expr, out);
            fprintf(out, "    movq %%rax, %%rsi\n");
            fprintf(out, "    movq %d(%%rbp), %%rdi\n", hidden);
            fprintf(out, "    movl $%d, %%edx\n", p.width);
            fprintf(out, "    movl $%d, %%ecx\n", free_it);
            gen_runtime_call("mx_text_add_text", out);
        } else if (is_collection(v.type)) {
            /* flags: 1 = back to front (rev[t]), 2 = free it afterwards (a
             * cell's result) */
            int flags = 0;
            if (is_fresh(p.expr)) {
                gen_fresh(p.expr, out);
                fprintf(out, "    movq %%rax, %%rsi\n");
                flags = 2;
            } else {
                gen_load_collection(v.kind == EXPR_REV ? v.left : v.value, "rsi", out);
                flags = v.kind == EXPR_REV;
            }
            fprintf(out, "    movq %d(%%rbp), %%rdi\n", hidden);
            fprintf(out, "    movl $%d, %%edx\n", flags);
            fprintf(out, "    movl $%d, %%ecx\n", p.base);
            fprintf(out, "    movl $%d, %%r8d\n", p.width);
            fprintf(out, "    movl $%d, %%r9d\n", p.zero_pad);
            gen_runtime_call("mx_text_add_coll", out);
        } else if (v.type == T_DEC) {
            /* mx_text_add_dec(t, value in %xmm0, width, decimals, zero_pad) */
            gen_expr(p.expr, out);
            fprintf(out, "    movq %d(%%rbp), %%rdi\n", hidden);
            fprintf(out, "    movl $%d, %%esi\n", p.width);
            fprintf(out, "    movl $%d, %%edx\n", p.decimals);
            fprintf(out, "    movl $%d, %%ecx\n", p.zero_pad);
            gen_runtime_call("mx_text_add_dec", out);
        } else {
            /* mx_text_add_int(t, value as 64 bits, base, width, zero_pad,
             * bits shown by x and b) */
            gen_as(p.expr, T_NUM64, out);
            fprintf(out, "    movq %%rax, %%rsi\n");
            fprintf(out, "    movq %d(%%rbp), %%rdi\n", hidden);
            fprintf(out, "    movl $%d, %%edx\n", p.base);
            fprintf(out, "    movl $%d, %%ecx\n", p.width);
            fprintf(out, "    movl $%d, %%r8d\n", p.zero_pad);
            fprintf(out, "    movl $%d, %%r9d\n", p.bits);
            gen_runtime_call("mx_text_add_int", out);
        }
    }
    fprintf(out, "    movq %d(%%rbp), %%rax\n", hidden);
}

/* upper(t), find(t, part), chr(n) ...: compute the arguments and push
 * them (a text's address, a num's value), pop them into the argument
 * registers, then add flags (bit i: argument i is a temporary text, which
 * the runtime frees) and the line. A text result is in %rax, a num in
 * %eax. */
static void gen_text_function(Expr e, FILE *out) {
    static const char *regs[] = { "rdi", "rsi", "rdx", "rcx", "r8" };
    const TextFunction *fn = &TEXT_FUNCTIONS[e.value];
    int flags = 0;
    for (int i = 0; i < e.right; i++) {
        int arg = args[e.left + i];
        if (fn->args[i] == T_TEXT) {
            flags |= gen_text(arg, out) << i;
        } else if (is_collection(fn->args[i]) && nodes[arg].kind == EXPR_VARIABLE) {
            gen_load_collection(nodes[arg].value, "rax", out);    /* join(t, ...) */
        } else if (is_collection(fn->args[i])) {
            gen_new_collection(arg, fn->args[i], out);   /* a [...] or a result */
            flags |= 1 << i;
        } else {
            gen_expr(arg, out);
        }
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
    }
    for (int i = e.right - 1; i >= 0; i--) {
        fprintf(out, "    popq %%%s\n", regs[i]);
        push_depth--;
    }
    fprintf(out, "    movl $%d, %%%s\n", flags, ARG_REGS32[e.right]);
    fprintf(out, "    movl $%d, %%%s\n", e.op.line, ARG_REGS32[e.right + 1]);
    gen_runtime_call(fn->runtime, out);
}

/* A collection nobody else has (see is_fresh): a cell's result or
 * split(...). Leaves its address in %rax. */
void gen_fresh(int n, FILE *out) {
    if (nodes[n].kind == EXPR_CALL) {
        gen_call(nodes[n], out);
    } else {
        gen_text_function(nodes[n], out);
    }
}

/* t[key] of a collection with texts in it: mx_get_any(t, key, free_key,
 * line). Leaves the element in %rax: a num, or a new text. */
static void gen_get_any(Expr e, FILE *out) {
    Type type = (Type)e.value;          /* the collection's type */
    int free_key = gen_any(e.right, key_type(type), out);
    fprintf(out, "    movq %%rax, %%rsi\n");
    fprintf(out, "    movl $%d, %%edx\n", free_key);
    gen_load_collection(e.left, "rdi", out);
    fprintf(out, "    movl $%d, %%ecx\n", e.op.line);
    gen_runtime_call("mx_get_any", out);
}

int gen_text(int n, FILE *out) {
    Expr e = nodes[n];
    switch (e.kind) {
    case EXPR_BUILTIN:                      /* pull(t): a text of one's own */
        gen_expr(n, out);
        return 1;
    case EXPR_TEXTFN:                       /* upper(t), replace(...) ... */
        gen_text_function(e, out);
        return 1;
    case EXPR_VARIABLE:
        fprintf(out, "    movq %s, %%rax\n", where(e.value));
        return 0;
    case EXPR_TEXT:
        gen_text_value(e, out);
        return 1;
    case EXPR_CALL:
        gen_call(e, out);
        return 1;
    case EXPR_INDEX:                        /* t[i] */
        if (e.value != 0) {
            gen_get_any(e, out);            /* an element of a trail(text) */
            return 1;
        }
        if (is_global(e.left) && has_call(e.right)) {
            /* g[f()]: f may change g, so read a copy taken before it. */
            fprintf(out, "    movq %s, %%rdi\n", where(e.left));
            gen_runtime_call("mx_text_copy", out);
            fprintf(out, "    pushq %%rax\n");
            push_depth++;
            gen_expr(e.right, out);
            fprintf(out, "    movl %%eax, %%esi\n");
            fprintf(out, "    popq %%rdi\n");
            push_depth--;
            fprintf(out, "    movl $%d, %%edx\n", e.op.line);
            fprintf(out, "    movl $1, %%ecx\n");
            gen_runtime_call("mx_text_at", out);
            return 1;
        }
        gen_expr(e.right, out);
        fprintf(out, "    movl %%eax, %%esi\n");
        fprintf(out, "    movq %s, %%rdi\n", where(e.left));
        fprintf(out, "    movl $%d, %%edx\n", e.op.line);
        fprintf(out, "    movl $0, %%ecx\n");
        gen_runtime_call("mx_text_at", out);
        return 1;
    case EXPR_SLICE: {                      /* t[a:b] */
        int from = args[e.left], to = args[e.left + 1];
        /* g[f():b] of an orbit text g: f may change g, so slice a copy
         * taken before the ends are worked out. */
        int copy = is_global((int)e.value) && (has_call(from) || has_call(to));
        if (copy) {
            fprintf(out, "    movq %s, %%rdi\n", where(e.value));
            gen_runtime_call("mx_text_copy", out);
            fprintf(out, "    pushq %%rax\n");
            fprintf(out, "    subq $8, %%rsp\n");   /* keeps %rsp aligned */
            push_depth += 2;
        }
        if (from >= 0) {
            gen_expr(from, out);
            fprintf(out, "    pushq %%rax\n");
            push_depth++;
        }
        if (to >= 0) {
            gen_expr(to, out);
            fprintf(out, "    movl %%eax, %%edx\n");
        } else {
            fprintf(out, "    movl $0, %%edx\n");
        }
        if (from >= 0) {
            fprintf(out, "    popq %%rsi\n");
            push_depth--;
        } else {
            fprintf(out, "    movl $0, %%esi\n");
        }
        if (copy) {
            fprintf(out, "    movq 8(%%rsp), %%rdi\n");
            fprintf(out, "    addq $16, %%rsp\n");
            push_depth -= 2;
        } else {
            fprintf(out, "    movq %s, %%rdi\n", where(e.value));
        }
        fprintf(out, "    movl $%d, %%ecx\n", (from >= 0) | (to >= 0) << 1);
        fprintf(out, "    movl $%d, %%r8d\n", copy);
        gen_runtime_call("mx_text_slice", out);
        return 1;
    }
    case EXPR_REV:                          /* rev[t] */
        fprintf(out, "    movq %s, %%rdi\n", where(e.left));
        fprintf(out, "    movl $0, %%esi\n");
        gen_runtime_call("mx_text_rev", out);
        return 1;
    case EXPR_BINARY:
        if (is_text(e.op, "+")) {
            gen_two_texts(e.left, e.right, out);
            gen_runtime_call("mx_text_join", out);
            return 1;
        }
        /* t * count, or count * t */
        if (nodes[e.left].type == T_TEXT) {
            int free_it = gen_text(e.left, out);
            fprintf(out, "    pushq %%rax\n");
            push_depth++;
            gen_expr(e.right, out);
            fprintf(out, "    movl %%eax, %%esi\n");
            fprintf(out, "    popq %%rdi\n");
            push_depth--;
            fprintf(out, "    movl $%d, %%edx\n", free_it);
        } else {
            gen_expr(e.left, out);
            fprintf(out, "    pushq %%rax\n");
            push_depth++;
            int free_it = gen_text(e.right, out);
            fprintf(out, "    movq %%rax, %%rdi\n");
            fprintf(out, "    popq %%rsi\n");
            push_depth--;
            fprintf(out, "    movl $%d, %%edx\n", free_it);
        }
        gen_runtime_call("mx_text_repeat", out);
        return 1;
    default:
        fprintf(stderr, "internal error: no text for node kind %d\n", e.kind);
        exit(1);
    }
}

/* A text the code owns from now on: a variable's text is copied. */
void gen_text_owned(int n, FILE *out) {
    if (!gen_text(n, out)) {
        fprintf(out, "    movq %%rax, %%rdi\n");
        gen_runtime_call("mx_text_copy", out);
    }
}

void gen_expr(int n, FILE *out) {
    Expr e = nodes[n];

    if (e.kind == EXPR_TEXTFN) {            /* find(t, part), num(t) ... */
        gen_text_function(e, out);
        return;
    }

    if (e.kind == EXPR_SCAN) {
        /* scan(prompt, x): mx_scan_num(&x, prompt, free_prompt) for a num,
         * mx_scan_text(x, prompt, free_prompt) for a text. */
        int free_prompt = 0;
        if (e.left >= 0) {
            free_prompt = gen_text(e.left, out);
            fprintf(out, "    movq %%rax, %%rsi\n");
        } else {
            fprintf(out, "    movl $0, %%esi\n");
        }
        fprintf(out, "    movl $%d, %%edx\n", free_prompt);
        if (e.right == T_TEXT) {
            fprintf(out, "    movq %s, %%rdi\n", where(e.value));
            gen_runtime_call("mx_scan_text", out);
        } else if (e.right == T_DEC) {
            fprintf(out, "    leaq %s, %%rdi\n", where(e.value));
            gen_runtime_call("mx_scan_dec", out);
        } else {
            /* mx_scan_int(&x, prompt, free_prompt, bits): the line must
             * fit in x's width */
            fprintf(out, "    leaq %s, %%rdi\n", where(e.value));
            fprintf(out, "    movl $%d, %%ecx\n", e.bits);
            gen_runtime_call("mx_scan_int", out);
        }
        return;
    }

    if (e.kind == EXPR_BUILTIN && nodes[args[e.left]].type == T_TEXT) {
        if (e.value == B_LEN) {                     /* len(t) */
            int free_it = gen_text(args[e.left], out);
            fprintf(out, "    movq %%rax, %%rdi\n");
            fprintf(out, "    movl $%d, %%esi\n", free_it);
            gen_runtime_call("mx_text_len", out);
        } else {                                    /* has(t, part) */
            gen_two_texts(args[e.left], args[e.left + 1], out);
            gen_runtime_call("mx_text_has", out);
        }
        return;
    }

    if (e.kind == EXPR_BINARY && nodes[e.left].type == T_TEXT && e.type == T_NUM) {
        /* Comparing two texts: mx_text_compare gives -1, 0 or 1, which is
         * compared with 0 the way two nums would be. */
        const char *set = "sete";
        if (is_text(e.op, "!=")) set = "setne";
        if (is_text(e.op, "<"))  set = "setl";
        if (is_text(e.op, ">"))  set = "setg";
        if (is_text(e.op, "<=")) set = "setle";
        if (is_text(e.op, ">=")) set = "setge";
        gen_two_texts(e.left, e.right, out);
        gen_runtime_call("mx_text_compare", out);
        fprintf(out, "    cmpl $0, %%eax\n");
        fprintf(out, "    %s %%al\n", set);
        fprintf(out, "    movzbl %%al, %%eax\n");
        return;
    }

    if (e.kind == EXPR_INDEX && (e.value & TEXT_FLAGS)) {
        gen_get_any(e, out);                /* a["key"] of an atlas(text: num) */
        return;
    }

    if (e.kind == EXPR_INDEX) {
        /* t[i]: mx_get(t, i, line) checks the index (or finds the key). */
        gen_expr(e.right, out);
        fprintf(out, "    movl %%eax, %%esi\n");
        gen_load_collection(e.left, "rdi", out);
        fprintf(out, "    movl $%d, %%edx\n", e.op.line);
        gen_runtime_call("mx_get", out);
        return;
    }

    if (e.kind == EXPR_BUILTIN) {
        gen_builtin(e, out);                /* push, pull, len, has, menu */
        return;
    }

    if (e.kind == EXPR_NUMBER) {
        if (e.type == T_NUM) {
            fprintf(out, "    movl $%lld, %%eax\n", e.value);
        } else {
            /* a num(64), or a dec's 64 bits */
            fprintf(out, "    movabsq $%lld, %%rax\n", e.value);
            if (e.type == T_DEC) {
                fprintf(out, "    movq %%rax, %%xmm0\n");
            }
        }
        return;
    }

    if (e.kind == EXPR_VARIABLE) {
        if (is_collection(e.type)) {
            /* Only as an argument to a cell, which shares it. */
            gen_load_collection(e.value, "rax", out);
        } else if (e.type == T_NUM64) {
            fprintf(out, "    movq %s, %%rax\n", where(e.value));
        } else if (e.type == T_DEC) {
            fprintf(out, "    movsd %s, %%xmm0\n", where(e.value));
        } else {
            char where[40];
            loc(e.value, where);
            fprintf(out, "    movl %s, %%eax\n", where);
        }
        return;
    }

    if (e.kind == EXPR_CALL) {
        gen_call(e, out);
        return;
    }

    if (e.kind == EXPR_UNARY) {
        gen_expr(e.left, out);
        Type t = nodes[e.left].type;
        if (is_text(e.op, "-") && t == T_DEC) {
            fprintf(out, "    movq %%xmm0, %%rax\n");   /* flip the sign bit */
            fprintf(out, "    btcq $63, %%rax\n");
            fprintf(out, "    movq %%rax, %%xmm0\n");
        } else if (is_text(e.op, "-")) {
            fprintf(out, t == T_NUM64 ? "    negq %%rax\n" : "    negl %%eax\n");
        } else if (is_text(e.op, "~")) {         /* flip every bit */
            fprintf(out, t == T_NUM64 ? "    notq %%rax\n" : "    notl %%eax\n");
        } else {                                  /* "!": 1 if zero, else 0 */
            test_zero(t, out);
            fprintf(out, "    sete %%al\n");
            fprintf(out, "    movzbl %%al, %%eax\n");
        }
        return;
    }

    if (e.kind == EXPR_CONVERT) {                /* num(d), dec(n) */
        gen_as(e.left, e.type, out);
        return;
    }

    if (is_text(e.op, "&&") || is_text(e.op, "||")) {
        /* Short-circuit: the right side only runs when it matters.
         *   a && b: if a is 0 the answer is 0, without looking at b.
         *   a || b: if a isn't 0 the answer is 1, without looking at b.
         * The result is always 1 or 0. */
        int id = label_count++;
        int is_and = is_text(e.op, "&&");
        const char *jump = is_and ? "je" : "jne";
        gen_expr(e.left, out);
        test_zero(nodes[e.left].type, out);
        fprintf(out, "    %s .Llogic_short_%d\n", jump, id);
        gen_expr(e.right, out);
        test_zero(nodes[e.right].type, out);
        fprintf(out, "    %s .Llogic_short_%d\n", jump, id);
        fprintf(out, "    movl $%d, %%eax\n", is_and ? 1 : 0);
        fprintf(out, "    jmp .Llogic_done_%d\n", id);
        fprintf(out, ".Llogic_short_%d:\n", id);
        fprintf(out, "    movl $%d, %%eax\n", is_and ? 0 : 1);
        fprintf(out, ".Llogic_done_%d:\n", id);
        return;
    }

    Type math = common_type(nodes[e.left].type, nodes[e.right].type);
    if (math == T_NUM64) {
        gen_binary64(e, out);
        return;
    }
    if (math == T_DEC) {
        gen_binary_dec(e, out);
        return;
    }

    char right[40];
    gen_operands(e, right, out);                /* left in %eax */

    if (is_text(e.op, "+")) {
        fprintf(out, "    addl %s, %%eax\n", right);
    } else if (is_text(e.op, "-")) {
        fprintf(out, "    subl %s, %%eax\n", right);
    } else if (is_text(e.op, "*")) {
        fprintf(out, "    imull %s, %%eax\n", right);
    } else if (is_text(e.op, "/") || is_text(e.op, "%")) {
        int divisor = nodes[e.right].value;
        int by_number = nodes[e.right].kind == EXPR_NUMBER;
        if (!by_number && strcmp(right, "%ecx") != 0) {
            fprintf(out, "    movl %s, %%ecx\n", right);
        }
        if (by_number && divisor == 1) {
            if (is_text(e.op, "%")) {
                fprintf(out, "    movl $0, %%eax\n");
            }
        } else if (by_number && divisor != 0 && divisor != -1) {
            gen_divide_by_constant(divisor, is_text(e.op, "%"), out);
        } else {
            if (by_number) {
                fprintf(out, "    movl %s, %%ecx\n", right);
            }
            gen_division(e, out);
        }
    } else if (is_bitwise(e.op)) {
        gen_bitwise(e, right, 0, out);
    } else if (is_text(e.op, "**")) {
        if (strcmp(right, "%ecx") != 0) {
            fprintf(out, "    movl %s, %%ecx\n", right);
        }
        /* Square-and-multiply: %eax = base, %ecx = exponent.
         *   result = 1
         *   while exponent > 0:
         *       if exponent is odd: result *= base
         *       base *= base; exponent /= 2
         * A negative exponent means 1 / base**n, rounded toward zero like
         * integer division: 1 for base 1, 1 or -1 for base -1 (even or odd
         * exponent), and 0 for every other base, including 0. */
        int id = label_count++;
        fprintf(out, "    movl %%eax, %%edx\n");      /* %edx = base   */
        fprintf(out, "    movl $1, %%eax\n");         /* %eax = result */
        fprintf(out, "    testl %%ecx, %%ecx\n");
        fprintf(out, "    jge .Lpow_loop_%d\n", id);
        fprintf(out, "    cmpl $1, %%edx\n");         /* negative exponent */
        fprintf(out, "    je .Lpow_done_%d\n", id);
        fprintf(out, "    cmpl $-1, %%edx\n");
        fprintf(out, "    jne .Lpow_zero_%d\n", id);
        fprintf(out, "    testl $1, %%ecx\n");
        fprintf(out, "    jz .Lpow_done_%d\n", id);
        fprintf(out, "    movl $-1, %%eax\n");
        fprintf(out, "    jmp .Lpow_done_%d\n", id);
        fprintf(out, ".Lpow_zero_%d:\n", id);
        fprintf(out, "    movl $0, %%eax\n");
        fprintf(out, "    jmp .Lpow_done_%d\n", id);
        fprintf(out, ".Lpow_loop_%d:\n", id);
        fprintf(out, "    testl %%ecx, %%ecx\n");
        fprintf(out, "    jle .Lpow_done_%d\n", id);
        fprintf(out, "    testl $1, %%ecx\n");
        fprintf(out, "    jz .Lpow_even_%d\n", id);
        fprintf(out, "    imull %%edx, %%eax\n");
        fprintf(out, ".Lpow_even_%d:\n", id);
        fprintf(out, "    imull %%edx, %%edx\n");
        fprintf(out, "    shrl $1, %%ecx\n");
        fprintf(out, "    jmp .Lpow_loop_%d\n", id);
        fprintf(out, ".Lpow_done_%d:\n", id);
    } else {
        /* A comparison: set %eax to 1 if it holds, 0 if not. */
        const char *set = "sete";
        if (is_text(e.op, "!=")) set = "setne";
        if (is_text(e.op, "<"))  set = "setl";
        if (is_text(e.op, ">"))  set = "setg";
        if (is_text(e.op, "<=")) set = "setle";
        if (is_text(e.op, ">=")) set = "setge";
        fprintf(out, "    cmpl %s, %%eax\n", right);
        fprintf(out, "    %s %%al\n", set);
        fprintf(out, "    movzbl %%al, %%eax\n");
    }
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
        return direct && e.value == var;
    case EXPR_INDEX:
        return (direct && e.left == var) || uses(e.right, var, only_scans);
    case EXPR_REV:
        return direct && e.left == var;
    case EXPR_SLICE:
        return (direct && e.value == var) || uses(args[e.left], var, only_scans) ||
               uses(args[e.left + 1], var, only_scans);
    case EXPR_SCAN:
        return e.value == var || uses(e.left, var, only_scans);
    case EXPR_UNARY: case EXPR_CONVERT:
        return uses(e.left, var, only_scans);
    case EXPR_BINARY:
        return uses(e.left, var, only_scans) || uses(e.right, var, only_scans);
    case EXPR_CALL: case EXPR_BUILTIN: case EXPR_LIST: case EXPR_TEXTFN: {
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
    case EXPR_INDEX:
        return any_part(e.right, test);
    case EXPR_SLICE:
        return any_part(args[e.left], test) || any_part(args[e.left + 1], test);
    case EXPR_SCAN: case EXPR_UNARY: case EXPR_CONVERT:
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
        return is_global((int)e.value);
    case EXPR_INDEX: case EXPR_REV:
        return is_global(e.left);
    case EXPR_SLICE: case EXPR_SCAN:
        return is_global((int)e.value);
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
