/* gen_loops.c: code for repeat loops.
 *
 * repeat i in a->b [by s] (gen_repeat) and repeat x in t / rev[t]
 * (gen_each), called from gen_stmt. chase is short enough to stay there. */

#include "monorax.h"

void gen_repeat(Stmt s, FILE *out) {
    /* repeat i in a->b by s: i, the end, the step size and the
     * direction each get a slot. a, b and s are computed once, before
     * the first round, and the direction is fixed then too. The loop
     * always runs at least once, since both ends are included:
     *
     *     i = a;  end = b;  size = |s| (1 without by, 1 if s is 0)
     *     up = (i <= end)
     * .Lrepeat_top_N:
     *     <body>
     * .Lrepeat_next_N:                    (skip jumps here)
     *     if up:   done if i >= end or end - i < size
     *              i = i + size
     *     else:    done if i <= end or i - end < size
     *              i = i - size
     *     jmp .Lrepeat_top_N
     * .Lrepeat_end_N:                     (stop jumps here)
     *
     * Checking the distance (as an unsigned number) before stepping
     * means i never goes past the end, so 0->2147483647 can't overflow
     * and loop forever. Checking i against the end first means a body
     * that moves i past the end still ends the loop. */
    int id = label_count++;
    char i_at[40], end_at[40], size_at[40], up_at[40];
    loc(s.var, i_at);
    loc(s.hidden, end_at);
    loc(s.hidden + 1, size_at);
    loc(s.hidden + 2, up_at);
    /* When both ends are numbers, the direction is known now: the
     * loop only needs the code for that one. Without by, the step is
     * 1, so "end - i < size" is the same as "i >= end" and the
     * distance check can go. */
    int known_up = -1;
    if (nodes[s.value].kind == EXPR_NUMBER && nodes[s.end].kind == EXPR_NUMBER) {
        known_up = nodes[s.value].value <= nodes[s.end].value;
    }

    gen_expr(s.value, out);
    fprintf(out, "    movl %%eax, %s\n", i_at);
    gen_expr(s.end, out);
    fprintf(out, "    movl %%eax, %s\n", end_at);
    if (s.by >= 0) {
        gen_expr(s.by, out);
        fprintf(out, "    movl %%eax, %%ecx\n");      /* size = |s| */
        fprintf(out, "    negl %%ecx\n");
        fprintf(out, "    cmovns %%ecx, %%eax\n");
        fprintf(out, "    cmpl $0, %%eax\n");         /* 0 counts as 1 */
        fprintf(out, "    jne .Lrepeat_size_%d\n", id);
        fprintf(out, "    movl $1, %%eax\n");
        fprintf(out, ".Lrepeat_size_%d:\n", id);
        fprintf(out, "    movl %%eax, %s\n", size_at);
    }
    if (known_up < 0) {
        fprintf(out, "    movl %s, %%eax\n", i_at);    /* up?  */
        fprintf(out, "    cmpl %s, %%eax\n", end_at);
        fprintf(out, "    setle %%al\n");
        fprintf(out, "    movzbl %%al, %%eax\n");
        fprintf(out, "    movl %%eax, %s\n", up_at);
    }

    fprintf(out, ".Lrepeat_top_%d:\n", id);
    loops[loop_count++] = (Loop){ id, "repeat", "next", owned_count, -1 };
    gen_block(s.body, out);
    loop_count--;
    fprintf(out, ".Lrepeat_next_%d:\n", id);
    if (reg_of(s.var) >= 0 && known_up == 1 && s.by < 0) {
        /* The usual repeat i in 1->n, with i in a register: compare and
         * step it where it is. */
        fprintf(out, "    cmpl %s, %s\n", end_at, i_at);
        fprintf(out, "    jge .Lrepeat_end_%d\n", id);
        fprintf(out, "    incl %s\n", i_at);
        fprintf(out, "    jmp .Lrepeat_top_%d\n", id);
        fprintf(out, ".Lrepeat_end_%d:\n", id);
        return;
    }
    fprintf(out, "    movl %s, %%eax\n", i_at);
    if (known_up < 0) {
        fprintf(out, "    cmpl $0, %s\n", up_at);
        fprintf(out, "    je .Lrepeat_down_%d\n", id);
    }
    if (known_up != 0) {                                 /* up   */
        fprintf(out, "    cmpl %s, %%eax\n", end_at);
        fprintf(out, "    jge .Lrepeat_end_%d\n", id);
        if (s.by >= 0) {
            fprintf(out, "    movl %s, %%edx\n", end_at);
            fprintf(out, "    subl %%eax, %%edx\n");     /* end - i */
            fprintf(out, "    cmpl %s, %%edx\n", size_at);
            fprintf(out, "    jb .Lrepeat_end_%d\n", id);
            fprintf(out, "    addl %s, %%eax\n", size_at);
        } else {
            fprintf(out, "    incl %%eax\n");
        }
        if (known_up < 0) {
            fprintf(out, "    jmp .Lrepeat_store_%d\n", id);
        }
    }
    if (known_up != 1) {                                 /* down */
        fprintf(out, ".Lrepeat_down_%d:\n", id);
        fprintf(out, "    cmpl %s, %%eax\n", end_at);
        fprintf(out, "    jle .Lrepeat_end_%d\n", id);
        if (s.by >= 0) {
            fprintf(out, "    movl %%eax, %%edx\n");
            fprintf(out, "    subl %s, %%edx\n", end_at); /* i - end */
            fprintf(out, "    cmpl %s, %%edx\n", size_at);
            fprintf(out, "    jb .Lrepeat_end_%d\n", id);
            fprintf(out, "    subl %s, %%eax\n", size_at);
        } else {
            fprintf(out, "    decl %%eax\n");
        }
    }
    fprintf(out, ".Lrepeat_store_%d:\n", id);
    fprintf(out, "    movl %%eax, %s\n", i_at);
    fprintf(out, "    jmp .Lrepeat_top_%d\n", id);
    fprintf(out, ".Lrepeat_end_%d:\n", id);
    return;
}

void gen_each(Stmt s, FILE *out) {
    /* repeat x in t: the runtime keeps a hidden position and hands
     * out one element per round (see mx_walk in runtime/collections.c). The
     * length is read again every round, so push and pull in the body
     * are safe; while the walk lasts, an atlas keeps every key in its
     * place, so pulling keys doesn't make the loop skip any.
     *
     *     mx_walk_start(t)
     *     pos = 0                         (rev: pos = 2147483647)
     * .Leach_top_N:
     *     done if !mx_walk(t, &pos, &x, rev)
     *     <body>
     * .Leach_next_N:                      (skip jumps here)
     *     jmp .Leach_top_N
     * .Leach_end_N:                       (stop jumps here)
     *     mx_walk_end(t)                  (return calls it too)   */
    int id = label_count++;
    Expr coll = nodes[s.value];
    int reversed = coll.kind == EXPR_REV;
    int t = reversed ? coll.left : coll.value;
    int pos = slot(s.hidden);

    if (coll.type == T_TEXT) {
        /* repeat c in t: c is the loop's own text, made before the
         * first round and freed after the last (stop jumps to the end
         * too; return frees it with the rest). Each round,
         * mx_walk_text puts the next character in it. */
        fprintf(out, "    movl $%d, %%edi\n", T_TEXT);
        fprintf(out, "    movl $0, %%esi\n");
        fprintf(out, "    movl $0, %%edx\n");
        gen_runtime_call("mx_new", out);
        fprintf(out, "    movq %%rax, %s\n", where(s.var));
        owned[owned_count++] = s.var;
        fprintf(out, "    movl $%d, %d(%%rbp)\n", reversed ? 2147483647 : 0, pos);
        fprintf(out, ".Leach_top_%d:\n", id);
        fprintf(out, "    movq %s, %%rdi\n", where(t));
        fprintf(out, "    leaq %d(%%rbp), %%rsi\n", pos);
        fprintf(out, "    movq %s, %%rdx\n", where(s.var));
        fprintf(out, "    movl $%d, %%ecx\n", reversed);
        gen_runtime_call("mx_walk_text", out);
        fprintf(out, "    cmpl $0, %%eax\n");
        fprintf(out, "    je .Leach_end_%d\n", id);
        loops[loop_count++] = (Loop){ id, "each", "next", owned_count, -1 };
        gen_block(s.body, out);
        loop_count--;
        fprintf(out, ".Leach_next_%d:\n", id);
        fprintf(out, "    jmp .Leach_top_%d\n", id);
        fprintf(out, ".Leach_end_%d:\n", id);
        fprintf(out, "    movq %s, %%rdi\n", where(s.var));
        gen_runtime_call("mx_free", out);
        owned_count--;
        return;
    }

    if (coll.type == T_SCROLL) {
        /* repeat line in s: line is the loop's own text, and each round
         * mx_scroll_walk reads the file's next line into it (from where
         * the last read stopped), until the end of the file. */
        fprintf(out, "    movl $%d, %%edi\n", T_TEXT);
        fprintf(out, "    movl $0, %%esi\n");
        fprintf(out, "    movl $0, %%edx\n");
        gen_runtime_call("mx_new", out);
        fprintf(out, "    movq %%rax, %s\n", where(s.var));
        owned[owned_count++] = s.var;
        fprintf(out, ".Leach_top_%d:\n", id);
        gen_load_collection(t, "rdi", out);
        fprintf(out, "    movq %s, %%rsi\n", where(s.var));
        fprintf(out, "    movl $%d, %%edx\n", s.name.line);
        gen_runtime_call("mx_scroll_walk", out);
        fprintf(out, "    cmpl $0, %%eax\n");
        fprintf(out, "    je .Leach_end_%d\n", id);
        loops[loop_count++] = (Loop){ id, "each", "next", owned_count, -1 };
        gen_block(s.body, out);
        loop_count--;
        fprintf(out, ".Leach_next_%d:\n", id);
        fprintf(out, "    jmp .Leach_top_%d\n", id);
        fprintf(out, ".Leach_end_%d:\n", id);
        fprintf(out, "    movq %s, %%rdi\n", where(s.var));
        gen_runtime_call("mx_free", out);
        owned_count--;
        return;
    }

    if (s.type == T_TEXT) {
        /* repeat x in a trail(text) (or the text keys of an atlas): as
         * for the characters of a text, x is the loop's own text, and
         * mx_walk_any puts a copy of the next element in it. */
        fprintf(out, "    movl $%d, %%edi\n", T_TEXT);
        fprintf(out, "    movl $0, %%esi\n");
        fprintf(out, "    movl $0, %%edx\n");
        gen_runtime_call("mx_new", out);
        fprintf(out, "    movq %%rax, %s\n", where(s.var));
        owned[owned_count++] = s.var;
        gen_load_collection(t, "rdi", out);
        gen_runtime_call("mx_walk_start", out);
        fprintf(out, "    movl $%d, %d(%%rbp)\n", reversed ? 2147483647 : 0, pos);
        fprintf(out, ".Leach_top_%d:\n", id);
        gen_load_collection(t, "rdi", out);
        fprintf(out, "    leaq %d(%%rbp), %%rsi\n", pos);
        fprintf(out, "    movq %s, %%rdx\n", where(s.var));
        fprintf(out, "    movl $%d, %%ecx\n", reversed);
        gen_runtime_call("mx_walk_any", out);
        fprintf(out, "    cmpl $0, %%eax\n");
        fprintf(out, "    je .Leach_end_%d\n", id);
        loops[loop_count++] = (Loop){ id, "each", "next", owned_count, t };
        gen_block(s.body, out);
        loop_count--;
        fprintf(out, ".Leach_next_%d:\n", id);
        fprintf(out, "    jmp .Leach_top_%d\n", id);
        fprintf(out, ".Leach_end_%d:\n", id);
        gen_load_collection(t, "rdi", out);
        gen_runtime_call("mx_walk_end", out);
        fprintf(out, "    movq %s, %%rdi\n", where(s.var));
        gen_runtime_call("mx_free", out);
        owned_count--;
        return;
    }

    /* repeat x in t of nums, or of shapes: x is then the element itself
     * (mx_walk_shape gives its address), shared with t. */
    gen_load_collection(t, "rdi", out);
    gen_runtime_call("mx_walk_start", out);
    fprintf(out, "    movl $%d, %d(%%rbp)\n", reversed ? 2147483647 : 0, pos);
    fprintf(out, ".Leach_top_%d:\n", id);
    gen_load_collection(t, "rdi", out);
    fprintf(out, "    leaq %d(%%rbp), %%rsi\n", pos);
    fprintf(out, "    leaq %s, %%rdx\n", where(s.var));
    fprintf(out, "    movl $%d, %%ecx\n", reversed);
    gen_runtime_call(IS_SHAPE(s.type) ? "mx_walk_shape" : "mx_walk", out);
    fprintf(out, "    cmpl $0, %%eax\n");
    fprintf(out, "    je .Leach_end_%d\n", id);
    loops[loop_count++] = (Loop){ id, "each", "next", owned_count, t };
    gen_block(s.body, out);
    loop_count--;
    fprintf(out, ".Leach_next_%d:\n", id);
    fprintf(out, "    jmp .Leach_top_%d\n", id);
    fprintf(out, ".Leach_end_%d:\n", id);
    gen_load_collection(t, "rdi", out);
    gen_runtime_call("mx_walk_end", out);
    return;
}
