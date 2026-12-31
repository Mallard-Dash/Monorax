/* parse_route.c: the route statement (a switch).
 *
 *   route  = "route" expr "{" NEWLINE* { arm NEWLINE* }
 *            [ "else" block NEWLINE* ] "}"
 *   arm    = value { "," value } block
 *   value  = expr | range                (a range: int routes only)
 *
 * The subject is an int (any width, a flag too), a text or an enum, worked
 * out once. A route on an enum without an else must have every value. Exactly one arm runs: the first whose values hold the subject,
 * else the else block, else nothing (no fall-through). Every value is
 * fixed (a number or text written out, or a latch), and no value may be
 * in two arms: ERROR 34. The values go into route_items[]; gen_route.c
 * turns them into a jump table or a chain of compares. */

#include "monorax.h"

/* The "..." behind a text value (a latch's own value), when it is a
 * plain text with no ${...}: its node, or -1. */
static int plain_text(int n) {
    Expr e = nodes[n];
    if (e.kind == EXPR_VARIABLE && vars[e.value].latch && vars[e.value].start >= 0) {
        n = vars[e.value].start;
        e = nodes[n];
    }
    if (e.kind != EXPR_TEXT) {
        return -1;
    }
    if (e.right == 0 || (e.right == 1 && parts[e.left].kind == PART_TEXT)) {
        return n;
    }
    return -1;
}

/* A text value: lo = its part in parts[] (-1 for ""), hi = its length. */
static void read_text_value(RouteItem *item, int n) {
    int plain = plain_text(n);
    if (plain < 0) {
        fail(34, "a fixed value for a route: a text written out with no "
             "${...}, or a latch (use if for values worked out while running)",
             item->at);
    }
    item->node = plain;
    item->lo = nodes[plain].right == 0 ? -1 : nodes[plain].left;
    item->hi = nodes[plain].right == 0 ? 0 : parts[nodes[plain].left].len;
}

/* A number value: its node must have been folded to a number. A u64's has
 * its top bit flipped, which puts them all in order as signed numbers
 * (gen_route flips it back). */
static long long read_number(int n, Type type, int bits, Token at) {
    need_fit_bits(type, bits, n);
    if (nodes[n].kind != EXPR_NUMBER && IS_ENUM(type)) {
        fail(34, "a fixed value for a route: one of the enum's values or a latch "
             "(use if for values worked out while running)", at);
    }
    if (nodes[n].kind != EXPR_NUMBER) {
        fail(34, "a fixed value for a route: a number written out or a "
             "latch (use if for values worked out while running)", at);
    }
    return type == T_UNUM64 ? nodes[n].value ^ LLONG_MIN : nodes[n].value;
}

/* value = expr | range */
static void parse_route_value(int s, int arm, RouteItem *item) {
    item->arm = arm;
    item->at = peek();
    Type type = stmts[s].type;
    if (is_range_start()) {
        if (type == T_TEXT) {
            fail(34, "a single text (ranges like [1..5] are for int routes)", peek());
        }
        if (IS_ENUM(type)) {
            fail(34, "a value of the enum (ranges like [1..5] are for int routes)", peek());
        }
        Range r;
        parse_range(&r);
        item->node = r.start;
        item->lo = read_number(r.start, type, stmts[s].bits, item->at);
        item->hi = read_number(r.end, type, stmts[s].bits, r.end_at);
        /* Without its open ends. (a > b first, so neither can overflow.) */
        if (item->lo > item->hi || (item->lo == item->hi && (r.open_start || r.open_end))) {
            fail(34, "a range from low to high (like [1..5])", r.end_at);
        }
        item->lo += r.open_start;
        item->hi -= r.open_end;
        if (item->lo > item->hi) {
            fail(34, "a range with a number in it", r.end_at);
        }
        return;
    }
    int n = parse_expr();
    item->node = n;
    if (peek().type == TOK_SYMBOL && is_text(peek(), "->")) {
        fail(27, "a range in brackets (1->5 is now [1..5])", peek());
    }
    if (peek().type == TOK_SYMBOL && is_text(peek(), "..")) {
        fail(1, "a bracket around the range (like [1..5])", peek());
    }
    if (type == T_TEXT) {
        need_fit(T_TEXT, n);
        read_text_value(item, n);
        return;
    }
    item->lo = item->hi = read_number(n, type, stmts[s].bits, item->at);
}

/* Orders for qsort: numbers by where they start, texts by length, then
 * by their characters. */
static int number_order(const void *pa, const void *pb) {
    const RouteItem *a = pa, *b = pb;
    return (a->lo > b->lo) - (a->lo < b->lo);
}

static int text_order(const void *pa, const void *pb) {
    const RouteItem *a = pa, *b = pb;
    if (a->hi != b->hi) {
        return a->hi < b->hi ? -1 : 1;
    }
    if (a->hi == 0) {
        return 0;
    }
    return memcmp(parts[a->lo].text, parts[b->lo].text, (size_t)a->hi);
}

/* No value may be in two arms (or twice in one): the later one written
 * is the mistake. */
static void check_overlaps(int first, int count, Type type) {
    int is_text_route = type == T_TEXT;
    if (count < 2) {
        return;
    }
    RouteItem *sorted = xmalloc(sizeof(RouteItem) * (size_t)count);
    memcpy(sorted, &route_items[first], sizeof(RouteItem) * (size_t)count);
    qsort(sorted, (size_t)count, sizeof(RouteItem),
          is_text_route ? text_order : number_order);
    for (int i = 1; i < count; i++) {
        RouteItem a = sorted[i - 1], b = sorted[i];
        int same = is_text_route ? text_order(&a, &b) == 0 : b.lo <= a.hi;
        if (same) {
            /* report the one written later */
            RouteItem later = a.at.start > b.at.start ? a : b;
            fail(34, is_text_route
                 ? "a value that no other arm of this route has (each text "
                   "may be in one arm only)"
                 : IS_ENUM(type) ? "a value that no other arm of this route has "
                   "(each one may be in one arm only)"
                 : "a value that no other arm of this route has (each number "
                   "may be in one arm only, also through a range)", later.at);
        }
    }
    free(sorted);
}

int parse_route(void) {
    int s = new_stmt(STMT_ROUTE);
    Token at = peek();
    enter(at);
    advance();
    int subject = parse_expr();
    Type type = nodes[subject].type;
    if (!is_int(type) && type != T_TEXT && !IS_ENUM(type)) {
        fail(28, type == T_DEC
             ? "an int or text to route on (a float is rarely exactly equal: "
               "compare it with if)"
             : "an int, text or enum to route on", nodes[subject].op);
    }
    stmts[s].value = subject;
    stmts[s].type = type;
    stmts[s].bits = default_bits(type);
    if (is_int(type) && nodes[subject].kind == EXPR_VARIABLE) {
        stmts[s].bits = vars[nodes[subject].value].bits;
    }
    stmts[s].else_body = -1;
    /* This route's values. They go into route_items[] at its end, all in a
     * row: a route inside one of its arms adds its own there first. */
    RouteItem *items = NULL;
    int count = 0, room = 0;

    expect_open_brace();
    skip_newlines();
    int arms = 0, last = -1, has_else = 0;
    while (!is_text(peek(), "}") && peek().type != TOK_EOF) {
        if (has_else) {
            fail(34, "} (else is the last arm of a route)", peek());
        }
        if (is_keyword(peek(), "else")) {
            advance();
            has_else = 1;
            stmts[s].else_body = parse_block();
        } else {
            int arm = new_stmt(STMT_ARM);
            stmts[arm].var = arms;
            while (1) {
                if (count == room) {
                    room = room ? 2 * room : 16;
                    items = realloc(items, sizeof(RouteItem) * (size_t)room);
                    if (items == NULL) {
                        fprintf(stderr, "out of memory\n");
                        exit(1);
                    }
                }
                parse_route_value(s, arms, &items[count++]);
                if (!(peek().type == TOK_SYMBOL && is_text(peek(), ","))) {
                    break;
                }
                advance();
            }
            stmts[arm].body = parse_block();
            if (last < 0) {
                stmts[s].body = arm;
            } else {
                stmts[last].next = arm;
            }
            last = arm;
            arms++;
        }
        /* the next arm on a new line; else may also follow as } else { */
        if (!is_text(peek(), "}") && !is_keyword(peek(), "else")) {
            expect_type(TOK_NEWLINE, "newline");
        }
        skip_newlines();
    }
    expect_symbol("}");
    stmts[s].end = route_item_count;
    stmts[s].by = count;
    if (count > 0) {
        memcpy(&route_items[route_item_count], items, sizeof(RouteItem) * (size_t)count);
        route_item_count += count;
    }
    free(items);
    check_overlaps(stmts[s].end, stmts[s].by, type);
    if (IS_ENUM(type) && !has_else) {
        need_every_value(type, &route_items[stmts[s].end], count, at);
    }
    leave();
    return s;
}
