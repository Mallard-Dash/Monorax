/* parse_orbit.c: the top-level blocks of global variables.
 *
 * A file's Orbit { ... } (its global variables and latches), and the
 * program's Args { ... } (its command-line options, see parse_args). Both
 * are noted in the first pass and parsed once every cell's header is known,
 * into the hidden start cell that the program runs before main. */

#include "monorax.h"

/* ---------- orbits: a file's global variables ----------
 *
 *   orbit = "Orbit" "{" NEWLINE* { declare NEWLINE NEWLINE* } "}"
 *
 * The first pass notes where a file's orbit is and skips it, like a
 * cell's body. Once every cell's header is known, parse_orbits reads each
 * orbit, the files a file fetches first (so latch i32 A = math.B works),
 * before any cell's body, so cells can use its variables. The
 * declarations become the body of a hidden cell, the start cell, which the
 * program runs before main (see generate). */
/* Skip a block in the first pass: its keyword, then { ... }, counting
 * braces, like a cell's body. Args has a description text before its {. */
static void skip_block(void) {
    advance();
    if (peek().type == TOK_STRING) {
        advance();
    }
    if (peek().type == TOK_NEWLINE) {
        expect_open_brace();    /* only to report { on its own line */
    }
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
}

void skip_orbit(void) {
    Module *m = &modules[current_module];
    if (m->orbit_pos >= 0) {
        fail(31, "one Orbit per file (put all of this file's variables in "
             "one)", peek());
    }
    m->orbit_pos = pos;
    skip_block();
}

static int is_declare_start(Token t) {
    static const char *WORDS[] = { "latch", "hold", "flag", "text",
                                   "array", "trail", "atlas", "scroll", "cell", NULL };
    for (int i = 0; WORDS[i] != NULL; i++) {
        if (is_keyword(t, WORDS[i])) {
            return 1;
        }
    }
    if (is_number_word(t)) {
        return 1;
    }
    int length;
    return t.type == TOK_NAME && named_type_at(&length) != 0;
}

static int orbit_last = -1;     /* the start cell's last statement so far */

/* Statement s gives a variable its start value: the start cell runs it. */
static void add_to_start(int s) {
    if (orbit_last < 0) {
        funcs[orbit_cell].body = s;
    } else {
        stmts[orbit_last].next = s;
    }
    orbit_last = s;
}

static void parse_orbit(int m) {
    if (modules[m].orbit_state != 0) {
        return;                 /* done, or being done (files that fetch
                                 * each other) */
    }
    modules[m].orbit_state = 1;
    for (int i = 0; i < modules[m].fetch_count; i++) {
        parse_orbit(modules[m].fetched[i]);
    }
    if (modules[m].orbit_pos >= 0) {
        use_module(m);
        pos = modules[m].orbit_pos;
        advance();
        expect_symbol("{");
        skip_newlines();
        declaring_orbit = 1;
        while (!is_text(peek(), "}") && peek().type != TOK_EOF) {
            if (!is_declare_start(peek())) {
                fail(31, "a declaration (an Orbit holds only variables and "
                     "latches, like i32 score = 0)", peek());
            }
            int s = parse_declare();
            Token name = stmts[s].name;
            if (find_func(m, name) >= 0) {
                fail(17, "a new name (a cell of this file is called that)", name);
            }
            int value = stmts[s].value >= 0 ? stmts[s].value : stmts[s].end;
            if (!is_fixed(value)) {
                fail(31, "a fixed start value: numbers, texts, [...] and latches "
                     "(set it in main or in a cell instead)", nodes[unfixed_part(value)].op);
            }
            /* A latch that is a number is that number wherever it is used
             * (parse_primary): it needs no place and no start code. */
            int var = stmts[s].var;
            if (stmts[s].latch && nodes[value].kind == EXPR_NUMBER &&
                nodes[value].type == stmts[s].type) {
                vars[var].folded = 1;
            } else {
                add_to_start(s);
            }
            expect_type(TOK_NEWLINE, "newline");
            skip_newlines();
        }
        expect_symbol("}");
        declaring_orbit = 0;
    }
    modules[m].orbit_state = 2;
}

/* ---------- Args: the program's command-line options ----------
 *
 *   args   = "Args" [ STRING ] "{" NEWLINE* { option NEWLINE NEWLINE* } "}"
 *   option = ( "flag" | int | "float" | "text" ) NAME STRING STRING [ "=" expr ]
 *          | "trail" "(" "text" ")" NAME [ STRING ]          (the rest)
 *
 * Only the program's own file has one. Each option is an orbit variable of
 * that file; its default is set by the start cell, then the runtime fills
 * in what the command line says (mx_args). The first text lists its names
 * ("-l, --loud"), the second is its line in the --help cheat sheet. */
void skip_args(void) {
    if (current_module != 0) {
        fail(32, "Args only in the program's own file (a fetched file can't "
             "add command-line options)", peek());
    }
    if (modules[0].args_pos >= 0) {
        fail(32, "one Args per program (put all of its options in one)", peek());
    }
    modules[0].args_pos = pos;
    skip_block();
}

static char *copy_text(const char *s, int len) {
    char *c = xmalloc((size_t)len + 1);
    memcpy(c, s, (size_t)len);
    c[len] = '\0';
    return c;
}

/* A text written in the code, without ${...}, as a C string. */
static char *plain_text(const char *what) {
    Token at = peek();
    if (at.type != TOK_STRING) {
        fail(32, what, at);
    }
    int n = parse_text_value();
    Expr e = nodes[n];
    if (e.right == 0) {
        return copy_text("", 0);
    }
    if (e.right > 1 || parts[e.left].kind != PART_TEXT) {
        fail(32, "a plain text, without ${...} (it is shown as it is)", at);
    }
    return copy_text(parts[e.left].text, parts[e.left].len);
}

static int same_text(const char *a, const char *b) {
    return a[0] != '\0' && strcmp(a, b) == 0;
}

/* "-l, --loud" into the option's short and long name, checked. */
static void option_names(Option *o, Token at) {
    char *list = plain_text("its names, like \"-l, --loud\"");
    o->short_name = copy_text("", 0);
    o->long_name = copy_text("", 0);
    for (char *p = list; *p != '\0'; ) {
        while (*p == ' ' || *p == ',') {
            p++;
        }
        char *start = p;
        while (*p != '\0' && *p != ' ' && *p != ',') {
            p++;
        }
        int len = (int)(p - start);
        if (len == 0) {
            break;
        }
        int is_long = len > 2 && start[0] == '-' && start[1] == '-';
        int is_short = len == 2 && start[0] == '-' && isalnum((unsigned char)start[1]);
        for (int i = 2; is_long && i < len; i++) {
            is_long = isalnum((unsigned char)start[i]) || start[i] == '-' || start[i] == '_';
        }
        if (!is_long && !is_short) {
            fail(32, "option names like -l or --loud (a - and one letter or digit, "
                 "or -- and a word), separated by commas", at);
        }
        char *name = is_long ? o->long_name : o->short_name;
        if (name[0] != '\0') {
            fail(32, is_long ? "at most one long name (--word) per option"
                             : "at most one short name (-x) per option", at);
        }
        free(name);
        name = is_long ? copy_text(start + 2, len - 2) : copy_text(start + 1, 1);
        if (is_long) {
            o->long_name = name;
        } else {
            o->short_name = name;
        }
    }
    free(list);
    if (o->short_name[0] == '\0' && o->long_name[0] == '\0') {
        fail(32, "at least one name, like \"-l, --loud\"", at);
    }
    if (strcmp(o->short_name, "h") == 0 || strcmp(o->long_name, "help") == 0) {
        fail(32, "other names (-h and --help are built in: they show the cheat sheet)", at);
    }
    for (int i = 0; i < option_count; i++) {
        if (same_text(o->short_name, options[i].short_name) ||
            same_text(o->long_name, options[i].long_name)) {
            fail(32, "names no other option has (each -x and --word once)", at);
        }
    }
}

static void parse_args(void) {
    if (modules[0].args_pos < 0) {
        return;
    }
    args_used = 1;
    use_module(0);
    pos = modules[0].args_pos;
    advance();
    if (peek().type == TOK_STRING) {
        args_about = plain_text("a description");
    }
    expect_symbol("{");
    skip_newlines();
    declaring_orbit = 1;
    while (!is_text(peek(), "}") && peek().type != TOK_EOF) {
        int s = new_stmt(STMT_DECLARE);
        Token at = peek();
        int bits;
        Type type = parse_type(&bits);
        need_no_scroll(type, at, "flag, a number type or text for an option");
        need_no_cell(type, at, "flag, a number type or text for an option");
        if (IS_ENUM(type)) {
            fail(32, "flag, a number type or text for an option (not an enum, for now)", at);
        }
        Token name = expect_type(TOK_NAME, "a name");
        if (find_var(name) >= 0) {
            fail(13, "a new variable name", name);
        }
        if (find_func(0, name) >= 0) {
            fail(17, "a new name (a cell of this file is called that)", name);
        }
        stmts[s].name = name;
        stmts[s].type = type;
        stmts[s].bits = bits;
        if (BASE(type) == T_TRAIL && (type & TEXT_VALUES)) {
            if (args_rest >= 0) {
                fail(32, "one trail(text) for the other arguments", at);
            }
            if (peek().type == TOK_STRING) {
                args_rest_help = plain_text("what the other arguments are");
            }
            stmts[s].var = add_var(name, type, 0);
            args_rest = stmts[s].var;
        } else if (is_collection(type)) {
            fail(32, "flag, a number type or text for an option (or trail(text) for "
                 "the other arguments)", at);
        } else {
            Option *o = &options[option_count];
            option_names(o, peek());
            o->help = plain_text("its help line, like \"Shout the greeting\"");
            if (peek().type == TOK_SYMBOL && is_text(peek(), "=")) {
                if (bits == 1) {
                    fail(32, "no default for a flag (it is 0, and 1 when given)", peek());
                }
                advance();
                stmts[s].value = parse_expr();
                need_fit_bits(type, bits, stmts[s].value);
                if (!is_fixed(stmts[s].value)) {
                    fail(31, "a fixed start value: numbers, texts, [...] and latches",
                         nodes[unfixed_part(stmts[s].value)].op);
                }
            }
            stmts[s].var = add_var(name, type, 0);
            o->var = stmts[s].var;
            option_count++;
        }
        if (bits) {
            vars[stmts[s].var].bits = bits;
        }
        add_to_start(s);
        expect_type(TOK_NEWLINE, "newline");
        skip_newlines();
    }
    expect_symbol("}");
    declaring_orbit = 0;
}

/* The hidden start cell, and every file's orbit into it. */
void parse_orbits(void) {
    int any = modules[0].args_pos >= 0;
    for (int m = 0; m < module_count; m++) {
        any |= modules[m].orbit_pos >= 0;
    }
    if (!any) {
        return;
    }
    Function f;
    memset(&f, 0, sizeof f);
    f.name = (Token){ TOK_NAME, "Orbit", 5, 0 };
    f.type = T_NUM;
    f.bits = 32;
    f.module = -1;              /* no file: it can't be called by name */
    f.body = -1;
    f.orbit_start = 1;
    funcs[func_count] = f;
    orbit_cell = func_count;
    current_func = func_count++;
    var_count = 0;
    max_vars = 0;
    for (int m = 0; m < module_count; m++) {
        parse_orbit(m);
    }
    parse_args();               /* after the orbits: a default may be a latch */
    funcs[current_func].frame_vars = max_vars;
    if (funcs[current_func].body < 0 && !args_used) {
        orbit_cell = -1;        /* only number latches: nothing to start */
    }
    for (int v = 0; v < max_vars; v++) {     /* no registers in it */
        slot_uses[v] = 0;
        slot_banned[v] = 0;
    }
}
