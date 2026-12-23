/* parse_scroll.c: scrolls, Monorax's files.
 *
 * scroll(path) opens a file (parse_open); push, pull, has, save and wipe
 * on a scroll, and found(path) (parse_scroll_builtin, called from
 * parse_builtin); the places a scroll can't go (need_no_scroll, ERROR 35);
 * and the warnings about writes that never reach the file, or loops that
 * may never end (scroll_warnings). Their code is in gen_call.c
 * (gen_scroll_builtin) and gen_loops.c (repeat line in s); the runtime
 * side is runtime/scroll.c. */

#include "monorax.h"

/*   open = "scroll" "(" expr ")"
 * The file's name, a text. Only the value of a scroll declaration
 * (scroll log = scroll("log.txt")): parse_declare checks that. */
int parse_open(void) {
    Token name = advance();
    expect_symbol("(");
    if (is_text(peek(), ")")) {
        fail(16, "1 argument for scroll: the file's name, like scroll(\"log.txt\")",
             peek());
    }
    int path = parse_expr();
    if (peek().type == TOK_SYMBOL && is_text(peek(), ",")) {
        fail(16, "1 argument for scroll: the file's name, like scroll(\"log.txt\")",
             peek());
    }
    expect_symbol(")");
    need_fit(T_TEXT, path);
    int start = arg_count;
    args[arg_count++] = path;
    Expr e = { EXPR_BUILTIN, B_OPEN, name, start, 1, T_SCROLL, 0 };
    return new_node(e);
}

static void need_count(Token name, int count, int wanted, const char *example) {
    if (count != wanted) {
        char expected[200];
        snprintf(expected, sizeof expected, "%d argument%s for %.*s, like %s",
                 wanted, wanted == 1 ? "" : "s", name.len, name.start, example);
        fail(16, expected, name);
    }
}

/* push(s, line), pull(s), has(s), save(s), wipe(s) on a scroll, and
 * found(path). The arguments are already in args[] from start on. A
 * scroll is always a variable: scroll(...) opens one only in a
 * declaration. */
int parse_scroll_builtin(Token name, int start, int count) {
    if (is_text(name, "found")) {
        need_count(name, count, 1, "found(\"save.txt\")");
        need_fit(T_TEXT, args[start]);
        Expr e = { EXPR_BUILTIN, B_FOUND, name, start, count, T_NUM, 0 };
        return new_node(e);
    }
    int id = is_text(name, "push") ? B_PUSH : is_text(name, "pull") ? B_PULL
           : is_text(name, "has") ? B_HAS : is_text(name, "len") ? B_LEN
           : is_text(name, "save") ? B_SAVE : B_WIPE;
    if (count == 0) {
        char expected[120];
        snprintf(expected, sizeof expected, "a scroll for %.*s, like %.*s(log)",
                 name.len, name.start, name.len, name.start);
        fail(16, expected, name);
    }
    int s = args[start];
    if (nodes[s].type != T_SCROLL) {
        fail(28, "a scroll (save and wipe work on an open file, like "
             "save(log))", nodes[s].op);
    }
    if (nodes[s].kind != EXPR_VARIABLE) {
        fail(35, "a scroll variable (open the file into a variable first: "
             "scroll log = scroll(\"log.txt\"))", nodes[s].op);
    }
    Type result = T_NUM;
    switch (id) {
    case B_LEN:
        fail(28, "a collection or text (a scroll is read line by line: count "
             "its lines with repeat line in s)", name);
        break;
    case B_PUSH:
        need_count(name, count, 2, "push(log, \"a line\")");
        need_fit(T_TEXT, args[start + 1]);
        break;
    case B_PULL:
        need_count(name, count, 1, "pull(log), which reads the next line");
        result = T_TEXT;
        break;
    case B_HAS:
        need_count(name, count, 1, "has(log), which tells if a line is left to read");
        break;
    default:
        need_count(name, count, 1, id == B_SAVE ? "save(log)" : "wipe(log)");
    }
    Expr e = { EXPR_BUILTIN, id, name, start, count, result, 0 };
    return new_node(e);
}

/* A scroll is an open file. It lives in one cell's variable (or is shared
 * with a cell as a parameter) and is closed at the end of its block, so it
 * can't be kept anywhere else: not in an orbit, a shape, a collection, a
 * latch, as a cell's result, or as an extern cell's argument. */
void need_no_scroll(Type t, Token at, const char *expected) {
    if (BASE(t) != T_SCROLL) {
        return;
    }
    char text[300];
    snprintf(text, sizeof text, "%s (a scroll is an open file: only a cell's "
             "variable or parameter can hold one)", expected);
    fail(35, text, at);
}

/* ---------- warnings ----------
 *
 * Things that compile but probably don't do what was meant. Each says what
 * will happen, and ends with "ignore this if it is what you meant". */

static const char *IGNORE = "ignore this if it is what you meant";

/* The node of the first push(var, ...) in expression n, or -1. */
static int find_push(int n, int var) {
    if (n < 0) {
        return -1;
    }
    Expr e = nodes[n];
    int found = -1;
    switch (e.kind) {
    case EXPR_BUILTIN:
        if (e.value == B_PUSH && nodes[args[e.left]].kind == EXPR_VARIABLE &&
            nodes[args[e.left]].value == var && nodes[args[e.left]].type == T_SCROLL) {
            return n;
        }
        /* fall through: its arguments */
        __attribute__((fallthrough));
    case EXPR_CALL: case EXPR_LIST: case EXPR_TEXTFN: {
        int count = e.type == T_LITERAL_PAIRS ? 2 * e.right : e.right;
        for (int i = 0; i < count && found < 0; i++) {
            found = find_push(args[e.left + i], var);
        }
        return found;
    }
    case EXPR_NEW:
        for (int i = 0; i < e.right && found < 0; i++) {
            found = find_push(args[e.left + 2 * i + 1], var);
        }
        return found;
    case EXPR_TEXT:
        for (int i = e.left; i < e.left + e.right && found < 0; i++) {
            if (parts[i].kind == PART_VALUE) {
                found = find_push(parts[i].expr, var);
            }
        }
        return found;
    case EXPR_UNARY: case EXPR_CONVERT: case EXPR_WRAP:
        return find_push(e.left, var);
    case EXPR_BINARY:
        found = find_push(e.left, var);
        return found >= 0 ? found : find_push(e.right, var);
    case EXPR_INDEX:
        return find_push(e.right, var);
    case EXPR_SLICE:
        found = find_push(args[e.left], var);
        return found >= 0 ? found : find_push(args[e.left + 1], var);
    case EXPR_SCAN:
        return find_push(e.left, var);
    default:
        return -1;
    }
}

/* The expressions of one statement (not those of the blocks inside it):
 * up to three, into list. A route's end and by aren't expressions. */
static int stmt_exprs(Stmt s, int *list) {
    int count = 0;
    switch (s.kind) {
    case STMT_ARM: case STMT_STOP: case STMT_SKIP:
        break;
    case STMT_REPEAT:
        list[count++] = s.by;
        /* fall through */
    case STMT_DECLARE: case STMT_SET:
        list[count++] = s.end;
        /* fall through */
    default:
        list[count++] = s.value;
    }
    return count;
}

/* Does the chain of statements from first on (and every block inside
 * them) use var? With push_only, the node of a push(var, ...) in it. */
static int chain_find(int first, int var, int push_only) {
    for (int i = first; i >= 0; i = stmts[i].next) {
        int list[3];
        int count = stmt_exprs(stmts[i], list);
        for (int k = 0; k < count; k++) {
            if (list[k] < 0) {
                continue;
            }
            if (push_only) {
                int n = find_push(list[k], var);
                if (n >= 0) {
                    return n;
                }
            } else if (mentions(list[k], var)) {
                return list[k];
            }
        }
        int inner = chain_find(stmts[i].body, var, push_only);
        if (inner < 0) {
            inner = chain_find(stmts[i].else_body, var, push_only);
        }
        if (inner >= 0) {
            return inner;
        }
    }
    return -1;
}

/* Does statement i itself (with the blocks inside it) use var? */
static int stmt_uses(int i, int var) {
    int list[3];
    int count = stmt_exprs(stmts[i], list);
    for (int k = 0; k < count; k++) {
        if (list[k] >= 0 && mentions(list[k], var)) {
            return 1;
        }
    }
    return chain_find(stmts[i].body, var, 0) >= 0 ||
           chain_find(stmts[i].else_body, var, 0) >= 0;
}

/* A statement that is just name(s, ...) for this built-in: its scroll's
 * variable, or -1. */
static int scroll_call(Stmt s, int id) {
    if (s.kind != STMT_CALL || nodes[s.value].kind != EXPR_BUILTIN ||
        nodes[s.value].value != id) {
        return -1;
    }
    int arg = args[nodes[s.value].left];
    return nodes[arg].type == T_SCROLL ? (int)nodes[arg].value : -1;
}

/* The name of the file a scroll is opened on, for a message: "log.txt",
 * or "the file" when the name is worked out while the program runs. */
static void file_name(int open, char *buf, size_t size) {
    int path = args[nodes[open].left];
    Expr e = nodes[path];
    if (e.kind == EXPR_TEXT && e.right == 1 && parts[e.left].kind == PART_TEXT) {
        snprintf(buf, size, "%.*s", parts[e.left].len, parts[e.left].text);
    } else {
        snprintf(buf, size, "the file");
    }
}

static void check_chain(int first) {
    /* Scrolls pushed to by a statement of this chain, with no other use
     * since: a wipe right after them erases what they pushed. */
    int pushed[32], pushed_line[32], pushed_count = 0;
    for (int i = first; i >= 0; i = stmts[i].next) {
        Stmt s = stmts[i];

        /* scroll log = scroll(...), then nothing uses log. */
        if (s.kind == STMT_DECLARE && s.type == T_SCROLL &&
            chain_find(s.next, s.var, 0) < 0) {
            char file[200];
            file_name(s.value, file, sizeof file);
            warn(s.name.line, "scroll %.*s is opened but never used: nothing is "
                 "read from or written to %s (%s)", s.name.len, s.name.start,
                 file, IGNORE);
        }

        /* repeat line in log { ... push(log, ...) ... } */
        if (s.kind == STMT_EACH && nodes[s.value].type == T_SCROLL) {
            int var = (int)nodes[s.value].value;
            int push = chain_find(s.body, var, 1);
            if (push >= 0) {
                Token name = nodes[s.value].op;
                warn(nodes[push].op.line, "pushing to %.*s while repeat reads it: "
                     "the loop also reads the lines pushed, so it may never end "
                     "(%s)", name.len, name.start, IGNORE);
            }
        }

        /* push(log, ...) ... wipe(log), with nothing reading log between. */
        int wiped = scroll_call(s, B_WIPE);
        for (int k = 0; k < pushed_count; k++) {
            if (pushed[k] == wiped) {
                Token name = nodes[args[nodes[s.value].left]].op;
                warn(nodes[s.value].op.line, "wipe(%.*s) erases the lines pushed "
                     "to it since ln %d before anything reads or saves them, so "
                     "they never reach the file (%s)", name.len, name.start,
                     pushed_line[k], IGNORE);
            }
        }
        /* A push keeps (or starts) its scroll's entry; any other use of
         * a scroll (a read, a save, a cell it is passed to) ends it. */
        int pusher = scroll_call(s, B_PUSH);
        int keep = 0, known = 0;
        for (int k = 0; k < pushed_count; k++) {
            if (pushed[k] == pusher || !stmt_uses(i, pushed[k])) {
                known |= pushed[k] == pusher;
                pushed[keep] = pushed[k];
                pushed_line[keep++] = pushed_line[k];
            }
        }
        pushed_count = keep;
        if (pusher >= 0 && !known && pushed_count < 32) {
            pushed[pushed_count] = pusher;
            pushed_line[pushed_count++] = nodes[s.value].op.line;
        }

        check_chain(s.body);
        check_chain(s.else_body);
    }
}

/* The warnings for one cell, right after its body is parsed. */
void scroll_warnings(int func) {
    check_chain(funcs[func].body);
}
