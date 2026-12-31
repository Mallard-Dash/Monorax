/* gen_math.c: arithmetic and conditions in assembly.
 *
 * The operands of an operator, conditions that jump (gen_branch), division
 * (with its checks, and by constants without idivl), and operators on
 * i64s and floats. */

#include "monorax.h"

/* / and %. idivl divides %edx:%eax by %ecx (cltd fills %edx with the sign
 * of %eax), leaving the quotient in %eax and the remainder in %edx. It
 * rounds toward zero and the remainder has the sign of the left side,
 * like C: -7 / 2 is -3, -7 % 3 is -1.
 *
 * idivl crashes the program in two cases, so those are checked first:
 * - dividing by 0: stop with a runtime error that names the line;
 * - -2147483648 / -1: the answer, 2147483648, doesn't fit in 32 bits.
 *   Dividing by -1 is the same as negating, so use negl instead (and the
 *   remainder is 0); like any result that doesn't fit, 2147483648 is a
 *   runtime error (gen_overflow_check). */
void gen_division(Expr e, FILE *out) {
    int id = label_count++;
    int is_div = is_text(e.op, "/");
    uses_div_check = 1;
    fprintf(out, "    testl %%ecx, %%ecx\n");
    fprintf(out, "    jne .Ldiv_ok_%d\n", id);
    fprintf(out, "    movl $%d, %%edi\n", e.op.line);
    fprintf(out, "    call .Lmx_div_zero\n");           /* doesn't return */
    fprintf(out, ".Ldiv_ok_%d:\n", id);
    fprintf(out, "    cmpl $-1, %%ecx\n");
    fprintf(out, "    jne .Ldiv_do_%d\n", id);
    if (is_div) {
        fprintf(out, "    negl %%eax\n");
        gen_overflow_check(e.op.line, out);
    } else {
        fprintf(out, "    movl $0, %%eax\n");
    }
    fprintf(out, "    jmp .Ldiv_done_%d\n", id);
    fprintf(out, ".Ldiv_do_%d:\n", id);
    fprintf(out, "    cltd\n");
    fprintf(out, "    idivl %%ecx\n");
    if (!is_div) {
        fprintf(out, "    movl %%edx, %%eax\n");
    }
    fprintf(out, ".Ldiv_done_%d:\n", id);
}

/* Hacker's Delight, 10-1: the magic number M and shift s for dividing a
 * signed 32-bit number by d (2 <= |d|): n / d is the high half of M * n,
 * corrected and shifted. Checked against real division for 40 million
 * pairs, divisors from -5000 to 5000 and both extremes included. */
static void magic_number(int d, int *magic, int *shift) {
    const unsigned two31 = 0x80000000u;
    unsigned ad = d < 0 ? 0u - (unsigned)d : (unsigned)d;
    unsigned t = two31 + ((unsigned)d >> 31);
    unsigned anc = t - 1 - t % ad;
    int p = 31;
    unsigned q1 = two31 / anc, r1 = two31 - q1 * anc;
    unsigned q2 = two31 / ad, r2 = two31 - q2 * ad, delta;
    do {
        p++;
        q1 *= 2;
        r1 *= 2;
        if (r1 >= anc) {
            q1++;
            r1 -= anc;
        }
        q2 *= 2;
        r2 *= 2;
        if (r2 >= ad) {
            q2++;
            r2 -= ad;
        }
        delta = ad - r2;
    } while (q1 < delta || (q1 == delta && r1 == 0));
    *magic = (int)(q2 + 1);
    if (d < 0) {
        *magic = -*magic;
    }
    *shift = p - 32;
}

/* %eax / d or %eax % d for a number d (not 0, 1 or -1), without idivl,
 * which takes 20-40 cycles: a multiplication and a few shifts and adds,
 * as C compilers do. Rounds toward zero, like idivl. */
void gen_divide_by_constant(int d, int remainder, FILE *out) {
    if (d > 1 && (d & (d - 1)) == 0) {
        /* d = 2 ** k: a shift. A negative n first gets d - 1 added, so
         * the shift rounds toward zero like idivl:
         *   q = (n + bias) >> k,  r = n - ((n + bias) & -d)
         * where bias = d - 1 for a negative n, else 0. */
        int k = 0;
        while ((1 << k) != d) {
            k++;
        }
        fprintf(out, "    movl %%eax, %%r10d\n");       /* n */
        fprintf(out, "    sarl $31, %%eax\n");          /* -1 or 0 */
        fprintf(out, "    shrl $%d, %%eax\n", 32 - k);  /* bias */
        fprintf(out, "    addl %%r10d, %%eax\n");
        if (remainder) {
            fprintf(out, "    andl $%d, %%eax\n", -d);
            fprintf(out, "    subl %%eax, %%r10d\n");
            fprintf(out, "    movl %%r10d, %%eax\n");
        } else {
            fprintf(out, "    sarl $%d, %%eax\n", k);
        }
        return;
    }
    int magic, shift;
    magic_number(d, &magic, &shift);
    fprintf(out, "    movl %%eax, %%r10d\n");           /* n */
    fprintf(out, "    movl $%d, %%ecx\n", magic);
    fprintf(out, "    imull %%ecx\n");                 /* %edx = (M * n) >> 32 */
    if (d > 0 && magic < 0) {
        fprintf(out, "    addl %%r10d, %%edx\n");
    }
    if (d < 0 && magic > 0) {
        fprintf(out, "    subl %%r10d, %%edx\n");
    }
    if (shift > 0) {
        fprintf(out, "    sarl $%d, %%edx\n", shift);
    }
    /* + 1 when the result is negative, to round toward zero */
    fprintf(out, "    movl %%%s, %%eax\n", d > 0 ? "r10d" : "edx");
    fprintf(out, "    shrl $31, %%eax\n");
    fprintf(out, "    addl %%eax, %%edx\n");           /* q */
    if (remainder) {
        fprintf(out, "    imull $%d, %%edx\n", d);
        fprintf(out, "    movl %%r10d, %%eax\n");
        fprintf(out, "    subl %%edx, %%eax\n");       /* n - q * d */
    } else {
        fprintf(out, "    movl %%edx, %%eax\n");
    }
}

/* .Lmx_div_zero(line %edi) and .Lmx_shift_negative(line %edi): print what
 * has been printed so far, then the runtime error (.L<name>_message) on
 * stderr, and end the program with exit code 1. It may be called in the
 * middle of an expression, with %rsp anywhere, so it first lines %rsp up
 * to 16 bytes itself; it never returns, so that's safe. */
void gen_error_helper(const char *name, FILE *out) {
    fprintf(out,
        "\n"
        ".L%s:\n"
        "    andq $-16, %%rsp\n"
        "    movl %%edi, %%ebx\n"                /* keep the line      */
        "    movl $0, %%edi\n"
        "    call fflush@PLT\n"                  /* fflush(NULL): all  */
        "    movl $2, %%edi\n"                   /* stderr             */
        "    leaq .L%s_message(%%rip), %%rsi\n"
        "    movl %%ebx, %%edx\n"
        "    movl $0, %%eax\n"
        "    call dprintf@PLT\n"
        "    movl $1, %%edi\n"
        "    call exit@PLT\n", name, name);
}

/* ---------- overflow ----------
 *
 * A whole-number result that doesn't fit its int stops the program with a
 * runtime error, instead of wrapping around without a word. After addl,
 * subl, imull and negl (and their q forms) the processor sets the
 * overflow flag when the signed result didn't fit; `jo` then jumps to a
 * stub for the line, .Lmx_overflow_ln<N>, which calls .Lmx_overflow. The
 * jump is almost never taken, so it costs about nothing. Storing into a
 * smaller int is checked the same way (gen_fits). Inside wrap(...)
 * (wrapping > 0) nothing is checked. */

int wrapping = 0;                       /* inside wrap(...)             */
static unsigned char *overflow_lines;   /* lines that have a stub       */
static int overflow_line_cap = 0;

/* A jump (jo, jne) to the overflow stub of `line`. */
static void jump_to_overflow(const char *jump, int line, FILE *out) {
    if (line >= overflow_line_cap) {
        int cap = line * 2 + 64;
        overflow_lines = realloc(overflow_lines, cap);
        if (overflow_lines == NULL) {
            perror("monorax");
            exit(1);
        }
        memset(overflow_lines + overflow_line_cap, 0, cap - overflow_line_cap);
        overflow_line_cap = cap;
    }
    overflow_lines[line] = 1;
    fprintf(out, "    %s .Lmx_overflow_ln%d\n", jump, line);
}

/* May node n's value wrap around? Inside wrap(...), or wrap(...) itself
 * where it is stored in a smaller int. */
int may_wrap(int n) {
    return wrapping > 0 || (n >= 0 && nodes[n].kind == EXPR_WRAP);
}

/* The same for any jump, unless this is inside wrap(...). */
void gen_overflow_jump(const char *jump, int line, FILE *out) {
    if (wrapping == 0) {
        jump_to_overflow(jump, line, out);
    }
}

/* After an add, sub, imul or neg: stop if the result didn't fit. */
void gen_overflow_check(int line, FILE *out) {
    if (wrapping == 0) {
        jump_to_overflow("jo", line, out);
    }
}

/* The value of node n, just computed, must fit in `bits` bits: an int in
 * %eax for 8 or 16 (-8 and -16: a u8 or u16), an i64 in %rax for 32 or -32
 * (and a whole number from a float, which cvttsd2si makes the smallest
 * i64 when it doesn't fit). */
void gen_fits(int bits, int n, FILE *out) {
    if (may_wrap(n)) {
        return;
    }
    int line = nodes[n].op.line;
    if (bits == 64) {                   /* from a float: cvttsd2si gave  */
        fprintf(out, "    cmpq $1, %%rax\n");   /* 1 << 63 if too big;  */
        jump_to_overflow("jo", line, out);      /* only it overflows -1 */
        return;
    }
    if (bits == 32) {
        fprintf(out, "    movslq %%eax, %%r10\n");
        fprintf(out, "    cmpq %%rax, %%r10\n");
    } else if (bits == -32) {           /* clears the upper half of %r10 */
        fprintf(out, "    movl %%eax, %%r10d\n");
        fprintf(out, "    cmpq %%rax, %%r10\n");
    } else {
        fprintf(out, "    mov%c%cl %%%s, %%r10d\n", bits < 0 ? 'z' : 's',
                abs(bits) == 8 ? 'b' : 'w', abs(bits) == 8 ? "al" : "ax");
        fprintf(out, "    cmpl %%eax, %%r10d\n");
    }
    jump_to_overflow("jne", line, out);
}

/* The stubs, one per line with a check, and .Lmx_overflow itself. */
void gen_overflow_helpers(FILE *out) {
    int any = 0;
    for (int line = 0; line < overflow_line_cap; line++) {
        if (overflow_lines[line]) {
            fprintf(out, ".Lmx_overflow_ln%d:\n", line);
            fprintf(out, "    movl $%d, %%edi\n", line);
            fprintf(out, "    jmp .Lmx_overflow\n");
            any = 1;
        }
    }
    if (any) {
        gen_error_helper("mx_overflow", out);
    }
}

/* Is the overflow helper (and its message) in the program? */
int uses_overflow_helper(void) {
    for (int line = 0; line < overflow_line_cap; line++) {
        if (overflow_lines[line]) {
            return 1;
        }
    }
    return 0;
}

/* & | ^ << >> on two ints (wide = 0: the left one in %eax, the right one
 * in `right`, see gen_operands) or two i64s (wide = 1: %rax and %rcx).
 * Leaves the result in %eax / %rax.
 *
 * Shifts work like the other operators on whole numbers, which wrap: bits
 * shifted out are gone, so shifting by the width or more gives 0 for <<,
 * and for >> (which keeps the sign, like Python) 0 or -1. The processor
 * would only use the lowest 5 or 6 bits of the count, so bigger counts are
 * handled here. A negative count is a runtime error. */
void gen_bitwise(Expr e, const char *right, int wide, FILE *out) {
    char q = wide ? 'q' : 'l';
    const char *acc = wide ? "%rax" : "%eax";
    if (is_text(e.op, "&") || is_text(e.op, "|") || is_text(e.op, "^")) {
        const char *name = is_text(e.op, "&") ? "and" : is_text(e.op, "|") ? "or" : "xor";
        fprintf(out, "    %s%c %s, %s\n", name, q, right, acc);
        return;
    }
    int width = wide ? 64 : 32;
    int is_left = is_text(e.op, "<<");
    const char *shift = is_left ? "sal" : "sar";
    if (nodes[e.right].kind == EXPR_NUMBER) {       /* x << 3 */
        long long k = nodes[e.right].value;         /* never negative */
        if (k < width) {
            fprintf(out, "    %s%c $%lld, %s\n", shift, q, k, acc);
        } else if (is_left) {
            fprintf(out, "    movl $0, %%eax\n");
        } else {
            fprintf(out, "    sar%c $%d, %s\n", q, width - 1, acc);
        }
        return;
    }
    if (!wide && strcmp(right, "%ecx") != 0) {
        fprintf(out, "    movl %s, %%ecx\n", right);
    }
    int id = label_count++;
    uses_shift_check = 1;
    fprintf(out, "    test%c %s, %s\n", q, wide ? "%rcx" : "%ecx", wide ? "%rcx" : "%ecx");
    fprintf(out, "    jns .Lshift_ok_%d\n", id);
    fprintf(out, "    movl $%d, %%edi\n", e.op.line);
    fprintf(out, "    call .Lmx_shift_negative\n");
    fprintf(out, ".Lshift_ok_%d:\n", id);
    fprintf(out, "    cmp%c $%d, %s\n", q, width - 1, wide ? "%rcx" : "%ecx");
    fprintf(out, "    jbe .Lshift_do_%d\n", id);
    if (is_left) {
        fprintf(out, "    movl $0, %%eax\n");
        fprintf(out, "    jmp .Lshift_done_%d\n", id);
    } else {
        fprintf(out, "    movl $%d, %%ecx\n", width - 1);
    }
    fprintf(out, ".Lshift_do_%d:\n", id);
    fprintf(out, "    %s%c %%cl, %s\n", shift, q, acc);
    fprintf(out, ".Lshift_done_%d:\n", id);
}

/* The two sides of an int operator: the left one in %eax, the right one in
 * `right`, an operand: "%ecx", or a number or variable used where it is
 * ($7, %ebx, -8(%rbp)), which saves pushing and popping it. The right side
 * is still worked out first, as it always was: a variable is only used in
 * place when the left side can't change it (only scan(x) can). */
void gen_operands(Expr e, char *right, FILE *out) {
    if (left_first(e.left, e.right)) {         /* g + f(): see left_first */
        gen_expr(e.left, out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_expr(e.right, out);
        fprintf(out, "    movl %%eax, %%ecx\n");
        fprintf(out, "    popq %%rax\n");
        push_depth--;
        strcpy(right, "%ecx");
        return;
    }
    if (simple_operand(e.right, right) &&
        !(nodes[e.right].kind == EXPR_VARIABLE && mentions(e.left, nodes[e.right].value))) {
        gen_expr(e.left, out);
        return;
    }
    char left[40];
    int left_simple = simple_operand(e.left, left);
    gen_expr(e.right, out);
    if (left_simple) {
        fprintf(out, "    movl %%eax, %%ecx\n");
        fprintf(out, "    movl %s, %%eax\n", left);
    } else {
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_expr(e.left, out);
        fprintf(out, "    popq %%rcx\n");
        push_depth--;
    }
    strcpy(right, "%ecx");
}

int is_compare(Token op) {
    static const char *ops[] = { "==", "!=", "<", ">", "<=", ">=" };
    for (int i = 0; i < 6; i++) {
        if (is_text(op, ops[i])) {
            return 1;
        }
    }
    return 0;
}

/* The jump for a comparison: the one taken when it holds, or (when
 * negated) when it doesn't. */
static const char *jump_for(Token op, int negated) {
    static const char *ops[] = { "==", "!=", "<", ">", "<=", ">=" };
    static const char *yes[] = { "je", "jne", "jl", "jg", "jle", "jge" };
    static const char *no[]  = { "jne", "je", "jge", "jle", "jg", "jl" };
    for (int i = 0; i < 6; i++) {
        if (is_text(op, ops[i])) {
            return negated ? no[i] : yes[i];
        }
    }
    return "jmp";
}

/* A condition (of if or chase): jump to label when it is true (when_true)
 * or when it is false. A comparison of ints becomes one compare and one
 * jump; &&, || and ! become jumps too, so a condition never makes a 1 or 0
 * first. Anything else is computed and tested. */
void gen_branch(int n, int when_true, const char *label, FILE *out) {
    Expr e = nodes[n];
    if (e.kind == EXPR_NUMBER) {
        if ((e.value != 0) == when_true) {
            fprintf(out, "    jmp %s\n", label);
        }
        return;
    }
    if (e.kind == EXPR_UNARY && is_text(e.op, "!")) {
        gen_branch(e.left, !when_true, label, out);
        return;
    }
    if (e.kind == EXPR_BINARY && (is_text(e.op, "&&") || is_text(e.op, "||"))) {
        int is_and = is_text(e.op, "&&");
        if (is_and != when_true) {
            /* a && b false: either is false; a || b true: either is true */
            gen_branch(e.left, when_true, label, out);
            gen_branch(e.right, when_true, label, out);
        } else {
            /* a && b true: a false skips, then b true; a || b false: a
             * true skips, then b false */
            char skip[32];
            snprintf(skip, sizeof skip, ".Lcond_skip_%d", label_count++);
            gen_branch(e.left, !when_true, skip, out);
            gen_branch(e.right, when_true, label, out);
            fprintf(out, "%s:\n", skip);
        }
        return;
    }
    if (e.kind == EXPR_BINARY && is_compare(e.op) && nodes[e.left].type == T_NUM &&
        nodes[e.right].type == T_NUM) {
        char right[40], left[40];
        if (nodes[e.left].kind == EXPR_VARIABLE && reg_of(nodes[e.left].value) >= 0 &&
            simple_operand(e.right, right) && simple_operand(e.left, left)) {
            /* n < 2 with n in %ebx: cmpl $2, %ebx */
            fprintf(out, "    cmpl %s, %s\n", right, left);
            fprintf(out, "    %s %s\n", jump_for(e.op, !when_true), label);
            return;
        }
        gen_operands(e, right, out);
        fprintf(out, "    cmpl %s, %%eax\n", right);
        fprintf(out, "    %s %s\n", jump_for(e.op, !when_true), label);
        return;
    }
    gen_expr(n, out);
    test_zero(e.type, out);
    fprintf(out, "    %s %s\n", when_true ? "jne" : "je", label);
}

/* An operator on two i64s, or on an i64 and an int: both are worked
 * out as 64 bits, the right one into %rcx, the left one into %rax. Like
 * the 32-bit code in gen_expr, but with the q (64-bit) instructions and
 * without its shortcuts. Leaves the result in %rax, or 1 / 0 in %eax for
 * a comparison. */
void gen_binary64(Expr e, FILE *out) {
    if (left_first(e.left, e.right)) {         /* g + f(): see left_first */
        gen_as(e.left, T_NUM64, out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_as(e.right, T_NUM64, out);
        fprintf(out, "    movq %%rax, %%rcx\n");
        fprintf(out, "    popq %%rax\n");
        push_depth--;
    } else {
        gen_as(e.right, T_NUM64, out);
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_as(e.left, T_NUM64, out);
        fprintf(out, "    popq %%rcx\n");
        push_depth--;
    }

    if (is_text(e.op, "+")) {
        fprintf(out, "    addq %%rcx, %%rax\n");
        gen_overflow_check(e.op.line, out);
    } else if (is_text(e.op, "-")) {
        fprintf(out, "    subq %%rcx, %%rax\n");
        gen_overflow_check(e.op.line, out);
    } else if (is_text(e.op, "*")) {
        fprintf(out, "    imulq %%rcx, %%rax\n");
        gen_overflow_check(e.op.line, out);
    } else if (is_text(e.op, "/") || is_text(e.op, "%")) {
        /* As gen_division: 0 is a runtime error, and -1 negates instead
         * of letting idivq crash on the smallest i64. */
        int id = label_count++;
        int is_div = is_text(e.op, "/");
        uses_div_check = 1;
        fprintf(out, "    testq %%rcx, %%rcx\n");
        fprintf(out, "    jne .Ldiv_ok_%d\n", id);
        fprintf(out, "    movl $%d, %%edi\n", e.op.line);
        fprintf(out, "    call .Lmx_div_zero\n");
        fprintf(out, ".Ldiv_ok_%d:\n", id);
        fprintf(out, "    cmpq $-1, %%rcx\n");
        fprintf(out, "    jne .Ldiv_do_%d\n", id);
        if (is_div) {
            fprintf(out, "    negq %%rax\n");
            gen_overflow_check(e.op.line, out);
        } else {
            fprintf(out, "    movl $0, %%eax\n");
        }
        fprintf(out, "    jmp .Ldiv_done_%d\n", id);
        fprintf(out, ".Ldiv_do_%d:\n", id);
        fprintf(out, "    cqto\n");
        fprintf(out, "    idivq %%rcx\n");
        if (!is_div) {
            fprintf(out, "    movq %%rdx, %%rax\n");
        }
        fprintf(out, ".Ldiv_done_%d:\n", id);
    } else if (is_bitwise(e.op)) {
        gen_bitwise(e, "%rcx", 1, out);
    } else if (is_text(e.op, "**")) {
        /* Square-and-multiply, as for 32 bits (see gen_expr). */
        int id = label_count++;
        fprintf(out, "    movq %%rax, %%rdx\n");       /* %rdx = base   */
        fprintf(out, "    movl $1, %%eax\n");          /* %rax = result */
        fprintf(out, "    testq %%rcx, %%rcx\n");
        fprintf(out, "    jge .Lpow_loop_%d\n", id);
        fprintf(out, "    cmpq $1, %%rdx\n");          /* negative exponent */
        fprintf(out, "    je .Lpow_done_%d\n", id);
        fprintf(out, "    cmpq $-1, %%rdx\n");
        fprintf(out, "    jne .Lpow_zero_%d\n", id);
        fprintf(out, "    testq $1, %%rcx\n");
        fprintf(out, "    jz .Lpow_done_%d\n", id);
        fprintf(out, "    movq $-1, %%rax\n");
        fprintf(out, "    jmp .Lpow_done_%d\n", id);
        fprintf(out, ".Lpow_zero_%d:\n", id);
        fprintf(out, "    movl $0, %%eax\n");
        fprintf(out, "    jmp .Lpow_done_%d\n", id);
        fprintf(out, ".Lpow_loop_%d:\n", id);
        fprintf(out, "    testq %%rcx, %%rcx\n");
        fprintf(out, "    jle .Lpow_done_%d\n", id);
        fprintf(out, ".Lpow_step_%d:\n", id);
        fprintf(out, "    testq $1, %%rcx\n");
        fprintf(out, "    jz .Lpow_even_%d\n", id);
        fprintf(out, "    imulq %%rdx, %%rax\n");
        gen_overflow_check(e.op.line, out);
        fprintf(out, ".Lpow_even_%d:\n", id);
        fprintf(out, "    shrq $1, %%rcx\n");
        fprintf(out, "    jz .Lpow_done_%d\n", id);
        fprintf(out, "    imulq %%rdx, %%rdx\n");
        gen_overflow_check(e.op.line, out);
        fprintf(out, "    jmp .Lpow_step_%d\n", id);
        fprintf(out, ".Lpow_done_%d:\n", id);
    } else {
        const char *set = "sete";
        if (is_text(e.op, "!=")) set = "setne";
        if (is_text(e.op, "<"))  set = "setl";
        if (is_text(e.op, ">"))  set = "setg";
        if (is_text(e.op, "<=")) set = "setle";
        if (is_text(e.op, ">=")) set = "setge";
        fprintf(out, "    cmpq %%rcx, %%rax\n");
        fprintf(out, "    %s %%al\n", set);
        fprintf(out, "    movzbl %%al, %%eax\n");
    }
}

/* An operator with a float on at least one side: both become floats, the
 * right one in %xmm1, the left one in %xmm0. Leaves the result in %xmm0,
 * or 1 / 0 in %eax for a comparison. Dividing by 0.0 is a runtime error,
 * as it is for ints (and in Python). */
void gen_binary_dec(Expr e, FILE *out) {
    if (left_first(e.left, e.right)) {         /* g + f(): see left_first */
        gen_as(e.left, T_DEC, out);
        fprintf(out, "    movq %%xmm0, %%rax\n");
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_as(e.right, T_DEC, out);
        fprintf(out, "    movq %%xmm0, %%xmm1\n");
        fprintf(out, "    popq %%rax\n");
        push_depth--;
        fprintf(out, "    movq %%rax, %%xmm0\n");
    } else {
        gen_as(e.right, T_DEC, out);
        fprintf(out, "    movq %%xmm0, %%rax\n");
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        gen_as(e.left, T_DEC, out);
        fprintf(out, "    popq %%rax\n");
        push_depth--;
        fprintf(out, "    movq %%rax, %%xmm1\n");
    }

    if (is_text(e.op, "/") || is_text(e.op, "%")) {
        int id = label_count++;
        uses_div_check = 1;
        fprintf(out, "    pxor %%xmm2, %%xmm2\n");
        fprintf(out, "    ucomisd %%xmm2, %%xmm1\n");
        fprintf(out, "    jne .Ldiv_ok_%d\n", id);
        fprintf(out, "    jp .Ldiv_ok_%d\n", id);         /* NaN isn't 0 */
        fprintf(out, "    movl $%d, %%edi\n", e.op.line);
        fprintf(out, "    call .Lmx_div_zero\n");
        fprintf(out, ".Ldiv_ok_%d:\n", id);
    }
    if (is_text(e.op, "+")) {
        fprintf(out, "    addsd %%xmm1, %%xmm0\n");
    } else if (is_text(e.op, "-")) {
        fprintf(out, "    subsd %%xmm1, %%xmm0\n");
    } else if (is_text(e.op, "*")) {
        fprintf(out, "    mulsd %%xmm1, %%xmm0\n");
    } else if (is_text(e.op, "/")) {
        fprintf(out, "    divsd %%xmm1, %%xmm0\n");
    } else if (is_text(e.op, "%")) {
        gen_runtime_call("mx_dec_mod", out);           /* C's fmod */
    } else if (is_text(e.op, "**")) {
        gen_runtime_call("mx_dec_pow", out);           /* C's pow  */
    } else {
        /* ucomisd sets the flags like an unsigned compare, and sets the
         * parity flag when either side is NaN (not a number), which makes
         * every comparison but != false. < and <= swap the sides, so all
         * four use seta / setae, which are false for NaN. */
        if (is_text(e.op, "==")) {
            fprintf(out, "    ucomisd %%xmm1, %%xmm0\n");
            fprintf(out, "    sete %%al\n");
            fprintf(out, "    setnp %%cl\n");
            fprintf(out, "    andb %%cl, %%al\n");
        } else if (is_text(e.op, "!=")) {
            fprintf(out, "    ucomisd %%xmm1, %%xmm0\n");
            fprintf(out, "    setne %%al\n");
            fprintf(out, "    setp %%cl\n");
            fprintf(out, "    orb %%cl, %%al\n");
        } else {
            int swap = is_text(e.op, "<") || is_text(e.op, "<=");
            int equal_too = is_text(e.op, "<=") || is_text(e.op, ">=");
            fprintf(out, "    ucomisd %s\n", swap ? "%xmm0, %xmm1" : "%xmm1, %xmm0");
            fprintf(out, "    %s %%al\n", equal_too ? "setae" : "seta");
        }
        fprintf(out, "    movzbl %%al, %%eax\n");
    }
}
