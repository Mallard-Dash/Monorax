/* tables.c: the compiler's shared state and small helpers.
 *
 * The tables every stage fills (nodes, statements, variables, cells ...),
 * allocated once in allocate_tables(); the helpers for walking the tokens
 * (peek, advance, expect_*) and reporting errors (fail); and the helpers
 * about types (type_name, is_int, common_type ...). */

#include <stdarg.h>

#include "monorax.h"

/* T_ARRAY ... T_TEXT have the numbers of the runtime's MX_ARRAY ... MX_TEXT,
 * so a Type can be passed to mx_new as it is.
 *
 * Numbers. An int variable has a width: i8, i16, i32 (a bare
 * int) or i64. Math is done in 32 bits (T_NUM), or in 64 bits (T_NUM64)
 * when an i64 takes part; storing into a smaller int is checked. Var.bits
 * keeps the width, and an i8 or i16 variable is stored sign-extended to 32
 * bits, so reading one is the same as reading an i32. T_DEC is a decimal
 * number (a C double, like Python's float); an int mixed with a float gives
 * a float. The unsigned ints and the smaller floats: see numbers.c. */

const char *type_name(Type t) {
    /* A few names at a time, so two can go into one message. */
    static char names[4][160];
    static int next = 0;
    int id = SHAPE_ID(t);
    char value[80];
    if (id >= 0) {
        snprintf(value, sizeof value, "%.*s", shapes[id].name.len, shapes[id].name.start);
    } else {
        snprintf(value, sizeof value, "%s", t & TEXT_VALUES ? "text" : elem_name(t));
    }
    if (BASE(t) == T_CELL && CELL_ID(t) >= 0) {
        /* cell f64(f64, i8): written into one buffer piece by piece */
        Signature *s = &sigs[CELL_ID(t)];
        char *name = names[next++ % 4];
        char built[sizeof names[0]];
        int len = snprintf(built, sizeof built, "cell %s(", is_number(s->result)
                           ? number_name(s->result, s->result_bits) : type_name(s->result));
        for (int i = 0; i < s->count && len < (int)sizeof built; i++) {
            const char *p = is_number(s->params[i]) ? number_name(s->params[i], s->bits[i])
                          : type_name(s->params[i]);
            len += snprintf(built + len, sizeof built - (size_t)len, "%s%s",
                            i > 0 ? ", " : "", p);
        }
        if (len < (int)sizeof built) {
            snprintf(built + len, sizeof built - (size_t)len, ")");
        }
        snprintf(name, sizeof names[0], "%s", built);
        return name;
    }
    if (IS_ENUM(t)) {
        return enum_name(t);
    }
    if (BASE(t) == T_SHAPE) {
        char *name = names[next++ % 4];
        snprintf(name, sizeof names[0], "%s", value);
        return name;
    }
    if (BASE(t) == T_ATLAS && (t & ANY_FLAGS)) {
        char *name = names[next++ % 4];
        snprintf(name, sizeof names[0], "atlas(%s: %s)",
                 t & TEXT_KEYS ? "text" : "i32", value);
        return name;
    }
    if ((BASE(t) == T_ARRAY || BASE(t) == T_TRAIL) && (t & VALUE_FLAGS)) {
        char *name = names[next++ % 4];
        snprintf(name, sizeof names[0], "%s(%s)",
                 BASE(t) == T_ARRAY ? "array" : "trail", value);
        return name;
    }
    if (BASE(t) == T_LITERAL_LIST && (id >= 0 || ELEM_CODE(t) >= ENUM_CODE)) {
        char *name = names[next++ % 4];
        snprintf(name, sizeof names[0], "[...] of %ss", value);
        return name;
    }
    if (BASE(t) == T_LITERAL_LIST && (t & TEXT_VALUES)) {
        return "[...] of texts";
    }
    switch (BASE(t)) {
    case T_NUM:   return "i32";
    case T_NUM64: return "i64";
    case T_UNUM64: return "u64";
    case T_DEC:   return "f64";
    case T_ARRAY: return "array";
    case T_TRAIL: return "trail";
    case T_ATLAS: return "atlas";
    case T_TEXT:  return "text";
    case T_SCROLL: return "scroll";
    default:      return "[...]";
    }
}

/* "n" when a type's name takes "an" (an array, an i32, an f64), else "". */
const char *article(Type t) {
    return BASE(t) == T_ARRAY || BASE(t) == T_ATLAS || (is_number(BASE(t)) && BASE(t) != T_UNUM64) ? "n" : "";
}

/* A whole number of any width. */
int is_int(Type t) {
    return t == T_NUM || t == T_NUM64 || t == T_UNUM64;
}

/* A whole or a decimal number: what arithmetic works on. */
int is_number(Type t) {
    return is_int(t) || t == T_DEC;
}

/* The type two numbers are worked out in: a float if either is one, else a
 * u64 if either is one, else 64 bits if either is an i64, else 32 bits. */
Type common_type(Type a, Type b) {
    if (a == T_DEC || b == T_DEC) {
        return T_DEC;
    }
    if (a == T_UNUM64 || b == T_UNUM64) {
        return T_UNUM64;
    }
    return a == T_NUM64 || b == T_NUM64 ? T_NUM64 : T_NUM;
}

/* The type operator op works in. For a shift or a power the right side is
 * only a count, so a u64 there doesn't make the left side one. */
Type math_type(Token op, Type a, Type b) {
    if (b == T_UNUM64 && (is_text(op, "<<") || is_text(op, ">>") || is_text(op, "**"))) {
        b = T_NUM64;
    }
    return common_type(a, b);
}

int is_collection(Type t) {
    t = BASE(t);
    return t == T_ARRAY || t == T_TRAIL || t == T_ATLAS;
}

/* What one element of a collection (or [...]) is: a text, enum or number. For
 * an atlas, its values. */
Type elem_type(Type t) {
    if (SHAPE_ID(t) >= 0) {
        return T_SHAPE | (t & SHAPE_MASK);
    }
    if (ELEM_CODE(t) >= ENUM_CODE && !enums_lowered) {
        return T_ENUM | (t & ELEM_MASK);
    }
    return t & TEXT_VALUES ? T_TEXT : elem_number(t);
}

/* What indexes a collection: an atlas's keys (text or int); a position
 * (an int) for the others. */
Type key_type(Type t) {
    return t & TEXT_KEYS ? T_TEXT : T_NUM;
}

/* A collection that nobody else has: the result of a cell or of a
 * built-in like split(t, sep). Whoever uses it must free it. */
int is_fresh(int n) {
    return is_collection(nodes[n].type) &&
           (nodes[n].kind == EXPR_CALL || nodes[n].kind == EXPR_TEXTFN);
}

/* Values that live on the heap: a variable holds their address, and the
 * block that made them frees them (see owned[]). */
int is_heap(Type t) {
    return is_collection(t) || t == T_TEXT || IS_SHAPE(t) || t == T_SCROLL;
}

/* The tables below have no fixed size: allocate_tables() makes each one
 * `capacity` entries long, where capacity is the length of the source
 * file plus a little. That is always enough. Every token is at least one
 * character long (only the final NEWLINE and EOF take none), and every
 * statement, expression node, variable, argument, cell and text part
 * uses up at least one character of the source. So a program can be as
 * long as memory allows, and the tables never need checking. */
static int capacity = 0;

Part *parts;

int part_count = 0;

Function *funcs;

int func_count = 0;

int current_func = -1;   /* the cell being parsed, for checking
                                 * what its return statements give     */

Module *modules;

int module_count = 0;

int current_module = 0;  /* the file being read, for errors     */

const char *lib_dir = NULL;      /* the standard library (lib/)   */

int building = 0;        /* making a program (-o), not just checking
                                 * a file: only then main is required, so
                                 * a library like lib/math.rax can be checked
                                 * on its own */

const char *search_dirs[16];     /* more folders, from --search    */

int search_count = 0;

Token *tokens;                   /* the tokens being parsed: those
                                         * of a file, or of a "${...}"     */

int pos = 0;

Stmt *stmts;

int stmt_count = 0;

RouteItem *route_items;         /* the values of every route's arms */

int route_item_count = 0;

Var *vars;

int var_count = 0;

int max_vars = 0;

Expr *nodes;

int node_count = 0;

int *depths;     /* depths[n]: how deep the tree under node n is
                         * (1 for a number or a name), see new_node     */

/* The arguments of every call, as node indexes. A call's arguments sit
 * next to each other: a call with left = 4, right = 2 has its arguments
 * at args[4] and args[5]. */
int *args;

int arg_count = 0;

Loop *loops;

/* The collection variables the code being generated has made and must
 * free (their variable numbers), innermost block last. A block frees its
 * own at its }. */
int *owned;

int owned_count = 0;

/* How often each variable slot of the cell being parsed is used, and which
 * slots can't be in a register (see use_slot). */
long long *slot_uses;

char *slot_banned;

/* vars[] and the slot counts have room for twice as many: the second
 * half, from global_base on, holds the orbit variables of every file. */
int global_base = 0;

int global_count = 0;

/* vars[] has a third part, from path_base on, for paths (fields, see
 * monorax.h), with their steps in steps[]. */
int path_base = 0;

int path_count = 0;

int *steps;

int step_total = 0;

Shape *shapes;

int enums_lowered = 0;

int shape_count = 0;

/* The hidden cell that starts every orbit (in funcs[]), or -1 when the
 * program has no Orbit. */
int orbit_cell = -1;

Option *options;

int option_count = 0;

int args_used = 0;

char *args_about = NULL;

int args_rest = -1;

char *args_rest_help = NULL;

static void *table_of(size_t count, size_t entry_size) {
    void *t = calloc(count, entry_size);
    if (t == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return t;
}

static void *table(size_t entry_size) {
    return table_of((size_t)capacity, entry_size);
}

/* malloc that stops the compiler when memory runs out. */
void *xmalloc(size_t size) {
    void *p = malloc(size);
    if (p == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

void allocate_tables(size_t source_length) {
    capacity = (int)source_length + 16;
    parts = table(sizeof(Part));
    funcs = table(sizeof(Function));
    stmts = table(sizeof(Stmt));
    route_items = table(sizeof(RouteItem));
    global_base = capacity;
    path_base = 2 * capacity;
    vars = table_of(3 * (size_t)capacity, sizeof(Var));
    steps = table_of(6 * (size_t)capacity, sizeof(int));
    shapes = table(sizeof(Shape));
    nodes = table(sizeof(Expr));
    slot_uses = table_of(2 * (size_t)capacity, sizeof(long long));
    slot_banned = table_of(2 * (size_t)capacity, sizeof(char));
    depths = table(sizeof(int));
    args = table(sizeof(int));
    loops = table(sizeof(Loop));
    owned = table(sizeof(int));
    options = table(sizeof(Option));
}

/* ---------- helpers ---------- */

Token peek(void) {
    return tokens[pos];
}

/* Look ahead: the token `offset` places after the current one.
 * Never reads past the final TOK_EOF. */
Token peek_at(int offset) {
    for (int i = 0; i < offset; i++) {
        if (tokens[pos + i].type == TOK_EOF) {
            return tokens[pos + i];
        }
    }
    return tokens[pos + offset];
}

Token advance(void) {
    Token t = tokens[pos];
    if (t.type != TOK_EOF) {
        pos++;
    }
    return t;
}

int is_text(Token t, const char *text) {
    return (int)strlen(text) == t.len && strncmp(t.start, text, t.len) == 0;
}

void fail(int code, const char *expected, Token got) {
    const char *text = got.start;
    int len = got.len;
    if (got.type == TOK_NEWLINE) { text = "newline";     len = 7;  }
    if (got.type == TOK_EOF)     { text = "end of file"; len = 11; }

    /* An error in a fetched file names it: ... on ln 4 in math.rax] */
    const char *file = current_module > 0 ? modules[current_module].path : NULL;
    const char *base = file ? strrchr(file, '/') : NULL;
    fprintf(stderr, "[ERROR %d - Expected %s, Got %.*s on ln %d%s%s]\n",
            code, expected, len, text, got.line, file ? " in " : "",
            file ? (base ? base + 1 : file) : "");
    exit(1);
}

/* Warnings: something that compiles but probably doesn't do what was
 * meant (see scroll_warnings). They are kept until the whole program has
 * been read, then printed by print_warnings, so a program with an error
 * shows only the error. The format is like an error's:
 *     [WARNING - <what> on ln <n>]          (+ " in file.rax")       */
static char **warnings;
static int warning_count, warning_room;

void warn(int line, const char *format, ...) {
    char what[600];
    va_list ap;
    va_start(ap, format);
    vsnprintf(what, sizeof what, format, ap);
    va_end(ap);
    const char *file = current_module > 0 ? modules[current_module].path : NULL;
    const char *base = file ? strrchr(file, '/') : NULL;
    char *text = xmalloc(sizeof what + 300);
    snprintf(text, sizeof what + 300, "[WARNING - %s on ln %d%s%s]", what, line,
             file ? " in " : "", file ? (base ? base + 1 : file) : "");
    if (warning_count == warning_room) {
        warning_room = warning_room ? 2 * warning_room : 8;
        char **bigger = xmalloc(sizeof(char *) * (size_t)warning_room);
        if (warning_count > 0) {
            memcpy(bigger, warnings, sizeof(char *) * (size_t)warning_count);
        }
        free(warnings);
        warnings = bigger;
    }
    warnings[warning_count++] = text;
}

void print_warnings(void) {
    for (int i = 0; i < warning_count; i++) {
        fprintf(stderr, "%s\n", warnings[i]);
    }
}

/* Like fail(), for a piece of a text instead of a whole token. */
void fail_text(int code, const char *expected, const char *text,
                      int len, int line) {
    Token t = { TOK_NAME, text, len, line };
    fail(code, expected, t);
}

/* Like expect(), but the token must also have the right type, so a NAME
 * that happens to be spelled "return" can never pass as the keyword. */
static void expect_kind(TokenType type, const char *text) {
    if (peek().type != type || !is_text(peek(), text)) {
        fail(1, text, peek());
    }
    advance();
}

void expect_keyword(const char *text) { expect_kind(TOK_KEYWORD, text); }

void expect_symbol(const char *text)  { expect_kind(TOK_SYMBOL,  text); }

Token expect_type(TokenType type, const char *description) {
    if (peek().type != type) {
        fail(2, description, peek());
    }
    return advance();
}

void skip_newlines(void) {
    while (peek().type == TOK_NEWLINE) {
        advance();
    }
}
