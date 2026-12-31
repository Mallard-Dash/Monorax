/* parse_text.c: text in quotes.
 *
 * Splitting "plain ${value|options} plain" into parts: decoding escapes,
 * parsing each ${...} as an expression of its own, and its options after
 * | (x, b, a width, .2, asc). */

#include "monorax.h"

static int parse_text(Token t, int *count);

/* "...": a text value. Its pieces (plain text and ${...} values) go in
 * parts[], as for print. */
int parse_text_value(void) {
    Token t = advance();
    int count;
    int first = parse_text(t, &count);
    int text_slot = new_hidden_var();
    ban_slot(text_slot);                /* holds the text while it's built */
    Expr e = { EXPR_TEXT, text_slot, t, first, count, T_TEXT, 0 };
    return new_node(e);
}

/* ---------- text in print ---------- */

/* Remove spaces at both ends of text[0..*len). */
static const char *trim(const char *text, int *len) {
    while (*len > 0 && text[0] == ' ') {
        text++;
        (*len)--;
    }
    while (*len > 0 && text[*len - 1] == ' ') {
        (*len)--;
    }
    return text;
}

/* One option after | in ${...}: x (hex), b (binary), a width like 8 or
 * 08, or asc. */
static void parse_option(Part *p, const char *opt, int len, int line) {
    if (len == 0) {
        fail_text(23, "an option after | (x, b or a width)", "nothing", 7,
                  line);
    }
    if (len == 1 && (opt[0] == 'x' || opt[0] == 'b')) {
        if (p->base != 10) {
            fail_text(23, "only one of x and b", opt, len, line);
        }
        p->base = opt[0] == 'x' ? 16 : 2;
        return;
    }
    if (isdigit((unsigned char)opt[0])) {
        int width = 0;
        for (int i = 0; i < len; i++) {
            if (!isdigit((unsigned char)opt[i]) || width > 1000) {
                fail_text(23, "a width from 1 to 64", opt, len, line);
            }
            width = width * 10 + (opt[i] - '0');
        }
        if (width < 1 || width > 64) {
            fail_text(23, "a width from 1 to 64", opt, len, line);
        }
        if (p->width != 0) {
            fail_text(23, "only one width", opt, len, line);
        }
        p->width = width;
        p->zero_pad = opt[0] == '0';
        return;
    }
    if (opt[0] == '.') {
        /* .2: how many digits a float shows after the dot */
        int digits = 0;
        for (int i = 1; i < len; i++) {
            if (!isdigit((unsigned char)opt[i]) || digits > 1000) {
                fail_text(23, "digits after the dot, from .0 to .17", opt, len, line);
            }
            digits = digits * 10 + (opt[i] - '0');
        }
        if (len == 1 || digits > 17) {
            fail_text(23, "digits after the dot, from .0 to .17", opt, len, line);
        }
        if (nodes[p->expr].type != T_DEC) {
            fail_text(23, "x, b or a width (.2 is for float values: an int has "
                      "no decimals)", opt, len, line);
        }
        if (p->decimals >= 0) {
            fail_text(23, "only one number of decimals", opt, len, line);
        }
        p->decimals = digits;
        return;
    }
    if (len == 3 && strncmp(opt, "asc", 3) == 0) {
        /* asc turns text into its characters' codes. An int already is a
         * number, so it has nothing to turn. */
        if (nodes[p->expr].type != T_TEXT) {
            fail_text(23, "x, b or a width (asc is only for text values; a "
                      "int can use x or b directly)", opt, len, line);
        }
        if (p->asc) {
            fail_text(23, "asc only once", opt, len, line);
        }
        p->asc = 1;
        return;
    }

    /* Unknown: guess what was meant (hex and bin were the old names). */
    const char *hint = "x (hex), b (binary) or a width like 8";
    char c = (char)tolower((unsigned char)opt[0]);
    if (c == 'h' || c == 'x') {
        hint = "x, b or a width (did you mean 'x' instead?)";
    } else if (c == 'b') {
        hint = "x, b or a width (did you mean 'b' instead?)";
    } else if (c == 'a') {
        hint = "x, b or a width (did you mean 'asc' instead?)";
    }
    fail_text(23, hint, opt, len, line);
}

/* The width of node n's number (see numbers.c), as far as the program
 * says: that of a variable, a cell's result, a conversion, an element, or
 * of its type. ${n|x} and ${n|b} show that many bits (${-1|x} of an i8 is
 * ff), an f32 is shown with as many digits as an f32 needs, and ~ flips
 * that many bits of an unsigned number. */
int value_bits(int n) {
    Expr e = nodes[n];
    if (!is_number(e.type)) {
        return 32;
    }
    switch (e.kind) {
    case EXPR_VARIABLE:
        return vars[e.value].bits;
    case EXPR_CONVERT:
        return e.bits;
    case EXPR_CALL: {
        int bits = call_bits(e);
        return bits ? bits : default_bits(e.type);
    }
    case EXPR_BINARY:
        if (is_text(e.op, "&") || is_text(e.op, "|") || is_text(e.op, "^") ||
            is_text(e.op, ">>")) {
            /* The bits of two unsigned numbers (or of one and a constant it
             * holds) stay as many as the wider one has. */
            int shift = is_text(e.op, ">>");
            int a = value_bits(e.left), b = shift ? a : value_bits(e.right);
            Expr l = nodes[e.left], r = nodes[e.right];
            if (l.kind == EXPR_NUMBER && l.value >= 0 && b < 0 && b > -64 &&
                l.value >> -b == 0) {
                a = b;
            }
            if (r.kind == EXPR_NUMBER && r.value >= 0 && a < 0 && a > -64 &&
                r.value >> -a == 0) {
                b = a;
            }
            if (a < 0 && b < 0) {
                return a < b ? a : b;
            }
        }
        return default_bits(e.type);
    default:
        return e.bits ? e.bits : default_bits(e.type);
    }
}

/* The inside of one ${...}: an expression, then options after each |.
 * The expression is lexed and parsed on its own, as if it were a tiny
 * program, then the parser goes back to where it was. */
static void parse_value(const char *inside, int len, Token text, Part *p) {
    /* The value ends at the first | that starts an option. A || (or) in
     * the value is two |s next to each other, so skip over those, over
     * texts in the value ("${replace(t, "|", "/")}"), and over a bitwise |
     * inside brackets: "${(a | b)|x}". */
    int expr_len = 0;
    int depth = 0;
    while (expr_len < len) {
        if (inside[expr_len] == '"') {
            const char *after = skip_text(inside + expr_len);
            expr_len = after != NULL ? (int)(after - inside) : len;
            continue;
        }
        if (inside[expr_len] == '(' || inside[expr_len] == '[') {
            depth++;
        } else if ((inside[expr_len] == ')' || inside[expr_len] == ']') && depth > 0) {
            depth--;
        }
        if (inside[expr_len] == '|' && depth == 0) {
            if (expr_len + 1 < len && inside[expr_len + 1] == '|') {
                expr_len += 2;
                continue;
            }
            break;
        }
        expr_len++;
    }
    int trimmed = expr_len;
    trim(inside, &trimmed);
    if (trimmed == 0) {
        fail_text(22, "a value inside ${}", "${}", 3, text.line);
    }

    /* The tokens point into this copy, and the tree keeps tokens (for
     * names in the printout and errors), so it is never freed. Each value
     * gets tokens of its own: it may hold a text with values in it. */
    char *source = xmalloc(expr_len + 1);
    memcpy(source, inside, expr_len);
    source[expr_len] = '\0';
    Token *value_tokens = xmalloc(sizeof(Token) * (size_t)(expr_len + 2));
    if (lex_from_line(source, value_tokens, expr_len + 2, text.line) < 0) {
        exit(1);
    }

    Token *saved_tokens = tokens;
    int saved_pos = pos;
    tokens = value_tokens;
    pos = 0;

    memset(p, 0, sizeof *p);
    p->kind = PART_VALUE;
    int expr = enum_as_text(parse_expr());
    need_printable(expr);
    if (peek().type != TOK_NEWLINE && peek().type != TOK_EOF) {
        fail(22, "the end of the value in ${...} (or a | before an option)",
             peek());
    }

    tokens = saved_tokens;
    pos = saved_pos;

    p->expr = expr;
    p->base = 10;
    p->decimals = -1;
    p->bits = value_bits(expr);

    /* The options: everything after the first |, split at each |. */
    int i = expr_len;
    while (i < len) {
        i++;    /* skip the | */
        int start = i;
        while (i < len && inside[i] != '|') {
            i++;
        }
        int opt_len = i - start;
        const char *opt = trim(inside + start, &opt_len);
        parse_option(p, opt, opt_len, text.line);
    }
    if (nodes[expr].type == T_TEXT && !p->asc && (p->base != 10 || p->zero_pad)) {
        fail_text(23, "a width for a text value (x, b and 0-padding are for "
                  "ints, or for a text's codes with asc: ${t|asc|x})", inside,
                  len, text.line);
    }
    Type of = nodes[expr].type;
    int decs = of == T_DEC || (is_collection(of) && elem_type(of) == T_DEC);
    if (is_collection(of) && IS_ENUM(elem_type(of)) &&
        (p->base != 10 || p->zero_pad)) {
        fail_text(23, "a width for a collection of enums (x and b are for ints)", inside,
                  len, text.line);
    }
    if (decs && p->base != 10) {
        fail_text(23, "a width or decimals like .2 for a float value (x and b "
                  "are for ints)", inside, len, text.line);
    }
}

/* A plain piece of text, added to a text's own list of pieces. */
static void add_text_piece(Part *mine, int *count, const char *text, int len) {
    if (len == 0) {
        return;
    }
    Part *p = &mine[(*count)++];
    memset(p, 0, sizeof *p);
    p->kind = PART_TEXT;
    p->text = xmalloc(len + 1);
    memcpy(p->text, text, len);
    p->text[len] = '\0';
    p->len = len;
}

/* Split a STRING token into parts: decode escapes in the plain text, and
 * turn each ${...} into a value part. A value may hold texts of its own,
 * which add their parts while this one is being read, so this text's
 * parts are collected here first and added to parts[] together at the
 * end. Gives where they start; *count gets how many. */
static int parse_text(Token t, int *count) {
    const char *s = t.start + 1;            /* skip the opening quote */
    const char *end = t.start + t.len - 1;  /* the closing quote      */
    char *buf = xmalloc(t.len + 1);         /* decoded text so far    */
    int n = 0;
    Part *mine = xmalloc(sizeof(Part) * (size_t)(t.len + 1));
    int mine_count = 0;

    while (s < end) {
        if (*s == '\\') {
            char c = s[1];
            char decoded = 0;
            if (c == 'n')  decoded = '\n';
            if (c == 't')  decoded = '\t';
            if (c == 'r')  decoded = '\r';   /* back to the line start */
            if (c == '"')  decoded = '"';
            if (c == '\\') decoded = '\\';
            if (c == '$')  decoded = '$';
            if (c == 'e')  decoded = 27;    /* ESC, for terminal colors */
            if (decoded == 0) {
                fail_text(24, "an escape: \\n, \\t, \\r, \\e, \\\", \\\\ or \\$", s, 2,
                          t.line);
            }
            buf[n++] = decoded;
            s += 2;
        } else if (s[0] == '$' && s + 1 < end && s[1] == '{') {
            add_text_piece(mine, &mine_count, buf, n);
            n = 0;
            const char *inside = s + 2;
            const char *close = skip_value(inside);
            if (close == NULL || close >= end) {
                fail_text(22, "} to close ${", s, (int)(end - s), t.line);
            }
            parse_value(inside, (int)(close - inside), t, &mine[mine_count++]);
            s = close + 1;
        } else {
            buf[n++] = *s++;
        }
    }
    add_text_piece(mine, &mine_count, buf, n);
    free(buf);
    int first = part_count;
    for (int i = 0; i < mine_count; i++) {
        parts[part_count++] = mine[i];
    }
    free(mine);
    *count = mine_count;
    return first;
}
