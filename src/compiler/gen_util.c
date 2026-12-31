/* gen_util.c: building blocks for the code generator.
 *
 * Where variables are (stack slots and registers), turning numbers of one
 * type into another (convert, gen_as, store_number), calling the runtime,
 * and making, printing and freeing collections. */

#include "monorax.h"

/* ---------- code generation: x86-64 assembly (GNU as, AT&T syntax) ---------- */

int label_count = 0;   /* keeps jump labels unique */

int uses_print = 0;    /* does the program need printf's format? */

int uses_print64 = 0;  /* ... the one for an i64?             */

int uses_print_unsigned = 0;    /* ... the one for a u64?     */

/* Write text as an assembler string: quotes, backslashes and characters
 * that can't be typed are written as escapes. */
void put_asm_string(const char *text, int len, FILE *out) {
    fputc('"', out);
    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c == '"' || c == '\\') {
            fprintf(out, "\\%c", c);
        } else if (c == '\n') {
            fprintf(out, "\\n");
        } else if (c == '\t') {
            fprintf(out, "\\t");
        } else if (c < 32 || c >= 127) {
            fprintf(out, "\\%03o", c);
        } else {
            fputc(c, out);
        }
    }
    fputc('"', out);
}

/* How many 8-byte values gen_expr has pushed and not yet popped. A call
 * needs %rsp to be a multiple of 16; at the start of a statement it is
 * (see generate_function), so an odd count here means it is 8 off. */
int push_depth = 0;

/* The loops the code being generated is inside, innermost last. stop
 * jumps to the end label of the innermost one, skip to its "next round"
 * label. */
int loop_count = 0;     /* how many of loops[] are in use */

/* The registers that carry arguments 1 to 6 in the x86-64 C calling
 * convention, as 64-bit and 32-bit names. */
const char *ARG_REGS64[ARG_REG_COUNT] = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };

const char *ARG_REGS32[ARG_REG_COUNT] = { "edi", "esi", "edx", "ecx", "r8d", "r9d" };

/* A cell's name in the assembly. main keeps its name, because the C
 * library starts the program there. Every other cell gets "mxc_" in front,
 * so a cell named printf or abs can't clash with the C library, and a
 * cell named get or free can't clash with the runtime library, whose
 * functions all start with "mx_" (mx_get, mx_free, ...). */
/*
 * A cell of a fetched file is "mxc_<file>.<cell>" (mxc_math.abs): the
 * assembler allows a dot in a name and Monorax doesn't, so it can never
 * clash with a cell of the program's own file. */
void put_func_name(int f, FILE *out) {
    Function *fn = &funcs[f];
    if (fn->orbit_start) {
        fprintf(out, "mx_orbits_start");
    } else if (fn->module == 0 && is_text(fn->name, "main")) {
        /* With orbits, main is a wrapper that starts them (generate). */
        fprintf(out, orbit_cell >= 0 ? "mxc_main" : "main");
    } else if (fn->module == 0) {
        fprintf(out, "mxc_%.*s", fn->name.len, fn->name.start);
    } else {
        fprintf(out, "mxc_%s.%.*s", modules[fn->module].name, fn->name.len, fn->name.start);
    }
}

/* Emit code that leaves the value of node n in %eax.
 *
 * For a binary operator: compute the right side and push it on the stack,
 * compute the left side into %eax, then pop the right side into %ecx.
 * The stack keeps the right side safe while the left side uses %eax and
 * %ecx for its own work. All math is 32-bit and wraps around on overflow. */
int uses_div_check = 0;    /* does it need .Lmx_div_zero? */
int uses_shift_check = 0;  /* does it need .Lmx_shift_negative? */

/* The stack slot of variable v. */
int slot(int v) {
    return -8 * (v + 1);
}

/* Where variable v is, as an operand: its stack slot ("-8(%rbp)"), or for
 * an orbit variable its place in the data section ("mxo_score(%rip)",
 * "mxo_math.PI(%rip)" for a fetched file's). A few results stay valid at
 * once, so one fprintf can use where() twice. */
const char *where(int v) {
    static char buffers[4][160];
    static int next = 0;
    char *buf = buffers[next];
    next = (next + 1) % 4;
    if (is_path(v)) {
        path_where(v, buf, sizeof buffers[0]);  /* a field (gen_shape.c) */
    } else if (!is_global(v)) {
        snprintf(buf, sizeof buffers[0], "%d(%%rbp)", slot(v));
    } else if (vars[v].module == 0) {
        snprintf(buf, sizeof buffers[0], "mxo_%.*s(%%rip)", vars[v].name.len, vars[v].name.start);
    } else {
        snprintf(buf, sizeof buffers[0], "mxo_%s.%.*s(%%rip)", modules[vars[v].module].name,
                 vars[v].name.len, vars[v].name.start);
    }
    return buf;
}

const char *VAR_REGS64[MAX_REGS] = { "rbx", "r12", "r13", "r14", "r15" };

static const char *VAR_REGS32[MAX_REGS] = { "ebx", "r12d", "r13d", "r14d", "r15d" };

int reg_of(int v) {
    Function *f = &funcs[current_func];
    for (int k = 0; k < f->reg_count; k++) {
        if (f->regs[k] == v) {
            return k;
        }
    }
    return -1;
}

/* Where register k is saved while the cell runs: below its variables. */
int save_slot(int k) {
    return -8 * (funcs[current_func].frame_vars + 1 + k);
}

/* Where int variable v is, as an operand: "%ebx", or "-8(%rbp)". */
void loc(int v, char *buf) {
    int r = reg_of(v);
    if (r >= 0) {
        sprintf(buf, "%%%s", VAR_REGS32[r]);
    } else {
        sprintf(buf, "%s", where(v));
    }
}

/* A number or an int variable can be used by an instruction as it is
 * ($7, %ebx, -8(%rbp)), without computing it into a register first. Gives
 * 1 and the operand in buf for one of those. */
int simple_operand(int n, char *buf) {
    Expr e = nodes[n];
    if (e.kind == EXPR_NUMBER && e.type == T_NUM) {
        sprintf(buf, "$%lld", e.value);
        return 1;
    }
    if (e.kind == EXPR_VARIABLE && e.type == T_NUM && !is_path((int)e.value)) {
        loc(e.value, buf);
        return 1;
    }
    return 0;
}

/* ---------- numbers of different types ----------
 *
 * gen_expr leaves a value where its type says: an int in %eax, an i64/u64 in
 * %rax, a float in %xmm0 (a text or collection's address in %rax). */

/* Turn the value of node n, just computed as type `from`, into type `to`.
 * An i64 becomes an int by keeping its lowest 32 bits, which %eax
 * already is, after checking that it fits (gen_fits); so does a float, whose
 * decimals are dropped. */
static void convert(Type from, Type to, int n, FILE *out) {
    if (from == to) {
        return;
    }
    if (to == T_UNUM64) {
        gen_to_unsigned(from, n, out);
    } else if (from == T_UNUM64) {
        gen_from_unsigned(to, n, out);
    } else if (to == T_NUM && from == T_NUM64) {
        gen_fits(32, n, out);
    } else if (to == T_NUM64 && from == T_NUM) {
        fprintf(out, "    movslq %%eax, %%rax\n");
    } else if (to == T_DEC && from == T_NUM) {
        fprintf(out, "    cvtsi2sdl %%eax, %%xmm0\n");
    } else if (to == T_DEC && from == T_NUM64) {
        fprintf(out, "    cvtsi2sdq %%rax, %%xmm0\n");
    } else if (is_int(to) && from == T_DEC) {
        /* i32(d): drop the decimals, rounding toward zero */
        fprintf(out, "    cvttsd2si %%xmm0, %%rax\n");
        gen_fits(64, n, out);
        if (to == T_NUM) {
            gen_fits(32, n, out);
        }
    }
}

/* Compute node n as a value of type `to`. */
void gen_as(int n, Type to, FILE *out) {
    gen_expr(n, out);
    convert(nodes[n].type, to, n, out);
}

/* The number just computed as `type`, put in %rax to be pushed or passed
 * to a cell: a float's 64 bits are moved over from %xmm0 as they are. */
void number_to_rax(Type type, FILE *out) {
    if (type == T_DEC) {
        fprintf(out, "    movq %%xmm0, %%rax\n");
    }
}

/* An i8 or i16 keeps only its lowest 8 or 16 bits, sign-extended
 * back to 32 so it reads like any int. A u8 or u16 gets zeros in front, and
 * so does a u32 (in %rax). */
void gen_narrow(int bits, FILE *out) {
    if (bits == 8) {
        fprintf(out, "    movsbl %%al, %%eax\n");
    } else if (bits == 16) {
        fprintf(out, "    movswl %%ax, %%eax\n");
    } else if (bits == -8) {
        fprintf(out, "    movzbl %%al, %%eax\n");
    } else if (bits == -16) {
        fprintf(out, "    movzwl %%ax, %%eax\n");
    } else if (bits == -32) {
        fprintf(out, "    movl %%eax, %%eax\n");
    }
}

/* Store the value of node `value`, just computed (as `type`), in number
 * variable v, checked or rounded to its width first (gen_settle). */
void store_number(int v, Type type, int bits, int value, FILE *out) {
    gen_settle(type, bits, value, out);
    if (type == T_DEC) {
        fprintf(out, "    movsd %%xmm0, %s\n", where(v));
    } else if (type != T_NUM) {
        fprintf(out, "    movq %%rax, %s\n", where(v));
    } else {
        char where[40];
        loc(v, where);
        fprintf(out, "    movl %%eax, %s\n", where);
    }
}

/* Is the value just computed (as `type`) zero? Sets the flags for je/jne. */
void test_zero(Type type, FILE *out) {
    if (type != T_NUM) {
        fprintf(out, "    testq %%rax, %%rax\n");
    } else {
        fprintf(out, "    testl %%eax, %%eax\n");
    }
}

/* Call a function of the runtime library (src/runtime/). Its arguments are
 * already in the argument registers. Like gen_call, keep %rsp a multiple
 * of 16 when values are pushed in the middle of an expression. */
void gen_runtime_call(const char *name, FILE *out) {
    int misaligned = push_depth % 2 != 0;
    if (misaligned) {
        fprintf(out, "    subq $8, %%rsp\n");
    }
    fprintf(out, "    call %s@PLT\n", name);
    if (misaligned) {
        fprintf(out, "    addq $8, %%rsp\n");
    }
}

/* Load collection variable v's address into a register. */
void gen_load_collection(int v, const char *reg, FILE *out) {
    fprintf(out, "    movq %s, %%%s\n", where(v), reg);
}

/* Leave a new collection of `kind` in %rax that nobody else uses yet, made
 * from node n: a [...] is built, a cell's result is taken over, and a
 * variable (or rev[variable]) is copied. The code using it becomes its
 * owner and must free it or hand it on. */
/* A key or value for the runtime's mx_*_any functions (runtime/colltext.c):
 * node n as a 64-bit value in %rax, an int or a text's address. Gives 1
 * when it is a temporary text the runtime may take over (or must free). */
int gen_any(int n, Type kind, FILE *out) {
    if (kind == T_TEXT) {
        return gen_text(n, out);
    }
    if (IS_SHAPE(kind)) {
        return gen_shape(n, out);
    }
    gen_num32(n, out);
    return 0;
}

/* The same, when `later` says that something worked out after it, but
 * before it is used, calls a cell. That cell may change the variable n
 * reads, or free the element it is in (g[0].name == f(), with f pulling
 * from g), so a copy is taken. */
int gen_kept(int n, Type kind, int later, FILE *out) {
    if (!later || nodes[n].kind != EXPR_VARIABLE || !may_change(n) ||
        !(kind == T_TEXT || IS_SHAPE(kind))) {
        return gen_any(n, kind, out);
    }
    gen_load_collection((int)nodes[n].value, "rdi", out);
    gen_runtime_call(kind == T_TEXT ? "mx_text_copy" : "mx_shape_copy", out);
    return 1;
}

/* Node n, an int or i64, as an int in %eax for a collection, which holds
 * i32s (an element, a key or an index): an i64 must fit. */
void gen_num32(int n, FILE *out) {
    gen_as(n, T_NUM, out);
}

void gen_new_collection(int n, Type kind, FILE *out) {
    Expr e = nodes[n];
    if (e.kind == EXPR_VARIABLE || e.kind == EXPR_REV) {
        gen_load_collection(e.kind == EXPR_REV ? e.left : e.value, "rdi", out);
        fprintf(out, "    movl $%d, %%esi\n", RUNTIME_KIND(kind));
        fprintf(out, "    movl $%d, %%edx\n", e.kind == EXPR_REV);
        gen_runtime_call("mx_copy", out);
        return;
    }
    if (is_fresh(n)) {
        gen_fresh(n, out);
        fprintf(out, "    movq %%rax, %%rdi\n");
        fprintf(out, "    movl $%d, %%esi\n", RUNTIME_KIND(kind));
        gen_runtime_call("mx_take", out);
        return;
    }
    /* A [...]: make it empty, keep its address in a hidden slot while the
     * elements are computed (they may call cells), and add them one by
     * one: push for an array or trail, set (key, value) for an atlas. */
    int hidden = e.value;
    fprintf(out, "    movl $%d, %%edi\n", RUNTIME_KIND(kind));
    fprintf(out, "    movl $0, %%esi\n");
    fprintf(out, "    movl $%d, %%edx\n", e.op.line);
    gen_runtime_call("mx_new", out);
    gen_shapes_of(kind, out);
    fprintf(out, "    movq %%rax, %d(%%rbp)\n", slot(hidden));
    Type held = kind;                   /* texts or numbers, keys and values */
    for (int i = 0; i < e.right; i++) {
        if (BASE(kind) == T_ATLAS && (held & ANY_FLAGS)) {
            int key_temp = gen_kept(args[e.left + 2 * i], key_type(held),
                                    has_call(args[e.left + 2 * i + 1]), out);
            fprintf(out, "    pushq %%rax\n");
            push_depth++;
            int value_temp = gen_element(args[e.left + 2 * i + 1], held, out);
            fprintf(out, "    movq %%rax, %%rdx\n");
            fprintf(out, "    popq %%rsi\n");
            push_depth--;
            fprintf(out, "    movl $%d, %%ecx\n", key_temp | value_temp << 1);
            fprintf(out, "    movl $%d, %%r8d\n", e.op.line);
            gen_load_collection(hidden, "rdi", out);
            gen_runtime_call("mx_set_any", out);
        } else if (held & VALUE_FLAGS) {
            int temp = gen_element(args[e.left + i], held, out);
            fprintf(out, "    movq %%rax, %%rsi\n");
            fprintf(out, "    movl $%d, %%edx\n", temp);
            gen_load_collection(hidden, "rdi", out);
            gen_runtime_call("mx_push_any", out);
        } else if (BASE(kind) == T_ATLAS) {
            gen_num32(args[e.left + 2 * i], out);             /* key   */
            fprintf(out, "    pushq %%rax\n");
            push_depth++;
            gen_num32(args[e.left + 2 * i + 1], out);         /* value */
            fprintf(out, "    movl %%eax, %%edx\n");
            fprintf(out, "    popq %%rsi\n");
            push_depth--;
            fprintf(out, "    movl $%d, %%ecx\n", e.op.line);
            gen_load_collection(hidden, "rdi", out);
            gen_runtime_call("mx_set", out);
        } else {
            gen_num32(args[e.left + i], out);
            fprintf(out, "    movl %%eax, %%esi\n");
            gen_load_collection(hidden, "rdi", out);
            gen_runtime_call("mx_push", out);
        }
    }
    /* The array was built by pushing; now it gets its own label. */
    gen_load_collection(hidden, "rax", out);
    if (BASE(kind) == T_ARRAY) {
        fprintf(out, "    movq %%rax, %%rdi\n");
        fprintf(out, "    movl $%d, %%esi\n", RUNTIME_KIND(kind));
        gen_runtime_call("mx_take", out);
    }
}

/* Print a collection (a variable, rev[variable] or a cell's result) with
 * the options of ${...}, without a line break. */
void gen_print_collection(int n, int base, int width, int zero_pad,
                                 FILE *out) {
    Expr e = nodes[n];
    int free_after = 0;
    if (is_fresh(n)) {
        gen_fresh(n, out);
        fprintf(out, "    movq %%rax, %%rdi\n");
        free_after = 1;
    } else {
        gen_load_collection(e.kind == EXPR_REV ? e.left : e.value, "rdi", out);
    }
    fprintf(out, "    movl $%d, %%esi\n", e.kind == EXPR_REV);
    fprintf(out, "    movl $%d, %%edx\n", base);
    fprintf(out, "    movl $%d, %%ecx\n", width);
    fprintf(out, "    movl $%d, %%r8d\n", zero_pad);
    fprintf(out, "    movl $%d, %%r9d\n", free_after);
    gen_runtime_call("mx_print", out);
}

/* Free the collections made since owned_count was `height`, newest first,
 * except variable `except` (-1 for none). The registers are free to use:
 * this runs between statements. */
void gen_free_owned(int height, int except, FILE *out) {
    for (int i = owned_count - 1; i >= height; i--) {
        if (owned[i] == except) {
            continue;
        }
        gen_load_collection(owned[i], "rdi", out);
        gen_runtime_call("mx_free", out);
    }
}

/* With @memory trace, the program always knows which line it is on, and in
 * which cell (runtime/trace.c). gen_trace_line says so before a statement;
 * gen_trace_again after a call, because the cell called said its own. Both
 * change only %r11, which is free there. */
static int traced_line;

void gen_trace_line(int line, FILE *out) {
    traced_line = line;
    gen_trace_again(out);
}

void gen_trace_again(FILE *out) {
    if (!trace_memory) {
        return;
    }
    fprintf(out, "    movl $%d, mx_trace_line(%%rip)\n", traced_line);
    fprintf(out, "    leaq .Lcell_name_%d(%%rip), %%r11\n", current_func);
    fprintf(out, "    movq %%r11, mx_trace_cell(%%rip)\n");
}
