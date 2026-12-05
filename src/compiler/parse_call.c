/* parse_call.c: calls and the built-in cells.
 *
 * Calls to cells (also in fetched files: math.abs(x)), push / pull / len /
 * has, the text functions (upper, find, replace ...), num(x), dec(x) and
 * text(x), scan, [...] lists, rev[t], t[i] and t[a:b] on a text, and the
 * hints for cells from other languages. */

#include "monorax.h"

static int text_function_node(Token name, int start, int count);

/* The names of the built-in cells (see parse_builtin). */
static const char *BUILTINS[] = { "push", "pull", "len", "has", NULL };

const TextFunction TEXT_FUNCTIONS[] = {
    { "upper",      "mx_text_upper",      1, { T_TEXT },                 T_TEXT },
    { "lower",      "mx_text_lower",      1, { T_TEXT },                 T_TEXT },
    { "strip",      "mx_text_strip",      1, { T_TEXT },                 T_TEXT },
    { "lstrip",     "mx_text_lstrip",     1, { T_TEXT },                 T_TEXT },
    { "rstrip",     "mx_text_rstrip",     1, { T_TEXT },                 T_TEXT },
    { "find",       "mx_text_find",       2, { T_TEXT, T_TEXT },         T_NUM },
    { "count",      "mx_text_count",      2, { T_TEXT, T_TEXT },         T_NUM },
    { "startswith", "mx_text_startswith", 2, { T_TEXT, T_TEXT },         T_NUM },
    { "endswith",   "mx_text_endswith",   2, { T_TEXT, T_TEXT },         T_NUM },
    { "replace",    "mx_text_replace",    3, { T_TEXT, T_TEXT, T_TEXT }, T_TEXT },
    { "ord",        "mx_text_ord",        1, { T_TEXT },                 T_NUM },
    { "chr",        "mx_text_chr",        1, { T_NUM },                  T_TEXT },
    { "isdigit",    "mx_text_isdigit",    1, { T_TEXT },                 T_NUM },
    { "isalpha",    "mx_text_isalpha",    1, { T_TEXT },                 T_NUM },
    { "isalnum",    "mx_text_isalnum",    1, { T_TEXT },                 T_NUM },
    { "isspace",    "mx_text_isspace",    1, { T_TEXT },                 T_NUM },
    { "isupper",    "mx_text_isupper",    1, { T_TEXT },                 T_NUM },
    { "islower",    "mx_text_islower",    1, { T_TEXT },                 T_NUM },
    { "isnum",      "mx_text_isnum",      1, { T_TEXT },                 T_NUM },
    { "num",        "mx_text_num",        1, { T_TEXT },                 T_NUM },
    { "dec",        "mx_text_dec",        1, { T_TEXT },                 T_DEC },
    { NULL, NULL, 0, { T_NUM }, T_NUM }
};

/* Which text function is called name, or -1. (num and dec are keywords,
 * so they only count when the token is one.) */
static int text_function(Token name) {
    for (int i = 0; TEXT_FUNCTIONS[i].name != NULL; i++) {
        if (is_text(name, TEXT_FUNCTIONS[i].name) &&
            (name.type == TOK_KEYWORD) == (is_text(name, "num") || is_text(name, "dec"))) {
            return i;
        }
    }
    return -1;
}

int is_builtin(Token name) {
    for (int i = 0; BUILTINS[i] != NULL; i++) {
        if (is_text(name, BUILTINS[i])) {
            return 1;
        }
    }
    return name.type == TOK_NAME && text_function(name) >= 0;
}

/* ---------- collections ---------- */

/*   list = "[" [ expr { "," expr } | expr ":" expr { "," expr ":" expr } ] "]"
 * Line breaks inside [ ] are ignored, so a long list can span lines. */
int parse_list(void) {
    Token open = advance();
    int entries[256];
    int *list = entries;
    int count = 0, room = 256, pairs = -1;
    while (!is_text(peek(), "]")) {
        if (count + 2 > room) {
            room *= 2;
            int *bigger = xmalloc(sizeof(int) * room);
            memcpy(bigger, list, sizeof(int) * count);
            if (list != entries) free(list);
            list = bigger;
        }
        int key = parse_expr();
        need_num(key);
        list[count++] = key;
        int is_pair = peek().type == TOK_SYMBOL && is_text(peek(), ":");
        if (pairs < 0) {
            pairs = is_pair;
        } else if (pairs != is_pair) {
            fail(28, pairs ? "key: value (every entry of an atlas has a key)"
                           : ", (pairs and plain values can't be mixed)", peek());
        }
        if (is_pair) {
            advance();
            int value = parse_expr();
            need_num(value);
            list[count++] = value;
        }
        if (!is_text(peek(), ",")) {
            break;
        }
        advance();
    }
    expect_symbol("]");

    int list_slot = new_hidden_var();
    ban_slot(list_slot);                /* holds the list while it's built */
    Expr e = { EXPR_LIST, list_slot, open, arg_count,
               pairs == 1 ? count / 2 : count,
               pairs < 0 ? T_LITERAL_EMPTY : pairs ? T_LITERAL_PAIRS
                                                   : T_LITERAL_LIST, 0 };
    for (int i = 0; i < count; i++) {
        args[arg_count++] = list[i];
    }
    if (list != entries) free(list);
    return new_node(e);
}

/* Look up a name that must be a collection variable, for t[i] and rev[t]. */
int collection_var(Token name) {
    int var = find_var(name);
    if (var < 0) {
        fail(12, "a declared variable", name);
    }
    if (!is_collection(vars[var].type)) {
        char expected[160];
        snprintf(expected, sizeof expected,
                 "an array, trail or atlas (%.*s is a %s)", name.len, name.start,
                 type_name(vars[var].type));
        fail(28, expected, name);
    }
    return var;
}

/* The same, but a text is fine too (t[i], rev[t], repeat c in t). */
int collection_or_text_var(Token name) {
    int var = find_var(name);
    if (var >= 0 && vars[var].type == T_TEXT) {
        return var;
    }
    return collection_var(name);
}

/*   rev = "rev" "[" NAME "]": the collection, back to front */
int parse_rev(void) {
    expect_keyword("rev");
    expect_symbol("[");
    Token name = expect_type(TOK_NAME, "the name of an array, trail, atlas or text");
    int var = collection_or_text_var(name);
    expect_symbol("]");
    Expr e = { EXPR_REV, 0, name, var, 0, vars[var].type, 0 };
    return new_node(e);
}

/* Arguments: "(" [ expr { "," expr } ] ")", stored in args[]. Returns
 * where they start; *count gets how many. */
static int parse_arguments(int *count) {
    expect_symbol("(");
    int list[MAX_PARAMS];
    *count = 0;
    if (!is_text(peek(), ")")) {
        while (1) {
            if (*count == MAX_PARAMS) {
                fail(18, "at most 6 arguments", peek());
            }
            list[(*count)++] = parse_expr();
            if (!is_text(peek(), ",")) {
                break;
            }
            advance();
        }
    }
    expect_symbol(")");
    /* Copy them into args[] only now: an argument may hold its own call,
     * whose arguments must not end up in between. */
    int start = arg_count;
    for (int i = 0; i < *count; i++) {
        args[arg_count++] = list[i];
    }
    return start;
}

static void wrong_count(Token name, int wanted, int got) {
    static char got_text[32];
    snprintf(got_text, sizeof got_text, "%d argument%s", got,
             got == 1 ? "" : "s");
    char expected[64];
    snprintf(expected, sizeof expected, "%d argument%s for %.*s", wanted,
             wanted == 1 ? "" : "s", name.len, name.start);
    Token t = { TOK_NAME, got_text, (int)strlen(got_text), name.line };
    fail(16, expected, t);
}

/*   push(t, value)   add value to the end of trail t; gives the new length
 *   pull(t)          remove the last value of trail t and give it
 *   pull(a, key)     remove key from atlas a and give its value (0 if none)
 *   len(t)           how many elements (or keys)
 *   has(t, x)        atlas: is x a key? array / trail: is x one of the values? */
static int parse_builtin(Token name) {
    int count;
    int start = parse_arguments(&count);
    int id = is_text(name, "push") ? B_PUSH : is_text(name, "pull") ? B_PULL
           : is_text(name, "len") ? B_LEN : B_HAS;
    int wanted = (id == B_LEN) ? 1 : (id == B_PULL) ? -1 : 2;
    if (count == 0 || (wanted > 0 && count != wanted)) {
        wrong_count(name, wanted > 0 ? wanted : 1, count);
    }
    Type t = nodes[args[start]].type;
    if (t == T_TEXT) {
        /* len(t) and has(t, part) take any text, like Python's len() and
         * in. A text never changes, so push and pull can't work on one. */
        if (id == B_PUSH || id == B_PULL) {
            fail(28, "a trail (a text can't change; make a new one, like "
                 "t = t + \"!\")", nodes[args[start]].op);
        }
        if (id == B_HAS) {
            need_fit(T_TEXT, args[start + 1]);
        }
        Expr e = { EXPR_BUILTIN, id, name, start, count, T_NUM, 0 };
        return new_node(e);
    }
    need_collection_var(args[start], "the name of an array, trail, atlas or text");

    if (id == B_PUSH && t != T_TRAIL) {
        fail(28, t == T_ARRAY
             ? "a trail (an array has a fixed length; use a trail to push)"
             : "a trail (to add to an atlas, write a[key] = value)",
             nodes[args[start]].op);
    }
    if (id == B_PULL) {
        if (t == T_ARRAY) {
            fail(28, "a trail or atlas (an array has a fixed length)",
                 nodes[args[start]].op);
        }
        if (t == T_TRAIL && count != 1) {
            wrong_count(name, 1, count);
        }
        if (t == T_ATLAS && count != 2) {
            fail(16, "2 arguments for pull from an atlas: pull(a, key)", name);
        }
    }
    for (int i = 1; i < count; i++) {
        need_num(args[start + i]);
    }
    Expr e = { EXPR_BUILTIN, id, name, start, count, T_NUM, 0 };
    return new_node(e);
}

/* Unknown cells that are well known from other languages. */
static void hint_unknown_cell(Token name) {
    if (is_text(name, "split") || is_text(name, "join")) {
        fail(15, "a cell that exists (split and join need collections of "
             "text, which Monorax doesn't have yet)", name);
    }
    static const char *HINTS[][2] = {
        { "append", "push" }, { "pop", "pull" }, { "length", "len" },
        { "size", "len" }, { "contains", "has" }, { "reversed", "rev[...]" },
        { "reverse", "rev[...]" }, { "printf", "print" }, { "input", "scan" },
        { "read", "scan" }, { "scanf", "scan" }, { "str", "text" },
        { "int", "num" }, { "atoi", "num" }, { "toupper", "upper" },
        { "toUpperCase", "upper" }, { "tolower", "lower" },
        { "toLowerCase", "lower" }, { "trim", "strip" }, { "indexOf", "find" },
        { "index", "find" }, { "strlen", "len" }, { "substr", "t[a:b]" },
        { "substring", "t[a:b]" }, { "isnumeric", "isnum" }, { "float", "dec" },
        { "atof", "dec" }, { NULL, NULL }
    };
    for (int i = 0; HINTS[i][0] != NULL; i++) {
        if (is_text(name, HINTS[i][0])) {
            char expected[96];
            snprintf(expected, sizeof expected,
                     "a cell that exists (did you mean '%s' instead?)",
                     HINTS[i][1]);
            fail(15, expected, name);
        }
    }
    fail(15, "a cell that exists", name);
}

static int parse_text_function(Token name) {
    int count;
    int start = parse_arguments(&count);
    return text_function_node(name, start, count);
}

/* The arguments are read: check them and make the node. */
static int text_function_node(Token name, int start, int count) {
    int id = text_function(name);
    const TextFunction *fn = &TEXT_FUNCTIONS[id];
    if (count != fn->count) {
        wrong_count(name, fn->count, count);
    }
    for (int i = 0; i < count; i++) {
        need_fit(fn->args[i], args[start + i]);
    }
    Expr e = { EXPR_TEXTFN, id, name, start, count, fn->result, 0 };
    return new_node(e);
}

/* num(x) and dec(x). From a text they read the number in it (see
 * TEXT_FUNCTIONS). num(d) of a dec drops the decimals (rounding toward
 * zero, like int() in Python) and gives a num(64), so nothing is lost
 * before it is stored; dec(n) of a num makes it a dec. */
int parse_conversion(Token name) {
    int count;
    int start = parse_arguments(&count);
    if (count != 1) {
        wrong_count(name, 1, count);
    }
    int value = args[start];
    if (nodes[value].type == T_TEXT) {
        return text_function_node(name, start, count);
    }
    int to_dec = is_text(name, "dec");
    if (to_dec) {
        need_number(value);
    } else if (!is_number(nodes[value].type)) {
        need_fit(T_TEXT, value);        /* says what it wants */
    }
    Type from = nodes[value].type;
    if ((to_dec && from == T_DEC) || (!to_dec && is_int(from))) {
        return value;                   /* already that */
    }
    Expr e = { EXPR_CONVERT, 0, name, value, 0, to_dec ? T_DEC : T_NUM64, 0 };
    return new_node(e);
}

/* text(x): x as text, the same as "${x}". */
int parse_to_text(void) {
    Token name = advance();
    int count;
    int start = parse_arguments(&count);
    if (count != 1) {
        wrong_count(name, 1, count);
    }
    int value = args[start];
    need_printable(value);
    Part *p = &parts[part_count++];
    memset(p, 0, sizeof *p);
    p->kind = PART_VALUE;
    p->expr = value;
    p->base = 10;
    p->decimals = -1;
    p->bits = value_bits(value);
    int text_slot = new_hidden_var();
    ban_slot(text_slot);
    Expr e = { EXPR_TEXT, text_slot, name, part_count - 1, 1, T_TEXT, 0 };
    return new_node(e);
}

/* The file the current file fetched as name, for name.cell(...). A
 * variable before the dot is a method call from another language. */
int fetched_module(Token name, Token dot) {
    Module *m = &modules[current_module];
    for (int i = 0; i < m->fetch_count; i++) {
        if (same_name(m->fetch_names[i], name)) {
            return m->fetched[i];
        }
    }
    if (find_var(name) >= 0) {
        /* t.upper(): say how it is written here. */
        Token method = peek_at(1);
        if (method.type == TOK_NAME && (text_function(method) >= 0 || is_builtin(method))) {
            char expected[200];
            snprintf(expected, sizeof expected, "a valid character (Monorax "
                     "has no methods: write %.*s(%.*s) instead of %.*s.%.*s())",
                     method.len, method.start, name.len, name.start,
                     name.len, name.start, method.len, method.start);
            fail(8, expected, dot);
        }
        fail(8, "a valid character (Monorax has no methods: write "
             "push(t, 5) instead of t.push(5))", dot);
    }
    char expected[160];
    snprintf(expected, sizeof expected,
             "a fetched file (write fetch %.*s at the top of the file)",
             name.len, name.start);
    fail(30, expected, name);
    return -1;
}

int parse_call(void) {
    Token name = advance();
    int module = current_module;
    if (peek().type == TOK_SYMBOL && is_text(peek(), ".")) {
        module = fetched_module(name, peek());
        advance();
        name = expect_type(TOK_NAME, "the name of a cell after the dot");
    } else if (text_function(name) >= 0) {
        return parse_text_function(name);
    } else if (is_builtin(name)) {
        return parse_builtin(name);
    }
    int f = find_func(module, name);
    if (f < 0 && module != current_module) {
        char expected[160];
        snprintf(expected, sizeof expected, "a cell that %s.mx has",
                 modules[module].name);
        fail(15, expected, name);
    }
    if (f < 0) {
        hint_unknown_cell(name);
    }
    int count;
    int start = parse_arguments(&count);
    if (count != funcs[f].param_count) {
        wrong_count(name, funcs[f].param_count, count);
    }
    /* A num parameter takes any num. A collection parameter shares the
     * caller's collection, so it must be a variable of exactly that type. */
    for (int i = 0; i < count; i++) {
        Type want = funcs[f].param_types[i];
        int arg = args[start + i];
        if (is_number(want)) {
            need_fit_bits(want, funcs[f].param_bits[i], arg);
        } else if (want == T_TEXT) {
            need_fit(T_TEXT, arg);      /* the cell gets its own copy */
        } else if (nodes[arg].kind != EXPR_VARIABLE || nodes[arg].type != want) {
            char expected[128];
            snprintf(expected, sizeof expected,
                     "a%s %s variable (the cell shares it with you)",
                     want == T_ARRAY || want == T_ATLAS ? "n" : "",
                     type_name(want));
            fail(28, expected, nodes[arg].op);
        }
    }
    Expr e = { EXPR_CALL, f, name, start, count, funcs[f].type, 0 };
    return new_node(e);
}

/* name( or file.name( */
int is_call_start(void) {
    if (peek().type != TOK_NAME || peek_at(1).type != TOK_SYMBOL) {
        return 0;
    }
    if (is_text(peek_at(1), "(")) {
        return 1;
    }
    return is_text(peek_at(1), ".") && peek_at(2).type == TOK_NAME &&
           peek_at(3).type == TOK_SYMBOL && is_text(peek_at(3), "(");
}

/*   scan = "scan" "(" [ expr "," ] NAME ")"
 * Read one line into a num or text variable, after showing the prompt. */
int parse_scan(void) {
    Token scan = advance();
    int count;
    int start = parse_arguments(&count);
    if (count < 1 || count > 2) {
        fail(16, "1 or 2 arguments for scan: scan(x) or scan(\"prompt\", x)", scan);
    }
    int target = args[start + count - 1];
    if (nodes[target].kind != EXPR_VARIABLE ||
        (!is_number(nodes[target].type) && nodes[target].type != T_TEXT)) {
        fail(28, "a num, dec or text variable to scan into, like scan(name)",
             nodes[target].op);
    }
    int prompt = -1;
    if (count == 2) {
        prompt = args[start];
        need_fit(T_TEXT, prompt);
    }
    int var = (int)nodes[target].value;
    ban_slot(var);                      /* scan gets its address */
    Expr e = { EXPR_SCAN, var, scan, prompt, nodes[target].type, T_NUM, vars[var].bits };
    return new_node(e);
}

/* t[i] or t[a:b] on a text. A slice's ends are both optional: t[:3],
 * t[2:], t[:]. */
int parse_text_index(Token name, int var) {
    int ends[2] = { -1, -1 };
    if (!(peek().type == TOK_SYMBOL && is_text(peek(), ":"))) {
        ends[0] = parse_expr();
        need_num(ends[0]);
    }
    if (peek().type == TOK_SYMBOL && is_text(peek(), ":")) {
        advance();
        if (!is_text(peek(), "]")) {
            ends[1] = parse_expr();
            need_num(ends[1]);
        }
        expect_symbol("]");
        int start = arg_count;
        args[arg_count++] = ends[0];
        args[arg_count++] = ends[1];
        Expr e = { EXPR_SLICE, var, name, start, 0, T_TEXT, 0 };
        return new_node(e);
    }
    expect_symbol("]");
    Expr e = { EXPR_INDEX, 0, name, var, ends[0], T_TEXT, 0 };
    return new_node(e);
}
