# The compiler pipeline

This page follows one small program through the compiler, stage by stage,
and maps each stage to its source files. It is the starting point for
reading the compiler's code; each stage has its own page under
*Development*. For colored maps of the whole build, the stages and which
file does what, see [Monorax in pictures](maps.md).

## The stages

```text
 double.rax                                  source text
    │  lexer           src/compiler/lexer.c
    ▼
 tokens                                      KEYWORD cell, NAME double, ...
    │  parser and      src/compiler/parse_*.c, types.c, program.c
    │  type checker
    ▼
 syntax tree                                 Function, Return, Binary * ...
    │  code generator  src/compiler/gen_*.c
    ▼
 double.s                                    x86-64 assembly
    │  gcc             + build/runtime.o (src/runtime/) + libc + libm
    ▼
 double                                      a Linux executable
```

The compiler itself is one C program, `build/parser`, built from
`src/compiler/`. It does the first three stages; `gcc` does the last.
[`bin/monorax`](../reference/commands.md#monorax) runs them all.

This is the program we follow:

```
cell i32 double(i32 n) {
    return n * 2;
}

cell i32 main() {
    print(double(21));
}
```

```output
42
```

## 1. Lexer: text to tokens

The [lexer](../development/lexer.md) reads the source text once, left to
right, and cuts it into **tokens**: keywords, names, numbers, texts and
symbols. Comments and spaces disappear. Line breaks that end a statement
become `NEWLINE` tokens, and so does a `;` (the two mean the same):

```text
KEYWORD  cell          KEYWORD  cell
KEYWORD  int           KEYWORD  int
NAME     double        NAME     main
SYMBOL   (             SYMBOL   (
KEYWORD  int           SYMBOL   )
NAME     n             SYMBOL   {
SYMBOL   )             KEYWORD  print
SYMBOL   {             SYMBOL   (
KEYWORD  return        NAME     double
NAME     n             SYMBOL   (
SYMBOL   *             NUMBER   21
NUMBER   2             SYMBOL   )
NEWLINE                SYMBOL   )
SYMBOL   }             NEWLINE
NEWLINE                SYMBOL   }
                       NEWLINE
                       EOF
```

A token doesn't copy its text: it points into the source, with a length
and a line number for error messages. A `;` becomes a `NEWLINE` token, like a
line break. Unknown characters (`$`, `'`) and
unclosed texts are reported here.

## 2. Parser and type checker: tokens to a tree

The [parser](../development/parser.md) reads the tokens with one C
function per grammar rule (a *recursive descent* parser) and builds a
**syntax tree**. It checks the program as it goes: every name must be
declared, every value must have the right type, every call must match the
cell it calls. `build/parser double.rax` prints the tree:

```text
Function double(n)
  Return
    Binary *
      Variable n
      Number 2
Function main()
  Print
    Call double
      Number 21
```

Two details make this work:

- **Two passes.** The parser first reads every cell's header (its name,
  parameter types and result type) and skips the bodies; then it parses
  the bodies. That is why `main` may call a cell defined further down,
  and still have the call checked.
- **Everything is checked here.** The code generator never reports an
  error: once a tree exists, it is a valid program. Numbers written in the
  code are also worked out now (`60 * 60` becomes `3600`).

## 3. Code generator: tree to assembly

The [code generator](../development/codegen.md) walks the tree and writes
x86-64 assembly for the GNU assembler. `build/parser double.rax -o double.s`
gives:

```text
mxc_double:                         main:
    pushq %rbp                          pushq %rbp
    movq %rsp, %rbp                     movq %rsp, %rbp
    subq $16, %rsp                      movl $21, %eax
    movq %rbx, -16(%rbp)                pushq %rax
    movl %edi, %ebx      ## n           popq %rdi            ## argument 1
    movl %ebx, %eax                     call mxc_double
    imull $2, %eax       ## n * 2       movl %eax, %esi
    movq -16(%rbp), %rbx                leaq .Lprint_format(%rip), %rdi
    leave                               movl $0, %eax
    ret                                 call printf@PLT
                                        movl $0, %eax
                                        leave
                                        ret
```

Each cell becomes an assembly function (`double` is renamed `mxc_double`
so it can't clash with C's names). Its parameter arrives in `%edi` as in
C, and is kept in the register `%ebx` because it is used most. The result
goes back in `%eax`. `print` of a number is a call to C's `printf`.

## 4. gcc: assembly to a program

`gcc` assembles `double.s` and links it with:

- the **runtime library**, [`src/runtime/`](../development/runtime.md),
  built once into `build/runtime.o`. It holds everything that is easier to
  write in C than to generate: texts, collections, `scan`, `menu`, number
  formatting and runtime errors. The generated code calls it like any C
  library (`mx_new`, `mx_text_print` ...).
- the C library (for `printf`, `malloc` ...) and the math library, `-lm`
  (for `**` and `%` on decimals).

## Source map

Each file holds one topic and starts with a comment saying what is in it.
The compiler's files share their types and functions through
[`monorax.h`](../../src/compiler/monorax.h); the lexer's through
[`token.h`](../../src/compiler/token.h).

| File | Stage | What it holds |
|---|---|---|
| `compiler/token.h`, `lexer.c` | lexer | tokens, the spelling of the language, statement endings |
| `compiler/monorax.h` | all | the types (`Type`, `Expr`, `Stmt`, `Var`, `Function` ...), the shared tables, every function used by more than one file |
| `compiler/tables.c` | parser | the tables, token helpers (`peek`, `advance`, `expect_*`), errors (`fail`), warnings (`warn`, `print_warnings`), type names |
| `compiler/types.c` | parser | reading types (`parse_type`), type checks (`need_num`, `need_fit`, `need_flag` ...), variables and register counts |
| `compiler/numbers.c` | parser | the table of number types (`NUMBERS`), what fits in each, constants of them |
| `compiler/parse_expr.c` | parser | expressions by precedence, operator nodes, numbers |
| `compiler/fold.c` | parser | constant folding (`fold`), the `ERROR 4` check for constants that don't fit (`need_no_overflow`), `wrap(...)` |
| `compiler/parse_call.c` | parser | calls, built-ins, text functions, conversions, `scan`, `[...]`, `rev`, indexes |
| `compiler/parse_text.c` | parser | `"..."` and `${...}` with its options |
| `compiler/parse_stmt.c` | parser | statements, blocks, `if`, declarations, assignments, `repeat` |
| `compiler/program.c` | parser | reading files and `fetch`, the two passes, registers per cell, `main()` |
| `compiler/parse_orbit.c` | parser | the top-level blocks: `Orbit` (global variables and latches) and `Args` (command-line options), into the hidden start cell |
| `compiler/parse_route.c` | parser | the `route` statement: its arms, fixed values and ranges, overlap checks (ERROR 34) |
| `compiler/parse_cellvalue.c` | parser | cells as values: the `cell f64(f64)` type and its signatures (`sigs[]`), a cell's name as a value, calls through a cell variable, where one can't go (ERROR 36) |
| `compiler/parse_dump.c` | parser | `hold` and `dump`: what can be dumped, and the check that follows every way through a cell so nothing is used after its `dump` (ERROR 38) |
| `compiler/parse_scroll.c` | parser | scrolls (files): `scroll(path)`, `push`/`pull`/`has`/`save`/`wipe` on one, `found`, where a scroll can't go (ERROR 35), the warnings about writes that never reach the file |
| `compiler/parse_shape.c` | parser | shapes: finding and reading them, shape names in types, `Point(x: 1)` (`parse_new`), fields as paths (`parse_postfix`) |
| `compiler/parse_enum.c` | parser | enums: finding and reading them, `Status.SEA`, `==` and `!=`, every value in a route; turning them into `i32`s before code is made (`lower_enums`), their names for `print` |
| `compiler/gen_util.c` | code generator | stack slots and registers, number conversions, runtime calls, building collections |
| `compiler/gen_math.c` | code generator | operands, conditions (`gen_branch`), division, bitwise operators, `i64` and `f64` operators, runtime-error helpers, overflow checks (`gen_overflow_check`, `gen_fits`) |
| `compiler/gen_unsigned.c` | code generator | the operators on a `u64`, and what every number goes through before it is stored (`gen_settle`) |
| `compiler/gen_expr.c` | code generator | `gen_expr`, texts (`gen_text`), text functions |
| `compiler/expr_info.c` | code generator | questions about an expression: what it uses (`mentions`, `scans_into`), whether it reads something a call may change (`may_change`, `left_first`) |
| `compiler/gen_shape.c` | code generator | shapes: where a field is (`path_where`), making one, comparing, the shape tables for the runtime |
| `compiler/gen_call.c` | code generator | calls to cells and to C functions, calls through a cell value and the wrappers for extern cells used as values, the collection built-ins, `menu` and the scroll built-ins |
| `compiler/gen_loops.c` | code generator | `repeat` loops (also over a scroll's lines) |
| `compiler/gen_route.c` | code generator | `route`: a jump table for dense numbers, otherwise a chain of compares; texts through `mx_route_text` |
| `compiler/gen_stmt.c` | code generator | statements, blocks, a cell's start and end (stack parameters) |
| `compiler/gen_program.c` | code generator | the whole file: cells, the main wrapper of an orbit, error helpers, texts, orbit/Args/shape data |
| `compiler/tree.c` | — | the tree printout |
| `runtime/runtime.h` | runtime | `MxColl` and every `mx_*` function the generated code calls |
| `runtime/errors.c` | runtime | runtime errors, the crash handler |
| `runtime/collections.c` | runtime | array, trail and atlas, the hash table |
| `runtime/colltext.c` | runtime | collections of text, `split`, `join` |
| `runtime/numbers.c`, `smallfloat.h` | runtime | the names of enum values, numbers packed in a collection, rounding `f8`, `f16` and `f32` (the compiler uses `smallfloat.h` too) |
| `runtime/shape.c` | runtime | shapes: making, copying, assigning, freeing, comparing and showing them; collections of shapes |
| `runtime/borrow.c` | runtime | keeping an element alive while a cell or a loop uses it |
| `runtime/text.c`, `textfn.c` | runtime | texts and building them; the text functions |
| `runtime/io.c` | runtime | `print`, `scan`, showing decimals |
| `runtime/scroll.c` | runtime | scrolls (files): reading and writing lines, writing what waits at exit and on Ctrl-C, `kill` or a crash |
| `runtime/menu.c` | runtime | the built-in `menu` |
| `runtime/keys.c` | runtime | single key presses, for `lib/keys.rax` (extern cells) |
| `runtime/args.c` | runtime | command-line options: `mx_args`, `--help`, "did you mean" |
| `runtime/stats.c` | runtime | the counters for `monorax --stats` |
| `runtime/trace.c` | runtime | the lines of `@memory trace` |
| `tools/measure.c` | — | `build/measure`: times a command and reports its peak memory, for `monorax -v` and `--stats` |

Files are kept at about 300 to 600 lines; one that grows past that is
split by topic.

## Shared data: tables, not pointers

The compiler keeps everything in a few big arrays, allocated once in
`allocate_tables()`: `tokens[]`, `nodes[]` (expressions), `stmts[]`
(statements), `vars[]`, `funcs[]`, `parts[]` (pieces of texts) and more.
A tree node points to its children by **index** into `nodes[]`, not by a
C pointer. Each table is as long as the source file has characters, which
is always enough, because every entry uses up at least one character. So
the parser never calls `malloc`, never checks for room, and a 20,000-line
program compiles in about a tenth of a second.

## Reading the code

A good order to read the compiler in:

1. [`lexer.c`](../../src/compiler/lexer.c): short, and the top section
   defines the language's spelling.
2. [`monorax.h`](../../src/compiler/monorax.h): the shapes of tokens,
   nodes, statements, variables and cells.
3. [`program.c`](../../src/compiler/program.c): `main()`, loading files
   and the two passes.
4. [`parse_stmt.c`](../../src/compiler/parse_stmt.c) and
   [`parse_expr.c`](../../src/compiler/parse_expr.c): the grammar as code.
5. [`gen_program.c`](../../src/compiler/gen_program.c),
   [`gen_stmt.c`](../../src/compiler/gen_stmt.c) and
   [`gen_expr.c`](../../src/compiler/gen_expr.c): the tree as assembly.
6. [`runtime.h`](../../src/runtime/runtime.h): what the generated code
   calls.

Run `monorax -v` on a small program alongside: it prints the tree and the
assembly for exactly the code you are reading.
