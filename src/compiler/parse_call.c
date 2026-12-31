/* parse_call.c: calls and the built-in cells.
 *
 * Calls to cells (also in fetched files: math.abs(x)), push / pull / len /
 * has, the text functions (upper, find, replace ...), i32(x), f64(x) and
 * text(x), scan, [...] lists, rev[t], t[i] and t[a:b] on a text, and the
 * hints for cells from other languages. */

#include "monorax.h"

static int text_function_node(Token name, int start, int count);

/* The names of the built-in cells (see parse_builtin). */
static const char *BUILTINS[] = { "push", "pull", "len", "has", "menu", "save",
                                  "wipe", "found", "wrap", NULL };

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
    { "i8",         "mx_text_i8",         1, { T_TEXT },                 T_NUM },
    { "i16",        "mx_text_i16",        1, { T_TEXT },                 T_NUM },
    { "i32",        "mx_text_i32",        1, { T_TEXT },                 T_NUM },
    { "i64",        "mx_text_i64",        1, { T_TEXT },                 T_NUM64 },
    { "u8",         "mx_text_u8",         1, { T_TEXT },                 T_NUM },
    { "u16",        "mx_text_u16",        1, { T_TEXT },                 T_NUM },
    { "u32",        "mx_text_u32",        1, { T_TEXT },                 T_NUM64 },
    { "u64",        "mx_text_u64",        1, { T_TEXT },                 T_UNUM64 },
    { "f8",         "mx_text_f8",         1, { T_TEXT },                 T_DEC },
    { "f16",        "mx_text_f16",        1, { T_TEXT },                 T_DEC },
    { "f32",        "mx_text_f32",        1, { T_TEXT },                 T_DEC },
    { "f64",        "mx_text_f64",        1, { T_TEXT },                 T_DEC },
    { "split",      "mx_text_split",      2, { T_TEXT, T_TEXT },         T_TRAIL | TEXT_VALUES },
    { "join",       "mx_text_joined",     2, { T_TRAIL | TEXT_VALUES, T_TEXT }, T_TEXT },
    /* print(s) of an enum: made by enum_as_text (a program can't write a
     * name with a space in it) */
    { "enum text",  "mx_enum_text",       2, { T_NUM, T_NUM },           T_TEXT },
    { NULL, NULL, 0, { T_NUM }, T_NUM }
};

int enum_text_function(void) {
    return (int)(sizeof TEXT_FUNCTIONS / sizeof TEXT_FUNCTIONS[0]) - 2;
}

/* Which text function is called name, or -1. (i32, f64 ... are keywords,
 * so they only count when the token is one.) */
static int text_function(Token name) {
    for (int i = 0; TEXT_FUNCTIONS[i].name != NULL; i++) {
        if (is_text(name, TEXT_FUNCTIONS[i].name) &&
            (name.type == TOK_KEYWORD) == is_number_word(name)) {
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

/* An entry of a [...]: a number or a text, the same kind as the first entry
 * of its column (first is -1 for the first entry itself). A key can't be
 * a float. */
static void need_element(int n, int first, int is_key) {
    if (first < 0) {
        if (nodes[n].type != T_TEXT && !IS_SHAPE(nodes[n].type) && !IS_ENUM(nodes[n].type)) {
            need_number(n);
        }
        first = n;
    }
    if (IS_SHAPE(nodes[first].type) || IS_SHAPE(nodes[n].type) ||
        IS_ENUM(nodes[first].type) || IS_ENUM(nodes[n].type)) {
        if (nodes[n].type != nodes[first].type) {
            char expected[160];
            snprintf(expected, sizeof expected, "a %s, like the first one (a [...] "
                     "holds one kind of value)", type_name(nodes[first].type));
            fail(28, expected, nodes[n].op);
        }
        return;
    }
    if (nodes[first].type == T_TEXT && nodes[n].type != T_TEXT) {
        fail(28, "a text, like the first one (a [...] holds texts or ints, "
             "not both)", nodes[n].op);
    }
    if (nodes[first].type != T_TEXT && nodes[n].type == T_TEXT) {
        fail(28, "an int, like the first one (a [...] holds texts or ints, "
             "not both)", nodes[n].op);
    }
    if (nodes[n].type != T_TEXT && is_key) {
        need_num(n);
    } else if (nodes[n].type != T_TEXT) {
        need_number(n);
    }
}

/* What goes into a collection, or is looked up in one, must be of the
 * kind it holds there: a text or a number. */
static void need_kind(Type kind, int n) {
    if (is_int(kind)) {
        need_num(n);
    } else {
        need_fit(kind, n);
    }
}

/* What a [...] whose elements have this type gets added to its own. */
static Type contents_of(Type element) {
    return IS_ENUM(element) ? element & ELEM_MASK : element & SHAPE_MASK;
}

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
        int is_pair = peek().type == TOK_SYMBOL && is_text(peek(), ":");
        need_element(key, count == 0 ? -1 : list[0], is_pair);
        list[count++] = key;
        if (pairs < 0) {
            pairs = is_pair;
        } else if (pairs != is_pair) {
            fail(28, pairs ? "key: value (every entry of an atlas has a key)"
                           : ", (pairs and plain values can't be mixed)", peek());
        }
        if (is_pair) {
            advance();
            int value = parse_expr();
            need_element(value, count == 1 ? -1 : list[1], 0);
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
    /* What it holds: texts, shapes or numbers, decided by the first entry.
     * With a float anywhere, all its numbers are f64s: [1, 2.5]. */
    Type type = pairs < 0 ? T_LITERAL_EMPTY : pairs ? T_LITERAL_PAIRS : T_LITERAL_LIST;
    if (pairs == 1) {
        if (IS_SHAPE(nodes[list[0]].type)) {
            fail(28, "i32 or text as a key (a shape can be a value: [\"a\": p])",
                 nodes[list[0]].op);
        }
        if (IS_ENUM(nodes[list[0]].type)) {
            fail(28, "i32 or text as a key (an enum can be a value: [\"a\": Status.SEA])",
                 nodes[list[0]].op);
        }
        type |= (nodes[list[0]].type == T_TEXT ? TEXT_KEYS : 0) |
                (nodes[list[1]].type == T_TEXT ? TEXT_VALUES : 0) |
                contents_of(nodes[list[1]].type);
    } else if (pairs == 0 && nodes[list[0]].type == T_TEXT) {
        type |= TEXT_VALUES;
    } else if (pairs == 0) {
        type |= contents_of(nodes[list[0]].type);
    }
    for (int i = pairs == 1; i < count; i += pairs == 1 ? 2 : 1) {
        if (nodes[list[i]].type == T_DEC) {
            type |= elem_flags(T_DEC, 0);
            break;
        }
    }
    Expr e = { EXPR_LIST, list_slot, open, arg_count,
               pairs == 1 ? count / 2 : count, type, 0 };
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
    int var = find_var(name);
    if (var < 0 && peek().type == TOK_SYMBOL && is_text(peek(), ".")) {
        /* rev[lexer.kinds]: a fetched file's orbit variable (read only) */
        int module = fetched_module(name, advance());
        name = expect_type(TOK_NAME, "the name of an Orbit variable");
        var = find_global(module, name);
        if (var < 0) {
            char expected[200];
            snprintf(expected, sizeof expected, "an Orbit variable (%s.rax has "
                     "no Orbit variable called %.*s)", modules[module].name,
                     name.len, name.start);
            fail(30, expected, name);
        }
        if (!IS_SHAPE(vars[var].type) && SHAPE_ID(vars[var].type) < 0) {
            if (!is_collection(vars[var].type) && vars[var].type != T_TEXT) {
                fail(28, "an array, trail, atlas or text to go through backwards", name);
            }
            expect_symbol("]");
            Expr e = { EXPR_REV, 0, name, var, 0, vars[var].type, 0 };
            return new_node(e);
        }
    }
    if (var >= 0 && (IS_SHAPE(vars[var].type) || SHAPE_ID(vars[var].type) >= 0)) {
        /* rev[e.path]: a field */
        Expr root = { EXPR_VARIABLE, var, name, 0, 1, vars[var].type, 0 };
        int n = parse_postfix(new_node(root));
        var = (int)nodes[n].value;
        name = nodes[n].op;
        if (!is_collection(vars[var].type) && vars[var].type != T_TEXT) {
            fail(28, "an array, trail, atlas or text to go through backwards", name);
        }
    } else {
        var = collection_or_text_var(name);
    }
    expect_symbol("]");
    Expr e = { EXPR_REV, 0, name, var, 0, vars[var].type, 0 };
    return new_node(e);
}

/* Arguments: "(" [ expr { "," expr } ] ")", stored in args[]. Returns
 * where they start; *count gets how many. */
int parse_arguments(int *count) {
    expect_symbol("(");
    int list[MAX_PARAMS];
    *count = 0;
    if (!is_text(peek(), ")")) {
        while (1) {
            if (*count == MAX_PARAMS) {
                fail(18, "at most 32 arguments", peek());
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

void wrong_count(Token name, int wanted, int got) {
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
    if (is_text(name, "menu")) {
        /* menu(options): the index of the option picked, or -1. */
        if (count != 1) {
            wrong_count(name, 1, count);
        }
        int options = args[start];
        Type t = nodes[options].type;
        if (!(BASE(t) == T_ARRAY || BASE(t) == T_TRAIL || BASE(t) == T_LITERAL_LIST) ||
            !(t & TEXT_VALUES)) {
            fail(28, "a trail(text) or array(text) of options, like "
                 "menu([\"Start\", \"Exit\"])", nodes[options].op);
        }
        Expr e = { EXPR_BUILTIN, B_MENU, name, start, count, T_NUM, 0 };
        return new_node(e);
    }
    /* save, wipe, found, and push / pull / has on a scroll: a file
     * (parse_scroll.c). */
    if (is_text(name, "save") || is_text(name, "wipe") || is_text(name, "found") ||
        (count > 0 && nodes[args[start]].type == T_SCROLL)) {
        return parse_scroll_builtin(name, start, count);
    }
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
    if (id == B_PUSH || id == B_PULL) {
        need_changeable((int)nodes[args[start]].value, nodes[args[start]].op);
    }

    if (id == B_PUSH && BASE(t) != T_TRAIL) {
        fail(28, BASE(t) == T_ARRAY
             ? "a trail (an array has a fixed length; use a trail to push)"
             : "a trail (to add to an atlas, write a[key] = value)",
             nodes[args[start]].op);
    }
    if (id == B_PULL) {
        if (BASE(t) == T_ARRAY) {
            fail(28, "a trail or atlas (an array has a fixed length)",
                 nodes[args[start]].op);
        }
        if (BASE(t) == T_TRAIL && count != 1) {
            wrong_count(name, 1, count);
        }
        if (BASE(t) == T_ATLAS && count != 2) {
            fail(16, "2 arguments for pull from an atlas: pull(a, key)", name);
        }
    }
    /* push(t, value) and pull(t) work on elements; pull(a, key) and
     * has(a, key) on an atlas's keys; has(t, x) on the elements. */
    Type result = T_NUM;
    if (count == 2) {
        int keyed = BASE(t) == T_ATLAS && id != B_PUSH;
        if (!keyed && ELEM_CODE(t) && (id == B_PUSH || elem_type(t) == T_DEC)) {
            need_fit_bits(elem_type(t), elem_bits(t), args[start + 1]);
        } else {
            need_kind(keyed ? key_type(t) : elem_type(t), args[start + 1]);
        }
    }
    int bits = 0;
    if (id == B_PULL) {
        result = elem_type(t);
        bits = ELEM_CODE(t) ? elem_bits(t) : 0;
    }
    Expr e = { EXPR_BUILTIN, id, name, start, count, result, bits };
    return new_node(e);
}

/* Unknown cells that are well known from other languages. */
static void hint_unknown_cell(Token name) {
    static const char *HINTS[][2] = {
        { "free", "dump" }, { "append", "push" }, { "pop", "pull" }, { "length", "len" },
        { "size", "len" }, { "contains", "has" }, { "reversed", "rev[...]" },
        { "reverse", "rev[...]" }, { "printf", "print" }, { "input", "scan" },
        { "read", "scan" }, { "scanf", "scan" }, { "str", "text" },
        { "int", "i32" }, { "atoi", "i32" }, { "toupper", "upper" },
        { "toUpperCase", "upper" }, { "tolower", "lower" },
        { "toLowerCase", "lower" }, { "trim", "strip" }, { "indexOf", "find" },
        { "index", "find" }, { "strlen", "len" }, { "substr", "t[a:b]" },
        { "substring", "t[a:b]" }, { "isnumeric", "isnum" }, { "float", "f64" },
        { "atof", "f64" }, { "num", "i32" }, { "dec", "f64" },
        { "open", "scroll" }, { "write", "push" },
        { "readline", "pull" }, { "exists", "found" }, { "flush", "save" },
        { "truncate", "wipe" }, { NULL, NULL }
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
    Type type;
    int bits = 0;
    if (number_word(name, &type, &bits) && bits > 0 && !is_small_float(bits)) {
        bits = 0;                       /* i8(t) ... i64(t): as its type says */
    }
    Expr e = { EXPR_TEXTFN, id, name, start, count, fn->result, bits };
    return new_node(e);
}

/* i8(x) ... u64(x) and f8(x) ... f64(x). From a text they read the number in it (see
 * TEXT_FUNCTIONS). An int must fit the new width, or the program stops
 * (gen_fits); a float's decimals are dropped, rounding toward zero like
 * int() in Python. f64(n) of an int makes it a float. */
int parse_conversion(Token name) {
    int count;
    int start = parse_arguments(&count);
    if (count != 1) {
        wrong_count(name, 1, count);
    }
    int value = args[start];
    if (!is_text(name, "flag")) {
        value = args[start] = enum_as_number(value);
    }
    if (is_text(name, "flag")) {
        /* flag(n): 1 if n isn't 0, else 0. It is just n != 0. */
        need_number(value);
        static const char NOT_EQUAL[] = "!=";
        Token op = { TOK_SYMBOL, NOT_EQUAL, 2, name.line };
        Expr zero = { EXPR_NUMBER, 0, name, 0, 0,
                      nodes[value].type == T_DEC ? T_DEC : T_NUM, 0 };
        return new_binary(op, value, new_node(zero));
    }
    if (nodes[value].type == T_TEXT) {
        return text_function_node(name, start, count);
    }
    int bits = 0;
    Type to = T_NUM;
    number_word(name, &to, &bits);
    if (to == T_DEC) {
        need_number(value);
        need_fit_bits(to, bits, value); /* f16(70000.0) too */
    } else if (!is_number(nodes[value].type)) {
        need_fit(T_TEXT, value);        /* says what it wants */
    } else if (is_int(nodes[value].type)) {
        need_fit_bits(to, bits, value); /* i8(300) is an error right away */
    }
    Type from = nodes[value].type;
    int has = is_number(from) ? value_bits(value) : 0;
    if (from == to && (has == bits || (to == T_NUM && has > 0 && has <= bits))) {
        return value;                   /* already that */
    }
    Expr e = { EXPR_CONVERT, 0, name, value, 0, to, bits };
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
    int value = enum_as_text(args[start]);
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
    int value = find_var(name);
    if (value >= 0 && BASE(vars[value].type) == T_CELL &&
        !(peek().type == TOK_SYMBOL && is_text(peek(), "."))) {
        return parse_value_call(name, value);   /* f(x) with f a cell variable */
    }
    if (peek().type == TOK_SYMBOL && is_text(peek(), ".")) {
        module = fetched_module(name, peek());
        advance();
        name = expect_type(TOK_NAME, "the name of a cell after the dot");
    } else if (text_function(name) >= 0) {
        return parse_text_function(name);
    } else if (is_text(name, "wrap")) {
        return parse_wrap(name);            /* see fold.c */
    } else if (is_builtin(name)) {
        return parse_builtin(name);
    }
    int f = find_func(module, name);
    if (f < 0 && module != current_module) {
        char expected[160];
        snprintf(expected, sizeof expected, "a cell that %s.rax has",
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
    /* An int parameter takes any int. A collection parameter shares the
     * caller's collection, so it must be a variable of exactly that type. */
    for (int i = 0; i < count; i++) {
        Type want = funcs[f].param_types[i];
        int arg = args[start + i];
        if (is_number(want)) {
            need_fit_bits(want, funcs[f].param_bits[i], arg);
        } else if (BASE(want) == T_CELL || IS_ENUM(want)) {
            need_fit(want, arg);        /* a cell, or a cell variable */
        } else if (want == T_TEXT) {
            need_fit(T_TEXT, arg);      /* the cell gets its own copy */
        } else if (need_shared_arg(want, arg)) {
            /* The cell may change it: another file's orbit collection
             * can't go there (it is read-only here). */
            int var = root_of((int)nodes[arg].value);
            if (is_global(var) && vars[var].module != current_module) {
                need_changeable(var, nodes[arg].op);
            }
        }
    }
    Expr e = { EXPR_CALL, f, name, start, count, funcs[f].type, 0 };
    return new_node(e);
}

/* An argument for a collection or shape parameter, which the cell shares.
 * A variable (or field) must be of exactly that type. A value made for the
 * call, like derive(p), Point(x: 1) or [1, 2], is made, shared for the
 * call and freed after it (gen_call). A scroll must be a variable. Gives 1
 * for a variable, 0 for a value made for the call. */
int need_shared_arg(Type want, int arg) {
    if (nodes[arg].kind != EXPR_VARIABLE && (is_collection(want) || IS_SHAPE(want))) {
        need_fit(want, arg);
        return 0;
    }
    if (nodes[arg].kind != EXPR_VARIABLE || nodes[arg].type != want) {
        char expected[200];
        snprintf(expected, sizeof expected,
                 "a%s %s variable (the cell shares it with you)",
                 article(want),
                 type_name(want));
        fail(28, expected, nodes[arg].op);
    }
    return 1;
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
 * Read one line into an int or text variable, after showing the prompt. */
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
        fail(28, "an int, float or text variable to scan into, like scan(name)",
             nodes[target].op);
    }
    if (nodes[target].type == T_NUM && vars[nodes[target].value].bits == 1) {
        fail(28, "an int, float or text variable to scan into (scan into an int, "
             "then set the flag from it)", nodes[target].op);
    }
    int prompt = -1;
    if (count == 2) {
        prompt = args[start];
        need_fit(T_TEXT, prompt);
    }
    int var = (int)nodes[target].value;
    need_changeable(var, nodes[target].op);
    ban_slot(var);                      /* scan gets its address */
    note_changed(var);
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
