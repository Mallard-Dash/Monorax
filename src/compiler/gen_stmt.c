/* gen_stmt.c: code for statements and cells.
 *
 * gen_stmt for each kind of statement (loops are in gen_loops.c), freeing
 * at the end of a block, and a cell's start and end (generate_function;
 * the rest of the file is in gen_program.c). */

#include "monorax.h"

static int gen_update_in_place(Stmt s, FILE *out);
static void gen_print(Stmt s, FILE *out);

/* A variable just declared: its text or collection is freed at the end of
 * its block. An orbit variable's lives as long as the program (it is
 * freed by mx_orbits_end, see generate). */
static void own(int v) {
    if (!is_global(v)) {
        owned[owned_count++] = v;
    }
}

/* Leave the function: undo the stack frame, then return %eax. */
static void gen_return(FILE *out) {
    /* Put back the registers the caller had (they hold its variables). */
    for (int k = 0; k < funcs[current_func].reg_count; k++) {
        fprintf(out, "    movq %d(%%rbp), %%%s\n", save_slot(k), VAR_REGS64[k]);
    }
    fprintf(out, "    leave\n");      /* movq %rbp, %rsp; popq %rbp */
    fprintf(out, "    ret\n");
}

/* t = t + a + b ...: add a, b, ... to t's own text in place
 * (mx_text_append), instead of copying t into a new text every time.
 * Only when none of a, b, ... uses t: in t = t + "x" + t the last t must
 * still be the old one. Gives 1 when it wrote the code. */
static int gen_text_append(Stmt s, FILE *out) {
    int pieces[64], count = 0;
    int n = s.value;
    while (nodes[n].kind == EXPR_BINARY && is_text(nodes[n].op, "+") &&
           nodes[n].type == T_TEXT && count < 64) {
        pieces[count++] = nodes[n].right;
        n = nodes[n].left;
    }
    if (count == 0 || nodes[n].kind != EXPR_VARIABLE || nodes[n].value != s.var) {
        return 0;
    }
    for (int i = 0; i < count && (is_global(s.var) || is_path(s.var)); i++) {
        if (has_call(pieces[i])) {
            return 0;           /* g = g + f(): f may change g first */
        }
    }
    for (int i = 0; i < count; i++) {
        if (mentions(pieces[i], s.var)) {
            return 0;
        }
    }
    for (int i = count - 1; i >= 0; i--) {     /* left to right */
        int free_it = gen_text(pieces[i], out);
        fprintf(out, "    movq %%rax, %%rsi\n");
        fprintf(out, "    movq %s, %%rdi\n", where(s.var));
        fprintf(out, "    movl $%d, %%edx\n", free_it);
        gen_runtime_call("mx_text_append", out);
    }
    return 1;
}

/* dump x: free it now. Its slot then holds 0, which mx_free leaves alone,
 * so freeing it again at the end of its block does nothing. */
static void gen_dump(Stmt s, FILE *out) {
    gen_load_collection(s.var, "rdi", out);
    gen_runtime_call("mx_free", out);
    fprintf(out, "    movq $0, %s\n", where(s.var));
}

/* x = value when x may have been dumped: if it was, it starts as a new
 * empty value, which the assignment can fill. */
static void gen_renew(Stmt s, FILE *out) {
    int id = label_count++;
    fprintf(out, "    cmpq $0, %s\n", where(s.var));
    fprintf(out, "    jne .Lrenewed_%d\n", id);
    gen_empty(s.type, s.name.line, out);
    fprintf(out, "    movq %%rax, %s\n", where(s.var));
    fprintf(out, ".Lrenewed_%d:\n", id);
}

static void gen_stmt(Stmt s, FILE *out) {
    if ((s.kind == STMT_DECLARE && s.hold) || (s.kind == STMT_ASSIGN && s.renew == 1)) {
        /* hold trail t = ...: declared, but not in owned[], so nothing
         * frees it. t = ... after a dump: made like a declaration would;
         * if its block frees it, it is in owned[] since that. */
        int height = owned_count;
        s.kind = STMT_DECLARE;
        s.hold = 0;
        gen_stmt(s, out);
        owned_count = height;
        return;
    }
    gen_trace_line(s.line, out);
    if (s.kind == STMT_DUMP) {
        gen_dump(s, out);
        return;
    }
    if (s.kind == STMT_ASSIGN && s.renew) {
        gen_renew(s, out);
    }
    if (s.kind == STMT_IF) {
        /*     <condition>                     if <condition> {
         *     cmpl $0, %eax                       <then>
         *     je .Lif_else_N                  } else {
         *     <then>                              <else>
         *     jmp .Lif_end_N                  }
         * .Lif_else_N:
         *     <else>
         * .Lif_end_N:                                              */
        int id = label_count++;
        char label[32];
        snprintf(label, sizeof label, ".Lif_else_%d", id);
        gen_branch(s.value, 0, label, out);
        gen_block(s.body, out);
        fprintf(out, "    jmp .Lif_end_%d\n", id);
        fprintf(out, ".Lif_else_%d:\n", id);
        gen_block(s.else_body, out);
        fprintf(out, ".Lif_end_%d:\n", id);
        return;
    }

    if (s.kind == STMT_CHASE) {
        /* .Lchase_top_N:                      chase <condition> {
         *     <condition>                         <body>
         *     cmpl $0, %eax                   }
         *     je .Lchase_end_N
         *     <body>
         *     jmp .Lchase_top_N
         * .Lchase_end_N:                                           */
        int id = label_count++;
        fprintf(out, ".Lchase_top_%d:\n", id);
        gen_trace_line(s.line, out);
        char label[32];
        snprintf(label, sizeof label, ".Lchase_end_%d", id);
        gen_branch(s.value, 0, label, out);
        loops[loop_count++] = (Loop){ id, "chase", "top", owned_count, -1, 0 };
        gen_block(s.body, out);
        loop_count--;
        fprintf(out, "    jmp .Lchase_top_%d\n", id);
        fprintf(out, ".Lchase_end_%d:\n", id);
        return;
    }

    if (s.kind == STMT_REPEAT) {
        gen_repeat(s, out);
        return;
    }

    if (s.kind == STMT_EACH) {
        gen_each(s, out);
        return;
    }

    if (s.kind == STMT_ROUTE) {
        gen_route(s, out);
        return;
    }

    if (s.kind == STMT_STOP || s.kind == STMT_SKIP) {
        /* Jumping out of blocks is safe: variables live in the frame, and
         * between statements nothing is left pushed on the stack. The
         * collections made inside the loop's body are freed first. */
        Loop loop = loops[loop_count - 1];
        gen_free_owned(loop.owned_height, -1, out);
        if (s.kind == STMT_STOP) {
            fprintf(out, "    jmp .L%s_end_%d\n", loop.kind, loop.id);
        } else {
            fprintf(out, "    jmp .L%s_%s_%d\n", loop.kind, loop.next, loop.id);
        }
        return;
    }

    if (s.kind == STMT_SET && (s.type & ANY_FLAGS)) {
        /* t[key] = value with texts, or other numbers: mx_set_any(t, key, value, flags,
         * line); flags say which of the two are temporary texts. */
        int key_temp = gen_kept(s.end, key_type(s.type), has_call(s.value), out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        int value_temp = gen_element(s.value, s.type, out);
        fprintf(out, "    movq %%rax, %%rdx\n");
        fprintf(out, "    popq %%rsi\n");
        push_depth--;
        gen_load_collection(s.var, "rdi", out);
        fprintf(out, "    movl $%d, %%ecx\n", key_temp | value_temp << 1);
        fprintf(out, "    movl $%d, %%r8d\n", s.name.line);
        gen_runtime_call("mx_set_any", out);
        return;
    }

    if (s.kind == STMT_SET) {
        /* t[i] = value: mx_set(t, i, value, line). */
        gen_num32(s.end, out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_num32(s.value, out);
        fprintf(out, "    movl %%eax, %%edx\n");
        fprintf(out, "    popq %%rsi\n");
        push_depth--;
        gen_load_collection(s.var, "rdi", out);
        fprintf(out, "    movl $%d, %%ecx\n", s.name.line);
        gen_runtime_call("mx_set", out);
        return;
    }

    Type var_type = s.type;
    if (s.kind == STMT_DECLARE && s.value < 0 && s.end < 0) {
        /* int x, text t, trail t ... without a value: 0, "" or []. */
        if (is_heap(var_type)) {
            gen_empty(var_type, s.name.line, out);
            fprintf(out, "    movq %%rax, %s\n", where(s.var));
            own(s.var);
        } else if (var_type == T_NUM) {
            char where[40];
            loc(s.var, where);
            fprintf(out, "    movl $0, %s\n", where);
        } else {
            fprintf(out, "    movq $0, %s\n", where(s.var));  /* 0.0 too */
        }
        return;
    }
    if ((s.kind == STMT_DECLARE || s.kind == STMT_ASSIGN) && BASE(var_type) == T_CELL) {
        /* cell f64(f64) f = square, f = cube: the cell's address */
        gen_expr(s.value, out);
        fprintf(out, "    movq %%rax, %s\n", where(s.var));
        return;
    }
    if (s.kind == STMT_DECLARE && var_type == T_SCROLL) {
        /* scroll log = scroll(path): opened here, closed at the block's
         * end like a collection is freed (mx_free closes it). */
        gen_expr(s.value, out);
        fprintf(out, "    movq %%rax, %s\n", where(s.var));
        own(s.var);
        return;
    }
    if (s.kind == STMT_DECLARE && is_collection(var_type)) {
        if (s.end >= 0) {
            /* array a[size]: size zeros. */
            gen_num32(s.end, out);
            fprintf(out, "    movl %%eax, %%esi\n");
            fprintf(out, "    movl $%d, %%edi\n", RUNTIME_KIND(var_type));
            fprintf(out, "    movl $%d, %%edx\n", s.name.line);
            gen_runtime_call("mx_new", out);
            gen_shapes_of(var_type, out);
        } else {
            gen_new_collection(s.value, var_type, out);
        }
        fprintf(out, "    movq %%rax, %s\n", where(s.var));
        own(s.var);
        return;
    }
    if (s.kind == STMT_DECLARE && IS_SHAPE(var_type)) {
        /* Enemy e = value: e's own shape (a copy, unless nobody else has
         * the value). */
        if (!gen_shape(s.value, out)) {
            fprintf(out, "    movq %%rax, %%rdi\n");
            gen_runtime_call("mx_shape_copy", out);
        }
        fprintf(out, "    movq %%rax, %s\n", where(s.var));
        own(s.var);
        return;
    }
    if (s.kind == STMT_ASSIGN && IS_SHAPE(var_type)) {
        /* e = value: e stays the same shape (others may share it) and gets
         * a copy of the value's fields. */
        int temp = gen_shape(s.value, out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        fprintf(out, "    movq %s, %%rdi\n", where(s.var));
        fprintf(out, "    popq %%rsi\n");
        push_depth--;
        gen_runtime_call(temp ? "mx_shape_assign_free" : "mx_shape_assign", out);
        return;
    }
    if (s.kind == STMT_DECLARE && var_type == T_TEXT) {
        /* text t = value: t gets its own text. */
        gen_text_owned(s.value, out);
        fprintf(out, "    movq %%rax, %s\n", where(s.var));
        own(s.var);
        return;
    }
    if (s.kind == STMT_ASSIGN && var_type == T_TEXT && gen_text_append(s, out)) {
        return;
    }
    if (s.kind == STMT_ASSIGN && var_type == T_TEXT) {
        /* t = value: t takes over a text of its own (mx_text_set frees
         * the old characters). t = t + "!" works: the new text is made
         * before the old one goes. */
        gen_text_owned(s.value, out);
        fprintf(out, "    movq %%rax, %%rsi\n");
        fprintf(out, "    movq %s, %%rdi\n", where(s.var));
        gen_runtime_call("mx_text_set", out);
        return;
    }
    if (s.kind == STMT_ASSIGN && is_collection(var_type)) {
        /* t = value: t keeps being the same collection (others may share
         * it) and gets a copy of the new elements. */
        Expr e = nodes[s.value];
        if (e.kind == EXPR_VARIABLE) {
            gen_load_collection(e.value, "rsi", out);
            gen_load_collection(s.var, "rdi", out);
            gen_runtime_call("mx_assign", out);
        } else {
            gen_new_collection(s.value, var_type, out);
            fprintf(out, "    movq %%rax, %%rsi\n");
            gen_load_collection(s.var, "rdi", out);
            gen_runtime_call("mx_assign_free", out);
        }
        return;
    }

    if (s.kind == STMT_RETURN) {
        /* Compute the result, free everything this cell made (except a
         * collection that is handed to the caller), then leave. */
        Type type = funcs[current_func].type;
        int keep = -1;
        if (is_collection(type)) {
            Expr e = nodes[s.value];
            if (e.kind == EXPR_VARIABLE && !e.right) {
                gen_load_collection(e.value, "rax", out);   /* hand it on */
                keep = e.value;
            } else {
                gen_new_collection(s.value, type, out);
            }
        } else if (IS_SHAPE(type)) {
            Expr e = nodes[s.value];
            if (e.kind == EXPR_VARIABLE && !e.right) {
                gen_load_collection(e.value, "rax", out);   /* hand it on */
                keep = e.value;
            } else if (!gen_shape(s.value, out)) {
                fprintf(out, "    movq %%rax, %%rdi\n");     /* someone else's */
                gen_runtime_call("mx_shape_copy", out);
            }
        } else if (type == T_TEXT) {
            Expr e = nodes[s.value];
            int lent = e.kind == EXPR_VARIABLE &&
                       ((e.value < funcs[current_func].param_count &&
                         is_lent(current_func, (int)e.value)) || is_global((int)e.value) ||
                        is_path((int)e.value));
            if (e.kind == EXPR_VARIABLE && !lent) {
                gen_load_collection(e.value, "rax", out);   /* hand it on */
                keep = e.value;
            } else {
                gen_text_owned(s.value, out);
            }
        } else {
            gen_as(s.value, type, out);
            gen_settle(type, funcs[current_func].bits, s.value, out);
            number_to_rax(type, out);       /* a float goes back in %rax */
        }
        int walks = 0;
        for (int i = 0; i < loop_count; i++) {
            walks += loops[i].walked >= 0 || loops[i].borrowed;
        }
        if (owned_count > 0 || walks > 0) {
            fprintf(out, "    pushq %%rax\n");
            fprintf(out, "    subq $8, %%rsp\n");
            /* First end the walks (the collection may be freed next). */
            for (int i = loop_count - 1; i >= 0; i--) {
                if (loops[i].walked >= 0) {
                    gen_load_collection(loops[i].walked, "rdi", out);
                    gen_runtime_call("mx_walk_end", out);
                }
                if (loops[i].borrowed) {
                    gen_load_collection(loops[i].borrowed, "rdi", out);
                    gen_runtime_call("mx_give_back", out);
                }
            }
            gen_free_owned(0, keep, out);
            fprintf(out, "    addq $8, %%rsp\n");
            fprintf(out, "    popq %%rax\n");
        }
        gen_return(out);
        return;
    }

    if (s.kind == STMT_PRINT || s.kind == STMT_EMIT) {
        gen_print(s, out);
        return;
    }

    if (s.kind == STMT_CALL && is_heap(nodes[s.value].type)) {
        /* The cell's result isn't used: free it. */
        gen_expr(s.value, out);
        fprintf(out, "    movq %%rax, %%rdi\n");
        gen_runtime_call("mx_free", out);
        return;
    }

    if (gen_update_in_place(s, out)) {
        return;
    }
    if (s.kind == STMT_DECLARE || s.kind == STMT_ASSIGN) {
        /* A number variable: its value, as its type, then store it. */
        gen_as(s.value, var_type, out);
        store_number(s.var, var_type, s.bits, s.value, out);
        return;
    }
    gen_expr(s.value, out);
    /* A call statement: the call has run; its result isn't used. */
}

/* print(x) and emit(x): write x as print shows it, then the line break
 * (print) or nothing (emit). Output to a terminal waits in C's buffer
 * until a line ends, so emit sends it on right away: a game's score line
 * or a "Loading..." shows before the program goes on. mx_emit_end only
 * does that for a terminal; to a file or a pipe the buffer stays, which
 * keeps many small emits fast. */
static void gen_print(Stmt s, FILE *out) {
    int n = s.value;
    if (n < 0) {
        /* print(): an empty line; emit(): nothing. */
    } else if (is_collection(nodes[n].type)) {
        gen_print_collection(n, 10, 0, 0, out);
    } else if (IS_SHAPE(nodes[n].type)) {
        int free_it = gen_shape(n, out);
        fprintf(out, "    movq %%rax, %%rdi\n");
        fprintf(out, "    movl $%d, %%esi\n", free_it);
        gen_runtime_call("mx_print_shape", out);
    } else if (nodes[n].type == T_TEXT) {
        int free_it = gen_text(n, out);
        fprintf(out, "    movq %%rax, %%rdi\n");
        fprintf(out, "    movl $%d, %%esi\n", free_it);
        gen_runtime_call("mx_text_print", out);
    } else if (nodes[n].type == T_DEC) {
        gen_expr(n, out);                           /* the value is in %xmm0 */
        fprintf(out, "    movl $%d, %%edi\n", s.bits);
        gen_runtime_call("mx_print_dec", out);
    } else {
        /* An int: C's printf("%d", value) (i64: "%lld"). The x86-64
         * calling convention puts the 1st argument in %rdi and the 2nd in
         * %esi, and %eax = 0 says no floating-point arguments are passed.
         * printf may change %eax, %ecx and %edx, but every variable lives
         * on the stack or in a saved register, so nothing is lost. %rsp is
         * a multiple of 16 here, as a call needs: the frame is rounded to
         * 16 and every push in gen_expr has been popped again. */
        gen_expr(n, out);
        if (nodes[n].type == T_NUM64) {
            uses_print64 = 1;
            fprintf(out, "    movq %%rax, %%rsi\n");
            fprintf(out, "    leaq .Lprint_format64(%%rip), %%rdi\n");
        } else if (nodes[n].type == T_UNUM64) {
            uses_print_unsigned = 1;
            fprintf(out, "    movq %%rax, %%rsi\n");
            fprintf(out, "    leaq .Lprint_format_unsigned(%%rip), %%rdi\n");
        } else {
            uses_print = 1;
            fprintf(out, "    movl %%eax, %%esi\n");
            fprintf(out, "    leaq .Lprint_format(%%rip), %%rdi\n");
        }
        fprintf(out, "    movl $0, %%eax\n");
        fprintf(out, "    call printf@PLT\n");
    }
    if (s.kind == STMT_PRINT) {
        fprintf(out, "    movl $10, %%edi\n");      /* '\n' */
        fprintf(out, "    call putchar@PLT\n");
    } else {
        gen_runtime_call("mx_emit_end", out);
    }
    if (trace_memory) {
        gen_runtime_call("mx_trace_go_on", out);
    }
}

/* x = x + e and x = x - e (counters, totals): add e to x where x is, in
 * one instruction (addl $1, %ebx for x = x + 1), instead of computing
 * x + e in %eax and storing it. Only when e doesn't use x, so it sees the
 * same x either way. Gives 1 when it wrote the code. */
static int gen_update_in_place(Stmt s, FILE *out) {
    if (s.kind != STMT_ASSIGN || s.type != T_NUM || s.bits != 32 || is_path(s.var)) {
        return 0;               /* an i8 or i16 must be checked; a
                                 * field's place is found right before use */
    }
    Expr e = nodes[s.value];
    if (e.kind != EXPR_BINARY || e.type != T_NUM || nodes[e.right].type != T_NUM ||
        !(is_text(e.op, "+") || is_text(e.op, "-")) ||
        nodes[e.left].kind != EXPR_VARIABLE || nodes[e.left].value != s.var ||
        mentions(e.right, s.var) || (is_global(s.var) && has_call(e.right))) {
        return 0;               /* g = g + f(): f may change g first */
    }
    const char *op = is_text(e.op, "+") ? "addl" : "subl";
    char where[40], operand[40];
    loc(s.var, where);
    int in_register = reg_of(s.var) >= 0;
    if (simple_operand(e.right, operand) &&
        (in_register || operand[0] == '$' || operand[0] == '%')) {
        /* addl $1, %ebx  or  addl %r12d, -8(%rbp): at most one in memory */
        fprintf(out, "    %s %s, %s\n", op, operand, where);
    } else {
        gen_expr(e.right, out);
        fprintf(out, "    %s %%eax, %s\n", op, where);
    }
    gen_overflow_check(e.op.line, out);     /* x += 1 past the top */
    return 1;
}

/* A block frees the collections it made at its }. */
void gen_block(int first, FILE *out) {
    int height = owned_count;
    for (int i = first; i >= 0; i = stmts[i].next) {
        gen_stmt(stmts[i], out);
    }
    if (first >= 0 && owned_count > height) {
        gen_trace_line(stmts[first].close_line, out);
    }
    gen_free_owned(height, -1, out);
    owned_count = height;
}

/* Parameter i (the 7th or later) came on the stack: the caller pushed it
 * above the return address, at 16(%rbp) for the 7th, 24(%rbp) for the
 * 8th ... (see gen_call). It is copied into its slot like the others. */
static void gen_stack_param(Function f, int i, FILE *out) {
    int from = 16 + 8 * (i - ARG_REG_COUNT);
    if (f.param_types[i] == T_NUM) {
        /* An i8 or i16 parameter keeps only the bits it holds (a u8 or
         * u16 already does: gen_settle). */
        const char *load = f.param_bits[i] == 8 ? "movsbl"
                         : f.param_bits[i] == 16 ? "movswl" : "movl";
        char where[40];
        loc(i, where);
        fprintf(out, "    %s %d(%%rbp), %%eax\n", load, from);
        fprintf(out, "    movl %%eax, %s\n", where);
    } else {
        fprintf(out, "    movq %d(%%rbp), %%rax\n", from);
        fprintf(out, "    movq %%rax, %d(%%rbp)\n", -8 * (i + 1));
    }
}

/* A cell starts by setting up a stack frame: %rbp marks where it begins,
 * and %rsp moves down to make room for the variables. A call leaves %rsp
 * 8 bytes off a multiple of 16 (the return address); pushing %rbp makes
 * up for that, and the frame is rounded up to 16 bytes, so %rsp is a
 * multiple of 16 again, ready for calls.
 *
 * The arguments arrive in registers (from the 7th on, on the stack) and
 * are stored in the first variable slots, so from then on a parameter is
 * just a variable.
 *
 * A `return` computes its value into %eax and leaves. If no `return` is
 * reached, the cell returns 0. */
void generate_function(int index, FILE *out) {
    Function f = funcs[index];
    int frame = ((f.frame_vars + f.reg_count) * 8 + 15) / 16 * 16;

    if (f.module == 0 && is_text(f.name, "main") && orbit_cell < 0) {
        fprintf(out, "    .globl main\n");
    }
    put_func_name(index, out);
    fprintf(out, ":\n");
    fprintf(out, "    pushq %%rbp\n");
    fprintf(out, "    movq %%rsp, %%rbp\n");
    if (frame > 0) {
        fprintf(out, "    subq $%d, %%rsp\n", frame);
    }
    if (f.module == 0 && is_text(f.name, "main") && orbit_cell < 0) {
        gen_enum_start(out);
    }
    if (trace_memory && f.module == 0 && is_text(f.name, "main") && orbit_cell < 0) {
        fprintf(out, "    movl $1, mx_tracing(%%rip)\n");
    }
    /* Save the registers this cell keeps variables in (see gen_return). */
    for (int k = 0; k < f.reg_count; k++) {
        fprintf(out, "    movq %%%s, %d(%%rbp)\n", VAR_REGS64[k], save_slot(k));
    }
    for (int i = 0; i < f.param_count; i++) {
        if (i >= ARG_REG_COUNT) {
            gen_stack_param(f, i, out);
        } else if (f.param_types[i] == T_NUM) {
            /* An i8 or i16 parameter keeps only the bits it holds (a u8 or
         * u16 already does: gen_settle). */
            static const char *REGS8[]  = { "dil", "sil", "dl", "cl", "r8b", "r9b" };
            static const char *REGS16[] = { "di", "si", "dx", "cx", "r8w", "r9w" };
            if (f.param_bits[i] == 8 || f.param_bits[i] == 16) {
                fprintf(out, "    movs%cl %%%s, %%%s\n", f.param_bits[i] == 8 ? 'b' : 'w',
                        (f.param_bits[i] == 8 ? REGS8 : REGS16)[i], ARG_REGS32[i]);
            }
            char where[40];
            loc(i, where);
            fprintf(out, "    movl %%%s, %s\n", ARG_REGS32[i], where);
        } else {
            /* the address of a text or collection, an i64, or a float's
             * 64 bits */
            fprintf(out, "    movq %%%s, %d(%%rbp)\n", ARG_REGS64[i], -8 * (i + 1));
        }
    }

    /* A text parameter the cell changes is its own copy (see gen_call): it
     * is freed when the cell ends, like a variable declared in it. One it
     * only reads is lent (is_lent), and stays the caller's. */
    owned_count = 0;
    for (int i = 0; i < f.param_count; i++) {
        if (f.param_types[i] == T_TEXT && !is_lent(index, i)) {
            owned[owned_count++] = i;
        }
    }
    gen_block(f.body, out);
    gen_free_owned(0, -1, out);

    /* No return was reached: give 0, or an empty collection or text. */
    if (is_heap(f.type)) {
        gen_empty(f.type, 0, out);
    } else {
        fprintf(out, "    movl $0, %%eax\n");
    }
    gen_return(out);
}
