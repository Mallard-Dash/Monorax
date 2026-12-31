/* monorax.h: what the compiler's files share.
 *
 * The compiler is split by topic (see the comment at the top of each
 * file): tables.c and types.c hold the shared state and type checks;
 * parse_*.c turn tokens into a tree; program.c reads the files and has
 * main(); gen_*.c write x86-64 assembly; tree.c prints the tree. This
 * header has the types they share, the tables (defined in tables.c unless
 * noted), and every function used by more than one file. */

#ifndef MONORAX_H
#define MONORAX_H

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "token.h"
#include "../runtime/smallfloat.h"

/* Types. Every variable, expression and cell has one. int is a 32-bit
 * integer; array, trail and atlas are collections of ints that live on
 * the heap (the variable holds their address). The three T_LITERAL_ kinds
 * are [...] written in the code, before it is known which collection they
 * become: [1, 2] can become an array or a trail, [1: 2] only an atlas, and
 * [] any of the three. */
typedef enum { T_NUM, T_ARRAY, T_TRAIL, T_ATLAS, T_TEXT,
               T_LITERAL_LIST, T_LITERAL_PAIRS, T_LITERAL_EMPTY,
               T_NUM64, T_DEC, T_SHAPE, T_SCROLL, T_CELL,
               T_UNUM64, T_ENUM } Type;

/* The number types a program can name (u8, f16 ...) are more than these:
 * T_NUM, T_NUM64, T_UNUM64 (a u64) and T_DEC say how math is done, and a
 * width (bits, next to every type of a variable, parameter, field ...)
 * says how the number is stored. See numbers.c. */

/* T_SCROLL is an open file (see parse_scroll.c and runtime/scroll.c): a
 * variable holds its address, like a collection's, and it is closed at
 * the end of its block. It can't be copied, stored or returned: only a
 * cell's variable or parameter (shared with the cell) holds one. */

/* What a collection holds is added to its Type: TEXT_VALUES for a
 * trail(text) or array(text) (an atlas: text values), TEXT_KEYS for an
 * atlas with text keys. A [...] of texts gets them too. BASE(t) is the
 * type without them; elem_type and key_type (tables.c) say what an
 * element and a key are. The same numbers as the runtime's MX_TEXT_VALUES
 * and MX_TEXT_KEYS, so a Type still goes to mx_new as it is. */
#define TEXT_VALUES 0x100
#define TEXT_KEYS   0x200
#define TEXT_FLAGS  (TEXT_VALUES | TEXT_KEYS)
#define BASE(t)     ((Type)((t) & 0xff))

/* Shapes. A shape's type is T_SHAPE with the shape's number (its index in
 * shapes[]) added as SHAPE_BITS; a collection of shapes has the same bits
 * added (trail(Enemy) is T_TRAIL | SHAPE_BITS(enemy)), the way
 * TEXT_VALUES says it holds texts. SHAPE_ID gives the number back, or -1.
 * The runtime never sees these bits (they are cut off before mx_new). */
#define SHAPE_BITS(id)  ((Type)(((id) + 1) << 12))
#define SHAPE_ID(t)     ((int)(((unsigned)(t) >> 12) & 0xfff) - 1)
#define SHAPE_MASK      0xfff000
/* Elements of a number type other than i32 (trail(u8), atlas(text: f64)):
 * its place in NUMBERS (numbers.c), 1 to 11, added as ELEM_BITS. A T_CELL
 * uses the same bits for its signature (CELL_BITS below). */
#define ELEM_BITS(code) ((Type)((code) << 24))
#define ELEM_CODE(t)    ((int)((unsigned)(t) >> 24 & 0x7f))
#define ELEM_MASK       0x7f000000
/* An enum's type is T_ENUM with ELEM_BITS(ENUM_CODE + its number); a
 * collection of them has the same bits (parse_enum.c). Only the parser
 * meets T_ENUM: lower_enums turns it into T_NUM. */
#define ENUM_CODE       16
#define MAX_ENUMS       (0x80 - ENUM_CODE)
#define IS_ENUM(t)      (BASE(t) == T_ENUM)
#define VALUE_FLAGS     (TEXT_VALUES | SHAPE_MASK | ELEM_MASK)  /* not i32s */
#define ANY_FLAGS       (TEXT_FLAGS | SHAPE_MASK | ELEM_MASK)
#define IS_SHAPE(t)     (BASE(t) == T_SHAPE)
/* for mx_new: the type, with the element code where KIND_ELEM looks */
#define RUNTIME_KIND(t) (((int)(t) & 0xfff) | ELEM_CODE(t) << 12)

/* Cell values: a variable or parameter that holds a cell, written
 * `cell f64(f64) f`. Its type is T_CELL with the number of its signature
 * (what it takes and gives, an index in sigs[]) added as CELL_BITS, so two
 * cell types are equal exactly when their signatures are (see
 * parse_cellvalue.c). */
#define CELL_BITS(id)   ((Type)(((id) + 1) << 24))
#define CELL_ID(t)      ((int)(((unsigned)(t) >> 24) & 0x7f) - 1)
#define MAX_SIGS        127
#define MAX_VALUE_PARAMS 6      /* a cell value's parameters: all in registers */

typedef struct {
    Type result;
    int result_bits;            /* a number result: its width             */
    int count;
    Type params[MAX_VALUE_PARAMS];
    int bits[MAX_VALUE_PARAMS];
} Signature;

extern Signature sigs[MAX_SIGS];
extern int sig_count;

/* The tree
 *
 * An expression is a tree of nodes. `2 + 3 * 4` becomes:
 *
 *        +
 *       / \
 *      2   *
 *         / \
 *        3   4
 *
 * Nodes live in one fixed array, nodes[], and point to their children by
 * index, so the parser never needs malloc. */
typedef enum { EXPR_NUMBER, EXPR_VARIABLE, EXPR_UNARY, EXPR_BINARY,
               EXPR_CALL, EXPR_LIST, EXPR_INDEX, EXPR_REV, EXPR_BUILTIN,
               EXPR_TEXT, EXPR_SLICE, EXPR_SCAN, EXPR_TEXTFN,
               EXPR_CONVERT,    /* i32(d) or f64(n): left = the value,
                                 * type = what it becomes               */
               EXPR_NEW,        /* Enemy(x: 1, y: 2): value = a hidden
                                 * slot that holds it while it is made,
                                 * left = its first (field, value) pair
                                 * in args[], right = how many pairs    */
               EXPR_CELL,       /* a cell used as a value (square,
                                 * math.sin): value = the cell in funcs[] */
               EXPR_WRAP        /* wrap(e): left = e, worked out without
                                 * overflow checks (see fold.c)         */
             } ExprKind;

/*   EXPR_TEXTFN   upper(t), find(t, part), i32(t) ...: value = which one
 *                 in TEXT_FUNCTIONS[], left / right = its arguments in
 *                 args[], like a call */
/* Text:
 *   EXPR_TEXT     "..." : left = its first part in parts[], right = how
 *                 many parts, value = a hidden slot for it while it is built
 *   EXPR_INDEX    t[i] on a text gives a text (type T_TEXT)
 *   EXPR_SLICE    t[a:b]: value = t's slot, left = the place in args[] of
 *                 a and b (-1 for a missing end), op = t's name
 *   EXPR_SCAN     scan(x) or scan(prompt, x): value = x's slot, left = the
 *                 prompt or -1, right = x's type, op = the scan keyword
 *   EXPR_BINARY   + and * with text give a text; comparisons of texts an int */
/* The collection expressions:
 *   EXPR_LIST     [1, 2, 3], [1: 30, 2: 41] or []: left = first entry in
 *                 args[], right = how many (two per key: value pair),
 *                 value = a hidden slot that holds it while it is built
 *   EXPR_INDEX    t[i]: left = t's slot, right = i, op = t's name
 *   EXPR_REV      rev[t]: left = t's slot, op = t's name
 *   EXPR_BUILTIN  push / pull / len / has: value = which one (B_PUSH...),
 *                 left / right = its arguments in args[], like a call */
enum { B_PUSH, B_PULL, B_LEN, B_HAS, B_MENU,
       B_OPEN,          /* scroll(path): open a file (type T_SCROLL)    */
       B_SAVE,          /* save(s): write what was pushed to the file   */
       B_WIPE,          /* wipe(s): empty the file                      */
       B_FOUND };       /* found(path): is there a file there?          */

typedef struct {
    ExprKind kind;
    long long value;    /* EXPR_NUMBER: the number (for a float, the bits
                         * of its double, see dec_bits);
                         * EXPR_VARIABLE: index into vars[];
                         * EXPR_CALL: index into funcs[], or -(v + 1)
                         * for a call through cell variable v (then
                         * bits = its signature in sigs[])               */
    Token op;           /* EXPR_UNARY / EXPR_BINARY: the operator;
                         * EXPR_VARIABLE / EXPR_CALL: the name          */
    int left;           /* EXPR_BINARY: left side; EXPR_UNARY: operand;
                         * EXPR_CALL: first argument's place in args[]  */
    int right;          /* EXPR_BINARY: right side;
                         * EXPR_CALL: how many arguments;
                         * EXPR_VARIABLE: 1 for a collection parameter
                         * (borrowed from the caller), else 0           */
    Type type;          /* what kind of value it gives                  */
    int bits;           /* EXPR_SCAN into a number, EXPR_CONVERT to one:
                         * its width; other numbers: the width of the
                         * value when the type alone doesn't tell it (an
                         * element of a trail(u8)), else 0 (value_bits)  */
} Expr;

/* Statements:
 *   return <expr>
 *   int <name> = <expr>          declare a new variable
 *   <name> = <expr>              change one that already exists
 *   if <expr> { ... } [ else { ... } | else if ... ]
 *   chase <expr> { ... }         loop while <expr> is not 0
 *   repeat <name> in [<a>..<b>] [by <s>] { ... }   (or ( and ))
 *                                counting loop: <name> goes from a to b,
 *                                both included, up or down, in steps of s
 *   repeat <name> in <t> { ... } every element of a collection (or key
 *                                of an atlas); rev[t] goes backwards
 *   <type> <name> = <expr>       also for array, trail and atlas
 *   array <name>[<size>]         an array (or trail) of size zeros
 *   <name>[<expr>] = <expr>      change one element
 *   stop                         leave the innermost loop (break)
 *   skip                         go on with its next round (continue)
 *   print(<expr>)                show the value, then a line break
 *   print("text ${expr|options}") show text with values in it, then a
 *                                line break
 *   <name>(<args>)               call a cell, ignoring what it returns
 *
 * A block ({ ... }) is a chain of statements: each one points to the next
 * by index, and -1 marks the end. Like expressions, statements live in a
 * fixed array, stmts[]. */
typedef enum { STMT_RETURN, STMT_DECLARE, STMT_ASSIGN,
               STMT_IF, STMT_CHASE,
               STMT_PRINT,      /* print(x): value = x, or -1 for print() */
               STMT_EMIT,       /* emit(x): print without the line break */
               STMT_CALL,
               STMT_REPEAT, STMT_STOP, STMT_SKIP,
               STMT_SET,        /* t[i] = value: var = t, end = i       */
               STMT_EACH,       /* repeat x in t: value = t or rev[t],
                                 * var = x, hidden = the position       */
               STMT_ROUTE,      /* route x { ... }: value = x, body =
                                 * the first STMT_ARM, else_body = the
                                 * else block or -1, end = its first
                                 * value in route_items[], by = how many,
                                 * type / bits = x's                    */
               STMT_DUMP,       /* dump x: frees var now               */
               STMT_ARM         /* one arm of a route (only reached
                                 * through it): body = its block, next =
                                 * the next arm, var = its number       */
             } StmtKind;

typedef struct {
    StmtKind kind;
    int value;          /* the expression (if/chase: the condition;
                         * repeat: the start), or -1 for stop and skip   */
    int var;            /* STMT_DECLARE / STMT_ASSIGN / STMT_REPEAT: the
                         * variable slot                                 */
    Token name;         /* the same: the variable name                   */
    int body;           /* STMT_IF: the "then" block; STMT_CHASE and
                         * STMT_REPEAT: the loop body. Index of its first
                         * statement, or -1.                             */
    int else_body;      /* STMT_IF: the else block, or -1 if none        */
    int next;           /* the next statement in the same block, or -1   */
    int end;            /* STMT_REPEAT: the end expression; STMT_SET:
                         * the index; STMT_DECLARE: the size of
                         * array a[size], or -1                          */
    int by;             /* STMT_REPEAT: the step expression, or -1       */
    int hidden;         /* STMT_REPEAT: the first of three hidden slots
                         * that keep the end, the step size and the
                         * direction                                     */
    Type type;          /* STMT_DECLARE / STMT_ASSIGN: the variable's type */
    int bits;           /* the same, for a number: its width; STMT_PRINT
                         * and STMT_EMIT: the value's                    */
    int open_start;     /* STMT_REPEAT: 1 for (a..: a itself is left out */
    int open_end;       /* ... and 1 for ..b): b is left out             */
    int latch;          /* STMT_DECLARE: 1 for a latch                   */
    int hold;           /* STMT_DECLARE: 1 for hold (never freed by itself) */
    int renew;          /* STMT_ASSIGN: 1 when the variable was dumped
                         * before, 2 when it may have been (parse_dump.c) */
    int line;           /* where it starts, and where the block it is    */
    int close_line;     /* the first statement of ends (for @memory trace) */
} Stmt;

/* One value of a route arm: a number or a range lo->hi (lo == hi for a
 * single number), or a text (node = its "..."). */
typedef struct {
    long long lo, hi;   /* an int route: the values it matches           */
    int node;           /* the value's node (a text route: its "...")    */
    int arm;            /* the arm it starts: 0, 1 ... in the order written */
    Token at;           /* where it is written, for errors               */
} RouteItem;

/* print("total: ${n|x}") is split into parts: plain text ("total: ") and
 * values (n, shown in hex). Each print's parts sit next to each other in
 * parts[]. */
typedef enum { PART_TEXT, PART_VALUE } PartKind;

typedef struct {
    PartKind kind;
    char *text;         /* PART_TEXT: the text, escapes already decoded  */
    int len;            /* PART_TEXT: its length                         */
    int expr;           /* PART_VALUE: the expression, index in nodes[]  */
    int base;           /* PART_VALUE: 10, 16 (hex) or 2 (bin)           */
    int width;          /* PART_VALUE: pad to this many characters, or 0 */
    int zero_pad;       /* PART_VALUE: pad with 0s instead of spaces?    */
    int asc;            /* PART_VALUE of a text: show its characters'
                         * codes (${t|asc}), with base, width, zero_pad  */
    int bits;           /* PART_VALUE of a number: its width, for how
                         * many bits x and b show and how many digits a
                         * small float needs                             */
    int decimals;       /* PART_VALUE of a float: digits after the dot
                         * (${d|.2}), or -1 for as many as it needs      */
} Part;

/* A cell. Its parameters are its first variables, so parameter i lives
 * in the same stack slot as variable i. */
#define MAX_PARAMS 32   /* the first 6 arguments travel in registers, the
                         * rest on the stack (see gen_call)             */
#define ARG_REG_COUNT 6 /* %rdi %rsi %rdx %rcx %r8 %r9                  */

typedef struct {
    Token name;
    Type type;                  /* what it returns                       */
    int bits;                   /* ... and its width, for a number        */
    Token params[MAX_PARAMS];   /* parameter names                       */
    Type param_types[MAX_PARAMS];
    int param_bits[MAX_PARAMS];
    int param_count;
    int body_pos;       /* where its { is in tokens[]                   */
    int body;           /* first statement of the body, or -1           */
    int frame_vars;     /* most variables in use at once: the frame size */
    int module;         /* the file it is in: an index into modules[]    */
    int external;       /* an extern cell: a C function, with no body    */
    int regs[5];        /* the variables kept in registers: regs[k] is
                         * the slot in register k (see choose_registers) */
    int reg_count;
    unsigned changed_params;    /* bit i: parameter i gets a new value
                         * (= or scan) in the body. A text parameter that
                         * doesn't is lent by the caller (see is_lent). */
    int orbit_start;    /* the hidden cell that gives every orbit
                         * variable its start value (see parse_orbits)  */
    int as_value;       /* an extern cell used as a value: it gets a
                         * wrapper with the Monorax calling convention   */
} Function;

/* The files of the program: the program's own (modules[0]) and every
 * file it fetches, and every file those fetch, each read once. A cell
 * belongs to one of them, and sees only the files that one fetched:
 * math.abs(x) is the cell abs of the file fetched as math. */
typedef struct {
    char *name;         /* "math" for math.rax; "" for the program's file  */
    char *path;         /* where the file was found                       */
    char *source;       /* its text; the tokens point into it            */
    Token *tokens;      /* its tokens, ending with TOK_EOF               */
    int start;          /* where its cells start, after the fetch lines   */
    Token *fetch_names; /* the names after its fetch lines ...           */
    int *fetched;       /* ... and the files they are, in modules[]      */
    int fetch_count;
    int orbit_pos;      /* where its Orbit is in tokens[], or -1       */
    int args_pos;       /* where its Args is (the program's file only)   */
    int orbit_state;    /* 0 not parsed, 1 being parsed, 2 parsed         */
} Module;

/* The variables that can be used right now. Variable i lives in the stack
 * slot at -8*(i+1)(%rbp): 8 bytes each, enough for the address of a
 * collection. An int uses the lower 4 bytes.
 *
 * A variable declared inside a block disappears at its closing }: the
 * block puts var_count back to what it was. A later variable may then
 * reuse that slot. max_vars remembers the most ever in use at once, which
 * decides how big the stack frame must be. */
typedef struct {
    Token name;         /* empty for a hidden slot                       */
    Type type;
    int bits;           /* a number: its width (see numbers.c)           */
    int borrowed;       /* a collection parameter: it belongs to the
                         * caller, so this cell must never free it       */
    int latch;          /* a latch: set once where it is declared, and
                         * never changed                                 */
    int module;         /* an orbit variable: the file it belongs to     */
    int start;          /* a latch: the node of its value, or -1         */
    int folded;         /* an orbit latch whose every use is its number:
                         * it needs no storage and no start code         */
    int root;           /* a field (a path, see below): the variable it
                         * starts from                                   */
    int step;           /* ... where its steps start in steps[]          */
    int step_count;     /* ... and how many                              */
    int looped;         /* the x of repeat x in t: the loop's, not to be
                         * dumped                                        */
} Var;

/* Fields: e.x, e.pos.x, t[i].x, game.enemies[i].hp. Each one the parser
 * meets becomes a path: a variable of its own (from path_base on in
 * vars[], never reused), with no slot. It starts at a variable (root) and
 * goes through steps: a field of a shape, or an element of a collection of
 * shapes. The code finds its place when it is used (where() in
 * gen_util.c), so a path works wherever a variable does: x = ..., x += 1,
 * scan(x), push(x, ...), repeat over x, passing x to a cell.
 *
 * A step is three ints in steps[]: the field's number (or -1 for an
 * element), the key's node (an element), and the type the step starts
 * from (a shape, or the collection). */
extern int path_base;
extern int path_count;
extern int *steps;
extern int step_total;
int is_path(int v);
int root_of(int v);

/* A shape: shape Enemy { int x ... } at the top of a file. */
typedef struct {
    Token name;
    Type type;
    int bits;           /* a number: its width, or 1 for a flag          */
    int start;          /* its start value's node, or -1                */
    int enum_id;        /* an enum: its number + 1, else 0 (lower_enums) */
} Field;

typedef struct {
    Token name;
    int module;         /* the file it is in                             */
    int pos;            /* where its "shape" is in the file's tokens     */
    Field *fields;
    int count;
    int state;          /* 0 not read, 1 being read, 2 read              */
} Shape;

extern Shape *shapes;
extern int shape_count;

/* Orbit variables (a file's Orbit { ... }, its global variables and
 * latches) live in vars[] too, from global_base on, so vars[v].type and
 * the like work for every variable. They never end, never get a register,
 * and live in the data section (see where() in gen_util.c). */
extern int global_base;
extern int global_count;
extern int trace_memory;        /* 1 with @memory trace                 */
extern int orbit_cell;

/* The program's command-line options: its Args { ... } (parse_args). Each
 * is an orbit variable of the program's file, which the runtime fills in
 * from the command line (mx_args in runtime/args.c) before main runs. */
typedef struct {
    int var;            /* its variable                                  */
    char *short_name;   /* "l" for -l, or ""                             */
    char *long_name;    /* "loud" for --loud, or ""                      */
    char *help;         /* its line in the cheat sheet                   */
} Option;

extern Option *options;
extern int option_count;
extern int args_used;           /* the program has an Args block         */
extern char *args_about;        /* its description, or NULL              */
extern int args_rest;           /* its trail(text) for the other
                                 * arguments, or -1                      */
extern char *args_rest_help;    /* what they are, or NULL                */
int is_global(int v);
int find_global(int module, Token name);

/* A loop the code generator is inside (see loops[] and gen_loops.c). */
typedef struct {
    int id;             /* the N in its labels                          */
    const char *kind;   /* "chase", "repeat" or "each": the label names  */
    const char *next;   /* where skip jumps: "top" or "next"             */
    int owned_height;   /* owned_count when its body started            */
    int walked;         /* "each": the slot of the collection it goes
                         * through (a return must end that walk); else -1 */
    int borrowed;       /* "each": the hidden slot with the element it
                         * borrows (see gen_each), or 0 for none         */
} Loop;

/* The built-in cells for text, like Python's str methods: upper(t) is
 * Python's t.upper(). Each is a runtime function (runtime/textfn.c) that takes
 * its arguments, then flags (which arguments are temporary texts to
 * free), then the line. i32(t) is here too; text(x) is "${x}". */
typedef struct {
    const char *name;
    const char *runtime;
    int count;              /* how many arguments                        */
    Type args[3];
    Type result;
} TextFunction;

/* The registers that can hold a cell's busiest int variables (see
 * choose_registers). The C calling convention says a function must leave
 * them as it found them, so a call (to a cell or to the runtime) never
 * changes them; each cell saves the ones it uses and puts them back. */
#define MAX_REGS 5

/* ---------- shared state ---------- */

/* tables.c */
extern Part *parts;
extern int part_count;
extern Function *funcs;
extern int func_count;
extern int current_func;
extern Module *modules;
extern int module_count;
extern int current_module;
extern const char *lib_dir;
extern int building;
extern const char *search_dirs[16];
extern int search_count;
extern Token *tokens;
extern int pos;
extern Stmt *stmts;
extern int stmt_count;
extern RouteItem *route_items;
extern int route_item_count;
extern Var *vars;
extern int var_count;
extern int max_vars;
extern Expr *nodes;
extern int node_count;
extern int *depths;
extern int *args;
extern int arg_count;
extern Loop *loops;
extern int *owned;
extern int owned_count;
extern long long *slot_uses;
extern char *slot_banned;

/* types.c */
extern int loop_depth;

/* fold.c */
extern int wrap_depth;

/* parse_expr.c */
extern const char *SUM_OPS[];
extern const char *PRODUCT_OPS[];

/* parse_call.c */
extern const TextFunction TEXT_FUNCTIONS[];

/* gen_util.c */
extern int label_count;
extern int uses_print;
extern int uses_print64;
extern int uses_print_unsigned;
extern int push_depth;
extern int loop_count;
extern const char *ARG_REGS64[ARG_REG_COUNT];
extern const char *ARG_REGS32[ARG_REG_COUNT];
extern int uses_div_check;
extern int uses_shift_check;
extern const char *VAR_REGS64[MAX_REGS];

/* gen_math.c */
extern int wrapping;

/* ---------- functions, by the file they are in ---------- */

/* tables.c */
const char *type_name(Type t);
int is_int(Type t);
int is_number(Type t);
Type common_type(Type a, Type b);
Type math_type(Token op, Type a, Type b);
int is_collection(Type t);
int is_heap(Type t);
Type elem_type(Type t);
Type key_type(Type t);
int is_fresh(int n);
void *xmalloc(size_t size);
void allocate_tables(size_t source_length);
Token peek(void);
Token peek_at(int offset);
Token advance(void);
int is_text(Token t, const char *text);
void fail(int code, const char *expected, Token got);
void fail_text(int code, const char *expected, const char *text, int len, int line);
void warn(int line, const char *format, ...) __attribute__((format(printf, 2, 3)));
void print_warnings(void);
/* A range: [a..b], [a..b), (a..b] or (a..b). */
typedef struct {
    int start, end;             /* nodes[] of a and b                    */
    int open_start, open_end;   /* 1 for ( and ): that end is left out   */
    Token end_at;               /* where b starts, for messages          */
} Range;

void expect_keyword(const char *text);
void expect_symbol(const char *text);
Token expect_type(TokenType type, const char *description);
void skip_newlines(void);

/* types.c */
extern int type_given;
int is_range_start(void);
void parse_range(Range *r);
const char *article(Type t);
Type parse_type(int *bits);
int find_var(Token name);
void note_changed(int var);
int is_lent(int func, int param);
void use_slot(int v, long long times);
void ban_slot(int v);
int add_var(Token name, Type type, int borrowed);
extern int declaring_orbit;
int is_fixed(int n);
int unfixed_part(int n);
void need_changeable(int var, Token at);
void need_num(int n);
void need_number(int n);
void need_fit(Type target, int n);
void need_fit_bits(Type target, int bits, int n);
void need_flag(int n);
void need_collection_var(int n, const char *what);
void need_printable(int n);
int new_hidden_var(void);

/* numbers.c */
int number_word(Token t, Type *type, int *bits);
int is_number_word(Token t);
int default_bits(Type type);
const char *number_name(Type type, int bits);
Type elem_flags(Type type, int bits);
Type elem_number(Type t);
int elem_bits(Type t);
const char *elem_name(Type t);
long long dec_bits(double d);
double bits_dec(long long b);
void need_int_range(int bits, int n);
void settle_number(Type type, int bits, int n);
int fold_unsigned(Token op, Expr a, Expr b, long long *out);

/* fold.c */
long long wrap_bits(unsigned long long v, int bits);
void need_no_overflow(Token op, long long a, long long b, int bits);
int fold(Token op, long long a, long long b, int bits, long long *out);
int parse_wrap(Token name);

/* parse_expr.c */
void enter(Token at);
void leave(void);
int new_node(Expr e);
int new_binary(Token op, int left, int right);
int is_bitwise(Token op);
int at_symbol(const char **list);
int parse_expr(void);

/* parse_call.c */
int is_builtin(Token name);
int parse_list(void);
int collection_var(Token name);
int collection_or_text_var(Token name);
int parse_rev(void);
int parse_conversion(Token name);
int parse_to_text(void);
int fetched_module(Token name, Token dot);
int parse_call(void);
int parse_arguments(int *count);
int need_shared_arg(Type want, int arg);
void wrong_count(Token name, int wanted, int got);
int is_call_start(void);
int parse_scan(void);
int parse_text_index(Token name, int var);

/* parse_text.c */
int parse_text_value(void);
int value_bits(int n);

/* parse_cellvalue.c */
Type parse_cell_type(void);
int parse_cell_ref(int f, Token name);
int parse_value_call(Token name, int var);
void need_no_cell(Type t, Token at, const char *expected);
int call_bits(Expr e);
int call_var(Expr e);

/* parse_scroll.c */
int parse_open(void);
int parse_scroll_builtin(Token name, int start, int count);
void need_no_scroll(Type t, Token at, const char *where);
void scroll_warnings(int func);

/* parse_dump.c */
extern int uses_dump;
void need_holdable(Type type, Token at);
int parse_dump(void);
void check_dumps(int func);

/* parse_route.c */
int parse_route(void);

/* gen_route.c */
void gen_route(Stmt s, FILE *out);

/* parse_stmt.c */
int is_keyword(Token t, const char *text);
int is_word(Token t, const char *word);
void expect_open_brace(void);
int parse_block(void);
int parse_declare(void);
int new_stmt(StmtKind kind);

/* program.c */
int same_name(Token a, Token b);
int find_func(int module, Token name);
void use_module(int m);

/* parse_enum.c */
extern int enum_count;
extern int enums_lowered;       /* (in tables.c) the code is being made  */
void find_enums(void);
int is_enum_name(Token name);
const char *enum_name(Type t);
Type named_type_at(int *length);
int parse_enum_value(void);
int new_enum_binary(Token op, int left, int right);
int enum_as_text(int n);
int enum_as_number(int n);
void need_every_value(Type type, const RouteItem *items, int count, Token at);
void lower_enums(void);
void gen_enum_data(FILE *out);
void gen_enum_start(FILE *out);
int enum_text_function(void);   /* (in parse_call.c) */

/* parse_shape.c */
int fetched_as(Token name);
void find_shapes(void);
void parse_shapes(void);
int shape_type_at(int *length);
int find_shape(int module, Token name);
int field_of(int id, Token name);
int parse_new(void);
int parse_postfix(int n);
int fresh_shape(int n);
void skip_shape(void);

/* gen_shape.c */
extern FILE *gen_out;
void path_where(int v, char *buf, size_t size);
void gen_new_shape(Expr e, FILE *out);
void gen_empty(Type type, int line, FILE *out);
int gen_shape(int n, FILE *out);
void gen_shapes_of(Type type, FILE *out);
void gen_shape_compare(Expr e, FILE *out);
void gen_shape_data(FILE *out);

/* parse_orbit.c */
void skip_orbit(void);
void skip_args(void);
void parse_orbits(void);

/* gen_util.c */
void put_asm_string(const char *text, int len, FILE *out);
void put_func_name(int f, FILE *out);
int slot(int v);
const char *where(int v);
int reg_of(int v);
int save_slot(int k);
void loc(int v, char *buf);
int simple_operand(int n, char *buf);
void gen_as(int n, Type to, FILE *out);
void number_to_rax(Type type, FILE *out);
void gen_narrow(int bits, FILE *out);
int gen_any(int n, Type kind, FILE *out);
int gen_kept(int n, Type kind, int later, FILE *out);
void gen_num32(int n, FILE *out);
void gen_fresh(int n, FILE *out);
void store_number(int v, Type type, int bits, int value, FILE *out);
void test_zero(Type type, FILE *out);
void gen_runtime_call(const char *name, FILE *out);
void gen_load_collection(int v, const char *reg, FILE *out);
void gen_new_collection(int n, Type kind, FILE *out);
void gen_print_collection(int n, int base, int width, int zero_pad, FILE *out);
void gen_free_owned(int height, int except, FILE *out);
void gen_trace_line(int line, FILE *out);
void gen_trace_again(FILE *out);

/* gen_math.c */
void gen_division(Expr e, FILE *out);
void gen_divide_by_constant(int d, int remainder, FILE *out);
void gen_error_helper(const char *name, FILE *out);
int may_wrap(int n);
void gen_overflow_check(int line, FILE *out);
void gen_fits(int bits, int n, FILE *out);
void gen_overflow_jump(const char *jump, int line, FILE *out);
void gen_overflow_helpers(FILE *out);
int uses_overflow_helper(void);
void gen_bitwise(Expr e, const char *right, int wide, FILE *out);
void gen_operands(Expr e, char *right, FILE *out);
int is_compare(Token op);
void gen_branch(int n, int when_true, const char *label, FILE *out);
void gen_binary64(Expr e, FILE *out);
void gen_binary_dec(Expr e, FILE *out);

/* gen_unsigned.c */
void gen_binary_unsigned(Expr e, FILE *out);
void gen_to_unsigned(Type from, int n, FILE *out);
void gen_from_unsigned(Type to, int n, FILE *out);
void gen_settle(Type type, int bits, int n, FILE *out);
void gen_number_as(int n, Type type, int bits, FILE *out);
int gen_element(int n, Type coll, FILE *out);
void gen_element_out(Type coll, FILE *out);

/* gen_call.c */
void gen_call(Expr e, FILE *out);
void gen_builtin(Expr e, FILE *out);
void gen_scroll_builtin(Expr e, FILE *out);
void put_value_name(int f, FILE *out);
void gen_value_wrappers(FILE *out);

/* gen_expr.c */
int gen_text(int n, FILE *out);
void gen_text_owned(int n, FILE *out);
void gen_expr(int n, FILE *out);

/* expr_info.c */
int mentions(int n, int var);
int place_mentions(int v, int var);
int scans_into(int n, int var);
int may_change(int n);
int in_element(int v);
int has_call(int n);
int left_first(int left, int right);

/* gen_loops.c */
void gen_repeat(Stmt s, FILE *out);
void gen_each(Stmt s, FILE *out);

/* gen_stmt.c */
void gen_block(int first, FILE *out);
void generate_function(int index, FILE *out);

/* gen_program.c */
void generate(FILE *out);

/* tree.c */
void print_tree(void);

#endif
