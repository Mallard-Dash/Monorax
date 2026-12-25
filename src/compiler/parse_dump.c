/* parse_dump.c: hold and dump, freeing a value by hand.
 *
 *     dump x               frees x now instead of at the end of its block
 *     hold trail x = []    never freed by itself, only by dump
 *
 * parse_dump() reads the statement. check_dumps() then follows every way
 * a cell can run (both sides of an if, every round of a loop, stop, skip
 * and return) and knows for each variable whether it may have been dumped
 * at that point. Using it then is an error; a hold that can reach the end
 * of its block without a dump gets a warning. Nothing is checked while the
 * program runs. */

#include "monorax.h"

/* Does the cell being parsed have a hold or dump? Most have none, and
 * then there is nothing to check. */
int uses_dump;

void need_holdable(Type type, Token at) {
    uses_dump = 1;
    if (!is_heap(type) && type != T_SCROLL) {
        fail(38, "hold with a text, collection, shape or scroll (a number, cell "
             "value or latch has nothing to free)", at);
    }
}

/*   dump = "dump" NAME
 * Only what the cell owns: a variable declared in it. */
int parse_dump(void) {
    int s = new_stmt(STMT_DUMP);
    uses_dump = 1;
    advance();
    Token name = expect_type(TOK_NAME, "the variable to free (like dump cache)");
    int var = find_var(name);
    if (var < 0) {
        fail(12, "a declared variable", name);
    }
    if (peek().type == TOK_SYMBOL && (is_text(peek(), ".") || is_text(peek(), "["))) {
        fail(38, "a whole variable after dump (to free what is in it, give a field "
             "an empty value, or pull an element out)", peek());
    }
    Type type = vars[var].type;
    char expected[256];
    const char *why = NULL;
    if (is_global(var)) {
        why = "is an Orbit variable, which other cells use too: give it an empty "
              "value instead";
    } else if (var < funcs[current_func].param_count) {
        why = "is a parameter: it belongs to the caller";
    } else if (vars[var].looped) {
        why = "is the loop's variable: the loop frees it";
    } else if (vars[var].latch) {
        why = "is a latch, which never changes";
    } else if (!is_heap(type) && type != T_SCROLL) {
        why = "has nothing to free";
    }
    if (why != NULL) {
        snprintf(expected, sizeof expected, "a text, collection, shape or scroll "
                 "declared in this cell (%.*s %s)", name.len, name.start, why);
        fail(38, expected, name);
    }
    stmts[s].name = name;
    stmts[s].var = var;
    stmts[s].type = type;
    return s;
}

/* ---------- the check ---------- */

/* What may be true of a variable at some point; both, after an if that
 * dumps it on one side. 0: not followed (a parameter, a loop's variable). */
enum { ALIVE = 1, DUMPED = 2 };

/* Every variable's marks, by its slot. live: can the program get here? */
typedef struct {
    unsigned char *marks;
    int live;
} State;

static int slots;               /* how many the cell has                     */
static int *dump_at;            /* by slot: the statement that dumped it     */
static int top;                 /* the slots below it are declared now       */

static int *holds;              /* the hold declarations in scope (stmts[])  */
static int hold_count;

/* The loops around the statement being checked. */
typedef struct LoopWay LoopWay;
struct LoopWay {
    State stops, skips;         /* joined from every stop and skip in it     */
    int hold_height;            /* hold_count when it started                */
    int walked;                 /* repeat x in t: t's variable, else -1      */
    LoopWay *outer;
};

static State new_state(int live) {
    State s = { xmalloc((size_t)slots + 1), live };
    memset(s.marks, 0, (size_t)slots + 1);
    return s;
}

static State copy_state(const State *from) {
    State s = new_state(from->live);
    memcpy(s.marks, from->marks, (size_t)slots);
    return s;
}

/* Two ways come together: whatever may be true on either. Only for the
 * variables declared by now. Gives 1 when it changed into. */
static int join(State *into, const State *from) {
    int changed = 0;
    if (!from->live) {
        return 0;
    }
    if (!into->live) {
        memset(into->marks, 0, (size_t)slots);
        into->live = 1;
        changed = 1;
    }
    for (int v = 0; v < top; v++) {
        unsigned char both = into->marks[v] | from->marks[v];
        changed |= both != into->marks[v];
        into->marks[v] = both;
    }
    return changed;
}

/* Statement i uses variable v after a dump of it. */
static void fail_dumped(int i, int v, const State *now) {
    Token name = stmts[dump_at[v]].name;
    char expected[200];
    snprintf(expected, sizeof expected, "a variable that has a value (%.*s %s on ln "
             "%d; give it a new value first)", name.len, name.start,
             now->marks[v] & ALIVE ? "may have been dumped" : "was dumped", stmts[dump_at[v]].line);
    name.line = stmts[i].line;
    fail(38, expected, name);
}

/* Does expression n of statement i use a variable that may be dumped? */
static void check_expr(int i, int n, const State *now) {
    for (int v = 0; n >= 0 && v < top; v++) {
        if (now->marks[v] & DUMPED && mentions(n, v)) {
            fail_dumped(i, v, now);
        }
    }
}

/* The same for the place that x.y = ... or t[i] = ... changes. */
static void check_place(int i, int place, const State *now) {
    for (int v = 0; v < top; v++) {
        if (now->marks[v] & DUMPED && place_mentions(place, v)) {
            fail_dumped(i, v, now);
        }
    }
}

/* The way ends here for the holds from `height` on: warn for each that
 * may still have its value (once). `kept` is handed to the caller. */
static void check_holds(int height, int kept, const State *now) {
    for (int k = height; now->live && k < hold_count; k++) {
        Stmt *s = &stmts[holds[k]];
        if (s->var != kept && now->marks[s->var] & ALIVE && s->hold == 1) {
            s->hold = 2;                    /* said */
            warn(s->name.line, "%.*s is held but may never be dumped, so it stays in "
                 "memory until the program ends: dump it on every way out of its "
                 "block (ignore this if it is what you meant)", s->name.len,
                 s->name.start);
        }
    }
}

static void walk_block(int first, State *now, LoopWay *loop);

static void walk_and_free(int first, State *now, LoopWay *loop, State *into) {
    walk_block(first, now, loop);
    join(into, now);
    free(now->marks);
}

/* A loop: its body may run any number of times, each round starting with
 * whatever the rounds before it left. So go through it until nothing new
 * may be true at its start. */
static void walk_loop(int i, State *now, LoopWay *outer) {
    Stmt s = stmts[i];
    LoopWay loop = { new_state(0), new_state(0), hold_count, -1, outer };
    if (s.kind == STMT_EACH) {
        Expr through = nodes[s.value];
        loop.walked = root_of(through.kind == EXPR_REV ? through.left : (int)through.value);
    }
    int changed = 1;
    while (changed) {
        if (s.kind == STMT_CHASE) {
            check_expr(i, s.value, now);
        } else {
            now->marks[s.var] = 0;
        }
        State body = copy_state(now);
        loop.skips.live = 0;
        walk_block(s.body, &body, &loop);
        changed = join(now, &body);
        changed |= join(now, &loop.skips);
        free(body.marks);
    }
    if (s.kind == STMT_CHASE && nodes[s.value].kind == EXPR_NUMBER && nodes[s.value].value) {
        now->live = 0;                      /* chase 1 { }: only stop leaves */
    }
    join(now, &loop.stops);
    free(loop.stops.marks);
    free(loop.skips.marks);
}

static void walk_dump(int i, State *now, LoopWay *loop) {
    int v = stmts[i].var;
    if (now->marks[v] & DUMPED) {
        fail_dumped(i, v, now);
    }
    for (LoopWay *l = loop; l != NULL; l = l->outer) {
        if (l->walked == v) {
            Token name = stmts[i].name;
            char expected[160];
            snprintf(expected, sizeof expected, "dump after the loop (a repeat is still "
                     "going through %.*s here)", name.len, name.start);
            fail(38, expected, name);
        }
    }
    now->marks[v] = DUMPED;
    dump_at[v] = i;
}

static void walk_stmt(int i, State *now, LoopWay *loop) {
    Stmt s = stmts[i];
    /* A chase's condition is checked every round; a route's end and by
     * aren't expressions. */
    if (s.kind != STMT_CHASE) {
        check_expr(i, s.value, now);
    }
    if (s.kind == STMT_DECLARE || s.kind == STMT_SET || s.kind == STMT_REPEAT) {
        check_expr(i, s.end, now);
    }
    switch (s.kind) {
    case STMT_DECLARE:
        now->marks[s.var] = ALIVE;
        top = s.var + 1;
        if (s.hold) {
            holds[hold_count++] = i;
        }
        break;
    case STMT_ASSIGN:
        if (is_path(s.var) || is_global(s.var)) {
            check_place(i, s.var, now);
            break;
        }
        stmts[i].renew = !(now->marks[s.var] & DUMPED) ? 0
                       : now->marks[s.var] & ALIVE ? 2 : 1;
        if (now->marks[s.var]) {
            now->marks[s.var] = ALIVE;
        }
        break;
    case STMT_SET:
        check_place(i, s.var, now);
        break;
    case STMT_DUMP:
        walk_dump(i, now, loop);
        break;
    case STMT_IF: {
        State other = copy_state(now);
        walk_block(s.body, now, loop);
        walk_and_free(s.else_body, &other, loop, now);
        break;
    }
    case STMT_ROUTE: {
        State after = new_state(0);
        for (int arm = s.body; arm >= 0; arm = stmts[arm].next) {
            State way = copy_state(now);
            walk_and_free(stmts[arm].body, &way, loop, &after);
        }
        walk_block(s.else_body, now, loop);     /* no arm fits */
        join(now, &after);
        free(after.marks);
        break;
    }
    case STMT_REPEAT:
        check_expr(i, s.by, now);
        walk_loop(i, now, loop);
        break;
    case STMT_CHASE: case STMT_EACH:
        walk_loop(i, now, loop);
        break;
    case STMT_STOP: case STMT_SKIP:
        check_holds(loop->hold_height, -1, now);
        join(s.kind == STMT_STOP ? &loop->stops : &loop->skips, now);
        now->live = 0;
        break;
    case STMT_RETURN:
        /* return x hands x itself to the caller */
        check_holds(0, nodes[s.value].kind == EXPR_VARIABLE ? (int)nodes[s.value].value : -1,
                    now);
        now->live = 0;
        break;
    default:
        break;
    }
}

static void walk_block(int first, State *now, LoopWay *loop) {
    int height = hold_count, outside = top;
    for (int i = first; i >= 0 && now->live; i = stmts[i].next) {
        walk_stmt(i, now, loop);
    }
    check_holds(height, -1, now);
    hold_count = height;
    top = outside;
}

/* Right after the body of cell `func` is parsed. */
void check_dumps(int func) {
    if (!uses_dump) {
        return;
    }
    uses_dump = 0;
    slots = max_vars;
    dump_at = xmalloc(sizeof(int) * (size_t)(slots + 1));
    holds = xmalloc(sizeof(int) * (size_t)(slots + 1));
    hold_count = 0;
    top = funcs[func].param_count;
    State now = new_state(1);
    walk_block(funcs[func].body, &now, NULL);
    free(now.marks);
    free(dump_at);
    free(holds);
}
