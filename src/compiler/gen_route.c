/* gen_route.c: code for the route statement (parse_route.c).
 *
 * The subject is worked out once. An int route then jumps straight to its
 * arm: through a jump table when its values are dense small numbers, or
 * else through a chain of compares (one per value or range). A text
 * route first finds which value the text is (mx_route_text, one call
 * that also frees a text made for the route), then jumps on that number
 * the same way. Every arm ends with a jump past the others: exactly one
 * runs, or the else block, or none.
 *
 *     <subject>                           route x {
 *     <dispatch to .Lroute_N_k>               1, [5..9] {
 *     jmp .Lroute_else_N                          <arm 0>
 * .Lroute_N_0:                                }
 *     <arm 0>                                 else {
 *     jmp .Lroute_end_N                           <else>
 * .Lroute_else_N:                             }
 *     <else>                              }
 * .Lroute_end_N:                                                     */

#include "monorax.h"

/* A value or range, and the arm it jumps to. */
typedef struct {
    long long lo, hi;
    int arm;
} Entry;

/* The jump table is used for at least this many values or ranges, all
 * within this many numbers, when at least half of those numbers belong to
 * an arm (fewer, and compares are as quick and smaller). */
#define TABLE_MIN_ENTRIES 4
#define TABLE_MAX_SPAN 1024

static int entry_order(const void *pa, const void *pb) {
    const Entry *a = pa, *b = pb;
    return (a->lo > b->lo) - (a->lo < b->lo);
}

/* A 64-bit number as the 32 bits an instruction keeps (wrapping). */
static int wrap32(long long v) {
    return (int)(unsigned)(unsigned long long)v;
}

static int fits32(long long v) {
    return v >= INT_MIN && v <= INT_MAX;
}

static int use_table(const Entry *e, int n, int wide) {
    if (wide || n < TABLE_MIN_ENTRIES) {
        return 0;
    }
    unsigned long long span = (unsigned long long)e[n - 1].hi - (unsigned long long)e[0].lo;
    if (span >= TABLE_MAX_SPAN) {
        return 0;
    }
    long long covered = 0;
    for (int i = 0; i < n; i++) {
        covered += e[i].hi - e[i].lo + 1;
    }
    return 2 * covered >= (long long)span + 1;
}

/* subject in %eax: one 4-byte entry per number from the lowest value to
 * the highest, each the distance from the table to the code to run (so
 * the program can be loaded anywhere). */
static void gen_table(const Entry *e, int n, int id, FILE *out) {
    long long lo = e[0].lo, hi = e[n - 1].hi;
    /* a 32-bit operation also clears the top half of %rax, which the
     * table index below uses */
    if (lo != 0) {
        fprintf(out, "    subl $%d, %%eax\n", wrap32(lo));
    } else {
        fprintf(out, "    movl %%eax, %%eax\n");
    }
    fprintf(out, "    cmpl $%d, %%eax\n", wrap32(hi - lo));
    fprintf(out, "    ja .Lroute_else_%d\n", id);
    fprintf(out, "    leaq .Lroute_table_%d(%%rip), %%rdx\n", id);
    fprintf(out, "    movslq (%%rdx,%%rax,4), %%rax\n");
    fprintf(out, "    addq %%rdx, %%rax\n");
    fprintf(out, "    jmp *%%rax\n");
    fprintf(out, "    .pushsection .rodata\n");
    fprintf(out, "    .p2align 2\n");
    fprintf(out, ".Lroute_table_%d:\n", id);
    int k = 0;
    for (long long v = lo; v <= hi; v++) {
        while (e[k].hi < v) {
            k++;
        }
        if (v >= e[k].lo) {
            fprintf(out, "    .long .Lroute_%d_%d-.Lroute_table_%d\n", id, e[k].arm, id);
        } else {
            fprintf(out, "    .long .Lroute_else_%d-.Lroute_table_%d\n", id, id);
        }
    }
    fprintf(out, "    .popsection\n");
}

/* subject in %eax (or %rax when wide): a compare per value; a range
 * lo->hi is one unsigned compare of subject - lo with hi - lo. */
static void gen_chain(const Entry *e, int n, int wide, int id, FILE *out) {
    for (int i = 0; i < n; i++) {
        long long lo = e[i].lo, hi = e[i].hi;
        if (!wide && lo == hi) {
            fprintf(out, "    cmpl $%d, %%eax\n", wrap32(lo));
            fprintf(out, "    je .Lroute_%d_%d\n", id, e[i].arm);
        } else if (!wide) {
            fprintf(out, "    leal %d(%%rax), %%edx\n", wrap32(-lo));
            fprintf(out, "    cmpl $%d, %%edx\n", wrap32(hi - lo));
            fprintf(out, "    jbe .Lroute_%d_%d\n", id, e[i].arm);
        } else if (lo == hi) {
            if (fits32(lo)) {
                fprintf(out, "    cmpq $%lld, %%rax\n", lo);
            } else {
                fprintf(out, "    movabsq $%lld, %%rdx\n", lo);
                fprintf(out, "    cmpq %%rdx, %%rax\n");
            }
            fprintf(out, "    je .Lroute_%d_%d\n", id, e[i].arm);
        } else {
            unsigned long long d = (unsigned long long)hi - (unsigned long long)lo;
            fprintf(out, "    movq %%rax, %%rdx\n");
            if (fits32(lo)) {
                fprintf(out, "    subq $%lld, %%rdx\n", lo);
            } else {
                fprintf(out, "    movabsq $%lld, %%rcx\n", lo);
                fprintf(out, "    subq %%rcx, %%rdx\n");
            }
            if (d <= INT_MAX) {
                fprintf(out, "    cmpq $%llu, %%rdx\n", d);
            } else {
                fprintf(out, "    movabsq $%lld, %%rcx\n", (long long)d);
                fprintf(out, "    cmpq %%rcx, %%rdx\n");
            }
            fprintf(out, "    jbe .Lroute_%d_%d\n", id, e[i].arm);
        }
    }
    fprintf(out, "    jmp .Lroute_else_%d\n", id);
}

/* A text route's values for mx_route_text: each one's characters (the
 * label of its "..." in the read-only data, see generate) and length. */
static void gen_text_values(Stmt s, int id, FILE *out) {
    /* addresses, which the loader fills in: read-only once it has */
    fprintf(out, "    .pushsection .data.rel.ro,\"aw\"\n");
    fprintf(out, "    .p2align 3\n");
    fprintf(out, ".Lroute_texts_%d:\n", id);
    for (int i = 0; i < s.by; i++) {
        RouteItem item = route_items[s.end + i];
        if (item.lo < 0) {
            fprintf(out, "    .quad .Lroute_texts_%d, 0\n", id);    /* "" */
        } else {
            fprintf(out, "    .quad .Ltext_%lld, %lld\n", item.lo, item.hi);
        }
    }
    fprintf(out, "    .popsection\n");
}

void gen_route(Stmt s, FILE *out) {
    int id = label_count++;
    int n = s.by;
    int wide = s.type == T_NUM64 || s.type == T_UNUM64;
    Entry *e = xmalloc(sizeof(Entry) * (size_t)(n > 0 ? n : 1));
    for (int i = 0; i < n; i++) {
        RouteItem item = route_items[s.end + i];
        e[i].arm = item.arm;
        if (s.type == T_TEXT) {
            e[i].lo = e[i].hi = i;      /* its place for mx_route_text */
        } else {
            long long flip = s.type == T_UNUM64 ? LLONG_MIN : 0;   /* read_number */
            e[i].lo = item.lo ^ flip;
            e[i].hi = item.hi ^ flip;
        }
    }

    if (s.type == T_TEXT) {
        int free_it = gen_text(s.value, out);
        fprintf(out, "    movq %%rax, %%rdi\n");
        fprintf(out, "    leaq .Lroute_texts_%d(%%rip), %%rsi\n", id);
        fprintf(out, "    movl $%d, %%edx\n", n);
        fprintf(out, "    movl $%d, %%ecx\n", free_it);
        gen_runtime_call("mx_route_text", out);
        gen_text_values(s, id, out);
    } else {
        gen_expr(s.value, out);
    }

    if (n > 0) {
        qsort(e, (size_t)n, sizeof(Entry), entry_order);
        if (use_table(e, n, wide)) {
            gen_table(e, n, id, out);
        } else {
            gen_chain(e, n, wide, id, out);
        }
    } else {
        fprintf(out, "    jmp .Lroute_else_%d\n", id);
    }
    free(e);

    for (int arm = s.body; arm >= 0; arm = stmts[arm].next) {
        fprintf(out, ".Lroute_%d_%d:\n", id, stmts[arm].var);
        gen_block(stmts[arm].body, out);
        fprintf(out, "    jmp .Lroute_end_%d\n", id);
    }
    fprintf(out, ".Lroute_else_%d:\n", id);
    gen_block(s.else_body, out);
    fprintf(out, ".Lroute_end_%d:\n", id);
}
