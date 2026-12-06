/* gen_call.c: code for calls.
 *
 * Calls to cells (gen_call), to extern cells, which are C functions called
 * the way C calls them (gen_extern_call), and the built-ins that work on
 * collections: push, pull, len, has and menu (gen_builtin). */

#include "monorax.h"

/* A call to an extern cell: a C function, called the way C calls it (the
 * System V x86-64 convention). Each argument is computed and pushed:
 * a num as a whole number, a dec as its 64 bits, a text as its C string
 * (char *, from mx_text_chars), with the text itself pushed too when it
 * has to be freed after the call. Then the registers are loaded from the
 * stack: whole numbers and strings in %rdi, %rsi, %rdx, %rcx, %r8, %r9 in
 * order, decs in %xmm0 ... %xmm7, and %al says how many %xmm registers
 * are used (printf and other variadic functions need that). */
static void gen_extern_call(Expr e, FILE *out) {
    Function *f = &funcs[e.value];
    int count = e.right;
    int slots[MAX_PARAMS];          /* where argument i's value is pushed */
    int frees[MAX_PARAMS];          /* where a text to free is, or -1     */
    int pushed = 0;
    for (int i = 0; i < count; i++) {
        Type want = f->param_types[i];
        int arg = args[e.left + i];
        frees[i] = -1;
        if (want == T_TEXT) {
            int free_it = gen_text(arg, out);
            if (free_it) {
                fprintf(out, "    pushq %%rax\n");
                push_depth++;
                frees[i] = pushed++;
            }
            fprintf(out, "    movq %%rax, %%rdi\n");
            gen_runtime_call("mx_text_chars", out);
        } else {
            gen_as(arg, want, out);
            number_to_rax(want, out);
        }
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        slots[i] = pushed++;
    }
    int ints = 0, decs = 0;
    for (int i = 0; i < count; i++) {
        int offset = 8 * (pushed - 1 - slots[i]);
        if (f->param_types[i] == T_DEC) {
            fprintf(out, "    movsd %d(%%rsp), %%xmm%d\n", offset, decs++);
        } else {
            fprintf(out, "    movq %d(%%rsp), %%%s\n", offset, ARG_REGS64[ints++]);
        }
    }
    fprintf(out, "    movl $%d, %%eax\n", decs);
    int misaligned = push_depth % 2 != 0;
    if (misaligned) {
        fprintf(out, "    subq $8, %%rsp\n");
    }
    fprintf(out, "    call %.*s@PLT\n", f->name.len, f->name.start);
    if (misaligned) {
        fprintf(out, "    addq $8, %%rsp\n");
    }

    /* What C gives back, as Monorax keeps it. */
    if (e.type == T_TEXT) {
        fprintf(out, "    movq %%rax, %%rdi\n");      /* char *, maybe NULL */
        gen_runtime_call("mx_text_from_c", out);
    } else if (e.type == T_NUM && f->bits == 1) {
        fprintf(out, "    testl %%eax, %%eax\n");      /* a flag: 0 or 1 */
        fprintf(out, "    setne %%al\n");
        fprintf(out, "    movzbl %%al, %%eax\n");
    } else if (e.type == T_NUM) {
        gen_narrow(f->bits, out);
    }

    /* Free the texts made for the call; keep the result safe meanwhile. */
    int any_free = 0;
    for (int i = 0; i < count; i++) {
        any_free |= frees[i] >= 0;
    }
    if (any_free) {
        if (e.type == T_DEC) {
            fprintf(out, "    movq %%xmm0, %%rax\n");
        }
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        for (int i = 0; i < count; i++) {
            if (frees[i] >= 0) {
                fprintf(out, "    movq %d(%%rsp), %%rdi\n", 8 * (pushed - frees[i]));
                gen_runtime_call("mx_free", out);
            }
        }
        fprintf(out, "    popq %%rax\n");
        push_depth--;
        if (e.type == T_DEC) {
            fprintf(out, "    movq %%rax, %%xmm0\n");
        }
    }
    if (pushed > 0) {
        fprintf(out, "    addq $%d, %%rsp\n", 8 * pushed);
        push_depth -= pushed;
    }
}

/* push, pull and has on a collection with texts in it: the mx_*_any
 * functions of runtime/colltext.c. A key or value goes in %rsi, with a
 * flag in %edx saying whether it is a temporary text. */
static void gen_builtin_any(Expr e, FILE *out) {
    int target = nodes[args[e.left]].value;
    Type type = nodes[args[e.left]].type;
    int temp = 0;
    if (e.right == 2) {
        int keyed = BASE(type) == T_ATLAS && e.value != B_PUSH;
        temp = gen_any(args[e.left + 1], keyed ? key_type(type) : elem_type(type), out);
        fprintf(out, "    movq %%rax, %%rsi\n");
        fprintf(out, "    movl $%d, %%edx\n", temp);
    }
    gen_load_collection(target, "rdi", out);
    if (e.value == B_PUSH) {
        gen_runtime_call("mx_push_any", out);
    } else if (e.value == B_PULL && e.right == 2) {
        gen_runtime_call("mx_pull_key_any", out);
    } else if (e.value == B_PULL) {
        fprintf(out, "    movl $%d, %%esi\n", e.op.line);
        gen_runtime_call("mx_pull_any", out);
    } else {
        gen_runtime_call("mx_has_any", out);
    }
}

void gen_call(Expr e, FILE *out) {
    if (funcs[e.value].external) {
        gen_extern_call(e, out);
        return;
    }
    /* A text goes to the cell in one of two ways:
     *  - lent (is_lent: the cell never changes it): a variable's text as
     *    it is, with no copy. A text made for the call ("..." or a + b)
     *    stays on the stack, and is freed here once the call is done.
     *  - given: the cell gets a text of its own, a copy of a variable's,
     *    and frees it itself.
     * When a later argument scans into the same variable, as in
     * f(t, scan(t)), the cell must see t from before: it is lent a copy,
     * made for the call and freed after it like a "...". */
    int lent_temp[MAX_PARAMS];
    int any_temp = 0;
    for (int i = 0; i < e.right; i++) {
        Type want = funcs[e.value].param_types[i];
        int arg = args[e.left + i];
        lent_temp[i] = 0;
        if (want == T_TEXT && is_lent((int)e.value, i)) {
            int scanned = 0;
            for (int j = i + 1; j < e.right && nodes[arg].kind == EXPR_VARIABLE; j++) {
                scanned |= scans_into(args[e.left + j], (int)nodes[arg].value);
            }
            /* An orbit text is never lent: the cell may change it while it
             * reads the parameter. It gets a copy, made for this call. */
            scanned |= nodes[arg].kind == EXPR_VARIABLE && is_global((int)nodes[arg].value);
            if (scanned) {
                gen_text_owned(arg, out);   /* a copy, for this call only */
                lent_temp[i] = 1;
            } else {
                lent_temp[i] = gen_text(arg, out);
            }
            any_temp |= lent_temp[i];
        } else if (want == T_TEXT) {
            gen_text_owned(arg, out);       /* the cell frees it */
        } else if (is_number(want)) {
            gen_as(arg, want, out);
            number_to_rax(want, out);
        } else {
            gen_expr(arg, out);
        }
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
    }
    if (any_temp) {
        /* Keep the arguments on the stack, to free the texts made for
         * the call afterwards: argument i is at 8 * (count - 1 - i). */
        for (int i = 0; i < e.right; i++) {
            fprintf(out, "    movq %d(%%rsp), %%%s\n", 8 * (e.right - 1 - i),
                    ARG_REGS64[i]);
        }
    } else {
        for (int i = e.right - 1; i >= 0; i--) {
            fprintf(out, "    popq %%%s\n", ARG_REGS64[i]);
            push_depth--;
        }
    }

    int misaligned = push_depth % 2 != 0;
    if (misaligned) {
        fprintf(out, "    subq $8, %%rsp\n");
    }
    fprintf(out, "    call ");
    put_func_name((int)e.value, out);
    fprintf(out, "\n");
    if (misaligned) {
        fprintf(out, "    addq $8, %%rsp\n");
    }
    if (any_temp) {
        /* Free them, keeping the result (in %rax, also for a dec) safe. */
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        for (int i = 0; i < e.right; i++) {
            if (lent_temp[i]) {
                fprintf(out, "    movq %d(%%rsp), %%rdi\n", 8 * (e.right - i));
                gen_runtime_call("mx_free", out);
            }
        }
        fprintf(out, "    popq %%rax\n");
        fprintf(out, "    addq $%d, %%rsp\n", 8 * e.right);
        push_depth -= 1 + e.right;
    }
    if (e.type == T_DEC) {
        fprintf(out, "    movq %%rax, %%xmm0\n");
    }
}

/* push(t, x), pull(t), pull(a, key), len(t), has(t, x) on a collection,
 * and menu(options). (len and has of a text are in gen_expr.) */
void gen_builtin(Expr e, FILE *out) {
    if (e.value == B_MENU) {
        /* menu(options): a variable is shared; a [...] or a result is
         * made for the menu, which frees it. */
        int options = args[e.left];
        int free_it = nodes[options].kind != EXPR_VARIABLE;
        if (free_it) {
            gen_new_collection(options, T_TRAIL | TEXT_VALUES, out);
        } else {
            gen_load_collection(nodes[options].value, "rax", out);
        }
        fprintf(out, "    movq %%rax, %%rdi\n");
        fprintf(out, "    movl $%d, %%esi\n", free_it);
        fprintf(out, "    movl $%d, %%edx\n", e.op.line);
        gen_runtime_call("mx_menu", out);
        return;
    }

    if (e.value != B_LEN && (nodes[args[e.left]].type & TEXT_FLAGS)) {
        gen_builtin_any(e, out);
        return;
    }

    int target = nodes[args[e.left]].value;    /* the collection's slot */
    if (e.right == 2) {
        gen_expr(args[e.left + 1], out);
        fprintf(out, "    movl %%eax, %%esi\n");
    }
    gen_load_collection(target, "rdi", out);
    switch (e.value) {
    case B_PUSH:
        gen_runtime_call("mx_push", out);
        break;
    case B_PULL:
        if (e.right == 2) {
            gen_runtime_call("mx_pull_key", out);
        } else {
            fprintf(out, "    movl $%d, %%esi\n", e.op.line);
            gen_runtime_call("mx_pull", out);
        }
        break;
    case B_LEN:
        gen_runtime_call("mx_len", out);
        break;
    default:
        gen_runtime_call("mx_has", out);
    }
}
