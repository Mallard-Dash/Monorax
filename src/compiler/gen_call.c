/* gen_call.c: code for calls.
 *
 * Calls to cells (gen_call), to extern cells, which are C functions called
 * the way C calls them (gen_extern_call), and the built-ins that work on
 * collections: push, pull, len, has and menu (gen_builtin). */

#include "monorax.h"

/* The arguments that don't fit in registers go on the stack (System V
 * x86-64): the first of them at the lowest address, right above the
 * return address, and %rsp a multiple of 16 at the call. They have
 * already been worked out and pushed; offsets[k] is where stack argument
 * k is from %rsp now. They are pushed again in the order the call wants,
 * last first, with 8 bytes of padding before them when the stack would
 * be misaligned. Gives how many bytes to drop after the call. */
static int gen_stack_args(const int *offsets, int count, FILE *out) {
    int pad = (push_depth + count) % 2;
    if (pad) {
        fprintf(out, "    subq $8, %%rsp\n");
    }
    for (int j = 0; j < count; j++) {
        int k = count - 1 - j;
        fprintf(out, "    pushq %d(%%rsp)\n", offsets[k] + 8 * (pad + j));
    }
    push_depth += pad + count;
    return 8 * (pad + count);
}

/* Drop what gen_stack_args pushed, once the call is done. */
static void drop_stack_args(int bytes, FILE *out) {
    if (bytes > 0) {
        fprintf(out, "    addq $%d, %%rsp\n", bytes);
        push_depth -= bytes / 8;
    }
}

/* A call to an extern cell: a C function, called the way C calls it (the
 * System V x86-64 convention). Each argument is computed and pushed:
 * an int as a whole number, a float as its 64 bits (an f32 becomes a C
 * float when it is loaded), a text as its C string
 * (char *, from mx_text_chars), with the text itself pushed too when it
 * has to be freed after the call. Then the registers are loaded from the
 * stack: whole numbers and strings in %rdi, %rsi, %rdx, %rcx, %r8, %r9 in
 * order, floats in %xmm0 ... %xmm7, the ones that don't fit on the stack,
 * and %al says how many %xmm registers are used (printf and other
 * variadic functions need that). */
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
            int later = 0;              /* does an argument after it call? */
            for (int j = i + 1; j < count; j++) {
                later |= has_call(args[e.left + j]);
            }
            int free_it = gen_kept(arg, T_TEXT, later, out);
            if (free_it) {
                fprintf(out, "    pushq %%rax\n");
                push_depth++;
                frees[i] = pushed++;
            }
            fprintf(out, "    movq %%rax, %%rdi\n");
            gen_runtime_call("mx_text_chars", out);
        } else {
            gen_number_as(arg, want, f->param_bits[i], out);
        }
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        slots[i] = pushed++;
    }
    /* Whole numbers and strings past the 6th, and floats past the 8th, go
     * on the stack, in the order they are written (gen_stack_args). */
    int ints = 0, decs = 0;
    int offsets[MAX_PARAMS];
    int on_stack = 0;
    for (int i = 0; i < count; i++) {
        int offset = 8 * (pushed - 1 - slots[i]);
        int single = f->param_types[i] == T_DEC && f->param_bits[i] == BITS_F32;
        if (f->param_types[i] == T_DEC && decs < 8) {
            fprintf(out, "    %s %d(%%rsp), %%xmm%d\n", single ? "cvtsd2ss" : "movsd",
                    offset, decs++);
        } else if (single) {                /* a C float, on the stack */
            fprintf(out, "    cvtsd2ss %d(%%rsp), %%xmm15\n", offset);
            fprintf(out, "    movss %%xmm15, %d(%%rsp)\n", offset);
            offsets[on_stack++] = offset;
        } else if (f->param_types[i] != T_DEC && ints < ARG_REG_COUNT) {
            fprintf(out, "    movq %d(%%rsp), %%%s\n", offset, ARG_REGS64[ints++]);
        } else {
            offsets[on_stack++] = offset;
        }
    }
    int dropped = 0;
    int misaligned = 0;
    if (on_stack > 0) {
        dropped = gen_stack_args(offsets, on_stack, out);
    } else {
        misaligned = push_depth % 2 != 0;
    }
    fprintf(out, "    movl $%d, %%eax\n", decs);
    if (misaligned) {
        fprintf(out, "    subq $8, %%rsp\n");
    }
    fprintf(out, "    call %.*s@PLT\n", f->name.len, f->name.start);
    if (misaligned) {
        fprintf(out, "    addq $8, %%rsp\n");
    }
    drop_stack_args(dropped, out);

    /* What C gives back, as Monorax keeps it. */
    if (e.type == T_TEXT) {
        fprintf(out, "    movq %%rax, %%rdi\n");      /* char *, maybe NULL */
        gen_runtime_call("mx_text_from_c", out);
    } else if (e.type == T_NUM && f->bits == 1) {
        fprintf(out, "    testl %%eax, %%eax\n");      /* a flag: 0 or 1 */
        fprintf(out, "    setne %%al\n");
        fprintf(out, "    movzbl %%al, %%eax\n");
    } else if (e.type == T_DEC && f->bits == BITS_F32) {
        fprintf(out, "    cvtss2sd %%xmm0, %%xmm0\n");
    } else if (e.type != T_DEC) {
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

/* push, pull and has on a collection with texts in it (or numbers other
 * than i32s): the mx_*_any
 * functions of runtime/colltext.c. A key or value goes in %rsi, with a
 * flag in %edx saying whether it is a temporary text. */
static void gen_builtin_any(Expr e, FILE *out) {
    int target = nodes[args[e.left]].value;
    Type type = nodes[args[e.left]].type;
    int temp = 0;
    if (e.right == 2) {
        int keyed = BASE(type) == T_ATLAS && e.value != B_PUSH;
        if (keyed) {
            temp = gen_any(args[e.left + 1], key_type(type), out);
        } else if (e.value == B_HAS && ELEM_CODE(type) && elem_type(type) != T_DEC) {
            /* any whole number may be looked for: 300 isn't in a trail(u8) */
            gen_as(args[e.left + 1], elem_type(type) == T_UNUM64 ? T_UNUM64 : T_NUM64, out);
        } else {
            temp = gen_element(args[e.left + 1], type, out);
        }
        fprintf(out, "    movq %%rax, %%rsi\n");
        fprintf(out, "    movl $%d, %%edx\n", temp);
    }
    gen_load_collection(target, "rdi", out);
    if (e.value == B_PUSH) {
        gen_runtime_call("mx_push_any", out);
    } else if (e.value == B_PULL && e.right == 2) {
        gen_runtime_call("mx_pull_key_any", out);
        gen_element_out(type, out);
    } else if (e.value == B_PULL) {
        fprintf(out, "    movl $%d, %%esi\n", e.op.line);
        gen_runtime_call("mx_pull_any", out);
        gen_element_out(type, out);
    } else {
        gen_runtime_call("mx_has_any", out);
    }
}

/* A cell shares a collection or shape argument with its owner. When that
 * is an element (f(t[i]), or f(t[i].path)), the cell, or a later argument,
 * may take the element out of t, which frees it. So borrow the argument
 * (in %rax) until the call is done (runtime/borrow.c). Gives 1 when it
 * did, to give it back then. */
static int borrow_element(int arg, FILE *out) {
    if (nodes[arg].kind != EXPR_VARIABLE || !in_element((int)nodes[arg].value)) {
        return 0;
    }
    fprintf(out, "    movq %%rax, %%rdi\n");
    gen_runtime_call("mx_borrow", out);
    return 1;
}

/* f(x) through a cell variable f (parse_cellvalue.c): the arguments go in
 * registers as for any cell (at most 6, no texts), then an indirect call
 * to the address f holds. An extern cell is reached through its wrapper
 * (gen_value_wrappers), so every cell value is called the same way. */
static void gen_value_call(Expr e, FILE *out) {
    Signature s = sigs[e.bits];
    int temps = 0;                      /* bit i: argument i is freed after, */
    int lent = 0;                       /* or given back after               */
    for (int i = 0; i < e.right; i++) {
        int arg = args[e.left + i];
        if (is_collection(s.params[i]) && nodes[arg].kind != EXPR_VARIABLE) {
            gen_new_collection(arg, s.params[i], out);
            temps |= 1 << i;
        } else if (IS_SHAPE(s.params[i]) && nodes[arg].kind != EXPR_VARIABLE) {
            gen_shape(arg, out);
            temps |= 1 << i;
        } else if (is_number(s.params[i])) {
            gen_number_as(arg, s.params[i], s.bits[i], out);
        } else {
            gen_expr(arg, out);         /* a collection, shape or cell */
            lent |= borrow_element(arg, out) << i;
        }
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
    }
    /* With values to free afterwards, the arguments stay on the stack
     * (argument i at 8 * (count - 1 - i)) until the call is done. */
    for (int i = e.right - 1; i >= 0; i--) {
        if (temps | lent) {
            fprintf(out, "    movq %d(%%rsp), %%%s\n", 8 * (e.right - 1 - i), ARG_REGS64[i]);
        } else {
            fprintf(out, "    popq %%%s\n", ARG_REGS64[i]);
            push_depth--;
        }
    }
    fprintf(out, "    movq %s, %%r11\n", where(call_var(e)));
    int misaligned = push_depth % 2 != 0;
    if (misaligned) {
        fprintf(out, "    subq $8, %%rsp\n");
    }
    fprintf(out, "    call *%%r11\n");
    gen_trace_again(out);
    if (misaligned) {
        fprintf(out, "    addq $8, %%rsp\n");
    }
    if (temps | lent) {
        fprintf(out, "    pushq %%rax\n");     /* the result, safe meanwhile */
        push_depth++;
        for (int i = 0; i < e.right; i++) {
            if ((temps | lent) >> i & 1) {
                fprintf(out, "    movq %d(%%rsp), %%rdi\n", 8 * (e.right - i));
                gen_runtime_call(lent >> i & 1 ? "mx_give_back" : "mx_free", out);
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

/* The name a cell value points at: the cell itself, or for an extern
 * cell its wrapper, mxv_<name> (mxv_<file>.<name> in a fetched file). */
void put_value_name(int f, FILE *out) {
    Function *fn = &funcs[f];
    if (!fn->external) {
        put_func_name(f, out);
    } else if (fn->module == 0) {
        fprintf(out, "mxv_%.*s", fn->name.len, fn->name.start);
    } else {
        fprintf(out, "mxv_%s.%.*s", modules[fn->module].name, fn->name.len, fn->name.start);
    }
}

/* An extern cell used as a value gets a wrapper that is called like a
 * Monorax cell: every argument in %rdi ... %r9 in order (a float as its 64
 * bits), the result in %rax (a float too). It moves the floats into %xmm0 ...
 * and the other arguments down into the registers C wants them in, calls
 * the C function, and brings the result back the Monorax way.
 *
 *     (f64 a, i32 b)    Monorax: %rdi = a, %rsi = b
 *                       C:       %xmm0 = a, %edi = b                     */
void gen_value_wrappers(FILE *out) {
    for (int f = 0; f < func_count; f++) {
        Function *fn = &funcs[f];
        if (!fn->external || !fn->as_value) {
            continue;
        }
        put_value_name(f, out);
        fprintf(out, ":\n");
        fprintf(out, "    pushq %%rbp\n");          /* %rsp a multiple of 16 */
        fprintf(out, "    movq %%rsp, %%rbp\n");
        int decs = 0, ints = 0;
        for (int i = 0; i < fn->param_count; i++) {
            if (fn->param_types[i] == T_DEC) {
                fprintf(out, "    movq %%%s, %%xmm%d\n", ARG_REGS64[i], decs);
                if (fn->param_bits[i] == BITS_F32) {
                    fprintf(out, "    cvtsd2ss %%xmm%d, %%xmm%d\n", decs, decs);
                }
                decs++;
            }
        }
        for (int i = 0; i < fn->param_count; i++) {
            if (fn->param_types[i] != T_DEC) {
                if (ints != i) {        /* only ever moves down: nothing lost */
                    fprintf(out, "    movq %%%s, %%%s\n", ARG_REGS64[i], ARG_REGS64[ints]);
                }
                ints++;
            }
        }
        fprintf(out, "    movl $%d, %%eax\n", decs);
        fprintf(out, "    call %.*s@PLT\n", fn->name.len, fn->name.start);
        if (fn->type == T_DEC) {
            if (fn->bits == BITS_F32) {
                fprintf(out, "    cvtss2sd %%xmm0, %%xmm0\n");
            }
            fprintf(out, "    movq %%xmm0, %%rax\n");
        } else if (fn->type == T_NUM && fn->bits == 1) {
            fprintf(out, "    testl %%eax, %%eax\n");
            fprintf(out, "    setne %%al\n");
            fprintf(out, "    movzbl %%al, %%eax\n");
        } else {
            gen_narrow(fn->bits, out);
        }
        fprintf(out, "    leave\n");
        fprintf(out, "    ret\n");
    }
}

void gen_call(Expr e, FILE *out) {
    if (e.value < 0) {
        gen_value_call(e, out);
        return;
    }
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
    int lent_temp[MAX_PARAMS];          /* 1: free it after the call; 2:
                                         * give it back (borrow_element)  */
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
            scanned |= nodes[arg].kind == EXPR_VARIABLE &&
                       (is_global((int)nodes[arg].value) || is_path((int)nodes[arg].value));
            if (scanned) {
                gen_text_owned(arg, out);   /* a copy, for this call only */
                lent_temp[i] = 1;
            } else {
                lent_temp[i] = gen_text(arg, out);
            }
            any_temp |= lent_temp[i];
        } else if (want == T_TEXT) {
            gen_text_owned(arg, out);       /* the cell frees it */
        } else if (is_collection(want) && nodes[arg].kind != EXPR_VARIABLE) {
            gen_new_collection(arg, want, out); /* made for the call, freed */
            lent_temp[i] = 1;                   /* after it                 */
            any_temp = 1;
        } else if (IS_SHAPE(want) && nodes[arg].kind != EXPR_VARIABLE) {
            gen_shape(arg, out);                /* the same for a shape     */
            lent_temp[i] = 1;
            any_temp = 1;
        } else if (is_number(want)) {
            gen_number_as(arg, want, funcs[e.value].param_bits[i], out);
        } else {
            gen_expr(arg, out);
            lent_temp[i] = borrow_element(arg, out) ? 2 : 0;
            any_temp |= lent_temp[i];
        }
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
    }
    /* From the 7th on, the arguments go on the stack (gen_stack_args). */
    int on_stack = e.right > ARG_REG_COUNT ? e.right - ARG_REG_COUNT : 0;
    int keep = any_temp || on_stack > 0;
    if (keep) {
        /* Keep the arguments on the stack, to free the texts made for
         * the call afterwards, or to push those that go on the stack:
         * argument i is at 8 * (count - 1 - i). */
        for (int i = 0; i < e.right && i < ARG_REG_COUNT; i++) {
            fprintf(out, "    movq %d(%%rsp), %%%s\n", 8 * (e.right - 1 - i),
                    ARG_REGS64[i]);
        }
    } else {
        for (int i = e.right - 1; i >= 0; i--) {
            fprintf(out, "    popq %%%s\n", ARG_REGS64[i]);
            push_depth--;
        }
    }

    int dropped = 0;
    int misaligned = 0;
    if (on_stack > 0) {
        int offsets[MAX_PARAMS];
        for (int k = 0; k < on_stack; k++) {
            offsets[k] = 8 * (on_stack - 1 - k);   /* argument 6 + k */
        }
        dropped = gen_stack_args(offsets, on_stack, out);
    } else {
        misaligned = push_depth % 2 != 0;
    }
    if (misaligned) {
        fprintf(out, "    subq $8, %%rsp\n");
    }
    fprintf(out, "    call ");
    put_func_name((int)e.value, out);
    fprintf(out, "\n");
    gen_trace_again(out);
    if (misaligned) {
        fprintf(out, "    addq $8, %%rsp\n");
    }
    drop_stack_args(dropped, out);
    if (keep && !any_temp) {
        fprintf(out, "    addq $%d, %%rsp\n", 8 * e.right);
        push_depth -= e.right;
    }
    if (any_temp) {
        /* Free them, keeping the result (in %rax, also for a float) safe. */
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        for (int i = 0; i < e.right; i++) {
            if (lent_temp[i]) {
                fprintf(out, "    movq %d(%%rsp), %%rdi\n", 8 * (e.right - i));
                gen_runtime_call(lent_temp[i] == 2 ? "mx_give_back" : "mx_free", out);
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

/* The built-ins for scrolls (parse_scroll.c), each a function of
 * runtime/scroll.c that gets the line last, for its errors:
 *   scroll(path)   mx_scroll_open(path, free_path, line)  -> the scroll
 *   found(path)    mx_scroll_found(path, free_path, line) -> 1 or 0
 *   push(s, t)     mx_scroll_push(s, t, free_t, line)
 *   pull(s)        mx_scroll_pull(s, line)                -> a new text
 *   has(s), save(s), wipe(s): mx_scroll_has / save / wipe(s, line) */
void gen_scroll_builtin(Expr e, FILE *out) {
    if (e.value == B_OPEN || e.value == B_FOUND) {
        int free_it = gen_text(args[e.left], out);
        fprintf(out, "    movq %%rax, %%rdi\n");
        fprintf(out, "    movl $%d, %%esi\n", free_it);
        fprintf(out, "    movl $%d, %%edx\n", e.op.line);
        gen_runtime_call(e.value == B_OPEN ? "mx_scroll_open" : "mx_scroll_found", out);
        return;
    }
    int scroll = (int)nodes[args[e.left]].value;
    if (e.value == B_PUSH) {
        int free_it = gen_text(args[e.left + 1], out);
        fprintf(out, "    movq %%rax, %%rsi\n");
        fprintf(out, "    movl $%d, %%edx\n", free_it);
        gen_load_collection(scroll, "rdi", out);
        fprintf(out, "    movl $%d, %%ecx\n", e.op.line);
        gen_runtime_call("mx_scroll_push", out);
        return;
    }
    gen_load_collection(scroll, "rdi", out);
    fprintf(out, "    movl $%d, %%esi\n", e.op.line);
    gen_runtime_call(e.value == B_PULL ? "mx_scroll_pull" : e.value == B_HAS ? "mx_scroll_has"
                     : e.value == B_SAVE ? "mx_scroll_save" : "mx_scroll_wipe", out);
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

    if (e.value != B_LEN && (nodes[args[e.left]].type & ANY_FLAGS)) {
        gen_builtin_any(e, out);
        return;
    }

    int target = nodes[args[e.left]].value;    /* the collection's slot */
    if (e.right == 2) {
        gen_num32(args[e.left + 1], out);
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
