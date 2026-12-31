/* parse_enum.c: enums, types that are one of a few named values.
 *
 *   enum = "enum" NAME "{" NEWLINE* NAME { "," NEWLINE* NAME }
 *          [ "," ] NEWLINE* "}"
 *
 * Finding and reading every enum before anything else (like shapes, so one
 * can be used above where it is declared), the enum names in types
 * (Status, or ships.Status of a fetched file), its values (Status.SEA),
 * and what only the parser knows about them: an enum is a type of its own
 * while the program is checked, so it never mixes with a number or another
 * enum, and a route must handle every value. lower_enums then turns them
 * all into the i32s they are (0 for the first value, 1 for the next ...),
 * so the code generator never meets one. Their names go into the program
 * for print (gen_enum_data). */

#include "monorax.h"

/* A value in the runtime takes 1 byte in a collection. */
#define MAX_VALUES 256

typedef struct {
    Token name;
    char *text;         /* the name as a C string, for messages          */
    int module;         /* the file it is in                             */
    Token *values;
    int count;
} Enum;

static Enum enums[MAX_ENUMS];
int enum_count = 0;

static int find_enum(int module, Token name) {
    for (int i = 0; i < enum_count; i++) {
        if (enums[i].module == module && same_name(enums[i].name, name)) {
            return i;
        }
    }
    return -1;
}

/* Is name an enum of this file? */
int is_enum_name(Token name) {
    return find_enum(current_module, name) >= 0;
}

/* The number of an enum type's enum. */
static int enum_of(Type t) {
    return ELEM_CODE(t) - ENUM_CODE;
}

/* An enum's name, from its type or that of a collection of them. */
const char *enum_name(Type t) {
    return enums[enum_of(t)].text;
}

/* Is an enum's name next (Status, or ships.Status of a fetched file)?
 * Gives its type and, in *length, how many tokens the name takes; else 0. */
static Type enum_type_at(int *length) {
    Token t = peek();
    if (t.type != TOK_NAME) {
        return 0;
    }
    int id = find_enum(current_module, t);
    *length = 1;
    if (id < 0 && peek_at(1).type == TOK_SYMBOL && is_text(peek_at(1), ".") &&
        peek_at(2).type == TOK_NAME && find_var(t) < 0) {
        int m = fetched_as(t);
        id = m >= 0 ? find_enum(m, peek_at(2)) : -1;
        *length = 3;
    }
    return id < 0 ? 0 : T_ENUM | ELEM_BITS(ENUM_CODE + id);
}

/* The same for any type with a name of its own: a shape or an enum. */
Type named_type_at(int *length) {
    int id = shape_type_at(length);
    return id >= 0 ? T_SHAPE | SHAPE_BITS(id) : enum_type_at(length);
}

/* ---------- declaring enums ---------- */

static void parse_enum(int m) {
    Token name = expect_type(TOK_NAME, "the name of the enum, like enum Status");
    if (!isupper((unsigned char)name.start[0])) {
        char expected[160];
        snprintf(expected, sizeof expected, "an enum name that starts with a capital "
                 "letter (like %c%.*s)", toupper((unsigned char)name.start[0]),
                 name.len - 1, name.start + 1);
        fail(39, expected, name);
    }
    if (find_enum(m, name) >= 0 || find_shape(m, name) >= 0) {
        fail(39, find_shape(m, name) >= 0
             ? "a new enum name (this file has a shape called that)"
             : "a new enum name (this file has an enum called that)", name);
    }
    if (enum_count == MAX_ENUMS) {
        fail(39, "at most 112 enums in a program", name);
    }
    Enum e = { name, NULL, m, NULL, 0 };
    e.text = xmalloc((size_t)name.len + 1);
    memcpy(e.text, name.start, (size_t)name.len);
    e.text[name.len] = '\0';
    e.values = xmalloc(sizeof(Token) * MAX_VALUES);
    expect_open_brace();
    skip_newlines();
    while (!is_text(peek(), "}")) {
        Token value = expect_type(TOK_NAME, "the name of a value, like "
                                  "enum Status { IDLE, SEA }");
        for (int i = 0; i < e.count; i++) {
            if (same_name(e.values[i], value)) {
                fail(39, "a new value (this enum has one called that)", value);
            }
        }
        if (e.count == MAX_VALUES) {
            fail(39, "at most 256 values in an enum", value);
        }
        e.values[e.count++] = value;
        if (peek().type == TOK_SYMBOL && is_text(peek(), "=")) {
            fail(39, "a comma or } (an enum's values number themselves: 0, 1, 2 ...)",
                 peek());
        }
        Token after = peek();
        skip_newlines();
        if (is_text(peek(), "}")) {
            break;
        }
        if (!(peek().type == TOK_SYMBOL && is_text(peek(), ","))) {
            fail(39, "a comma between the values, like enum Status { IDLE, SEA }",
                 after.type == TOK_NEWLINE ? after : peek());
        }
        advance();
        skip_newlines();
    }
    if (e.count == 0) {
        fail(39, "at least one value, like enum Status { IDLE, SEA }", peek());
    }
    expect_symbol("}");
    enums[enum_count++] = e;
}

/* Read every enum of every file (after find_shapes, before anything uses
 * a type). They sit at the top level, outside every { }. */
void find_enums(void) {
    for (int m = 0; m < module_count; m++) {
        use_module(m);
        pos = modules[m].start;
        int depth = 0;
        while (peek().type != TOK_EOF) {
            Token t = advance();
            if (t.type == TOK_SYMBOL && is_text(t, "{")) depth++;
            if (t.type == TOK_SYMBOL && is_text(t, "}")) depth--;
            if (depth == 0 && is_keyword(t, "enum")) {
                parse_enum(m);
            }
        }
    }
}

/* ---------- values: Status.SEA ---------- */

/* The names of an enum's values, for messages: "IDLE, LOADING, SEA". With
 * `used`, only those not marked in it. */
static const char *value_list(int id, const char *used) {
    static char list[200];
    list[0] = '\0';
    for (int k = 0; k < enums[id].count; k++) {
        if (used != NULL && used[k]) {
            continue;
        }
        char name[80];
        snprintf(name, sizeof name, "%s%.*s", list[0] ? ", " : "",
                 enums[id].values[k].len, enums[id].values[k].start);
        if (strlen(list) + strlen(name) + 6 >= sizeof list) {
            strcat(list, ", ...");
            break;
        }
        strcat(list, name);
    }
    return list;
}

/* If an enum's value is next (Status.SEA, ships.Status.SEA): its node, a
 * number of the enum's type. Else -1. */
int parse_enum_value(void) {
    int length;
    Type type = enum_type_at(&length);
    if (type == 0 || peek_at(length).type != TOK_SYMBOL) {
        return -1;
    }
    int id = enum_of(type);
    char expected[400];
    if (is_text(peek_at(length), "(")) {
        snprintf(expected, sizeof expected, "a value of %s, like %s.%.*s (a number "
                 "can't be turned into one)", enum_name(type), enum_name(type),
                 enums[id].values[0].len, enums[id].values[0].start);
        fail(39, expected, peek());
    }
    if (!is_text(peek_at(length), ".")) {
        return -1;
    }
    pos += length + 1;
    Token name = peek();
    for (int k = 0; k < enums[id].count; k++) {
        if (name.type == TOK_NAME && same_name(enums[id].values[k], name)) {
            advance();
            Expr e = { EXPR_NUMBER, k, name, 0, 0, type, 0 };
            return new_node(e);
        }
    }
    snprintf(expected, sizeof expected, "a value of %s (%s)", enum_name(type),
             value_list(id, NULL));
    fail(39, expected, name);
    return -1;
}

/* == and != of two values of one enum: all that can be done with them. */
int new_enum_binary(Token op, int left, int right) {
    int is_left = IS_ENUM(nodes[left].type);
    Type type = nodes[is_left ? left : right].type;
    int other = is_left ? right : left;
    char expected[240];
    if (!is_text(op, "==") && !is_text(op, "!=")) {
        snprintf(expected, sizeof expected, "== or != with an enum (a %s is a name, "
                 "not a number; i32(x) gives its number)", enum_name(type));
        fail(28, expected, op);
    }
    if (nodes[other].type != type) {
        snprintf(expected, sizeof expected, "a %s on both sides of %.*s", enum_name(type),
                 op.len, op.start);
        fail(28, expected, nodes[other].op);
    }
    if (nodes[left].kind == EXPR_NUMBER && nodes[right].kind == EXPR_NUMBER) {
        int same = nodes[left].value == nodes[right].value;
        Expr e = { EXPR_NUMBER, is_text(op, "==") ? same : !same, op, 0, 0, T_NUM, 0 };
        return new_node(e);
    }
    Expr e = { EXPR_BINARY, 0, op, left, right, T_NUM, 0 };
    return new_node(e);
}

/* Node n for print, ${...} and text(x): an enum's value becomes the text
 * of its name (mx_enum_text), anything else stays as it is. */
int enum_as_text(int n) {
    if (!IS_ENUM(nodes[n].type)) {
        return n;
    }
    Expr id = { EXPR_NUMBER, enum_of(nodes[n].type), nodes[n].op, 0, 0, T_NUM, 0 };
    int first = new_node(id);
    int start = arg_count;
    args[arg_count++] = first;
    args[arg_count++] = n;
    Expr e = { EXPR_TEXTFN, enum_text_function(), nodes[n].op, start, 2, T_TEXT, 0 };
    return new_node(e);
}

/* i32(s): the number of an enum's value. */
int enum_as_number(int n) {
    if (!IS_ENUM(nodes[n].type)) {
        return n;
    }
    Expr e = nodes[n];
    if (e.kind != EXPR_NUMBER) {
        Expr convert = { EXPR_CONVERT, 0, e.op, n, 0, T_NUM, 32 };
        return new_node(convert);
    }
    e.type = T_NUM;
    return new_node(e);
}

/* A route on an enum without an else must have an arm for every value, so
 * a value added later isn't forgotten. */
void need_every_value(Type type, const RouteItem *items, int count, Token at) {
    int id = enum_of(type);
    char used[MAX_VALUES] = { 0 };
    int left = enums[id].count;
    for (int i = 0; i < count; i++) {
        used[items[i].lo] = 1;          /* each value once: check_overlaps */
        left--;
    }
    if (left > 0) {
        char expected[400];
        snprintf(expected, sizeof expected, "an arm for every value of %s, or an else "
                 "(missing: %s)", enum_name(type), value_list(id, used));
        fail(34, expected, at);
    }
}

/* ---------- after parsing ---------- */

/* An enum becomes the i32 it is, in place. A collection of them keeps its
 * element code: the runtime stores 1 byte each and prints their names. */
static void lower(Type *type, int *bits) {
    if (IS_ENUM(*type)) {
        *type = T_NUM;
        if (bits != NULL) {
            *bits = 32;
        }
    }
}

/* The whole program is checked: from here on, enums are i32s. */
void lower_enums(void) {
    for (int i = 0; i < node_count; i++) {
        lower(&nodes[i].type, NULL);
    }
    for (int i = 0; i < stmt_count; i++) {
        lower(&stmts[i].type, &stmts[i].bits);
    }
    for (int v = 0; v < path_base + path_count; v++) {
        lower(&vars[v].type, &vars[v].bits);
    }
    for (int f = 0; f < func_count; f++) {
        lower(&funcs[f].type, &funcs[f].bits);
        for (int i = 0; i < funcs[f].param_count; i++) {
            lower(&funcs[f].param_types[i], &funcs[f].param_bits[i]);
        }
    }
    for (int s = 0; s < sig_count; s++) {
        lower(&sigs[s].result, &sigs[s].result_bits);
        for (int i = 0; i < sigs[s].count; i++) {
            lower(&sigs[s].params[i], &sigs[s].bits[i]);
        }
    }
    for (int s = 0; s < shape_count; s++) {
        for (int k = 0; k < shapes[s].count; k++) {
            Field *f = &shapes[s].fields[k];
            f->enum_id = IS_ENUM(f->type) ? enum_of(f->type) + 1 : 0;
            lower(&f->type, &f->bits);
        }
    }
    enums_lowered = 1;
}

/* The names of every enum's values, for the runtime (mx_enums). */
void gen_enum_data(FILE *out) {
    if (enum_count == 0) {
        return;
    }
    fprintf(out, "    .section .rodata\n");
    for (int i = 0; i < enum_count; i++) {
        for (int k = 0; k < enums[i].count; k++) {
            fprintf(out, ".Lenum_%d_%d:\n    .string ", i, k);
            put_asm_string(enums[i].values[k].start, enums[i].values[k].len, out);
            fprintf(out, "\n");
        }
    }
    fprintf(out, "    .data\n    .p2align 3\n");
    for (int i = 0; i < enum_count; i++) {
        fprintf(out, ".Lenum_%d:\n", i);
        for (int k = 0; k < enums[i].count; k++) {
            fprintf(out, "    .quad .Lenum_%d_%d\n", i, k);
        }
    }
    fprintf(out, ".Lenums:\n");
    for (int i = 0; i < enum_count; i++) {
        fprintf(out, "    .quad .Lenum_%d\n", i);
    }
}

/* At the start of main: tell the runtime where they are. */
void gen_enum_start(FILE *out) {
    if (enum_count > 0) {
        fprintf(out, "    leaq .Lenums(%%rip), %%rax\n");
        fprintf(out, "    movq %%rax, mx_enums(%%rip)\n");
    }
}
