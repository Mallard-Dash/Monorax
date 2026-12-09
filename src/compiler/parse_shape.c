/* parse_shape.c: shapes, values with named fields.
 *
 *   shape = "shape" NAME "{" NEWLINE* { field NEWLINE NEWLINE* } "}"
 *   field = type NAME [ "=" NUMBER | "=" STRING ]
 *
 * Finding every shape before anything else (so cells, orbits and other
 * shapes can use one declared further down), reading their fields, the
 * shape names in types (Enemy, geom.Point), making one with
 * Enemy(x: 1, y: 2) (parse_new), and fields: e.x, e.pos.x, t[i].x, which
 * become paths (parse_postfix; see monorax.h). */

#include "monorax.h"

/* The shape called name in file `module`, or -1. */
int find_shape(int module, Token name) {
    for (int i = 0; i < shape_count; i++) {
        if (shapes[i].module == module && same_name(shapes[i].name, name)) {
            return i;
        }
    }
    return -1;
}

/* The field called name of shape id, or -1. */
int field_of(int id, Token name) {
    for (int k = 0; k < shapes[id].count; k++) {
        if (same_name(shapes[id].fields[k].name, name)) {
            return k;
        }
    }
    return -1;
}

/* The file fetched as name by the file being read, or -1 (no errors). */
static int fetched_as(Token name) {
    Module *m = &modules[current_module];
    for (int i = 0; i < m->fetch_count; i++) {
        if (same_name(m->fetch_names[i], name)) {
            return m->fetched[i];
        }
    }
    return -1;
}

/* Is a shape's name next (Enemy, or geom.Point of a fetched file)? Gives
 * the shape and, in *length, how many tokens its name takes; or -1. */
int shape_type_at(int *length) {
    Token t = peek();
    if (t.type != TOK_NAME) {
        return -1;
    }
    Token dot = peek_at(1), member = peek_at(2);
    if (dot.type == TOK_SYMBOL && is_text(dot, ".") && member.type == TOK_NAME &&
        find_var(t) < 0) {
        int m = fetched_as(t);
        if (m >= 0 && find_shape(m, member) >= 0) {
            *length = 3;
            return find_shape(m, member);
        }
    }
    *length = 1;
    return find_shape(current_module, t);
}

/* ---------- declaring shapes ---------- */

/* Skip { ... }, counting braces. */
static void skip_braces(void) {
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

/* Before anything else: note every shape of every file, its name and
 * where it is, so types can name shapes declared anywhere. Shapes sit at
 * the top level, outside every { }. */
void find_shapes(void) {
    for (int m = 0; m < module_count; m++) {
        use_module(m);
        pos = modules[m].start;
        int depth = 0;
        while (peek().type != TOK_EOF) {
            Token t = advance();
            if (t.type == TOK_SYMBOL && is_text(t, "{")) depth++;
            if (t.type == TOK_SYMBOL && is_text(t, "}")) depth--;
            if (depth != 0 || !is_keyword(t, "shape")) {
                continue;
            }
            Token name = expect_type(TOK_NAME, "the name of the shape, like shape Point");
            if (!isupper((unsigned char)name.start[0])) {
                char expected[160];
                snprintf(expected, sizeof expected, "a shape name that starts with a "
                         "capital letter (like %c%.*s)", toupper((unsigned char)name.start[0]),
                         name.len - 1, name.start + 1);
                fail(33, expected, name);
            }
            if (find_shape(m, name) >= 0) {
                fail(33, "a new shape name (this file has a shape called that)", name);
            }
            Shape *s = &shapes[shape_count++];
            memset(s, 0, sizeof *s);
            s->name = name;
            s->module = m;
            s->pos = pos;
            if (peek().type == TOK_NEWLINE) {
                expect_open_brace();    /* only to report { on its own line */
            }
            skip_braces();
        }
    }
}

/* At the top level of the first pass: a shape was read by find_shapes. */
void skip_shape(void) {
    advance();
    advance();
    if (peek().type == TOK_NEWLINE) {
        expect_open_brace();
    }
    skip_braces();
}

/* A field's start value: a number (or a flag's 0 or 1) or a text,
 * written out. */
static int field_start(Field *f) {
    Token at = peek();
    if (is_collection(f->type) || IS_SHAPE(f->type)) {
        fail(33, "the end of the line (a collection or shape field starts "
             "empty; give it a value when you make the shape)", at);
    }
    int n = parse_expr();
    Expr e = nodes[n];
    int plain = e.kind == EXPR_NUMBER;
    if (e.kind == EXPR_TEXT) {
        plain = e.right == 0 || (e.right == 1 && parts[e.left].kind == PART_TEXT);
    }
    if (!plain) {
        fail(33, "a number or a text written out as a field's start value "
             "(set other values when you make the shape)", at);
    }
    need_fit_bits(f->type, f->bits, n);
    return n;
}

/* Does shape id hold shape `inner` (itself, or one of its shapes ...)? */
static int contains(int id, int inner, int depth) {
    if (depth > shape_count) {
        return 0;
    }
    for (int k = 0; k < shapes[id].count; k++) {
        int sub = IS_SHAPE(shapes[id].fields[k].type) ? SHAPE_ID(shapes[id].fields[k].type) : -1;
        if (sub == inner || (sub >= 0 && contains(sub, inner, depth + 1))) {
            return 1;
        }
    }
    return 0;
}

static void parse_shape(int id) {
    Shape *s = &shapes[id];
    use_module(s->module);
    pos = s->pos;
    skip_newlines();
    expect_symbol("{");
    skip_newlines();
    int room = 8;
    s->fields = xmalloc(sizeof(Field) * (size_t)room);
    while (!is_text(peek(), "}") && peek().type != TOK_EOF) {
        if (is_keyword(peek(), "latch")) {
            fail(33, "a field (a field can't be a latch: every shape gets its "
                 "own values)", peek());
        }
        Field f;
        Token type_at = peek();
        f.type = parse_type(&f.bits);
        need_no_scroll(f.type, type_at, "a field type");
        need_no_cell(f.type, type_at, "a field type");
        if (f.type == T_NUM64) {
            f.bits = 64;
        }
        f.name = expect_type(TOK_NAME, "the field's name");
        if (field_of(id, f.name) >= 0) {
            fail(33, "a new field name (this shape has a field called that)", f.name);
        }
        f.start = -1;
        if (peek().type == TOK_SYMBOL && is_text(peek(), "=")) {
            advance();
            f.start = field_start(&f);
        }
        if (s->count == room) {
            room *= 2;
            Field *bigger = xmalloc(sizeof(Field) * (size_t)room);
            memcpy(bigger, s->fields, sizeof(Field) * (size_t)s->count);
            free(s->fields);
            s->fields = bigger;
        }
        s->fields[s->count++] = f;
        expect_type(TOK_NEWLINE, "newline (one field per line)");
        skip_newlines();
    }
    expect_symbol("}");
}

/* Read every shape's fields (after find_shapes, before the cells). */
void parse_shapes(void) {
    int saved_func = current_func;
    current_func = -1;
    for (int i = 0; i < shape_count; i++) {
        var_count = 0;
        parse_shape(i);
    }
    var_count = 0;
    max_vars = 0;
    current_func = saved_func;
    /* A shape can't hold itself, directly or through other shapes: making
     * one would never end. A trail of them is fine (it starts empty). */
    for (int i = 0; i < shape_count; i++) {
        for (int k = 0; k < shapes[i].count; k++) {
            Field f = shapes[i].fields[k];
            if (IS_SHAPE(f.type) && (SHAPE_ID(f.type) == i || contains(SHAPE_ID(f.type), i, 0))) {
                use_module(shapes[i].module);
                fail(33, "a field that isn't the shape itself (a shape can't hold "
                     "itself; a trail of them works: trail(Node) children)", f.name);
            }
        }
    }
}

/* ---------- making a shape: Enemy(x: 1, y: 2) ---------- */

/* The field names of shape id, for error messages: "x, y, hp". */
static const char *field_list(int id) {
    static char list[200];
    list[0] = '\0';
    for (int k = 0; k < shapes[id].count; k++) {
        char name[64];
        snprintf(name, sizeof name, "%s%.*s", k > 0 ? ", " : "",
                 shapes[id].fields[k].name.len, shapes[id].fields[k].name.start);
        if (strlen(list) + strlen(name) + 5 >= sizeof list) {
            strcat(list, ", ...");
            break;
        }
        strcat(list, name);
    }
    return list;
}

static void unknown_field(int id, Token name) {
    char expected[320];
    if (shapes[id].count == 0) {
        snprintf(expected, sizeof expected, "a field of %.*s (it has none)",
                 shapes[id].name.len, shapes[id].name.start);
    } else {
        snprintf(expected, sizeof expected, "a field of %.*s (%s)",
                 shapes[id].name.len, shapes[id].name.start, field_list(id));
    }
    fail(33, expected, name);
}

/*   new = shape_name "(" [ NAME ":" expr { "," NAME ":" expr } ] ")"
 * The fields not named keep their start values. */
int parse_new(void) {
    int length;
    int id = shape_type_at(&length);
    Token name = peek_at(length - 1);
    pos += length;
    expect_symbol("(");
    int pairs[512];
    int count = 0;
    while (!is_text(peek(), ")")) {
        Token field = peek();
        if (field.type != TOK_NAME || !(peek_at(1).type == TOK_SYMBOL &&
                                        is_text(peek_at(1), ":"))) {
            char expected[300];
            snprintf(expected, sizeof expected, "field: value (name each field, "
                     "like %.*s(%.*s: ...))", name.len, name.start,
                     shapes[id].count > 0 ? shapes[id].fields[0].name.len : 1,
                     shapes[id].count > 0 ? shapes[id].fields[0].name.start : "x");
            fail(33, expected, field);
        }
        int k = field_of(id, field);
        if (k < 0) {
            unknown_field(id, field);
        }
        for (int i = 0; i < count; i++) {
            if (pairs[2 * i] == k) {
                fail(33, "each field once", field);
            }
        }
        advance();
        advance();
        int value = parse_expr();
        Field f = shapes[id].fields[k];
        need_fit_bits(f.type, f.bits, value);
        if (count == 256) {
            fail(33, "at most 256 fields in one ( )", field);
        }
        pairs[2 * count] = k;
        pairs[2 * count + 1] = value;
        count++;
        if (!is_text(peek(), ",")) {
            break;
        }
        advance();
    }
    expect_symbol(")");
    int start = arg_count;
    for (int i = 0; i < 2 * count; i++) {
        args[arg_count++] = pairs[i];
    }
    int hidden = new_hidden_var();
    ban_slot(hidden);                   /* holds it while it's made */
    Expr e = { EXPR_NEW, hidden, name, start, count, T_SHAPE | SHAPE_BITS(id), 0 };
    return new_node(e);
}

/* A shape nobody else has: made here, a cell's result, or pulled out of
 * a collection. The code that gets it must free it or keep it. */
int fresh_shape(int n) {
    ExprKind k = nodes[n].kind;
    return k == EXPR_NEW || k == EXPR_CALL || k == EXPR_BUILTIN;
}

/* ---------- fields: e.x, t[i].x ---------- */

/* A new path: node n's variable (or path), one step further. */
static int extend(int n, int field, int key, Token name) {
    Expr e = nodes[n];
    int var = (int)e.value;
    Type from = e.type;
    int p = path_base + path_count++;
    Var *v = &vars[p];
    memset(v, 0, sizeof *v);
    v->name = name;
    v->module = current_module;
    v->start = -1;
    v->borrowed = 1;
    v->root = root_of(var);
    v->step = step_total;
    if (is_path(var)) {
        memcpy(&steps[step_total], &steps[vars[var].step], sizeof(int) * 3 * (size_t)vars[var].step_count);
        step_total += 3 * vars[var].step_count;
        v->step_count = vars[var].step_count;
    }
    steps[step_total++] = field;
    steps[step_total++] = key;
    steps[step_total++] = (int)from;
    v->step_count++;
    if (field >= 0) {
        Field f = shapes[SHAPE_ID(from)].fields[field];
        v->type = f.type;
        v->bits = f.bits ? f.bits : 32;
    } else {
        v->type = elem_type(from);
        v->bits = 32;
    }
    Expr node = { EXPR_VARIABLE, p, name, 0, 1, v->type, 0 };
    return new_node(node);
}

/* After a variable (node n): its fields and the elements of its
 * collections of shapes, as far as they go: e.pos.x, t[i].hp,
 * game.enemies[k].path. Gives the last one's node. */
int parse_postfix(int n) {
    while (nodes[n].kind == EXPR_VARIABLE) {
        Type type = nodes[n].type;
        Token next = peek();
        if (next.type == TOK_SYMBOL && is_text(next, ".") && peek_at(1).type == TOK_NAME) {
            if (!IS_SHAPE(type)) {
                break;
            }
            advance();
            Token name = advance();
            int k = field_of(SHAPE_ID(type), name);
            if (k < 0) {
                unknown_field(SHAPE_ID(type), name);
            }
            n = extend(n, k, -1, name);
        } else if (next.type == TOK_SYMBOL && is_text(next, "[") &&
                   is_collection(type) && SHAPE_ID(type) >= 0) {
            Token name = nodes[n].op;
            advance();
            int key = parse_expr();
            if (key_type(type) == T_TEXT) {
                need_fit(T_TEXT, key);
            } else {
                need_num(key);
            }
            if (has_call(key)) {
                fail(28, "an index without a call for an element of a collection "
                     "of shapes (put the index in a variable first)", nodes[key].op);
            }
            expect_symbol("]");
            n = extend(n, -1, key, name);
        } else {
            break;
        }
    }
    return n;
}
