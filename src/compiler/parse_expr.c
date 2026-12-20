/* parse_expr.c: expressions.
 *
 * One function per precedence level, from parse_expr (||) down to
 * parse_primary, plus building operator nodes (new_binary), working out
 * constants while parsing (fold) and reading numbers (parse_number). */

#include "monorax.h"

static int parse_unary(void);
static int parse_index(Token name, int var);
static int parse_element_of(int n);
static int parse_name(void);

/* ---------- expressions ----------
 *
 * One function per precedence level, from loosest to tightest:
 *
 *   expr       = and { "||" and }
 *   and        = compare { "&&" compare }
 *   compare    = bit_or [ ("==" | "!=" | "<" | ">" | "<=" | ">=") bit_or ]
 *   bit_or     = bit_xor { "|" bit_xor }
 *   bit_xor    = bit_and { "^" bit_and }
 *   bit_and    = shift { "&" shift }
 *   shift      = sum { ("<<" | ">>") sum }
 *   sum        = product { ("+" | "-") product }
 *   product    = unary { ("*" | "/" | "%") unary }
 *   unary      = ("-" | "!" | "~") unary | power
 *   power      = primary [ "**" unary ]
 *   primary    = NUMBER | "(" expr ")"
 *
 * A tighter level is parsed first, so in 2 + 3 * 4 the 3 * 4 is grouped
 * before the +. The loops in sum and product make - and / work left to
 * right: 10 - 3 - 2 is (10 - 3) - 2. power calls unary for its right side,
 * which calls power again, so 2 ** 3 ** 2 is 2 ** (3 ** 2). Each function
 * returns the index of the node it built.
 *
 * The bitwise operators bind tighter than comparisons, as in Python (not
 * C): x & 1 == 0 is (x & 1) == 0. */

/* How deep code may nest. The parser and the code generator call
 * themselves once per level, so without a limit a deeply nested program
 * would crash the compiler instead of getting an error.
 *   MAX_NESTING     blocks inside blocks, ( inside (, else if chains
 *   MAX_EXPR_DEPTH  the depth of one expression's tree, such as a long
 *                   1 + 1 + 1 + ... (each + is one level)               */
#define MAX_NESTING 1000

#define MAX_EXPR_DEPTH 10000

static int nesting = 0;

void enter(Token at) {
    if (++nesting > MAX_NESTING) {
        fail(29, "less nesting (at most 1000 levels deep)", at);
    }
}

void leave(void) {
    nesting--;
}

static int deeper(int depth, int n) {
    return depths[n] > depth ? depths[n] : depth;
}

int new_node(Expr e) {
    int depth = 0;
    switch (e.kind) {
    case EXPR_BINARY:
        depth = deeper(deeper(0, e.left), e.right);
        break;
    case EXPR_UNARY: case EXPR_CONVERT:
        depth = deeper(0, e.left);
        break;
    case EXPR_INDEX:
        depth = deeper(0, e.right);
        break;
    case EXPR_CALL: case EXPR_BUILTIN: case EXPR_LIST: case EXPR_TEXTFN: {
        int count = e.type == T_LITERAL_PAIRS ? 2 * e.right : e.right;
        for (int i = 0; i < count; i++) {
            depth = deeper(depth, args[e.left + i]);
        }
        break;
    }
    default:
        break;
    }
    if (depth + 1 > MAX_EXPR_DEPTH) {
        fail(29, "a simpler expression (it nests more than 10000 levels "
             "deep; split it up with variables)", e.op);
    }
    depths[node_count] = depth + 1;
    nodes[node_count] = e;
    return node_count++;
}

/* An operator with a text on one side. Like Python: + joins two texts,
 * * repeats a text a number of times, and comparisons compare two texts
 * character by character. Anything else wants nums. */
static int new_text_binary(Token op, int left, int right) {
    int left_text = nodes[left].type == T_TEXT;
    int right_text = nodes[right].type == T_TEXT;
    Type type = T_NUM;
    static const char *compare[] = { "==", "!=", "<", ">", "<=", ">=" };
    int is_compare = 0;
    for (int i = 0; i < 6; i++) {
        is_compare |= is_text(op, compare[i]);
    }
    if (is_text(op, "+")) {
        if (!left_text || !right_text) {
            fail(28, "a text on both sides of + (put a num into text with "
                 "\"${...}\", like \"${n}\")", nodes[left_text ? right : left].op);
        }
        type = T_TEXT;
    } else if (is_text(op, "*")) {
        if (left_text && right_text) {
            fail(28, "a num on one side of * (text * num repeats the text)",
                 nodes[right].op);
        }
        need_num(left_text ? right : left);
        type = T_TEXT;
    } else if (is_compare) {
        if (!left_text || !right_text) {
            char expected[96];
            snprintf(expected, sizeof expected, "a text on both sides of %.*s",
                     op.len, op.start);
            fail(28, expected, nodes[left_text ? right : left].op);
        }
    } else {
        need_num(left_text ? left : right);     /* reports the text */
    }
    Expr e = { EXPR_BINARY, 0, op, left, right, type, 0 };
    return new_node(e);
}

/* ---------- working out constants while parsing ----------
 *
 * An operator on numbers written in the code (60 * 60) is worked out now,
 * so the program just has 3600. The rules are the same as when the
 * program runs: 32 or 64 bits that wrap around, division rounding toward
 * zero. A division by 0 is left for the program, which stops with a
 * runtime error on the right line. Decimals are left for the program too. */

/* Keep the lowest `bits` bits (32 or 64) of v, as a signed number. */
static long long wrap(unsigned long long v, int bits) {
    return bits == 32 ? (long long)(int)(unsigned)v : (long long)v;
}

/* base ** exponent, as the code for ** computes it (see gen_expr).
 * Multiplying in 64 bits and keeping the lowest 32 at the end gives the
 * same as wrapping after every step. */
static long long power(long long base, long long exponent, int bits) {
    if (exponent < 0) {
        if (base == 1) return 1;
        if (base == -1) return (exponent & 1) ? -1 : 1;
        return 0;
    }
    unsigned long long result = 1, b = (unsigned long long)base;
    unsigned long long e = (unsigned long long)exponent;
    while (e > 0) {
        if (e & 1) result *= b;
        b *= b;
        e >>= 1;
    }
    return wrap(result, bits);
}

/* Gives 1 and the value in *out when op can be worked out now, with
 * numbers of `bits` bits (32 or 64). */
static int fold(Token op, long long a, long long b, int bits, long long *out) {
    unsigned long long ua = (unsigned long long)a, ub = (unsigned long long)b;
    if (is_text(op, "+"))  { *out = wrap(ua + ub, bits); return 1; }
    if (is_text(op, "-"))  { *out = wrap(ua - ub, bits); return 1; }
    if (is_text(op, "*"))  { *out = wrap(ua * ub, bits); return 1; }
    if (is_text(op, "/") || is_text(op, "%")) {
        if (b == 0) {
            return 0;                       /* a runtime error */
        }
        if (b == -1) {
            *out = is_text(op, "/") ? wrap(0 - ua, bits) : 0;
        } else {
            *out = is_text(op, "/") ? a / b : a % b;
        }
        return 1;
    }
    if (is_text(op, "**")) { *out = power(a, b, bits); return 1; }
    if (is_text(op, "&"))  { *out = a & b; return 1; }
    if (is_text(op, "|"))  { *out = a | b; return 1; }
    if (is_text(op, "^"))  { *out = a ^ b; return 1; }
    if (is_text(op, "<<") || is_text(op, ">>")) {
        /* b is 0 or more (new_binary checks). Shifting by the width or
         * more shifts every bit out: << gives 0, >> keeps only the sign. */
        int left = is_text(op, "<<");
        if (b >= bits) {
            *out = left ? 0 : (a < 0 ? -1 : 0);
        } else {
            *out = left ? wrap(ua << b, bits) : a >> b;
        }
        return 1;
    }
    if (is_text(op, "==")) { *out = a == b; return 1; }
    if (is_text(op, "!=")) { *out = a != b; return 1; }
    if (is_text(op, "<"))  { *out = a < b; return 1; }
    if (is_text(op, ">"))  { *out = a > b; return 1; }
    if (is_text(op, "<=")) { *out = a <= b; return 1; }
    if (is_text(op, ">=")) { *out = a >= b; return 1; }
    if (is_text(op, "&&")) { *out = a != 0 && b != 0; return 1; }
    if (is_text(op, "||")) { *out = a != 0 || b != 0; return 1; }
    return 0;
}

/* & | ^ << >>: the operators on the bits of whole numbers. */
int is_bitwise(Token op) {
    static const char *ops[] = { "&", "|", "^", "<<", ">>" };
    for (int i = 0; i < 5; i++) {
        if (op.type == TOK_SYMBOL && is_text(op, ops[i])) {
            return 1;
        }
    }
    return 0;
}

/* Two shapes can only be compared with == and != (every field the same).
 * Anything else with a shape is an error. */
static int new_shape_binary(Token op, int left, int right) {
    int shape = IS_SHAPE(nodes[left].type) ? left : right;
    int other = shape == left ? right : left;
    char expected[200];
    if (!is_text(op, "==") && !is_text(op, "!=")) {
        snprintf(expected, sizeof expected, "== or != with a shape (a %s can only "
                 "be compared; use its fields for math, like p.x + 1)",
                 type_name(nodes[shape].type));
        fail(28, expected, op);
    }
    if (nodes[other].type != nodes[shape].type) {
        snprintf(expected, sizeof expected, "a %s on both sides of %.*s",
                 type_name(nodes[shape].type), op.len, op.start);
        fail(28, expected, nodes[other].op);
    }
    Expr e = { EXPR_BINARY, 0, op, left, right, T_NUM, 0 };
    return new_node(e);
}

int new_binary(Token op, int left, int right) {
    if (IS_SHAPE(nodes[left].type) || IS_SHAPE(nodes[right].type)) {
        return new_shape_binary(op, left, right);
    }
    if (nodes[left].type == T_TEXT || nodes[right].type == T_TEXT) {
        return new_text_binary(op, left, right);
    }
    /* && and || are for conditions, and the bitwise operators work on the
     * bits of whole numbers: both want nums. Every other operator works on
     * decimals too. */
    int logic = is_text(op, "&&") || is_text(op, "||");
    int bitwise = is_bitwise(op);
    if (logic || bitwise) {
        need_num(left);
        need_num(right);
    } else {
        need_number(left);
        need_number(right);
    }
    /* A comparison gives 1 or 0; arithmetic gives the operands' type. */
    Type math = common_type(nodes[left].type, nodes[right].type);
    static const char *ARITH[] = { "+", "-", "*", "/", "%", "**" };
    Type type = bitwise ? math : T_NUM;
    for (int i = 0; i < 6; i++) {
        if (is_text(op, ARITH[i])) {
            type = math;
        }
    }
    if ((is_text(op, "<<") || is_text(op, ">>")) &&
        nodes[right].kind == EXPR_NUMBER && nodes[right].value < 0) {
        fail(4, "a shift count of 0 or more", nodes[right].op);
    }
    long long value;
    if (nodes[left].kind == EXPR_NUMBER && nodes[right].kind == EXPR_NUMBER &&
        math != T_DEC &&
        fold(op, nodes[left].value, nodes[right].value,
             math == T_NUM64 ? 64 : 32, &value)) {
        Expr e = { EXPR_NUMBER, value, op, 0, 0, type, 0 };
        return new_node(e);
    }
    Expr e = { EXPR_BINARY, 0, op, left, right, type, 0 };
    return new_node(e);
}

/* Is the current token one of the symbols in the NULL-ended list? */
int at_symbol(const char **list) {
    if (peek().type != TOK_SYMBOL) {
        return 0;
    }
    for (int i = 0; list[i] != NULL; i++) {
        if (is_text(peek(), list[i])) {
            return 1;
        }
    }
    return 0;
}

static const char *COMPARE_OPS[] = { "==", "!=", "<", ">", "<=", ">=", NULL };

const char *SUM_OPS[]     = { "+", "-", NULL };

const char *PRODUCT_OPS[] = { "*", "/", "%", NULL };

static const char *UNARY_OPS[]   = { "-", "!", "~", NULL };

static const char *SHIFT_OPS[]   = { "<<", ">>", NULL };

/* The value of one digit: '7' -> 7, 'b' or 'B' -> 11. */
static int digit_value(char d) {
    if (d >= '0' && d <= '9') {
        return d - '0';
    }
    if (d >= 'a' && d <= 'f') {
        return d - 'a' + 10;
    }
    if (d >= 'A' && d <= 'F') {
        return d - 'A' + 10;
    }
    return 0;
}

/* A number. With negated, a - was in front of it: that makes
 * -9223372036854775808 possible, the one negative num(64) whose number
 * alone doesn't fit in 64 bits. A whole number that fits in 32 bits is a
 * num, a bigger one a num(64); one with a dot is a dec. */
static int parse_number(int negated) {
    Token t = advance();

    if (memchr(t.start, '.', (size_t)t.len) != NULL) {
        char text[400];
        if (t.len >= (int)sizeof text) {
            fail(4, "a decimal number with fewer digits", t);
        }
        memcpy(text, t.start, (size_t)t.len);
        text[t.len] = '\0';
        double d = strtod(text, NULL);
        Expr e = { EXPR_NUMBER, dec_bits(negated ? -d : d), t, 0, 0, T_DEC, 0 };
        return new_node(e);
    }

    /* 0x... is hex, 0b... binary (the lexer checked the digits). max_len
     * is the most digits that fit in 64 bits. */
    const char *digits = t.start;
    int len = t.len;
    int base = 10;
    int max_len = 19;
    if (digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) {
        base = 16;
        max_len = 16;
        digits += 2;
        len -= 2;
    } else if (digits[0] == '0' && (digits[1] == 'b' || digits[1] == 'B')) {
        base = 2;
        max_len = 64;
        digits += 2;
        len -= 2;
    }

    /* Skip leading zeros, so 00000000042 counts as 2 digits, not 11. */
    while (len > 1 && *digits == '0') {
        digits++;
        len--;
    }

    unsigned long long value = 0;
    int too_big = len > max_len;
    for (int i = 0; i < len && !too_big; i++) {
        value = value * base + (unsigned long long)digit_value(digits[i]);
    }
    if (too_big || value > (negated ? 9223372036854775808ULL : 9223372036854775807ULL)) {
        fail(4, "a number that fits in 64 bits", t);
    }
    long long number = negated ? (long long)(0 - value) : (long long)value;
    Type type = number >= INT_MIN && number <= INT_MAX ? T_NUM : T_NUM64;
    Expr e = { EXPR_NUMBER, number, t, 0, 0, type, 0 };
    return new_node(e);
}

static int parse_primary(void) {
    if (peek().type == TOK_NUMBER) {
        return parse_number(0);
    }
    if (peek().type == TOK_STRING) {
        return parse_text_value();
    }
    if (peek().type == TOK_KEYWORD && is_text(peek(), "scan")) {
        return parse_scan();
    }
    /* num(t), dec(t), flag(n) and text(x): a type name used like a cell
     * converts. */
    if (peek().type == TOK_KEYWORD &&
        (is_text(peek(), "num") || is_text(peek(), "dec") || is_text(peek(), "flag")) &&
        peek_at(1).type == TOK_SYMBOL && is_text(peek_at(1), "(")) {
        return parse_conversion(advance());
    }
    if (peek().type == TOK_KEYWORD && is_text(peek(), "text") &&
        peek_at(1).type == TOK_SYMBOL && is_text(peek_at(1), "(")) {
        return parse_to_text();
    }
    if (peek().type == TOK_SYMBOL && is_text(peek(), "[")) {
        return parse_list();
    }
    if (peek().type == TOK_KEYWORD && is_text(peek(), "scroll")) {
        return parse_open();            /* scroll("log.txt") */
    }
    if (peek().type == TOK_KEYWORD && is_text(peek(), "rev")) {
        return parse_rev();
    }
    int length;
    if (shape_type_at(&length) >= 0 && peek_at(length).type == TOK_SYMBOL &&
        is_text(peek_at(length), "(")) {
        return parse_new();             /* Enemy(x: 1, y: 2) */
    }
    if (peek().type == TOK_NAME && peek_at(1).type == TOK_SYMBOL &&
        is_text(peek_at(1), "[")) {
        /* t[i]: one element */
        Token name = advance();
        int var = collection_or_text_var(name);
        if (SHAPE_ID(vars[var].type) >= 0) {
            /* t[i] of shapes: the element itself, like a variable */
            Expr e = { EXPR_VARIABLE, var, name, 0, 1, vars[var].type, 0 };
            return parse_element_of(parse_postfix(new_node(e)));
        }
        return parse_index(name, var);
    }
    if (is_call_start()) {
        return parse_call();
    }
    return parse_name();
}

/* After t[ : an element of a collection of nums or texts, or a character
 * of a text (or a part, t[a:b]). var may be a field (e.path[0]). */
static int parse_index(Token name, int var) {
    advance();
    if (vars[var].type == T_TEXT) {
        return parse_text_index(name, var);
    }
    if (peek().type == TOK_SYMBOL && is_text(peek(), ":")) {
        fail(28, "an index (slices like [1:3] are only for text, for now)", peek());
    }
    int index = parse_expr();
    if (peek().type == TOK_SYMBOL && is_text(peek(), ":")) {
        fail(28, "] (slices like [1:3] are only for text, for now)", peek());
    }
    /* A position, or an atlas's key: a num, or a text for
     * atlas(text: ...). The element is a num or a text. */
    Type type = vars[var].type;
    if (key_type(type) == T_TEXT) {
        need_fit(T_TEXT, index);
    } else {
        need_num(index);
    }
    expect_symbol("]");
    /* value: the collection's type, for the code (vars[] is reused
     * by later variables by then); 0 marks t[i] of a text. */
    Expr e = { EXPR_INDEX, type, name, var, index, elem_type(type), 0 };
    return new_node(e);
}

/* A field ending in a collection or text, then [: e.path[0], e.name[1:]. */
static int parse_element_of(int n) {
    Expr e = nodes[n];
    if (e.kind == EXPR_VARIABLE && peek().type == TOK_SYMBOL && is_text(peek(), "[") &&
        (is_collection(e.type) || e.type == T_TEXT)) {
        return parse_index(e.op, (int)e.value);
    }
    return n;
}

/* A variable (with its fields: e.x), a fetched file's orbit variable
 * (math.PI), or a value in ( ). */
static int parse_name(void) {
    int var = -1;
    Token name = peek();
    int field_next = peek().type == TOK_NAME && find_var(name) >= 0 &&
                     IS_SHAPE(vars[find_var(name)].type);
    if (!field_next && peek().type == TOK_NAME && peek_at(1).type == TOK_SYMBOL &&
        is_text(peek_at(1), ".")) {
        /* math.PI: a variable or latch of a fetched file's Orbit (read
         * only here). t.len has no meaning: a variable has no methods. */
        advance();
        int module = fetched_module(name, peek());
        Token member = peek_at(1);
        var = member.type == TOK_NAME ? find_global(module, member) : -1;
        int f = member.type == TOK_NAME && var < 0 ? find_func(module, member) : -1;
        if (f >= 0) {
            advance();
            advance();
            return parse_cell_ref(f, member);   /* math.sin as a value */
        }
        if (var < 0) {
            char expected[200];
            snprintf(expected, sizeof expected, "a call or an Orbit variable, like "
                     "math.abs(x) or math.PI (%s.mx has no Orbit variable called "
                     "%.*s)", modules[module].name, member.len, member.start);
            fail(30, expected, member);
        }
        advance();
        name = advance();
    }
    if (var >= 0 || peek().type == TOK_NAME) {
        if (var < 0) {
            name = advance();
            var = find_var(name);
        }
        if (var < 0 && find_func(current_module, name) >= 0) {
            /* a cell's name as a value: slope(square, 2.0) */
            return parse_cell_ref(find_func(current_module, name), name);
        }
        if (var < 0 && is_text(name, "not")) {
            fail(27, "a value (did you mean '!' instead?)", name);
        }
        if (var < 0 && (is_text(name, "true") || is_text(name, "True"))) {
            fail(27, "a value (did you mean 1? a flag holds 0 or 1)", name);
        }
        if (var < 0 && (is_text(name, "false") || is_text(name, "False"))) {
            fail(27, "a value (did you mean 0? a flag holds 0 or 1)", name);
        }
        if (var < 0) {
            fail(12, "a declared variable", name);
        }
        /* A latch whose value is a number is that number, so it can be
         * worked out while compiling (latch num H = 60 * 60). */
        int start = vars[var].latch ? vars[var].start : -1;
        if (start >= 0 && nodes[start].kind == EXPR_NUMBER &&
            nodes[start].type == vars[var].type) {
            Expr number = nodes[start];
            number.op = name;
            return new_node(number);
        }
        if (vars[var].type == T_NUM && !is_global(var)) {
            use_slot(var, 1);
        }
        /* An orbit's text or collection belongs to the orbit: like a
         * borrowed parameter, a cell never frees it or hands it on. */
        int borrowed = vars[var].borrowed || is_global(var);
        Expr e = { EXPR_VARIABLE, var, name, 0, borrowed, vars[var].type, 0 };
        return parse_element_of(parse_postfix(new_node(e)));
    }
    if (peek().type == TOK_SYMBOL && is_text(peek(), "(")) {
        advance();
        int inner = parse_expr();
        expect_symbol(")");
        return inner;
    }
    fail(2, "a number, name, text or (", peek());
    return 0;   /* not reached: fail() exits */
}

static int parse_power(void) {
    int base = parse_primary();
    if (peek().type == TOK_SYMBOL && is_text(peek(), "**")) {
        Token op = advance();
        return new_binary(op, base, parse_unary());
    }
    return base;
}

static int parse_unary(void) {
    /* - right before a number is part of it: -5 is the number -5. Not
     * when ** follows, since -2 ** 2 is -(2 ** 2). */
    if (peek().type == TOK_SYMBOL && is_text(peek(), "-") &&
        peek_at(1).type == TOK_NUMBER &&
        !(peek_at(2).type == TOK_SYMBOL && is_text(peek_at(2), "**"))) {
        advance();
        return parse_number(1);
    }
    enter(peek());
    int result;
    if (at_symbol(UNARY_OPS)) {
        Token op = advance();
        int operand = parse_unary();
        int negate = is_text(op, "-");
        int invert = is_text(op, "~");
        if (negate) {
            need_number(operand);           /* -x */
        } else {
            need_num(operand);              /* !x: a condition; ~x: bits */
        }
        Type type = negate || invert ? nodes[operand].type : T_NUM;
        if (nodes[operand].kind == EXPR_NUMBER) {    /* -(2 ** 3), !0, ~5 */
            long long v = nodes[operand].value;
            long long folded;
            if (invert) {
                folded = ~v;
            } else if (!negate) {
                folded = v == 0;
            } else if (type == T_DEC) {
                folded = dec_bits(-bits_dec(v));
            } else {
                folded = wrap(0 - (unsigned long long)v, type == T_NUM64 ? 64 : 32);
            }
            Expr e = { EXPR_NUMBER, folded, op, 0, 0, type, 0 };
            result = new_node(e);
        } else {
            Expr e = { EXPR_UNARY, 0, op, operand, 0, type, 0 };
            result = new_node(e);
        }
    } else {
        result = parse_power();
    }
    leave();
    return result;
}

static int parse_product(void) {
    int left = parse_unary();
    while (at_symbol(PRODUCT_OPS)) {
        Token op = advance();
        left = new_binary(op, left, parse_unary());
    }
    return left;
}

static int parse_sum(void) {
    int left = parse_product();
    while (at_symbol(SUM_OPS)) {
        Token op = advance();
        left = new_binary(op, left, parse_product());
    }
    return left;
}

static int parse_shift(void) {
    int left = parse_sum();
    while (at_symbol(SHIFT_OPS)) {
        Token op = advance();
        left = new_binary(op, left, parse_sum());
    }
    return left;
}

static int parse_bit_and(void) {
    int left = parse_shift();
    while (peek().type == TOK_SYMBOL && is_text(peek(), "&")) {
        Token op = advance();
        left = new_binary(op, left, parse_shift());
    }
    return left;
}

static int parse_bit_xor(void) {
    int left = parse_bit_and();
    while (peek().type == TOK_SYMBOL && is_text(peek(), "^")) {
        Token op = advance();
        left = new_binary(op, left, parse_bit_and());
    }
    return left;
}

static int parse_bit_or(void) {
    int left = parse_bit_xor();
    while (peek().type == TOK_SYMBOL && is_text(peek(), "|")) {
        Token op = advance();
        left = new_binary(op, left, parse_bit_xor());
    }
    return left;
}

/* At most one comparison: 1 < 2 < 3 is an error, because it would not
 * mean what it looks like (it would compare the result of 1 < 2, a 1 or
 * a 0, with 3). Join comparisons with && instead: 1 < 2 && 2 < 3. */
static int parse_compare(void) {
    int left = parse_bit_or();
    if (at_symbol(COMPARE_OPS)) {
        Token op = advance();
        left = new_binary(op, left, parse_bit_or());
        if (at_symbol(COMPARE_OPS)) {
            fail(10, "one comparison at a time (join them with &&)", peek());
        }
    }
    /* Python's words for && and || are ordinary names in Monorax. */
    if (peek().type == TOK_NAME && is_text(peek(), "and")) {
        fail(27, "an operator (did you mean '&&' instead?)", peek());
    }
    if (peek().type == TOK_NAME && is_text(peek(), "or")) {
        fail(27, "an operator (did you mean '||' instead?)", peek());
    }
    return left;
}

static int parse_and(void) {
    int left = parse_compare();
    while (peek().type == TOK_SYMBOL && is_text(peek(), "&&")) {
        Token op = advance();
        left = new_binary(op, left, parse_compare());
    }
    return left;
}

/* && binds tighter than ||, as in C and Python: a || b && c is
 * a || (b && c). */
int parse_expr(void) {
    int left = parse_and();
    while (peek().type == TOK_SYMBOL && is_text(peek(), "||")) {
        Token op = advance();
        left = new_binary(op, left, parse_and());
    }
    return left;
}
