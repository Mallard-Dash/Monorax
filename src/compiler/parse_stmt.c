/* parse_stmt.c: statements and blocks.
 *
 * Blocks, if / else, declarations, assignments, repeat, and
 * parse_statement, which picks the right one; plus the hints for keywords
 * from other languages. */

#include "monorax.h"

static int parse_statement(void);

int new_stmt(StmtKind kind) {
    Stmt s = { kind, -1, 0, peek(), -1, -1, -1, -1, -1, -1, T_NUM, 32, 0, 0, 0,
               0, 0, peek().line, 0 };
    stmts[stmt_count] = s;
    return stmt_count++;
}

int is_keyword(Token t, const char *text) {
    return t.type == TOK_KEYWORD && is_text(t, text);
}

/* A name with this exact spelling, like the "in" and "by" of repeat. */
int is_word(Token t, const char *word) {
    return t.type == TOK_NAME && is_text(t, word);
}

static int parse_loop_body(void) {
    loop_depth++;
    int body = parse_block();
    loop_depth--;
    return body;
}

/*   block = "{" NEWLINE* statement* "}"
 * Returns the index of the first statement, or -1 for an empty block. */
/* { must end the line before it, as in } else {. When it is on a line of
 * its own instead (as in some C styles), say so. */
void expect_open_brace(void) {
    if (peek().type == TOK_NEWLINE) {
        int ahead = 0;
        while (peek_at(ahead).type == TOK_NEWLINE) {
            ahead++;
        }
        if (peek_at(ahead).type == TOK_SYMBOL && is_text(peek_at(ahead), "{")) {
            fail(1, "{ at the end of the line before (not on a line of its "
                 "own)", peek_at(ahead));
        }
    }
    expect_symbol("{");
}

int parse_block(void) {
    enter(peek());
    expect_open_brace();
    /* No NEWLINE check here: '{' never ends a statement, so the lexer
     * does not emit one after it. Blank lines are still skipped. */
    skip_newlines();

    int saved_vars = var_count;   /* variables declared in here end at } */
    int first = -1, last = -1;
    while (!is_text(peek(), "}") && peek().type != TOK_EOF) {
        int line = peek().line;
        int s = parse_statement();
        stmts[s].line = line;
        if (first < 0) {
            first = s;
        } else {
            stmts[last].next = s;
        }
        last = s;
    }
    if (first >= 0) {
        stmts[first].close_line = peek().line;
    }
    expect_symbol("}");
    var_count = saved_vars;
    leave();
    return first;
}

/*   if = "if" expr block [ "else" ( if | block ) ]
 * `else if` is an else block holding just one if statement. */
/* After the condition of an if or chase: a lone = is a mistake for ==. */
static void hint_compare(void) {
    if (peek().type == TOK_SYMBOL && is_text(peek(), "=")) {
        fail(27, "{ (to compare, write == instead of =)", peek());
    }
}

static int parse_if(void) {
    int s = new_stmt(STMT_IF);
    enter(peek());
    expect_keyword("if");
    stmts[s].value = parse_expr();
    need_num(stmts[s].value);
    hint_compare();
    stmts[s].body = parse_block();

    /* A line break after } ends the if statement, so `else` must be on
     * the same line: } else {. Catch the other way with a clear error. */
    int ahead = 0;
    while (peek_at(ahead).type == TOK_NEWLINE) {
        ahead++;
    }
    if (ahead > 0 && is_keyword(peek_at(ahead), "else")) {
        fail(14, "else on the same line as }", peek_at(ahead));
    }
    if (is_word(peek(), "elif")) {
        fail(27, "else if", peek());
    }

    if (is_keyword(peek(), "else")) {
        advance();
        if (is_keyword(peek(), "if")) {
            stmts[s].else_body = parse_if();
        } else {
            stmts[s].else_body = parse_block();
        }
    }
    leave();
    return s;
}

/*   declare = [ "latch" ] type NAME [ "=" expr ]
 *           | ( "array" | "trail" ) NAME "[" expr "]"     (size zeros)
 * (without the NEWLINE after it). Without "= expr" the variable starts
 * empty: 0 for an int or float, "" for a text, [] for a collection.
 * hold in front: it is only freed by dump (parse_dump.c).
 * A latch is a variable that never changes: it needs its value here, and
 * holds an int, f64, flag or text. */
int parse_declare(void) {
    int s = new_stmt(STMT_DECLARE);
    int latch = 0, hold = 0;
    Token hold_at = peek();
    if (is_keyword(peek(), "hold")) {
        if (declaring_orbit) {
            fail(38, "a declaration without hold (an orbit variable already "
                 "lives until the program ends)", hold_at);
        }
        advance();
        hold = 1;
    }
    Token latch_at = peek();
    if (is_keyword(peek(), "latch")) {
        advance();
        latch = 1;
    }
    int bits;
    Type type = parse_type(&bits);
    int given = type_given;
    if (hold) {
        need_holdable(latch ? T_NUM : type, hold_at);
    }
    if (latch) {
        need_no_scroll(type, latch_at, "i32, f64, flag or text after latch");
    }
    if (declaring_orbit) {
        need_no_scroll(type, latch_at, "an i32, f64, flag, text, collection or shape "
                       "in an Orbit");
    }
    Token name = expect_type(TOK_NAME, "a name");
    if (find_var(name) >= 0) {
        fail(13, "a new variable name", name);
    }
    if ((BASE(type) == T_ARRAY || BASE(type) == T_TRAIL) &&
        peek().type == TOK_SYMBOL && is_text(peek(), "[")) {
        advance();
        stmts[s].end = parse_expr();
        need_num(stmts[s].end);
        expect_symbol("]");
    } else if (peek().type != TOK_NEWLINE) {
        expect_symbol("=");
        /* Parse the value before adding the name, so `i32 x = x + 1`
         * reports x as undeclared instead of reading an empty slot. */
        stmts[s].value = parse_expr();
        /* trail t = ["a", "b"] or = split(...): without trail(text), what
         * it holds comes from its value. */
        Type of = nodes[stmts[s].value].type;
        if (is_collection(type) && !given && (is_collection(of) || BASE(of) == T_LITERAL_LIST ||
                                              BASE(of) == T_LITERAL_PAIRS)) {
            type |= of & ANY_FLAGS;
        }
        need_fit_bits(type, bits, stmts[s].value);
    }
    if (latch && IS_SHAPE(type)) {
        fail(28, "i32, f64, flag or text after latch (a latch can't hold a "
             "shape, whose fields could still be changed)", latch_at);
    }
    if (type == T_SCROLL && stmts[s].value < 0) {
        fail(35, "= scroll(\"file name\") (a scroll is opened on a file, like "
             "scroll log = scroll(\"log.txt\"))", peek());
    }
    if (type == T_SCROLL && !(nodes[stmts[s].value].kind == EXPR_BUILTIN &&
                              nodes[stmts[s].value].value == B_OPEN)) {
        fail(35, "scroll(\"file name\") (a scroll can't be copied; pass it to a "
             "cell, which shares it)", nodes[stmts[s].value].op);
    }
    if (BASE(type) == T_CELL && stmts[s].value < 0) {
        fail(36, "= and a cell (a cell value starts with a cell, like "
             "cell f64(f64) f = square)", peek());
    }
    if (latch && is_collection(type)) {
        fail(28, "i32, f64, flag or text after latch (a latch can't hold a "
             "collection, which could still be changed)", latch_at);
    }
    if (latch && stmts[s].value < 0) {
        fail(1, "= and a value (a latch gets its value once, here)", peek());
    }
    stmts[s].name = name;
    stmts[s].type = type;
    stmts[s].bits = bits;
    stmts[s].hold = hold;
    stmts[s].var = add_var(name, type, 0);
    if (bits) {
        vars[stmts[s].var].bits = bits;
    }
    if (latch) {
        stmts[s].latch = 1;
        vars[stmts[s].var].latch = 1;
        vars[stmts[s].var].start = stmts[s].value;
    }
    if (type == T_NUM || IS_ENUM(type)) {
        use_slot(stmts[s].var, 1);
    }
    return s;
}

/* x -= 1, x *= 2 and the like: Monorax has =, += and -= only. */
static void hint_compound(Token name, int element) {
    if ((at_symbol(SUM_OPS) || at_symbol(PRODUCT_OPS)) &&
        peek_at(1).type == TOK_SYMBOL && is_text(peek_at(1), "=")) {
        const char *at = element ? "[...]" : "";
        char expected[200];
        snprintf(expected, sizeof expected, "=, += or -= (write %.*s%s = %.*s%s %.*s ... "
                 "instead of %.*s%s %.*s= ...)", name.len, name.start, at, name.len,
                 name.start, at, peek().len, peek().start, name.len, name.start, at,
                 peek().len, peek().start);
        fail(27, expected, peek());
    }
}

static const char *COMPOUND_OPS[] = { "+=", "-=", NULL };
static int at_compound(void) {
    return at_symbol(COMPOUND_OPS);
}

/* x += e is x = x + e: a + node with x (or t[k]) on its left, made the way
 * x + e would be, so the type checks and the code are the same. 
 * -= works the same way with a - node.*/
static int compound(int left) {
    Token plus = advance();
    plus.len = 1;                       /* the + of += , the - of the -=*/
    return new_binary(plus, left, parse_expr());
}

/*   assign = place ( "=" | "+=" | "-=") expr
 *   place  = NAME { "." NAME | "[" expr "]" }     (fields, elements)
 * (without the NEWLINE after it). A field (e.x, t[i].hp) is a path, set
 * like a variable; an element of a collection of ints or texts is a
 * STMT_SET. */
static int parse_assign(void) {
    int s = new_stmt(STMT_ASSIGN);
    Token name = expect_type(TOK_NAME, "a name");
    stmts[s].name = name;
    int var = find_var(name);
    if (var < 0) {
        fail(12, "a declared variable", name);
    }
    if (is_collection(vars[var].type) || IS_SHAPE(vars[var].type)) {
        /* e.x, t[i].hp, e.path[0]: follow the fields first */
        Expr root = { EXPR_VARIABLE, var, name, 0, 1, vars[var].type, 0 };
        int n = parse_postfix(new_node(root));
        var = (int)nodes[n].value;
        name = nodes[n].op;
        stmts[s].name = name;
    }
    if (peek().type == TOK_SYMBOL && is_text(peek(), "[")) {
        stmts[s].kind = STMT_SET;
        if (vars[var].type == T_TEXT) {
            fail(28, "an array, trail or atlas (a text can't be changed one "
                 "character at a time; give it a new value, like "
                 "t = t[:1] + \"x\" + t[2:])", name);
        }
        if (!is_collection(vars[var].type)) {
            char expected[160];
            snprintf(expected, sizeof expected,
                     "an array, trail or atlas (%.*s is a %s)", name.len, name.start,
                     type_name(vars[var].type));
            fail(28, expected, name);
        }
        stmts[s].var = var;
        need_changeable(stmts[s].var, name);
        Type type = vars[stmts[s].var].type;
        advance();
        stmts[s].end = parse_expr();
        if (key_type(type) == T_TEXT) {
            need_fit(T_TEXT, stmts[s].end);
        } else {
            need_num(stmts[s].end);
        }
        expect_symbol("]");
        hint_compound(name, 1);
        if (at_compound()) {
            /* t[k] += e: t[k] is read, then set. The index is worked out
             * for both, so it may not call anything. */
            if (has_call(stmts[s].end)) {
                fail(28, "an index without a call for += or -= (it would run twice: "
                     "put the index in a variable first)", peek());
            }
            Expr read = { EXPR_INDEX, type, name, stmts[s].var, stmts[s].end,
                          elem_type(type), ELEM_CODE(type) ? elem_bits(type) : 0 };
            stmts[s].value = compound(new_node(read));
        } else {
            expect_symbol("=");
            stmts[s].value = parse_expr();
        }
        if (elem_type(type) == T_TEXT) {
            need_fit(T_TEXT, stmts[s].value);
        } else if (ELEM_CODE(type)) {
            need_fit_bits(elem_type(type), elem_bits(type), stmts[s].value);
        } else {
            need_num(stmts[s].value);
        }
        stmts[s].type = type;
        return s;
    }
    if (vars[var].type == T_SCROLL) {
        fail(35, "a variable that can get a new value (a scroll stays on its "
             "file; open another one: scroll other = scroll(\"other.txt\"))", name);
    }
    stmts[s].var = var;
    need_changeable(stmts[s].var, name);
    note_changed(stmts[s].var);
    hint_compound(name, 0);
    if (at_compound()) {
        Expr read = { EXPR_VARIABLE, var, name, 0,
                      vars[var].borrowed || is_global(var) || is_path(var),
                      vars[var].type, 0 };
        stmts[s].value = compound(new_node(read));
    } else {
        expect_symbol("=");
        stmts[s].value = parse_expr();
    }
    stmts[s].type = vars[stmts[s].var].type;
    stmts[s].bits = vars[stmts[s].var].bits;
    if (stmts[s].type == T_NUM || IS_ENUM(stmts[s].type)) {
        use_slot(stmts[s].var, 1);
    }
    need_fit_bits(stmts[s].type, stmts[s].bits, stmts[s].value);
    return s;
}

/* Is a range next? A [ always starts one where this is asked (repeat and
 * route); a ( does when a .. follows before its closing bracket, because
 * it may also start an expression, like (A + 1). */
int is_range_start(void) {
    if (peek().type != TOK_SYMBOL) {
        return 0;
    }
    if (is_text(peek(), "[")) {
        return 1;
    }
    if (!is_text(peek(), "(")) {
        return 0;
    }
    int depth = 0;
    for (int i = 0; peek_at(i).type != TOK_EOF && peek_at(i).type != TOK_NEWLINE; i++) {
        Token t = peek_at(i);
        if (t.type != TOK_SYMBOL) {
            continue;
        }
        if (is_text(t, "(") || is_text(t, "[")) {
            depth++;
        } else if ((is_text(t, ")") || is_text(t, "]")) && --depth == 0) {
            return 0;
        } else if (depth == 1 && is_text(t, "..")) {
            return 1;
        }
    }
    return 0;
}

/*   range = ( "[" | "(" ) expr ".." expr ( "]" | ")" )
 * A square bracket includes its end, a round one leaves it out. */
void parse_range(Range *r) {
    r->open_start = is_text(advance(), "(");
    r->start = parse_expr();
    if (peek().type == TOK_SYMBOL && is_text(peek(), ",")) {
        fail(28, "a range like [1..10] (to go through a [...] of values, store "
             "it in a variable first)", peek());
    }
    if (peek().type != TOK_SYMBOL || !is_text(peek(), "..")) {
        fail(1, ".. between the start and the end (like [1..10])", peek());
    }
    advance();
    r->end_at = peek();
    if (peek().type == TOK_SYMBOL && is_text(peek(), "=")) {
        fail(27, "the end of the range (] after it includes it, ) leaves it out)",
             peek());
    }
    r->end = parse_expr();
    if (peek().type != TOK_SYMBOL || !(is_text(peek(), "]") || is_text(peek(), ")"))) {
        fail(1, "] or ) after the range (] includes the end, ) leaves it out)", peek());
    }
    r->open_end = is_text(advance(), ")");
}

/* A number written in the code (not a latch or worked out)? */
static int is_written(int n) {
    return nodes[n].kind == EXPR_NUMBER && nodes[n].op.type != TOK_NAME;
}

/*   repeat = "repeat" NAME "in" range [ "by" expr ] block
 * NAME is a new variable that only exists inside the loop. "in" and "by"
 * are ordinary names everywhere else. */
static int parse_repeat(void) {
    int s = new_stmt(STMT_REPEAT);
    expect_keyword("repeat");
    Token name = expect_type(TOK_NAME, "a name for the counter");
    if (find_var(name) >= 0) {
        fail(13, "a new variable name", name);
    }
    if (!is_word(peek(), "in")) {
        fail(1, "in (like repeat i in [1..10])", peek());
    }
    advance();

    /* repeat x in t { or repeat x in rev[t] {: every element of t (t may
     * be a field, like e.path, or another file's orbit variable, like
     * lexer.kinds). A bracket starts a range instead. */
    int first = -1;
    int is_each = !(peek().type == TOK_SYMBOL &&
                    (is_text(peek(), "[") || is_text(peek(), "(")));
    if (is_each && !(peek().type == TOK_KEYWORD && is_text(peek(), "rev"))) {
        first = parse_expr();
        if (peek().type == TOK_SYMBOL && is_text(peek(), "->")) {
            fail(27, "a range in brackets (1->10 is now [1..10])", peek());
        }
        if (peek().type == TOK_SYMBOL && is_text(peek(), "..")) {
            fail(1, "a bracket around the range (like [1..10], or [0..n) without n)",
                 peek());
        }
    }
    if (is_each) {
        stmts[s].kind = STMT_EACH;
        if (first < 0) {
            stmts[s].value = parse_rev();
        } else {
            Expr e = nodes[first];
            if (e.kind != EXPR_VARIABLE ||
                !(is_collection(e.type) || e.type == T_TEXT || e.type == T_SCROLL)) {
                fail(28, IS_SHAPE(e.type)
                     ? "a collection or text to go through (a shape has no "
                       "elements; go through one of its collections, like e.path)"
                     : "a collection or text to go through, or a range like [1..10]",
                     e.op);
            }
            stmts[s].value = first;
        }
        int saved_vars = var_count;
        stmts[s].name = name;
        /* Each element of a collection (each key of an atlas) is an int or
         * a text; each character of a text a one-character text; each
         * line of a scroll a text. */
        Type of = nodes[stmts[s].value].type;
        Type item = of == T_TEXT || of == T_SCROLL ? T_TEXT
                  : BASE(of) == T_ATLAS ? key_type(of) : elem_type(of);
        stmts[s].var = add_var(name, item, IS_SHAPE(item));   /* shared */
        vars[stmts[s].var].looped = 1;
        if (is_collection(of) && BASE(of) != T_ATLAS && ELEM_CODE(of)) {
            vars[stmts[s].var].bits = elem_bits(of);
        }
        stmts[s].type = item;                   /* for the code */
        stmts[s].hidden = new_hidden_var();     /* the position */
        ban_slot(stmts[s].var);                 /* mx_walk gets their */
        ban_slot(stmts[s].hidden);              /* addresses          */
        Expr through = nodes[stmts[s].value];
        if (in_element(through.kind == EXPR_REV ? through.left : (int)through.value)) {
            ban_slot(new_hidden_var());         /* the one it borrows */
        }
        stmts[s].body = parse_loop_body();
        var_count = saved_vars;
        return s;
    }

    /* The range is read before the counter exists, so [1..i] can't use it.
     * The counter is an i32, so the range must fit in one. */
    Range r;
    parse_range(&r);
    need_fit_bits(T_NUM, 32, r.start);
    need_fit_bits(T_NUM, 32, r.end);
    stmts[s].value = r.start;
    stmts[s].end = r.end;
    stmts[s].open_start = r.open_start;
    stmts[s].open_end = r.open_end;
    int down = 0;                           /* counts down, or -1: not known */
    if (is_word(peek(), "by")) {
        Token by = advance();
        stmts[s].by = parse_expr();
        need_fit_bits(T_NUM, 32, stmts[s].by);
        Expr e = nodes[stmts[s].by];
        if (e.kind == EXPR_NUMBER && e.value == 0) {
            fail(26, "a step that isn't 0", by);
        }
        down = e.kind != EXPR_NUMBER ? -1 : e.value < 0;
    }
    /* [5..1] written out never runs: the step's sign is forgotten. */
    if (is_written(r.start) && is_written(r.end)) {
        long long a = nodes[r.start].value, b = nodes[r.end].value;
        if (down == 0 && a > b) {
            fail(26, "a range that counts up (add by -1 to count down)", r.end_at);
        }
        if (down == 1 && a < b) {
            fail(26, "a range that counts down (a step below 0 needs a start "
                 "above the end)", r.end_at);
        }
    }

    int saved_vars = var_count;
    stmts[s].name = name;
    stmts[s].var = add_var(name, T_NUM, 0);
    stmts[s].hidden = new_hidden_var();     /* the end           */
    new_hidden_var();                        /* the step size     */
    new_hidden_var();                        /* the direction     */
    /* Used every round (inside the loop, so one level deeper). */
    use_slot(stmts[s].var, 3 * 8);
    use_slot(stmts[s].hidden, 8);
    if (stmts[s].by >= 0) {
        use_slot(stmts[s].hidden + 1, 2 * 8);
    }
    use_slot(stmts[s].hidden + 2, 8);

    stmts[s].body = parse_loop_body();
    var_count = saved_vars;
    return s;
}

/* A statement that starts with a name must be an assignment (name = ...).
 * If the name isn't followed by =, it may be a word from another language:
 * say which Monorax word to use instead. */
static void hint_other_language(Token start) {
    static const char *HINTS[][2] = {
        { "break", "stop" },  { "STOP", "stop" },  { "continue", "skip" },
        { "RES", "skip" },    { "while", "chase" }, { "for", "repeat" },
        { "trace", "repeat" }, { "def", "cell" },  { "function", "cell" },
        { "fn", "cell" },     { "int", "i32" },    { "elif", "else if" },
        { "printf", "print" }, { "list", "trail" }, { "dict", "atlas" },
        { "string", "text" }, { "str", "text" }, { "input", "scan" },
        { "float", "f64" }, { "double", "f64" }, { "long", "i64" },
        { "num", "i32" }, { "dec", "f64" }, { "short", "i16" }, { "byte", "u8" },
        { "uint", "u32" }, { "unsigned", "u32" },
        { "bool", "flag" }, { "boolean", "flag" },
        { "const", "latch" }, { "final", "latch" },
        { "global", "Orbit" }, { "static", "Orbit" },
        { "switch", "route" }, { "match", "route" }, { "file", "scroll" },
        { "with", "scroll" },
        { "free", "dump" }, { "delete", "dump" }, { "del", "dump" },
        { "drop", "dump" }, { "keep", "hold" },
        { NULL, NULL }
    };
    if (peek_at(1).type == TOK_SYMBOL &&
        (is_text(peek_at(1), "=") || is_text(peek_at(1), "["))) {
        return;
    }
    for (int i = 0; HINTS[i][0] != NULL; i++) {
        if (is_text(start, HINTS[i][0])) {
            char expected[96];
            snprintf(expected, sizeof expected,
                     "a statement (did you mean '%s' instead?)", HINTS[i][1]);
            fail(27, expected, start);
        }
    }
}

/*   statement = ( "return" expr
 *               | type NAME "=" expr
 *               | NAME "=" expr
 *               | if
 *               | route                 (parse_route.c)
 *               | "chase" expr block
 *               | repeat
 *               | "stop" | "skip"
 *               | "dump" NAME           (parse_dump.c)
 *               | ( "print" | "emit" ) "(" [ expr | STRING ] ")"
 *               | call ) NEWLINE NEWLINE*
 * Returns the index of the new statement in stmts[]. */
static int parse_statement(void) {
    Token start = peek();
    int s;

    int length;
    if (is_number_word(start) ||
        is_keyword(start, "flag") || is_keyword(start, "latch") ||
        is_keyword(start, "hold") ||
        is_keyword(start, "array") || is_keyword(start, "trail") ||
        is_keyword(start, "atlas") || is_keyword(start, "text") ||
        is_keyword(start, "scroll") || is_keyword(start, "cell") ||
        (named_type_at(&length) && peek_at(length).type == TOK_NAME)) {
        s = parse_declare();
    } else if (is_keyword(start, "dump")) {
        s = parse_dump();
    } else if (is_keyword(start, "scan")) {
        /* scan(x) on its own: its result (1 or 0) isn't used. */
        s = new_stmt(STMT_CALL);
        stmts[s].value = parse_expr();
    } else if (is_keyword(start, "return")) {
        s = new_stmt(STMT_RETURN);
        advance();
        stmts[s].value = parse_expr();
        need_fit_bits(funcs[current_func].type, funcs[current_func].bits,
                      stmts[s].value);
    } else if (parse_enum_value() >= 0) {
        fail(39, "a statement (an enum's value does nothing by itself, and can't "
             "be changed)", start);
        return -1;
    } else if (is_call_start()) {
        s = new_stmt(STMT_CALL);
        stmts[s].value = parse_call();
    } else if (start.type == TOK_NAME && peek_at(1).type == TOK_SYMBOL &&
               is_text(peek_at(1), ".") && peek_at(2).type == TOK_NAME &&
               !(find_var(start) >= 0 && IS_SHAPE(vars[find_var(start)].type))) {
        /* math.x = 1: another file's orbit variable is read-only here. */
        int module = fetched_module(start, peek_at(1));
        int var = find_global(module, peek_at(2));
        if (var >= 0) {
            need_changeable(var, peek_at(2));
        }
        s = new_stmt(STMT_CALL);
        stmts[s].value = parse_expr();     /* reports what is wrong */
    } else if (start.type == TOK_NAME) {
        if (find_var(start) < 0) {
            hint_other_language(start);
        }
        s = parse_assign();
    } else if (is_keyword(start, "if")) {
        s = parse_if();
    } else if (is_keyword(start, "chase")) {
        s = new_stmt(STMT_CHASE);
        advance();
        stmts[s].value = parse_expr();
        need_num(stmts[s].value);
        hint_compare();
        stmts[s].body = parse_loop_body();
    } else if (is_keyword(start, "repeat")) {
        s = parse_repeat();
    } else if (is_keyword(start, "route")) {
        s = parse_route();
    } else if (is_keyword(start, "stop") || is_keyword(start, "skip")) {
        if (loop_depth == 0) {
            fail(20, "a chase or repeat loop around it", start);
        }
        s = new_stmt(is_text(start, "stop") ? STMT_STOP : STMT_SKIP);
        advance();
    } else if (is_keyword(start, "print") || is_keyword(start, "emit")) {
        /* print("text ${value}") or print(value): always in ( ). emit is
         * the same without the line break at the end. */
        int emit = is_text(start, "emit");
        s = new_stmt(emit ? STMT_EMIT : STMT_PRINT);
        advance();
        if (peek().type != TOK_SYMBOL || !is_text(peek(), "(")) {
            char expected[96];
            snprintf(expected, sizeof expected,
                     "( after %s (write %s(%s) with parentheses)",
                     emit ? "emit" : "print", emit ? "emit" : "print",
                     peek().type == TOK_STRING ? "\"text\"" : "value");
            fail(1, expected, peek());
        }
        advance();
        /* print() alone is an empty line, as in Python (value stays -1);
         * emit() writes nothing. */
        if (!(peek().type == TOK_SYMBOL && is_text(peek(), ")"))) {
            stmts[s].value = enum_as_text(parse_expr());
            need_printable(stmts[s].value);
            stmts[s].bits = value_bits(stmts[s].value);
        }
        expect_symbol(")");
    } else if (is_keyword(start, "enum")) {
        fail(39, "a statement (an enum is declared at the top of the file, next to "
             "the cells)", start);
        return -1;
    } else {
        fail(1, "a statement (return, i32, f64, text, if, route, chase, repeat, print, emit, scan or a name)", start);
        return -1;  /* not reached: fail() exits */
    }

    expect_type(TOK_NEWLINE, "newline");
    skip_newlines();
    return s;
}
