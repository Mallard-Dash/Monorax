/* types.c: types and variables.
 *
 * Reading a type (i8 ... u64, f8 ... f64, text, collections), the type
 * checks the parser runs while it builds the tree (need_num, need_fit,
 * need_fit_bits ...), and the variables in scope: their slots, and how
 * often each is used (which decides what goes in a register). */

#include "monorax.h"

/* ---------- parse functions ---------- */

/* Did the type just read say what its collection holds, like trail(text)?
 * Without it, a declaration works it out from its value. */
int type_given = 0;

/* One kind of element: a number type, text, a shape or an enum. */
static Type parse_element(void) {
    need_no_scroll(peek().type == TOK_KEYWORD && is_text(peek(), "scroll") ? T_SCROLL : T_NUM,
                   peek(), "a number type, text or a shape in a collection");
    need_no_cell(peek().type == TOK_KEYWORD && is_text(peek(), "cell") ? T_CELL : T_NUM,
                 peek(), "a number type, text or a shape in a collection");
    if (peek().type == TOK_KEYWORD && is_text(peek(), "text")) {
        advance();
        return T_TEXT;
    }
    int length;
    Type named = named_type_at(&length);
    if (named) {
        pos += length;
        return IS_ENUM(named) ? T_NUM | (named & ELEM_MASK) : named;
    }
    Type type;
    int bits;
    if (number_word(peek(), &type, &bits)) {
        advance();
        return T_NUM | elem_flags(type, bits);
    }
    fail(28, "a number type like i32, text, a shape or an enum (a collection "
         "holds numbers, texts, shapes or enums)", peek());
    return T_NUM;
}

/* After array, trail or atlas: what it holds, if given.
 *   contents = "(" element ")"                (array, trail)
 *            | "(" element ":" element ")"    (atlas: key: value)
 * Gives TEXT_VALUES / TEXT_KEYS / ELEM_BITS to add to the type. A "(" only starts it
 * when int or text follows, so in "cell trail () {" the parser still
 * reports the missing name. */
static Type parse_contents(int atlas) {
    int length;
    int shape_next = 0;
    if (peek().type == TOK_SYMBOL && is_text(peek(), "(")) {
        pos++;
        shape_next = named_type_at(&length) != 0;
        pos--;
    }
    if (!(peek().type == TOK_SYMBOL && is_text(peek(), "(") &&
          (shape_next || (peek_at(1).type == TOK_KEYWORD &&
          (is_number_word(peek_at(1)) || is_text(peek_at(1), "text") ||
           is_text(peek_at(1), "flag") ||
           is_text(peek_at(1), "scroll") || is_text(peek_at(1), "cell")))))) {
        return 0;
    }
    advance();
    type_given = 1;
    Type flags = 0;
    Token first_at = peek();
    Type first = parse_element();
    if (atlas) {
        if (IS_SHAPE(first)) {
            fail(28, "i32 or text as an atlas's key (a shape can be its value: "
                 "atlas(text: Point))", first_at);
        }
        if (first & ELEM_MASK) {
            fail(28, "i32 or text as an atlas's key (the other number types and "
                 "enums can be its values: atlas(i32: f64))", first_at);
        }
        if (!(peek().type == TOK_SYMBOL && is_text(peek(), ":"))) {
            fail(1, ": between the key and the value, like atlas(text: i32)", peek());
        }
        advance();
        Type value = parse_element();
        flags = (first == T_TEXT ? TEXT_KEYS : 0) | (value == T_TEXT ? TEXT_VALUES : 0) |
                (value & (SHAPE_MASK | ELEM_MASK));
    } else {
        if (peek().type == TOK_SYMBOL && is_text(peek(), ":")) {
            fail(28, ") (only an atlas has keys: atlas(text: i32))", peek());
        }
        flags = (first == T_TEXT ? TEXT_VALUES : 0) | (first & (SHAPE_MASK | ELEM_MASK));
    }
    expect_symbol(")");
    return flags;
}

/* A type's size is in its name, so "(" and a number can't follow it. */
static void need_no_size(const char *why) {
    if (is_text(peek(), "(") && peek_at(1).type == TOK_NUMBER) {
        fail(3, why, peek());
    }
}

/*   type = "i8" | "i16" | "i32" | "i64" | "u8" | "u16" | "u32" | "u64"
 *        | "f8" | "f16" | "f32" | "f64" | "flag"
 *        | "array" | "trail" | "atlas" | "text" | "scroll"
 *        | "cell" type "(" [ type { "," type } ] ")"
 * *bits gets a number's width (1 for a flag, see numbers.c), else 0. */
Type parse_type(int *bits) {
    *bits = 0;
    if (is_text(peek(), "flag") && peek().type == TOK_KEYWORD) {
        advance();
        need_no_size("a name (flag has no size: it holds 0 or 1)");
        *bits = 1;                      /* an int that is 0 or 1 */
        return T_NUM;
    }
    Type number;
    if (number_word(peek(), &number, bits)) {
        advance();
        need_no_size("a name (the size is part of the type: i32, u8, f64 ...)");
        return number;
    }
    type_given = 0;
    if (is_text(peek(), "array") && peek().type == TOK_KEYWORD) {
        advance();
        return T_ARRAY | parse_contents(0);
    }
    if (is_text(peek(), "trail") && peek().type == TOK_KEYWORD) {
        advance();
        return T_TRAIL | parse_contents(0);
    }
    if (is_text(peek(), "atlas") && peek().type == TOK_KEYWORD) {
        advance();
        return T_ATLAS | parse_contents(1);
    }
    if (is_text(peek(), "text") && peek().type == TOK_KEYWORD) {
        advance();
        return T_TEXT;
    }
    if (is_text(peek(), "scroll") && peek().type == TOK_KEYWORD) {
        advance();
        return T_SCROLL;
    }
    if (is_text(peek(), "cell") && peek().type == TOK_KEYWORD) {
        advance();
        return parse_cell_type();       /* cell f64(f64): a cell value */
    }
    int length;
    Type named = named_type_at(&length);
    if (named) {
        pos += length;
        return named;
    }
    static const char *OLD[][2] = {     /* earlier Monorax, other languages */
        { "num", "i32" }, { "int", "i32" }, { "dec", "f64" }, { "float", "f64" },
        { "double", "f64" }, { "uint", "u32" }, { "unsigned", "u32" },
        { "byte", "u8" }, { NULL, NULL }
    };
    for (int i = 0; OLD[i][0] != NULL; i++) {
        if (is_text(peek(), OLD[i][0])) {
            char expected[64];
            snprintf(expected, sizeof expected, "a type (did you mean '%s' instead?)",
                     OLD[i][1]);
            fail(1, expected, peek());
        }
    }
    fail(1, "a type (i8 to i64, u8 to u64, f8 to f64, flag, text, array, trail, "
         "atlas, scroll, cell, a shape or an enum)", peek());
    return T_NUM;
}

/* Which variable has this name? The cell's own variables first, then the
 * orbit of the file being parsed. Returns its index, or -1 if none. */
int find_var(Token name) {
    for (int i = 0; i < var_count; i++) {
        if (vars[i].name.len == name.len &&
            strncmp(vars[i].name.start, name.start, name.len) == 0) {
            return i;
        }
    }
    return find_global(current_module, name);
}

int is_global(int v) {
    return v >= global_base && v < path_base;
}

int is_path(int v) {
    return v >= path_base;
}

/* The variable a path starts from (a variable is its own root). */
int root_of(int v) {
    return is_path(v) ? vars[v].root : v;
}

/* The orbit variable `name` of file `module`, or -1. */
int find_global(int module, Token name) {
    for (int g = global_base; g < global_base + global_count; g++) {
        if (vars[g].module == module && vars[g].name.len == name.len &&
            strncmp(vars[g].name.start, name.start, name.len) == 0) {
            return g;
        }
    }
    return -1;
}

/* var is about to get a new value (=, scan, or a change to its
 * collection): only a variable of this file's own, and not a latch. */
void need_changeable(int var, Token at) {
    char expected[200];
    var = root_of(var);
    if (vars[var].latch) {
        snprintf(expected, sizeof expected, "a variable that can change (%.*s is "
                 "a latch: its value is set once, where it is declared)",
                 vars[var].name.len, vars[var].name.start);
        fail(31, expected, at);
    }
    if (is_global(var) && vars[var].module != current_module) {
        snprintf(expected, sizeof expected, "a variable of this file (only %s.rax "
                 "changes its own Orbit variables: give it a cell that does, "
                 "or copy the value into a variable of your own)",
                 modules[vars[var].module].name);
        fail(31, expected, at);
    }
}

/* Is the expression a fixed value, known without running the program?
 * Numbers, texts, [...] lists of them, latches, and operators and text
 * functions on those. An orbit variable starts with one. */
int is_fixed(int n) {
    if (n < 0) {
        return 1;
    }
    Expr e = nodes[n];
    switch (e.kind) {
    case EXPR_NUMBER: case EXPR_CELL:
        return 1;
    case EXPR_VARIABLE:
        return vars[e.value].latch;
    case EXPR_UNARY: case EXPR_CONVERT: case EXPR_WRAP:
        return is_fixed(e.left);
    case EXPR_BINARY:
        return is_fixed(e.left) && is_fixed(e.right);
    case EXPR_NEW:
        for (int i = 0; i < e.right; i++) {
            if (!is_fixed(args[e.left + 2 * i + 1])) {
                return 0;
            }
        }
        return 1;
    case EXPR_LIST: case EXPR_TEXTFN: {
        int count = e.type == T_LITERAL_PAIRS ? 2 * e.right : e.right;
        for (int i = 0; i < count; i++) {
            if (!is_fixed(args[e.left + i])) {
                return 0;
            }
        }
        return 1;
    }
    case EXPR_TEXT:
        for (int i = e.left; i < e.left + e.right; i++) {
            if (parts[i].kind == PART_VALUE && !is_fixed(parts[i].expr)) {
                return 0;
            }
        }
        return 1;
    default:
        return 0;
    }
}

/* Variable var gets a new value (= or scan). For a parameter, remember
 * it: the cell then needs a text of its own (see is_lent). */
void note_changed(int var) {
    Function *f = &funcs[current_func];
    if (var >= 0 && var < f->param_count) {
        f->changed_params |= 1u << var;
    }
}

/* Is text parameter `param` of cell `func` lent? A text never changes, so
 * when the cell doesn't give the parameter a new value, it can read the
 * caller's text instead of a copy: the caller passes its variable's text
 * as it is, and frees a text it made for the call (gen_call). The cell
 * neither frees it nor hands it on in a return (it copies it then). */
int is_lent(int func, int param) {
    Function *f = &funcs[func];
    return !f->external && f->param_types[param] == T_TEXT &&
           !(f->changed_params >> param & 1);
}

/* ---------- which variables go in registers ----------
 *
 * While a cell is parsed, every use of an int variable's slot is counted,
 * weighted by how deep in loops it is (8 times per loop), since that is
 * where the time goes. At the end of the cell the most used slots get the
 * registers %ebx, %r12d ... %r15d (see choose_registers and gen_*), which
 * are much faster than memory. A slot can't be in a register when it ever
 * holds something other than an int (a collection's or text's address), or
 * when its address is passed to the runtime (scan(x), repeat x in t).
 *
 * loop_depth: how many chase / repeat loops the parser is inside right
 * now. It weighs the counts, and stop and skip need it to be more than 0. */
int loop_depth;

void use_slot(int v, long long times) {
    if (is_path(v)) {
        return;                 /* a field has no slot */
    }
    long long weight = times;
    for (int i = 0; i < loop_depth && i < 6; i++) {
        weight *= 8;
    }
    slot_uses[v] += weight;
}

void ban_slot(int v) {
    if (is_path(v)) {
        return;
    }
    slot_banned[v] = 1;
}

/* The part of a start value that isn't fixed (n itself, or the first
 * part inside it that isn't), for the error message. */
int unfixed_part(int n) {
    Expr e = nodes[n];
    switch (e.kind) {
    case EXPR_NEW:
        for (int i = 0; i < e.right; i++) {
            if (!is_fixed(args[e.left + 2 * i + 1])) {
                return unfixed_part(args[e.left + 2 * i + 1]);
            }
        }
        return n;
    case EXPR_UNARY: case EXPR_CONVERT: case EXPR_WRAP:
        return is_fixed(e.left) ? n : unfixed_part(e.left);
    case EXPR_BINARY:
        return !is_fixed(e.left) ? unfixed_part(e.left)
             : !is_fixed(e.right) ? unfixed_part(e.right) : n;
    case EXPR_LIST: case EXPR_TEXTFN: {
        int count = e.type == T_LITERAL_PAIRS ? 2 * e.right : e.right;
        for (int i = 0; i < count; i++) {
            if (!is_fixed(args[e.left + i])) {
                return unfixed_part(args[e.left + i]);
            }
        }
        return n;
    }
    case EXPR_TEXT:
        for (int i = e.left; i < e.left + e.right; i++) {
            if (parts[i].kind == PART_VALUE && !is_fixed(parts[i].expr)) {
                return unfixed_part(parts[i].expr);
            }
        }
        return n;
    default:
        return n;
    }
}

/* 1 while an Orbit is parsed: add_var then adds orbit variables. */
int declaring_orbit = 0;

/* Add a variable in the next free slot and return the slot (in an orbit:
 * the next orbit variable). */
int add_var(Token name, Type type, int borrowed) {
    if (declaring_orbit) {
        int g = global_base + global_count++;
        Var v = { name, type, default_bits(type), 0, 0, current_module, -1, 0, g, 0, 0, 0 };
        vars[g] = v;
        return g;
    }
    vars[var_count].latch = 0;
    vars[var_count].looped = 0;
    vars[var_count].start = -1;
    vars[var_count].module = current_module;
    vars[var_count].name = name;
    vars[var_count].type = type;
    vars[var_count].bits = default_bits(type);
    vars[var_count].borrowed = borrowed;
    if (type != T_NUM && !IS_ENUM(type)) {
        slot_banned[var_count] = 1;
    }
    if (++var_count > max_vars) {
        max_vars = var_count;
    }
    return var_count - 1;
}

/* ---------- type checks ---------- */

/* The node must give an int. If not, say what it is instead:
 * "Expected an int (t is a trail), Got t". */
void need_num(int n) {
    Expr e = nodes[n];
    if (is_int(e.type)) {
        return;
    }
    char expected[160];
    if (IS_ENUM(e.type)) {
        snprintf(expected, sizeof expected, "an int (this is a %s; i32(...) gives its "
                 "number)", enum_name(e.type));
    } else if (e.type == T_DEC && e.kind == EXPR_VARIABLE) {
        snprintf(expected, sizeof expected, "an int (%.*s is a float; i64(%.*s) "
                 "drops the decimals)", e.op.len, e.op.start, e.op.len, e.op.start);
    } else if (e.type == T_DEC) {
        snprintf(expected, sizeof expected, "an int (this gives a float; i64(...) "
                 "drops the decimals)");
    } else if (e.kind == EXPR_VARIABLE) {
        snprintf(expected, sizeof expected, "an int (%.*s is a%s %s)",
                 e.op.len, e.op.start, article(e.type), type_name(e.type));
    } else if (e.kind == EXPR_LIST) {
        snprintf(expected, sizeof expected,
                 "an int ([...] can only be stored in an array, trail or atlas)");
    } else {
        snprintf(expected, sizeof expected, "an int (this gives a%s %s)",
                 article(e.type),
                 type_name(e.type));
    }
    fail(28, expected, e.op);
}

/* Is node n always 0 or 1? Then it can go in a flag: a comparison, &&,
 * || or !, another flag, a cell that gives a flag, a yes/no built-in
 * (has, startswith, isdigit ...), scan(x), or & | ^ of two of those. */
static int is_flag_value(int n) {
    Expr e = nodes[n];
    switch (e.kind) {
    case EXPR_NUMBER:
        return e.type != T_DEC && (e.value == 0 || e.value == 1);
    case EXPR_VARIABLE:
        return e.type == T_NUM && vars[e.value].bits == 1;
    case EXPR_CALL:
        return e.type == T_NUM && call_bits(e) == 1;
    case EXPR_UNARY:
        return is_text(e.op, "!");
    case EXPR_BINARY:
        if (is_text(e.op, "&") || is_text(e.op, "|") || is_text(e.op, "^")) {
            return is_flag_value(e.left) && is_flag_value(e.right);
        }
        return is_compare(e.op) || is_text(e.op, "&&") || is_text(e.op, "||");
    case EXPR_BUILTIN:
        return e.value == B_HAS || e.value == B_FOUND;
    case EXPR_SCAN:
        return 1;
    case EXPR_TEXTFN: {
        const char *name = TEXT_FUNCTIONS[e.value].name;
        return strncmp(name, "is", 2) == 0 || strcmp(name, "startswith") == 0 ||
               strcmp(name, "endswith") == 0;
    }
    default:
        return 0;
    }
}

/* The node goes into a flag, so it must be 0 or 1 (see is_flag_value). */
void need_flag(int n) {
    if (is_flag_value(n)) {
        return;
    }
    char expected[160];
    snprintf(expected, sizeof expected, "a flag, 0 or 1 (turn an int into one "
             "with flag(x) or x != 0)");
    fail(28, expected, nodes[n].op);
}

void need_number(int n) {
    if (nodes[n].type != T_DEC) {
        need_num(n);
    }
}

/* Does a collection hold numbers (of any type)? Also for a [...]. */
static int holds_numbers(Type t) {
    return !(t & (TEXT_VALUES | SHAPE_MASK)) && ELEM_CODE(t) < ENUM_CODE;
}

/* Is node n a [...] of numbers going into a collection of numbers? Then its
 * elements may be of another type than the collection's: [1, 2] fits a
 * trail(f64) and a trail(u8) (need_fit_elements checks each one). */
static int is_number_list(Type target, int n) {
    Type t = nodes[n].type;
    return nodes[n].kind == EXPR_LIST && BASE(t) != T_LITERAL_EMPTY &&
           is_collection(target) && holds_numbers(t) && holds_numbers(target) &&
           (t & TEXT_KEYS) == (target & TEXT_KEYS);
}

/* Can a value of node n be stored in a variable of type target? An array
 * and a trail hold the same kind of elements, so either can be made from
 * the other (as a copy). An int takes an int of any width (keeping the bits
 * that fit), a float takes any number. */
static int fits(Type target, int n) {
    Type t = nodes[n].type;
    /* A collection's contents must match, except for an empty []. */
    if (is_collection(target) && BASE(t) != T_LITERAL_EMPTY &&
        (t & ANY_FLAGS) != (target & ANY_FLAGS) && !is_number_list(target, n)) {
        return 0;
    }
    if (IS_SHAPE(target) || IS_SHAPE(t) || IS_ENUM(target) || IS_ENUM(t) || BASE(target) == T_CELL || BASE(t) == T_CELL) {
        return t == target;
    }
    t = BASE(t);
    switch (BASE(target)) {
    case T_NUM: case T_NUM64: case T_UNUM64:
        return is_int(t);
    case T_DEC:
        return is_number(t);
    case T_ARRAY: case T_TRAIL:
        return t == T_ARRAY || t == T_TRAIL || t == T_LITERAL_LIST ||
               t == T_LITERAL_EMPTY;
    case T_ATLAS:
        return t == T_ATLAS || t == T_LITERAL_PAIRS || t == T_LITERAL_EMPTY;
    case T_TEXT:
        return t == T_TEXT;
    case T_SCROLL:
        return t == T_SCROLL;
    default:
        return 0;
    }
}

/* Every number of a [...] must fit the collection it becomes. In one of
 * i32s, a number too big stops the program when it gets there. */
static void need_fit_elements(Type target, int n) {
    Expr e = nodes[n];
    int step = BASE(target) == T_ATLAS ? 2 : 1;
    for (int i = step - 1; i < step * e.right; i += step) {
        if (ELEM_CODE(target)) {
            need_fit_bits(elem_type(target), elem_bits(target), args[e.left + i]);
        } else {
            need_num(args[e.left + i]);
        }
    }
}

void need_fit(Type target, int n) {
    if (fits(target, n)) {
        if (is_number_list(target, n)) {
            need_fit_elements(target, n);
        }
        return;
    }
    if (is_int(target)) {
        need_num(n);
    }
    if (target == T_DEC) {
        need_number(n);
    }
    char expected[128];
    Type t = nodes[n].type;
    if (target == T_TEXT && is_int(t)) {
        fail(28, "a text (put an int into text with \"${...}\", like \"${n}\")",
             nodes[n].op);
    }
    Type tb = BASE(t), targetb = BASE(target);
    if (tb == T_LITERAL_PAIRS && targetb != T_ATLAS) {
        snprintf(expected, sizeof expected,
                 "a value for a%s %s (key: value pairs are only for an atlas)",
                 targetb == T_ARRAY ? "n" : "", type_name(target));
    } else if (tb == T_LITERAL_LIST && targetb == T_ATLAS) {
        snprintf(expected, sizeof expected,
                 "key: value pairs for an atlas, like [1: 30, 2: 41]");
    } else if (IS_ENUM(target)) {
        snprintf(expected, sizeof expected, "a %s, written %s.NAME (this is a%s %s)",
                 type_name(target), type_name(target), article(t), type_name(t));
    } else if (IS_SHAPE(target) && tb == T_LITERAL_PAIRS) {
        snprintf(expected, sizeof expected, "a value for a %s (make one with "
                 "%s(field: value, ...), with ( ) instead of [ ])",
                 type_name(target), type_name(target));
    } else {
        snprintf(expected, sizeof expected, "a value for a%s %s (this is a%s %s)",
                 article(target),
                 type_name(target),
                 article(t), type_name(t));
    }
    fail(28, expected, nodes[n].op);
}

/* need_fit for an int of `bits` bits: a number written in the code must
 * also fit in it, so i8 x = 300 is an error instead of wrapping
 * around to 44. (A value worked out while the program runs wraps.) */
void need_fit_bits(Type target, int bits, int n) {
    need_fit(target, n);
    Expr e = nodes[n];
    if (bits == 1 && e.kind == EXPR_NUMBER && (e.value == 0 || e.value == 1)) {
        return;
    }
    if (bits == 1 && e.kind != EXPR_NUMBER) {
        need_flag(n);
        return;
    }
    if (e.kind != EXPR_NUMBER) {
        return;
    }
    if (is_int(target)) {
        need_int_range(bits, n);
    }
    if (is_small_float(bits) || (is_int(target) && (bits == -32 || bits == -64))) {
        settle_number(target, bits, n);
    }
}

/* The node must be a collection variable (not a [...] or a call), because
 * it will be shared or changed: the argument of push, a collection passed
 * to a cell, and so on. */
void need_collection_var(int n, const char *what) {
    Expr e = nodes[n];
    if (e.kind == EXPR_VARIABLE && is_collection(e.type)) {
        return;
    }
    char expected[128];
    snprintf(expected, sizeof expected, "%s", what);
    fail(28, expected, e.op);
}

/* print and ${...} take an int or a collection, but not a [...] (there is
 * nothing to print it from: store it in a variable first). */
void need_printable(int n) {
    Type t = nodes[n].type;
    t = BASE(t);
    if (t == T_LITERAL_LIST || t == T_LITERAL_PAIRS || t == T_LITERAL_EMPTY) {
        fail(28, "an int or a collection variable (store the [...] in a "
             "variable first)", nodes[n].op);
    }
    if (t == T_CELL) {
        fail(28, "a value to print (a cell can't be printed; call it, like "
             "f(x))", nodes[n].op);
    }
    if (t == T_SCROLL) {
        fail(28, "a value to print (a scroll is a file: print its lines with "
             "repeat line in s { print(line) })", nodes[n].op);
    }
}

/* A slot for a value the program needs but the user can't name. Its name
 * is empty, so find_var never finds it. */
int new_hidden_var(void) {
    Token none = { TOK_NAME, "", 0, 0 };
    int saved = declaring_orbit;        /* a slot of the cell, even in an orbit */
    declaring_orbit = 0;
    int v = add_var(none, T_NUM, 0);
    declaring_orbit = saved;
    return v;
}
