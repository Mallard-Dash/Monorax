/* gen_stmt.c: code for statements, cells and the whole program.
 *
 * gen_stmt for each kind of statement (loops are in gen_loops.c), freeing
 * at the end of a block, a cell's start and end, and generate(), which
 * writes the whole assembly file. */

#include "monorax.h"

static int gen_update_in_place(Stmt s, FILE *out);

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
    for (int i = 0; i < count && is_global(s.var); i++) {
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

static void gen_stmt(Stmt s, FILE *out) {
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
        char label[32];
        snprintf(label, sizeof label, ".Lchase_end_%d", id);
        gen_branch(s.value, 0, label, out);
        loops[loop_count++] = (Loop){ id, "chase", "top", owned_count, -1 };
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

    if (s.kind == STMT_SET && (s.type & TEXT_FLAGS)) {
        /* t[key] = value with texts: mx_set_any(t, key, value, flags,
         * line); flags say which of the two are temporary texts. */
        int key_temp = gen_any(s.end, key_type(s.type), out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        int value_temp = gen_any(s.value, elem_type(s.type), out);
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
        gen_expr(s.end, out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_expr(s.value, out);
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
        /* num x, text t, trail t ... without a value: 0, "" or []. */
        if (is_heap(var_type)) {
            fprintf(out, "    movl $%d, %%edi\n", var_type);
            fprintf(out, "    movl $0, %%esi\n");
            fprintf(out, "    movl $%d, %%edx\n", s.name.line);
            gen_runtime_call("mx_new", out);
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
    if (s.kind == STMT_DECLARE && is_collection(var_type)) {
        if (s.end >= 0) {
            /* array a[size]: size zeros. */
            gen_expr(s.end, out);
            fprintf(out, "    movl %%eax, %%esi\n");
            fprintf(out, "    movl $%d, %%edi\n", var_type);
            fprintf(out, "    movl $%d, %%edx\n", s.name.line);
            gen_runtime_call("mx_new", out);
        } else {
            gen_new_collection(s.value, var_type, out);
        }
        fprintf(out, "    movq %%rax, %s\n", where(s.var));
        own(s.var);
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
        } else if (type == T_TEXT) {
            Expr e = nodes[s.value];
            int lent = e.kind == EXPR_VARIABLE &&
                       ((e.value < funcs[current_func].param_count &&
                         is_lent(current_func, (int)e.value)) || is_global((int)e.value));
            if (e.kind == EXPR_VARIABLE && !lent) {
                gen_load_collection(e.value, "rax", out);   /* hand it on */
                keep = e.value;
            } else {
                gen_text_owned(s.value, out);
            }
        } else {
            gen_as(s.value, type, out);
            if (type == T_NUM) {
                gen_narrow(funcs[current_func].bits, out);
            }
            number_to_rax(type, out);       /* a dec goes back in %rax */
        }
        int walks = 0;
        for (int i = 0; i < loop_count; i++) {
            walks += loops[i].walked >= 0;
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
            }
            gen_free_owned(0, keep, out);
            fprintf(out, "    addq $8, %%rsp\n");
            fprintf(out, "    popq %%rax\n");
        }
        gen_return(out);
        return;
    }

    if (s.kind == STMT_PRINT && s.value >= 0 && is_collection(nodes[s.value].type)) {
        gen_print_collection(s.value, 10, 0, 0, out);
        fprintf(out, "    movl $10, %%edi\n");      /* '\n' */
        fprintf(out, "    call putchar@PLT\n");
        return;
    }

    if (s.kind == STMT_PRINT && s.value >= 0 && nodes[s.value].type == T_TEXT) {
        int free_it = gen_text(s.value, out);
        fprintf(out, "    movq %%rax, %%rdi\n");
        fprintf(out, "    movl $%d, %%esi\n", free_it);
        gen_runtime_call("mx_text_print", out);
        return;
    }

    if (s.kind == STMT_CALL && is_heap(nodes[s.value].type)) {
        /* The cell's result isn't used: free it. */
        gen_expr(s.value, out);
        fprintf(out, "    movq %%rax, %%rdi\n");
        gen_runtime_call("mx_free", out);
        return;
    }

    if (s.kind == STMT_PRINT && s.value < 0) {
        /* print(): an empty line. */
        fprintf(out, "    movl $10, %%edi\n");      /* '\n' */
        fprintf(out, "    call putchar@PLT\n");
        return;
    }

    if (gen_update_in_place(s, out)) {
        return;
    }
    if (s.kind == STMT_DECLARE || s.kind == STMT_ASSIGN) {
        /* A number variable: its value, as its type, then store it. */
        gen_as(s.value, var_type, out);
        store_number(s.var, var_type, s.bits, out);
        return;
    }
    gen_expr(s.value, out);
    if (s.kind == STMT_PRINT && nodes[s.value].type == T_DEC) {
        gen_runtime_call("mx_print_dec", out);     /* the value is in %xmm0 */
    } else if (s.kind == STMT_PRINT && nodes[s.value].type == T_NUM64) {
        uses_print64 = 1;
        fprintf(out, "    movq %%rax, %%rsi\n");
        fprintf(out, "    leaq .Lprint_format64(%%rip), %%rdi\n");
        fprintf(out, "    movl $0, %%eax\n");
        fprintf(out, "    call printf@PLT\n");
    } else if (s.kind == STMT_PRINT) {
        /* print(<expr>): call C's printf("%d\n", value). The x86-64 calling convention
         * puts the 1st argument in %rdi and the 2nd in %esi, and %eax = 0
         * says no floating-point arguments are passed. printf may change
         * %eax, %ecx and %edx, but every variable lives on the stack, so
         * nothing is lost. %rsp is a multiple of 16 here, as a call needs:
         * the frame is rounded to 16 and every push in gen_expr has been
         * popped again. */
        uses_print = 1;
        fprintf(out, "    movl %%eax, %%esi\n");
        fprintf(out, "    leaq .Lprint_format(%%rip), %%rdi\n");
        fprintf(out, "    movl $0, %%eax\n");
        fprintf(out, "    call printf@PLT\n");
    }
    /* A call statement: the call has run; its result isn't used. */
}

/* x = x + e and x = x - e (counters, totals): add e to x where x is, in
 * one instruction (addl $1, %ebx for x = x + 1), instead of computing
 * x + e in %eax and storing it. Only when e doesn't use x, so it sees the
 * same x either way. Gives 1 when it wrote the code. */
static int gen_update_in_place(Stmt s, FILE *out) {
    if (s.kind != STMT_ASSIGN || s.type != T_NUM || s.bits != 32) {
        return 0;               /* a num(8) or num(16) must wrap first */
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
    if (simple_operand(e.right, operand) && (in_register || operand[0] != '-')) {
        /* addl $1, %ebx  or  addl %r12d, -8(%rbp): at most one in memory */
        fprintf(out, "    %s %s, %s\n", op, operand, where);
    } else {
        gen_expr(e.right, out);
        fprintf(out, "    %s %%eax, %s\n", op, where);
    }
    return 1;
}

/* A block frees the collections it made at its }. */
void gen_block(int first, FILE *out) {
    int height = owned_count;
    for (int i = first; i >= 0; i = stmts[i].next) {
        gen_stmt(stmts[i], out);
    }
    gen_free_owned(height, -1, out);
    owned_count = height;
}

/* A cell starts by setting up a stack frame: %rbp marks where it begins,
 * and %rsp moves down to make room for the variables. A call leaves %rsp
 * 8 bytes off a multiple of 16 (the return address); pushing %rbp makes
 * up for that, and the frame is rounded up to 16 bytes, so %rsp is a
 * multiple of 16 again, ready for calls.
 *
 * The arguments arrive in registers and are stored in the first variable
 * slots, so from then on a parameter is just a variable.
 *
 * A `return` computes its value into %eax and leaves. If no `return` is
 * reached, the cell returns 0. */
static void generate_function(int index, FILE *out) {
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
    /* Save the registers this cell keeps variables in (see gen_return). */
    for (int k = 0; k < f.reg_count; k++) {
        fprintf(out, "    movq %%%s, %d(%%rbp)\n", VAR_REGS64[k], save_slot(k));
    }
    for (int i = 0; i < f.param_count; i++) {
        if (f.param_types[i] == T_NUM) {
            /* A num(8) or num(16) parameter keeps only the bits it holds. */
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
            /* the address of a text or collection, a num(64), or a dec's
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
        fprintf(out, "    movl $%d, %%edi\n", f.type);
        fprintf(out, "    movl $0, %%esi\n");
        fprintf(out, "    movl $0, %%edx\n");
        gen_runtime_call("mx_new", out);
    } else {
        fprintf(out, "    movl $0, %%eax\n");
    }
    gen_return(out);
}

/* An orbit variable's label, without the (%rip) where() adds. */
static void put_global_label(int v, FILE *out) {
    const char *w = where(v);
    fprintf(out, "%.*s", (int)(strlen(w) - strlen("(%rip)")), w);
}

/* A program with an Orbit: main starts every orbit (mx_orbits_start,
 * the hidden start cell), runs the program's main cell, frees the orbits'
 * texts and collections (mx_orbits_end), and returns main's exit code.
 * Every orbit variable has 8 bytes in .bss, which start as 0. */
static void gen_orbits(FILE *out) {
    fprintf(out, "\n    .globl main\n");
    fprintf(out, "main:\n");
    fprintf(out, "    pushq %%rbp\n");
    fprintf(out, "    movq %%rsp, %%rbp\n");
    if (args_used) {
        /* main(argc, argv): keep them for mx_args, which reads the
         * command line once the defaults are set (see gen_args_data). */
        fprintf(out, "    pushq %%rdi\n");
        fprintf(out, "    pushq %%rsi\n");
        fprintf(out, "    call mx_orbits_start\n");
        fprintf(out, "    movl -8(%%rbp), %%edi\n");
        fprintf(out, "    movq -16(%%rbp), %%rsi\n");
        fprintf(out, "    leaq .Largs(%%rip), %%rdx\n");
        fprintf(out, "    call mx_args@PLT\n");
    } else {
        fprintf(out, "    call mx_orbits_start\n");
    }
    fprintf(out, "    call mxc_main\n");
    fprintf(out, "    pushq %%rax\n");             /* the exit code */
    fprintf(out, "    subq $8, %%rsp\n");
    fprintf(out, "    call mx_orbits_end\n");
    fprintf(out, "    addq $8, %%rsp\n");
    fprintf(out, "    popq %%rax\n");
    fprintf(out, "    leave\n");
    fprintf(out, "    ret\n");

    fprintf(out, "\nmx_orbits_end:\n");
    fprintf(out, "    pushq %%rbp\n");
    fprintf(out, "    movq %%rsp, %%rbp\n");
    for (int v = global_base; v < global_base + global_count; v++) {
        if (is_heap(vars[v].type)) {
            fprintf(out, "    movq %s, %%rdi\n", where(v));
            fprintf(out, "    call mx_free@PLT\n");
        }
    }
    fprintf(out, "    leave\n");
    fprintf(out, "    ret\n");
}

/* The program's Args, for mx_args (runtime/args.c: MxArgs and MxOption,
 * which this layout must match): the description, the rest trail, the
 * cell that frees the orbits (so --help and mistakes can end the program
 * cleanly), and one record per option. The texts go in .rodata. */
static void gen_args_data(FILE *out) {
    if (!args_used) {
        return;
    }
    fprintf(out, "    .section .rodata\n");
    fprintf(out, ".Largs_about:\n    .string ");
    put_asm_string(args_about ? args_about : "", args_about ? (int)strlen(args_about) : 0, out);
    fprintf(out, "\n.Largs_rest_help:\n    .string ");
    put_asm_string(args_rest_help ? args_rest_help : "",
                   args_rest_help ? (int)strlen(args_rest_help) : 0, out);
    fprintf(out, "\n.Largs_rest_name:\n    .string ");
    if (args_rest >= 0) {
        put_asm_string(vars[args_rest].name.start, vars[args_rest].name.len, out);
    } else {
        put_asm_string("", 0, out);
    }
    fprintf(out, "\n");
    for (int i = 0; i < option_count; i++) {
        const char *texts[3] = { options[i].short_name, options[i].long_name, options[i].help };
        for (int k = 0; k < 3; k++) {
            fprintf(out, ".Largs_%d_%d:\n    .string ", i, k);
            put_asm_string(texts[k], (int)strlen(texts[k]), out);
            fprintf(out, "\n");
        }
    }
    fprintf(out, "    .data\n");
    fprintf(out, "    .p2align 3\n");
    fprintf(out, ".Largs:\n");
    fprintf(out, "    .quad .Largs_about\n");
    fprintf(out, "    .quad .Largs_rest_name\n");
    fprintf(out, "    .quad .Largs_rest_help\n");
    if (args_rest >= 0) {
        fprintf(out, "    .quad ");
        put_global_label(args_rest, out);
        fprintf(out, "\n");
    } else {
        fprintf(out, "    .quad 0\n");
    }
    fprintf(out, "    .quad mx_orbits_end\n");
    fprintf(out, "    .long %d\n", option_count);
    fprintf(out, "    .long 0\n");
    fprintf(out, "    .quad .Largs_options\n");
    fprintf(out, ".Largs_options:\n");
    for (int i = 0; i < option_count; i++) {
        Var v = vars[options[i].var];
        /* the kind: 0 flag, 1 num (bits 8 ... 64), 2 dec, 3 text */
        int kind = v.type == T_DEC ? 2 : v.type == T_TEXT ? 3 : v.bits == 1 ? 0 : 1;
        fprintf(out, "    .quad .Largs_%d_0\n", i);
        fprintf(out, "    .quad .Largs_%d_1\n", i);
        fprintf(out, "    .quad .Largs_%d_2\n", i);
        fprintf(out, "    .quad ");
        put_global_label(options[i].var, out);
        fprintf(out, "\n");
        fprintf(out, "    .long %d\n", kind);
        fprintf(out, "    .long %d\n", v.type == T_NUM64 ? 64 : v.bits);
    }
}

static void gen_orbit_data(FILE *out) {
    if (orbit_cell < 0) {
        return;
    }
    gen_args_data(out);
    fprintf(out, "    .bss\n");
    fprintf(out, "    .p2align 3\n");
    for (int v = global_base; v < global_base + global_count; v++) {
        if (vars[v].folded) {
            continue;
        }
        put_global_label(v, out);
        fprintf(out, ":\n    .zero 8\n");
    }
}

void generate(FILE *out) {
    fprintf(out, "    .text\n");
    for (int i = 0; i < func_count; i++) {
        if (funcs[i].external || (funcs[i].orbit_start && orbit_cell < 0)) {
            continue;                   /* a C function: linked in; or an
                                         * orbit with nothing to start */
        }
        if (i > 0) {
            fprintf(out, "\n");
        }
        current_func = i;
        generate_function(i, out);
    }
    if (orbit_cell >= 0) {
        gen_orbits(out);
    }

    if (uses_div_check) {
        gen_error_helper("mx_div_zero", out);
    }
    if (uses_shift_check) {
        gen_error_helper("mx_shift_negative", out);
    }

    /* The plain pieces of every "...", in the read-only data section. */
    if (uses_print || uses_print64 || part_count > 0 || uses_div_check ||
        uses_shift_check) {
        fprintf(out, "    .section .rodata\n");
    }
    if (uses_div_check) {
        fprintf(out, ".Lmx_div_zero_message:\n");
        fprintf(out, "    .string \"[RUNTIME ERROR - division by zero on ln %%d]\\n\"\n");
    }
    if (uses_shift_check) {
        fprintf(out, ".Lmx_shift_negative_message:\n");
        fprintf(out, "    .string \"[RUNTIME ERROR - shift by a negative number on ln %%d]\\n\"\n");
    }
    if (uses_print) {
        fprintf(out, ".Lprint_format:\n");
        fprintf(out, "    .string \"%%d\\n\"\n");
    }
    if (uses_print64) {
        fprintf(out, ".Lprint_format64:\n");
        fprintf(out, "    .string \"%%lld\\n\"\n");
    }
    for (int i = 0; i < part_count; i++) {
        if (parts[i].kind == PART_TEXT) {
            fprintf(out, ".Ltext_%d:\n    .string ", i);
            put_asm_string(parts[i].text, parts[i].len, out);
            fprintf(out, "\n");
        }
    }
    gen_orbit_data(out);
    /* Tell the linker this program doesn't need an executable stack. */
    fprintf(out, "    .section .note.GNU-stack,\"\",@progbits\n");
}
