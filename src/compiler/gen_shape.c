/* gen_shape.c: code for shapes.
 *
 * Where a field is (path_where, for where() in gen_util.c), making a
 * shape (Enemy(...), or an empty one), a shape's address for the code
 * that uses it (gen_shape), comparing two (==), and the shape tables the
 * runtime reads (gen_shape_data: the MxShapeInfo and MxField of
 * runtime.h). A shape's field k is at 16 + 8 * k from its address. */

#include "monorax.h"

/* The file being written, for path_where (where() writes no code of its
 * own for a variable, but a field needs a few loads first). */
FILE *gen_out;

static int field_offset(int k) {
    return 16 + 8 * k;
}

/* The code that finds the place of field (path) v, written right before
 * the instruction that uses it: buf gets the operand, like 24(%r11).
 *
 * Fields only (e.pos.x): a few loads into %r11, which nothing else uses.
 * Through an element (t[i].x): the key is worked out and mx_place finds
 * the element, which may call into the runtime, so every register that
 * may hold a value right now is saved around it first. */
void path_where(int v, char *buf, size_t size) {
    FILE *out = gen_out;
    Var p = vars[v];
    int *step = &steps[p.step];
    int fields_only = 1;
    for (int i = 0; i < p.step_count; i++) {
        fields_only &= step[3 * i] >= 0;
    }
    if (fields_only) {
        fprintf(out, "    movq %s, %%r11\n", where(p.root));
        for (int i = 0; i < p.step_count - 1; i++) {
            fprintf(out, "    movq %d(%%r11), %%r11\n", field_offset(step[3 * i]));
        }
        snprintf(buf, size, "%d(%%r11)", field_offset(step[3 * (p.step_count - 1)]));
        return;
    }
    static const char *SAVED[] = { "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9" };
    for (int i = 0; i < 7; i++) {
        fprintf(out, "    pushq %%%s\n", SAVED[i]);
    }
    fprintf(out, "    subq $16, %%rsp\n");
    fprintf(out, "    movsd %%xmm0, (%%rsp)\n");
    fprintf(out, "    movsd %%xmm1, 8(%%rsp)\n");
    push_depth += 9;
    fprintf(out, "    movq %s, %%rax\n", where(p.root));
    for (int i = 0; i < p.step_count; i++) {
        int field = step[3 * i], key = step[3 * i + 1];
        Type from = (Type)step[3 * i + 2];
        int last = i == p.step_count - 1;
        if (field >= 0) {
            fprintf(out, "    %s %d(%%rax), %%rax\n", last ? "leaq" : "movq", field_offset(field));
            continue;
        }
        fprintf(out, "    pushq %%rax\n");
        push_depth++;
        int temp = gen_any(key, key_type(from), out);
        fprintf(out, "    movq %%rax, %%rsi\n");
        fprintf(out, "    popq %%rdi\n");
        push_depth--;
        fprintf(out, "    movl $%d, %%edx\n", temp);
        fprintf(out, "    movl $%d, %%ecx\n", nodes[key].op.line);
        gen_runtime_call("mx_place", out);
        if (!last) {
            fprintf(out, "    movq (%%rax), %%rax\n");
        }
    }
    fprintf(out, "    movq %%rax, %%r11\n");
    fprintf(out, "    movsd (%%rsp), %%xmm0\n");
    fprintf(out, "    movsd 8(%%rsp), %%xmm1\n");
    fprintf(out, "    addq $16, %%rsp\n");
    for (int i = 6; i >= 0; i--) {
        fprintf(out, "    popq %%%s\n", SAVED[i]);
    }
    push_depth -= 9;
    snprintf(buf, size, "(%%r11)");
}

/* A collection of shapes just made (in %rax) learns which shape it holds
 * (an array's elements are made too). Keeps it in %rax. */
void gen_shapes_of(Type type, FILE *out) {
    if (SHAPE_ID(type) < 0) {
        return;
    }
    fprintf(out, "    movq %%rax, %%rdi\n");
    fprintf(out, "    leaq .Lshape_%d(%%rip), %%rsi\n", SHAPE_ID(type));
    gen_runtime_call("mx_shapes_of", out);
}

/* A new, empty value of `type` in %rax: "" for a text, [] for a
 * collection, a shape with its start values. */
void gen_empty(Type type, int line, FILE *out) {
    if (IS_SHAPE(type)) {
        fprintf(out, "    leaq .Lshape_%d(%%rip), %%rdi\n", SHAPE_ID(type));
        gen_runtime_call("mx_shape_new", out);
        return;
    }
    fprintf(out, "    movl $%d, %%edi\n", RUNTIME_KIND(type));
    fprintf(out, "    movl $0, %%esi\n");
    fprintf(out, "    movl $%d, %%edx\n", line);
    gen_runtime_call("mx_new", out);
    gen_shapes_of(type, out);
}

/* Enemy(x: 1, ...): made with its start values, kept in a hidden slot
 * while the values are worked out (they may call cells), and each named
 * field set with mx_shape_put(shape, k, value, temp). */
void gen_new_shape(Expr e, FILE *out) {
    int id = SHAPE_ID(e.type);
    int hidden = slot((int)e.value);
    fprintf(out, "    leaq .Lshape_%d(%%rip), %%rdi\n", id);
    gen_runtime_call("mx_shape_new", out);
    fprintf(out, "    movq %%rax, %d(%%rbp)\n", hidden);
    for (int i = 0; i < e.right; i++) {
        int k = args[e.left + 2 * i];
        int value = args[e.left + 2 * i + 1];
        Field f = shapes[id].fields[k];
        int temp = 0;
        if (f.type == T_TEXT) {
            temp = gen_text(value, out);
        } else if (is_collection(f.type)) {
            if (nodes[value].kind == EXPR_VARIABLE) {
                gen_load_collection((int)nodes[value].value, "rax", out);
            } else {
                gen_new_collection(value, f.type, out);
                temp = 1;
            }
        } else if (IS_SHAPE(f.type)) {
            temp = gen_shape(value, out);
        } else {
            gen_number_as(value, f.type, f.bits, out);
            if (f.type == T_NUM) {
                fprintf(out, "    movslq %%eax, %%rax\n");
            }
        }
        fprintf(out, "    movq %%rax, %%rdx\n");
        fprintf(out, "    movl $%d, %%ecx\n", temp);
        fprintf(out, "    movl $%d, %%esi\n", k);
        fprintf(out, "    movq %d(%%rbp), %%rdi\n", hidden);
        gen_runtime_call("mx_shape_put", out);
    }
    fprintf(out, "    movq %d(%%rbp), %%rax\n", hidden);
}

/* Node n's shape, its address in %rax. Gives 1 when it is one nobody
 * else has (fresh_shape), which the code must free or keep. */
int gen_shape(int n, FILE *out) {
    Expr e = nodes[n];
    if (e.kind == EXPR_VARIABLE) {
        fprintf(out, "    movq %s, %%rax\n", where((int)e.value));
        return 0;
    }
    if (e.kind == EXPR_NEW) {
        gen_new_shape(e, out);
    } else {
        gen_expr(n, out);               /* a call, or pull(t) */
    }
    return 1;
}

/* a == b or a != b of two shapes: mx_shape_equal(a, b, flags). */
void gen_shape_compare(Expr e, FILE *out) {
    int free_left = gen_kept(e.left, nodes[e.left].type, has_call(e.right), out);
    fprintf(out, "    pushq %%rax\n");
    push_depth++;
    int free_right = gen_shape(e.right, out);
    fprintf(out, "    movq %%rax, %%rsi\n");
    fprintf(out, "    popq %%rdi\n");
    push_depth--;
    fprintf(out, "    movl $%d, %%edx\n", free_left | free_right << 1);
    gen_runtime_call("mx_shape_equal", out);
    if (is_text(e.op, "!=")) {
        fprintf(out, "    xorl $1, %%eax\n");
    }
}

/* ---------- the shape tables ----------
 *
 * For each shape, in .data (they hold addresses):
 *   .Lshape_N:  name, field count, fields      (MxShapeInfo)
 *   .Lshape_N_fields: per field: name, kind, bits, collection kind,
 *               its shape (or 0), start value, start length   (MxField)
 * The names and start texts go in .rodata. */
static int field_kind(Type t) {
    if (t == T_NUM64 || t == T_UNUM64) return 1;
    if (t == T_DEC)   return 2;
    if (t == T_TEXT)  return 3;
    if (is_collection(t)) return 4;
    if (IS_SHAPE(t))  return 5;
    return 0;
}

void gen_shape_data(FILE *out) {
    if (shape_count == 0) {
        return;
    }
    fprintf(out, "    .section .rodata\n");
    for (int i = 0; i < shape_count; i++) {
        Shape *s = &shapes[i];
        fprintf(out, ".Lshape_%d_name:\n    .string ", i);
        put_asm_string(s->name.start, s->name.len, out);
        fprintf(out, "\n");
        for (int k = 0; k < s->count; k++) {
            Field f = s->fields[k];
            fprintf(out, ".Lshape_%d_%d_name:\n    .string ", i, k);
            put_asm_string(f.name.start, f.name.len, out);
            fprintf(out, "\n");
            if (f.type == T_TEXT && f.start >= 0 && nodes[f.start].right == 1) {
                Part p = parts[nodes[f.start].left];
                fprintf(out, ".Lshape_%d_%d_start:\n    .string ", i, k);
                put_asm_string(p.text, p.len, out);
                fprintf(out, "\n");
            }
        }
    }
    fprintf(out, "    .data\n");
    fprintf(out, "    .p2align 3\n");
    for (int i = 0; i < shape_count; i++) {
        Shape *s = &shapes[i];
        fprintf(out, ".Lshape_%d:\n", i);
        fprintf(out, "    .quad .Lshape_%d_name\n", i);
        fprintf(out, "    .long %d\n", s->count);
        fprintf(out, "    .long 0\n");
        fprintf(out, "    .quad .Lshape_%d_fields\n", i);
        fprintf(out, ".Lshape_%d_fields:\n", i);
        for (int k = 0; k < s->count; k++) {
            Field f = s->fields[k];
            int sub = SHAPE_ID(f.type);
            fprintf(out, "    .quad .Lshape_%d_%d_name\n", i, k);
            fprintf(out, "    .long %d\n", field_kind(f.type));
            fprintf(out, "    .long %d\n", is_number(f.type) ? f.bits : 0);
            fprintf(out, "    .long %d\n", is_collection(f.type) ? RUNTIME_KIND(f.type) : 0);
            fprintf(out, "    .long %d\n", f.enum_id);
            if (sub >= 0) {
                fprintf(out, "    .quad .Lshape_%d\n", sub);
            } else {
                fprintf(out, "    .quad 0\n");
            }
            int text_start = f.type == T_TEXT && f.start >= 0 && nodes[f.start].right == 1;
            if (text_start) {
                fprintf(out, "    .quad .Lshape_%d_%d_start\n", i, k);
                fprintf(out, "    .long %d\n", parts[nodes[f.start].left].len);
            } else {
                long long start = f.start >= 0 && f.type != T_TEXT ? nodes[f.start].value : 0;
                if (f.type == T_DEC && f.start >= 0 && nodes[f.start].type != T_DEC) {
                    /* f64 x = 1 */
                    start = dec_bits(nodes[f.start].type == T_UNUM64
                                     ? (double)(unsigned long long)start : (double)start);
                }
                fprintf(out, "    .quad %lld\n", start);
                fprintf(out, "    .long 0\n");
            }
            fprintf(out, "    .long 0\n");
        }
    }
}
