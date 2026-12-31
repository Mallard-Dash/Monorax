/* gen_program.c: the parts of the assembly file around the cells.
 *
 * generate() writes the whole file: every cell (generate_function, in
 * gen_stmt.c), the main wrapper of a program with an Orbit (gen_orbits),
 * the runtime-error helpers, the read-only texts, and the data of the
 * orbits, the Args options and the shapes. */

#include "monorax.h"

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
    gen_enum_start(out);
    if (trace_memory) {
        fprintf(out, "    movl $1, mx_tracing(%%rip)\n");
    }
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
    if (trace_memory) {
        fprintf(out, "    movl $0, mx_trace_line(%%rip)\n");  /* "at the end" */
    }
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
        /* the kind: 0 flag, 1 int, 2 float, 3 text */
        int kind = v.type == T_DEC ? 2 : v.type == T_TEXT ? 3 : v.bits == 1 ? 0 : 1;
        fprintf(out, "    .quad .Largs_%d_0\n", i);
        fprintf(out, "    .quad .Largs_%d_1\n", i);
        fprintf(out, "    .quad .Largs_%d_2\n", i);
        fprintf(out, "    .quad ");
        put_global_label(options[i].var, out);
        fprintf(out, "\n");
        fprintf(out, "    .long %d\n", kind);
        fprintf(out, "    .long %d\n", v.bits);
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

/* The cells' names as @memory trace shows them: main, math.abs, and Orbit
 * for the start values of the orbits. */
static void gen_cell_names(FILE *out) {
    if (!trace_memory) {
        return;
    }
    fprintf(out, "    .section .rodata\n");
    for (int i = 0; i < func_count; i++) {
        Function *f = &funcs[i];
        fprintf(out, ".Lcell_name_%d:\n    .string \"", i);
        if (f->orbit_start) {
            fprintf(out, "Orbit\"\n");
        } else if (f->module == 0) {
            fprintf(out, "%.*s\"\n", f->name.len, f->name.start);
        } else {
            fprintf(out, "%s.%.*s\"\n", modules[f->module].name, f->name.len, f->name.start);
        }
    }
}

void generate(FILE *out) {
    gen_out = out;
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
    gen_value_wrappers(out);            /* extern cells used as values */

    if (uses_div_check) {
        gen_error_helper("mx_div_zero", out);
    }
    if (uses_shift_check) {
        gen_error_helper("mx_shift_negative", out);
    }
    gen_overflow_helpers(out);          /* results that don't fit */
    int overflow = uses_overflow_helper();

    /* The plain pieces of every "...", in the read-only data section. */
    if (uses_print || uses_print64 || uses_print_unsigned || part_count > 0 || uses_div_check ||
        uses_shift_check || overflow) {
        fprintf(out, "    .section .rodata\n");
    }
    if (uses_div_check) {
        fprintf(out, ".Lmx_div_zero_message:\n");
        fprintf(out, "    .string \"[RUNTIME ERROR - division by zero on ln %%d]\\n\"\n");
    }
    if (overflow) {
        fprintf(out, ".Lmx_overflow_message:\n");
        fprintf(out, "    .string \"[RUNTIME ERROR - a whole number doesn't fit its int "
                "(it would wrap around; write wrap(...) if it should) on ln %%d]\\n\"\n");
    }
    if (uses_shift_check) {
        fprintf(out, ".Lmx_shift_negative_message:\n");
        fprintf(out, "    .string \"[RUNTIME ERROR - shift by a negative number on ln %%d]\\n\"\n");
    }
    if (uses_print) {
        fprintf(out, ".Lprint_format:\n");
        fprintf(out, "    .string \"%%d\"\n");
    }
    if (uses_print64) {
        fprintf(out, ".Lprint_format64:\n");
        fprintf(out, "    .string \"%%lld\"\n");
    }
    if (uses_print_unsigned) {
        fprintf(out, ".Lprint_format_unsigned:\n");
        fprintf(out, "    .string \"%%llu\"\n");
    }
    for (int i = 0; i < part_count; i++) {
        if (parts[i].kind == PART_TEXT) {
            fprintf(out, ".Ltext_%d:\n    .string ", i);
            put_asm_string(parts[i].text, parts[i].len, out);
            fprintf(out, "\n");
        }
    }
    gen_cell_names(out);
    gen_orbit_data(out);
    gen_shape_data(out);
    gen_enum_data(out);
    /* Tell the linker this program doesn't need an executable stack. */
    fprintf(out, "    .section .note.GNU-stack,\"\",@progbits\n");
}
