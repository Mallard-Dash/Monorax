/* gen_unsigned.c: operators on u64s, and storing every number type.
 *
 * A u64 needs instructions of its own: its top bit is a value, not a
 * sign, so comparing, dividing, shifting right and checking for overflow
 * differ from an i64's (gen_binary64 in gen_math.c). The smaller unsigned
 * ints don't: they are worked out as i32s and i64s, which hold all their
 * values. Also the last step before a number is stored or passed on
 * (gen_settle): checking that it fits its type, and rounding a small
 * float. */

#include "monorax.h"

/* Node n as 64 bits in %rax, for an operator with a u64 on one side. With
 * `positive`, a negative number stops the program: a u64 can't be one. */
static void gen_operand(int n, int positive, FILE *out) {
    gen_expr(n, out);
    Type type = nodes[n].type;
    if (type == T_NUM) {
        fprintf(out, "    movslq %%eax, %%rax\n");
    }
    if (positive && type != T_UNUM64 &&
        !(nodes[n].kind == EXPR_NUMBER && nodes[n].value >= 0)) {
        fprintf(out, "    testq %%rax, %%rax\n");
        gen_overflow_jump("js", nodes[n].op.line, out);
    }
}

/* left in %rax and right in %rcx, compared as the numbers they are: a
 * negative one is below every u64. */
static void gen_compare_unsigned(Expr e, FILE *out) {
    static const char *ops[] = { "==", "!=", "<", ">", "<=", ">=" };
    static const char *set[] = { "sete", "setne", "setb", "seta", "setbe", "setae" };
    int left_signed = nodes[e.left].type != T_UNUM64;
    int right_signed = nodes[e.right].type != T_UNUM64;
    int op = 0;
    while (op < 5 && !is_text(e.op, ops[op])) {
        op++;
    }
    int id = label_count++;
    if (left_signed || right_signed) {
        int below = op == 1 || (left_signed ? op == 2 || op == 4 : op == 3 || op == 5);
        const char *side = left_signed ? "%rax" : "%rcx";
        fprintf(out, "    testq %s, %s\n", side, side);
        fprintf(out, "    jns .Lcompare_%d\n", id);
        fprintf(out, "    movl $%d, %%eax\n", below);
        fprintf(out, "    jmp .Lcompare_done_%d\n", id);
        fprintf(out, ".Lcompare_%d:\n", id);
    }
    fprintf(out, "    cmpq %%rcx, %%rax\n");
    fprintf(out, "    %s %%al\n", set[op]);
    fprintf(out, "    movzbl %%al, %%eax\n");
    if (left_signed || right_signed) {
        fprintf(out, ".Lcompare_done_%d:\n", id);
    }
}

/* %rax << %rcx or %rax >> %rcx. Shifting by 64 or more leaves 0, and a
 * negative count is a runtime error, as for the other ints. */
static void gen_shift_unsigned(Expr e, FILE *out) {
    int id = label_count++;
    if (nodes[e.right].type != T_UNUM64) {
        uses_shift_check = 1;
        fprintf(out, "    testq %%rcx, %%rcx\n");
        fprintf(out, "    jns .Lshift_ok_%d\n", id);
        fprintf(out, "    movl $%d, %%edi\n", e.op.line);
        fprintf(out, "    call .Lmx_shift_negative\n");
        fprintf(out, ".Lshift_ok_%d:\n", id);
    }
    fprintf(out, "    cmpq $63, %%rcx\n");
    fprintf(out, "    jbe .Lshift_do_%d\n", id);
    fprintf(out, "    movl $0, %%eax\n");
    fprintf(out, ".Lshift_do_%d:\n", id);       /* 0 shifted is still 0 */
    fprintf(out, "    %s %%cl, %%rax\n", is_text(e.op, "<<") ? "salq" : "shrq");
}

/* %rax ** %rcx: square-and-multiply, as in gen_binary64. mulq leaves the
 * upper half of its result in %rdx and sets the overflow flag when that
 * isn't 0. A negative exponent gives 1 for the base 1, else 0. */
static void gen_power_unsigned(Expr e, FILE *out) {
    int id = label_count++;
    fprintf(out, "    movq %%rax, %%r10\n");            /* %r10 = base   */
    fprintf(out, "    movl $1, %%eax\n");               /* %rax = result */
    fprintf(out, "    testq %%rcx, %%rcx\n");
    fprintf(out, "    jz .Lpow_done_%d\n", id);
    if (nodes[e.right].type != T_UNUM64) {
        fprintf(out, "    jns .Lpow_step_%d\n", id);
        fprintf(out, "    cmpq $1, %%r10\n");
        fprintf(out, "    sete %%al\n");
        fprintf(out, "    movzbl %%al, %%eax\n");
        fprintf(out, "    jmp .Lpow_done_%d\n", id);
    }
    fprintf(out, ".Lpow_step_%d:\n", id);
    fprintf(out, "    testq $1, %%rcx\n");
    fprintf(out, "    jz .Lpow_even_%d\n", id);
    fprintf(out, "    mulq %%r10\n");
    gen_overflow_jump("jo", e.op.line, out);
    fprintf(out, ".Lpow_even_%d:\n", id);
    fprintf(out, "    shrq $1, %%rcx\n");
    fprintf(out, "    jz .Lpow_done_%d\n", id);
    fprintf(out, "    movq %%rax, %%r11\n");
    fprintf(out, "    movq %%r10, %%rax\n");
    fprintf(out, "    mulq %%rax\n");
    gen_overflow_jump("jo", e.op.line, out);
    fprintf(out, "    movq %%rax, %%r10\n");
    fprintf(out, "    movq %%r11, %%rax\n");
    fprintf(out, "    jmp .Lpow_step_%d\n", id);
    fprintf(out, ".Lpow_done_%d:\n", id);
}

/* An operator with a u64 on at least one side (math_type says T_UNUM64).
 * Leaves the result in %rax, or 1 / 0 in %eax for a comparison. */
void gen_binary_unsigned(Expr e, FILE *out) {
    int by_bits = is_bitwise(e.op), compare = is_compare(e.op);
    int power = is_text(e.op, "**");
    int left_positive = !by_bits && !compare;
    int right_positive = left_positive && !power;
    if (left_first(e.left, e.right)) {          /* g + f(): see left_first */
        gen_operand(e.left, left_positive, out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_operand(e.right, right_positive, out);
        fprintf(out, "    movq %%rax, %%rcx\n");
        fprintf(out, "    popq %%rax\n");
        push_depth--;
    } else {
        gen_operand(e.right, right_positive, out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_operand(e.left, left_positive, out);
        fprintf(out, "    popq %%rcx\n");
        push_depth--;
    }
    if (compare) {
        gen_compare_unsigned(e, out);
    } else if (power) {
        gen_power_unsigned(e, out);
    } else if (is_text(e.op, "<<") || is_text(e.op, ">>")) {
        gen_shift_unsigned(e, out);
    } else if (by_bits) {
        fprintf(out, "    %s %%rcx, %%rax\n", is_text(e.op, "&") ? "andq"
                : is_text(e.op, "|") ? "orq" : "xorq");
    } else if (is_text(e.op, "+") || is_text(e.op, "-")) {
        fprintf(out, "    %s %%rcx, %%rax\n", is_text(e.op, "+") ? "addq" : "subq");
        gen_overflow_jump("jc", e.op.line, out);        /* past 2 ** 64, or below 0 */
    } else if (is_text(e.op, "*")) {
        fprintf(out, "    mulq %%rcx\n");
        gen_overflow_jump("jo", e.op.line, out);
    } else {                                            /* / and % */
        int id = label_count++;
        uses_div_check = 1;
        fprintf(out, "    testq %%rcx, %%rcx\n");
        fprintf(out, "    jne .Ldiv_ok_%d\n", id);
        fprintf(out, "    movl $%d, %%edi\n", e.op.line);
        fprintf(out, "    call .Lmx_div_zero\n");
        fprintf(out, ".Ldiv_ok_%d:\n", id);
        fprintf(out, "    xorl %%edx, %%edx\n");
        fprintf(out, "    divq %%rcx\n");
        if (is_text(e.op, "%")) {
            fprintf(out, "    movq %%rdx, %%rax\n");
        }
    }
}

/* ---------- turning numbers into and out of u64 ---------- */

/* The value of node n, of type `from`, becomes a u64 in %rax. */
void gen_to_unsigned(Type from, int n, FILE *out) {
    if (from == T_DEC) {
        fprintf(out, "    movl $%d, %%edi\n", nodes[n].op.line);
        gen_runtime_call("mx_dec_to_u64", out);
        return;
    }
    if (from == T_NUM) {
        fprintf(out, "    movslq %%eax, %%rax\n");
    }
    if (!may_wrap(n)) {
        fprintf(out, "    testq %%rax, %%rax\n");
        gen_overflow_jump("js", nodes[n].op.line, out);
    }
}

/* The u64 in %rax, the value of node n, becomes `to`: an i32 or i64 it must
 * fit in, or a float. cvtsi2sdq reads an i64, so a u64 past its top is
 * halved first (keeping the lowest bit, for the rounding) and doubled. */
void gen_from_unsigned(Type to, int n, FILE *out) {
    if (to == T_DEC) {
        int id = label_count++;
        fprintf(out, "    testq %%rax, %%rax\n");
        fprintf(out, "    js .Lbig_%d\n", id);
        fprintf(out, "    cvtsi2sdq %%rax, %%xmm0\n");
        fprintf(out, "    jmp .Lbig_done_%d\n", id);
        fprintf(out, ".Lbig_%d:\n", id);
        fprintf(out, "    movq %%rax, %%r10\n");
        fprintf(out, "    shrq $1, %%r10\n");
        fprintf(out, "    andl $1, %%eax\n");
        fprintf(out, "    orq %%r10, %%rax\n");
        fprintf(out, "    cvtsi2sdq %%rax, %%xmm0\n");
        fprintf(out, "    addsd %%xmm0, %%xmm0\n");
        fprintf(out, ".Lbig_done_%d:\n", id);
        return;
    }
    if (may_wrap(n)) {
        return;
    }
    fprintf(out, "    testq %%rax, %%rax\n");
    gen_overflow_jump("js", nodes[n].op.line, out);
    if (to == T_NUM) {
        gen_fits(32, n, out);
    }
}

/* ---------- storing ---------- */

/* The value of node n, just computed as `type`, is about to be stored in
 * (or passed as, or returned as) a number of `bits` bits: an int must fit,
 * or keeps the bits that do inside wrap(...); a small float is rounded. */
void gen_settle(Type type, int bits, int n, FILE *out) {
    if (type == T_DEC) {
        if (is_small_float(bits) &&
            !(nodes[n].kind == EXPR_NUMBER && nodes[n].bits == bits)) {
            fprintf(out, "    movl $%d, %%edi\n", bits);
            fprintf(out, "    movl $%d, %%esi\n", nodes[n].op.line);
            gen_runtime_call("mx_round_dec", out);
        }
        return;
    }
    if (bits == 8 || bits == 16 || bits == -8 || bits == -16 || bits == -32) {
        gen_fits(bits, n, out);
        gen_narrow(bits, out);
    }
}

/* Node n as an argument (or a shape's field) of a number type, in %rax: an
 * int as it is, a float's 64 bits. */
void gen_number_as(int n, Type type, int bits, FILE *out) {
    gen_as(n, type, out);
    gen_settle(type, bits, n, out);
    number_to_rax(type, out);
}

/* Node n as an element of a collection of type `coll`, for the runtime's
 * mx_*_any functions: gen_any, and for a number of any type its 64 bits. */
int gen_element(int n, Type coll, FILE *out) {
    if (ELEM_CODE(coll) == 0) {
        return gen_any(n, elem_type(coll), out);
    }
    gen_number_as(n, elem_type(coll), elem_bits(coll), out);
    if (elem_type(coll) == T_NUM) {
        fprintf(out, "    movslq %%eax, %%rax\n");
    }
    return 0;
}

/* The element of a collection of type `coll` just taken out, in %rax, goes
 * where gen_expr leaves a value of its type: a float in %xmm0. */
void gen_element_out(Type coll, FILE *out) {
    if (elem_type(coll) == T_DEC) {
        fprintf(out, "    movq %%rax, %%xmm0\n");
    }
}
