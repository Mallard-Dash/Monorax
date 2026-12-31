/* program.c: the whole program, and main().
 *
 * Reading the files (load_module: a program and every file it fetches),
 * the two passes over them (read_header for every cell, then
 * parse_function for each body), choosing registers per cell, and main(),
 * which prints the tree or writes the assembly. */

#include <strings.h>

#include "monorax.h"

int same_name(Token a, Token b) {
    return a.len == b.len && strncmp(a.start, b.start, a.len) == 0;
}

/* The cell called name in a file, or -1. */
int find_func(int module, Token name) {
    for (int i = 0; i < func_count; i++) {
        if (funcs[i].module == module && same_name(funcs[i].name, name)) {
            return i;
        }
    }
    return -1;
}

/* Start reading file m: its tokens, and its name in error messages. */
void use_module(int m) {
    current_module = m;
    tokens = modules[m].tokens;
    lex_file_name = m > 0 ? strrchr(modules[m].path, '/') ? strrchr(modules[m].path, '/') + 1
                                                          : modules[m].path
                          : NULL;
}

/* C has no f8, and an f16 isn't passed the same way everywhere. */
static void need_c_number(Function *f, int bits, Token at) {
    if (f->external && (bits == BITS_F8 || bits == BITS_F16)) {
        fail(28, "f32 or f64 in an extern cell (C functions take no f8 or f16)", at);
    }
}

/*   header = [ "extern" ] "cell" type NAME "(" [ param { "," param } ] ")"
 *   param  = type NAME
 * Read one cell's header into funcs[], then skip its body: the first pass
 * (read_signatures) only collects what each cell takes and returns. An
 * extern cell is a C function (from libc): it has no body, and takes and
 * gives only numbers, flags and texts. */
static void read_header(void) {
    Function f;
    memset(&f, 0, sizeof f);
    if (is_keyword(peek(), "extern")) {
        advance();
        f.external = 1;
    }
    expect_keyword("cell");
    Token type_at = peek();
    f.type = parse_type(&f.bits);
    f.name = expect_type(TOK_NAME, "a name");
    f.module = current_module;
    if (find_func(current_module, f.name) >= 0) {
        fail(17, "a new cell name", f.name);
    }
    if (is_builtin(f.name)) {
        fail(17, "a new cell name (this one is built in)", f.name);
    }
    /* Only the program's own main is where it starts. A fetched file may
     * have a cell called main too; it is an ordinary cell there. */
    int is_main = is_text(f.name, "main") && current_module == 0;
    need_no_scroll(f.type, type_at, "a type a cell can give back");
    if (f.external) {
        need_no_cell(f.type, type_at, "a number type, flag or text for an extern cell");
    }
    if (f.external && (is_collection(f.type) || IS_SHAPE(f.type) || IS_ENUM(f.type))) {
        fail(28, "a number type, flag or text for an extern cell (C has no "
             "collections, shapes or enums)", type_at);
    }
    need_c_number(&f, f.bits, type_at);
    if (find_shape(current_module, f.name) >= 0) {
        fail(17, "a new cell name (a shape is called that)", f.name);
    }
    if (is_enum_name(f.name)) {
        fail(17, "a new cell name (an enum is called that)", f.name);
    }
    if (f.external && is_main) {
        fail(17, "a new cell name (main is where the program starts)", f.name);
    }
    if (is_main && f.type != T_NUM) {
        fail(28, "i32 as the type of main (its result is the exit code)",
             f.name);
    }

    expect_symbol("(");
    if (!is_text(peek(), ")")) {
        while (1) {
            if (is_main) {
                fail(19, "no parameters for main", peek());
            }
            if (f.param_count == MAX_PARAMS) {
                fail(18, "at most 32 parameters", peek());
            }
            int bits;
            Token param_at = peek();
            Type type = parse_type(&bits);
            if (f.external) {
                need_no_scroll(type, param_at, "a number type, flag or text for an "
                               "extern cell's parameter");
                need_no_cell(type, param_at, "a number type, flag or text for an "
                             "extern cell's parameter");
            }
            if (f.external && (is_collection(type) || IS_SHAPE(type) || IS_ENUM(type))) {
                fail(28, "a number type, flag or text for an extern cell's "
                     "parameter (C has no collections, shapes or enums)", param_at);
            }
            need_c_number(&f, bits, param_at);
            Token name = expect_type(TOK_NAME, "a name");
            for (int i = 0; i < f.param_count; i++) {
                if (same_name(f.params[i], name)) {
                    fail(13, "a new variable name", name);
                }
            }
            f.param_bits[f.param_count] = bits;
            f.param_types[f.param_count] = type;
            f.params[f.param_count++] = name;
            if (!is_text(peek(), ",")) {
                break;
            }
            advance();
        }
    }
    expect_symbol(")");
    if (f.external) {
        /* No body: the line ends here. */
        if (peek().type == TOK_SYMBOL && is_text(peek(), "{")) {
            fail(2, "the end of the line (an extern cell has no body: it "
                 "is a C function)", peek());
        }
        f.body = -1;
        funcs[func_count++] = f;
        return;
    }

    /* Skip the body: find the } that matches its {. */
    if (peek().type == TOK_NEWLINE) {
        expect_open_brace();    /* only to report { on its own line */
    }
    f.body_pos = pos;
    expect_symbol("{");
    int depth = 1;
    while (depth > 0) {
        Token t = advance();
        if (t.type == TOK_EOF) {
            fail(1, "}", t);
        }
        if (t.type == TOK_SYMBOL && is_text(t, "{")) depth++;
        if (t.type == TOK_SYMBOL && is_text(t, "}")) depth--;
    }
    funcs[func_count++] = f;
}

/* Give the most used int slots of the cell just parsed a register each,
 * then clear the counts for the next cell. */
static void choose_registers(Function *f) {
    f->reg_count = 0;
    for (int k = 0; k < 5; k++) {
        int best = -1;
        for (int v = 0; v < max_vars; v++) {
            int taken = 0;
            for (int j = 0; j < f->reg_count; j++) {
                taken |= f->regs[j] == v;
            }
            if (!taken && !slot_banned[v] && slot_uses[v] > 0 &&
                (best < 0 || slot_uses[v] > slot_uses[best])) {
                best = v;
            }
        }
        if (best < 0) {
            break;
        }
        f->regs[f->reg_count++] = best;
    }
    for (int v = 0; v < max_vars; v++) {
        slot_uses[v] = 0;
        slot_banned[v] = 0;
    }
}

/* The second pass: parse one cell's body. Its parameters become its first
 * variables, in slots 0, 1, 2, ... */
static void parse_function(int index) {
    Function *f = &funcs[index];
    use_module(f->module);
    current_func = index;
    var_count = 0;
    max_vars = 0;
    for (int i = 0; i < f->param_count; i++) {
        if (find_global(f->module, f->params[i]) >= 0) {
            fail(13, "a new parameter name (this file's Orbit has a "
                 "variable with this name)", f->params[i]);
        }
        add_var(f->params[i], f->param_types[i],
                is_collection(f->param_types[i]) || IS_SHAPE(f->param_types[i]) ||
                f->param_types[i] == T_SCROLL);
        if (f->param_bits[i]) {
            vars[i].bits = f->param_bits[i];
        }
    }
    pos = f->body_pos;
    f->body = parse_block();
    scroll_warnings(index);
    f->frame_vars = max_vars;
    check_dumps(index);
    choose_registers(f);
}

/*   program = NEWLINE* { "fetch" NAME NEWLINE NEWLINE* }
 *             function { NEWLINE* function } NEWLINE* EOF
 * To make a program, one of the cells of its own file must be called
 * main. (The fetch lines were read by load_module.)
 *
 * The program is read in two passes. The first reads only each cell's
 * header (name, parameters, what it returns) and skips its body. The
 * second parses the bodies. That way a call can be checked as soon as it
 * is parsed, even when the cell it calls is defined further down. */
static void parse_program(void) {
    find_shapes();
    find_enums();
    parse_shapes();
    for (int m = 0; m < module_count; m++) {
        use_module(m);
        pos = modules[m].start;
        skip_newlines();
        while (peek().type != TOK_EOF) {
            if (is_keyword(peek(), "fetch")) {
                fail(30, "fetch at the top of the file, before the first cell", peek());
            }
            if (peek().type == TOK_SYMBOL && is_text(peek(), "@")) {
                fail(37, "@memory trace at the top of the file, before the "
                     "first fetch", peek());
            }
            if (is_keyword(peek(), "Orbit")) {
                skip_orbit();
                skip_newlines();
                continue;
            }
            if (is_keyword(peek(), "Args")) {
                skip_args();
                skip_newlines();
                continue;
            }
            if (is_keyword(peek(), "shape") || is_keyword(peek(), "enum")) {
                skip_shape();           /* read by find_shapes, find_enums */
                skip_newlines();
                continue;
            }
            if (peek().type == TOK_NAME && peek().len == 4 &&
                strncasecmp(peek().start, "args", 4) == 0) {
                fail(27, "Args (the block of command-line options is written "
                     "with a capital A: Args { ... })", peek());
            }
            if (peek().type == TOK_NAME && peek().len == 5 &&
                strncasecmp(peek().start, "orbit", 5) == 0) {
                fail(27, "Orbit (an orbit is always written with a capital O: "
                     "Orbit { ... })", peek());
            }
            if (is_keyword(peek(), "latch")) {
                fail(5, "cell, Orbit, Args or end of file (a latch outside a cell "
                     "goes in the file's Orbit { ... })", peek());
            }
            if (!is_keyword(peek(), "cell") && !is_keyword(peek(), "extern")) {
                fail(5, "cell, shape, enum, Orbit, Args or end of file", peek());
            }
            read_header();
            skip_newlines();
        }
    }
    use_module(0);
    pos = 0;
    while (peek().type != TOK_EOF) {
        advance();
    }
    Token main_name = { TOK_NAME, "main", 4, 0 };
    if (building && find_func(0, main_name) < 0) {
        fail(6, "a cell called main", peek());
    }
    parse_orbits();
    for (int i = 0; i < func_count; i++) {
        if (!funcs[i].external && !funcs[i].orbit_start) {
            parse_function(i);
        }
    }
}

/* ---------- reading the files ---------- */

static char *copy_string(const char *s) {
    char *c = xmalloc(strlen(s) + 1);
    strcpy(c, s);
    return c;
}

/* "dir/name.rax", or NULL if there is no such file. */
static char *file_in(const char *dir, const char *name) {
    size_t size = strlen(dir) + strlen(name) + sizeof "/.rax";
    char *path = xmalloc(size);
    snprintf(path, size, "%s/%s.rax", dir, name);
    if (access(path, R_OK) == 0) {
        return path;
    }
    free(path);
    return NULL;
}

static char *dir_of(const char *path) {
    const char *slash = strrchr(path, '/');
    if (slash == NULL) {
        return copy_string(".");
    }
    char *dir = xmalloc((size_t)(slash - path) + 1);
    memcpy(dir, path, (size_t)(slash - path));
    dir[slash - path] = '\0';
    return dir[0] ? dir : copy_string("/");
}

/* The standard library: lib/ next to the folder the compiler is in
 * (build/parser -> lib/), unless --lib says otherwise. */
static const char *default_lib_dir(void) {
    char exe[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) {
        return NULL;
    }
    exe[n] = '\0';
    char *bin = dir_of(exe);
    char *root = dir_of(bin);
    char *lib = xmalloc(strlen(root) + 5);
    sprintf(lib, "%s/lib", root);
    return lib;
}

int trace_memory = 0;

/*   setting = "@" "memory" "trace" NEWLINE
 * The settings of the program, at the top of its own file. They say how to
 * run it and never change what the code means, so a fetched file can't
 * have them. */
static void parse_settings(void) {
    while (peek().type == TOK_SYMBOL && is_text(peek(), "@")) {
        Token at = advance();
        if (current_module != 0) {
            fail(37, "settings only in the program's own file (a fetched file "
                 "can't change how the program runs)", at);
        }
        if (!is_word(peek(), "memory")) {
            fail(37, "@memory trace (the only setting there is)", peek());
        }
        advance();
        if (is_word(peek(), "manual")) {
            fail(37, "@memory trace (@memory manual is planned, but isn't "
                 "there yet)", peek());
        }
        if (!is_word(peek(), "trace")) {
            fail(37, "trace (like @memory trace)", peek());
        }
        if (trace_memory) {
            fail(37, "each setting once", peek());
        }
        advance();
        expect_type(TOK_NEWLINE, "newline");
        skip_newlines();
        trace_memory = 1;
    }
}

/* Read a file, lex it, read its fetch lines, and load every file it
 * fetches (each file only once). Gives its index in modules[]. */
static int load_module(const char *name, const char *path) {
    static int room = 0;
    if (module_count == room) {
        room = room ? room * 2 : 8;
        modules = realloc(modules, sizeof(Module) * (size_t)room);
        if (modules == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
    }
    int m = module_count++;
    memset(&modules[m], 0, sizeof(Module));
    modules[m].orbit_pos = -1;
    modules[m].args_pos = -1;
    modules[m].name = copy_string(name);
    modules[m].path = copy_string(path);
    modules[m].source = read_file(path);
    if (modules[m].source == NULL) {
        fprintf(stderr, "could not read %s\n", path);
        exit(1);
    }
    /* A source of n characters has at most n + 2 tokens. */
    size_t length = strlen(modules[m].source);
    modules[m].tokens = xmalloc(sizeof(Token) * (length + 2));
    use_module(m);
    if (lex(modules[m].source, modules[m].tokens, (int)length + 2) < 0) {
        exit(1);
    }

    /* The settings and the fetch lines at the top. */
    pos = 0;
    skip_newlines();
    parse_settings();
    int start = pos, count = 0;
    while (is_keyword(peek(), "fetch")) {
        advance();
        expect_type(TOK_NAME, "the name of a file to fetch, like fetch math");
        expect_type(TOK_NEWLINE, "newline");
        skip_newlines();
        count++;
    }
    modules[m].start = pos;
    modules[m].fetch_names = xmalloc(sizeof(Token) * (size_t)(count + 1));
    modules[m].fetched = xmalloc(sizeof(int) * (size_t)(count + 1));

    /* Find and load each one: next to this file, then in the --search
     * folders, then in the standard library. */
    char *here = dir_of(path);
    pos = start;
    for (int i = 0; i < count; i++) {
        use_module(m);
        advance();                                      /* fetch */
        Token file = advance();
        skip_newlines();
        int saved = pos;
        char wanted[256];
        snprintf(wanted, sizeof wanted, "%.*s", file.len > 200 ? 200 : file.len, file.start);
        for (int j = 0; j < modules[m].fetch_count; j++) {
            if (same_name(modules[m].fetch_names[j], file)) {
                fail(30, "each file fetched once", file);
            }
        }
        int found = -1;
        for (int j = 1; j < module_count; j++) {
            if (strcmp(modules[j].name, wanted) == 0) {
                found = j;
            }
        }
        if (found < 0) {
            char *where = file_in(here, wanted);
            for (int k = 0; where == NULL && k < search_count; k++) {
                where = file_in(search_dirs[k], wanted);
            }
            if (where == NULL && lib_dir != NULL) {
                where = file_in(lib_dir, wanted);
            }
            if (where == NULL) {
                char expected[400];
                snprintf(expected, sizeof expected, "%s.rax next to %s or in "
                         "the standard library (%s)", wanted,
                         m == 0 ? "the program" : "the file fetching it",
                         lib_dir ? lib_dir : "lib/ not found");
                fail(30, expected, file);
            }
            found = load_module(wanted, where);
            free(where);
        }
        modules[m].fetch_names[modules[m].fetch_count] = file;
        modules[m].fetched[modules[m].fetch_count++] = found;
        use_module(m);
        pos = saved;
    }
    free(here);
    return m;
}

/* ---------- main: read a .rax file, lex it, parse it ---------- */

int main(int argc, char **argv) {
    /* parser [options] <file.rax>            print the syntax tree
     * parser [options] <file.rax> -o <out.s>  write assembly to out.s
     *   --lib <folder>     the standard library (default: lib/ next to
     *                      the folder this program is in)
     *   --search <folder>  also look for fetched files here, before the
     *                      library (the editor extension uses this) */
    const char *out_path = NULL;
    const char *in_path = NULL;
    lib_dir = default_lib_dir();
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            out_path = argv[++i];
            building = 1;
        } else if (strcmp(argv[i], "--lib") == 0 && i + 1 < argc) {
            lib_dir = argv[++i];
        } else if (strcmp(argv[i], "--search") == 0 && i + 1 < argc && search_count < 16) {
            search_dirs[search_count++] = argv[++i];
        } else if (in_path == NULL && argv[i][0] != '-') {
            in_path = argv[i];
        } else {
            in_path = NULL;
            break;
        }
    }
    if (in_path == NULL) {
        fprintf(stderr, "usage: %s [--lib <folder>] [--search <folder>] "
                "<file.rax> [-o <out.s>]\n", argv[0]);
        return 1;
    }
    if (access(in_path, R_OK) != 0) {
        fprintf(stderr, "could not read %s\n", in_path);
        return 1;
    }

    load_module("", in_path);
    size_t total = 0;
    for (int m = 0; m < module_count; m++) {
        total += strlen(modules[m].source);
    }
    allocate_tables(total);

    parse_program();
    print_warnings();

    if (out_path == NULL) {
        print_tree();
    } else {
        lower_enums();
        FILE *out = fopen(out_path, "w");
        if (out == NULL) {
            fprintf(stderr, "could not write %s\n", out_path);
            return 1;
        }
        generate(out);
        if (fclose(out) != 0) {
            fprintf(stderr, "could not write %s\n", out_path);
            return 1;
        }
    }
    return 0;
}
