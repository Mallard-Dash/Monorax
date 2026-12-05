# The Monorax Parser

Source: [`src/compiler/`](../src/compiler/monorax.h) (see [Where the code lives](#where-the-code-lives))

The parser is the second stage of the compiler. It takes the tokens made by
the [lexer](lexer.md) and checks that they form a valid program, building a
small **syntax tree** along the way. For now it prints that tree.

## Building and running

From the top folder of the repository:

```sh
mkdir -p build
gcc -Wall -Wextra -o build/parser src/compiler/*.c
build/parser main.mx
```

Output for this `main.mx`:

```
cell num main() {
    return 42
}
```


```
Function main()
  Return
    Number 42
```

The parser's files and the lexer share the `Token` type and the functions
`lex()` and `read_file()` through [`token.h`](../src/compiler/token.h), and
everything else they share through
[`monorax.h`](../src/compiler/monorax.h). All the files in `src/compiler/`
are compiled together. A compiled program also needs the runtime library,
[`src/runtime/`](../src/runtime/runtime.h) (see
[Collections](#collections-and-the-runtime-library)).

### Where the code lives

Each file holds one topic and opens with a comment saying what is in it.
Files are kept at about 300 to 600 lines; one that grows much past that is
split by topic the same way.

| File | What it holds |
|---|---|
| `compiler/token.h`, `lexer.c` | tokens, and the [lexer](lexer.md) |
| `compiler/monorax.h` | the types (`Type`, `Expr`, `Stmt`, `Var`, `Function` ...), the shared tables, and every function used by more than one file |
| `compiler/tables.c` | the tables, token helpers (`peek`, `advance`, `expect_*`), errors (`fail`) |
| `compiler/types.c` | `parse_type`, type checks (`need_num`, `need_fit`, `need_fit_bits`, `need_flag` ...), variables and register counts |
| `compiler/parse_expr.c` | expressions by precedence, `new_binary`, constant folding (`fold`), `parse_number` |
| `compiler/parse_call.c` | calls, built-in cells, text functions, `num()` / `dec()` / `text()`, `scan`, lists, `rev`, indexes |
| `compiler/parse_text.c` | text in quotes and `${...}` with its options |
| `compiler/parse_stmt.c` | statements, blocks, `if`, declarations, assignments, `repeat` |
| `compiler/program.c` | reading files and `fetch`, the two passes, registers per cell, `main()` |
| `compiler/gen_util.c` | stack slots and registers, number conversions, runtime calls, collection helpers |
| `compiler/gen_math.c` | operands, conditions (`gen_branch`), division, bitwise operators and shifts (`gen_bitwise`), runtime-error helpers, `num(64)` and `dec` operators |
| `compiler/gen_expr.c` | `gen_expr`, text (`gen_text`), text functions |
| `compiler/gen_call.c` | calls to cells (`gen_call`) and to C functions (`gen_extern_call`), the collection built-ins and `menu` (`gen_builtin`) |
| `compiler/gen_loops.c` | `repeat` loops (`gen_repeat`, `gen_each`) |
| `compiler/gen_stmt.c` | `gen_stmt`, blocks, a cell's start and end, `generate()` |
| `compiler/tree.c` | the tree printout |
| `runtime/runtime.h` | `MxColl` and every `mx_*` function the generated code calls |
| `runtime/errors.c`, `collections.c`, `text.c`, `textfn.c`, `io.c` | runtime errors; array, trail and atlas; text; the text functions; print and scan |
| `runtime/colltext.c`, `menu.c` | collections with texts in them, `split` and `join`; the built-in `menu` |

## What it accepts

The grammar so far, one rule per parse function:

```
program    = NEWLINE* { "fetch" NAME NEWLINE NEWLINE* }
             function { NEWLINE* function } NEWLINE* EOF
function   = "cell" type NAME "(" [ param { "," param } ] ")" block
           | "extern" "cell" type NAME "(" [ param { "," param } ] ")"
                                     (a C function: no body)
param      = type NAME
block      = "{" NEWLINE* statement* "}"
type       = "num" [ "(" NUMBER ")" ]     (8, 16, 32 or 64; num is num(32))
           | "flag" | "dec" | "text"
           | ( "array" | "trail" ) [ "(" element ")" ]
           | "atlas" [ "(" element ":" element ")" ]   (key: value)
element    = "num" | "text"
statement  = ( "return" expr
             | type NAME [ "=" expr ]      (declare a new variable; without
                                            a value it is 0, 0.0, "" or [])
             | ("array" | "trail") NAME "[" expr "]"   (that many zeros)
             | NAME "=" expr               (change an existing one)
             | NAME "[" expr "]" "=" expr  (change one element)
             | if
             | "chase" expr block          (while loop)
             | repeat                      (counting loop)
             | "stop"                      (break)
             | "skip"                      (continue)
             | "print" "(" [ expr ] ")"     (show a value)
             | scan                        (read a line, ignore its result)
             | call                        (call a cell, ignore its result)
             ) NEWLINE NEWLINE*
if         = "if" expr block [ "else" ( if | block ) ]
repeat     = "repeat" NAME "in" expr "->" expr [ "by" expr ] block
           | "repeat" NAME "in" ( NAME | rev ) block   (every element or
                                                        character)

expr       = and { "||" and }
and        = compare { "&&" compare }
compare    = bit_or [ ("==" | "!=" | "<" | ">" | "<=" | ">=") bit_or ]
bit_or     = bit_xor { "|" bit_xor }
bit_xor    = bit_and { "^" bit_and }
bit_and    = shift { "&" shift }
shift      = sum { ("<<" | ">>") sum }
sum        = product { ("+" | "-") product }
product    = unary { ("*" | "/" | "%") unary }
unary      = ("-" | "!" | "~") unary | power
power      = primary [ "**" unary ]
primary    = NUMBER | STRING | call | scan | NAME | rev | list
           | NAME "[" expr "]"                 (an element or a character)
           | NAME "[" [ expr ] ":" [ expr ] "]"   (a slice of a text)
           | "(" expr ")"
call       = [ NAME "." ] NAME "(" [ expr { "," expr } ] ")"
                                     (also push, pull, len, has, the text
                                      functions upper, find, replace ...,
                                      num(x), dec(x), flag(x) and text(x); NAME "." is a
                                      fetched file: math.abs(x))
scan       = "scan" "(" [ expr "," ] NAME ")"       (prompt, then the variable)
rev        = "rev" "[" NAME "]"
list       = "[" [ expr { "," expr } | expr ":" expr { "," expr ":" expr } ] "]"
```

`[ x ]` means "x, optionally" and `{ x }` means "x, any number of times".

On top of that grammar:

- A program is one or more `cell`s. One of them must be called `main`,
  and `main` takes no parameters. Two cells can't share a name.
- A cell can call any cell in the file, including ones defined further
  down, and itself (recursion). The number of arguments must match the
  number of parameters.
- A cell has at most 6 parameters.
- A cell returns the type in its header: `cell num f()`, `cell trail
  f()`. A cell that ends without `return` returns `0` (or an empty
  collection). `main` must return a `num`, its exit code. A call can be
  used as a statement on its own (`greet(3)`); then its result is thrown
  away (and freed, for a collection).
- A `num` parameter is a copy: changing it doesn't affect the caller
  (`bump(x)` leaves `x` as it was). A collection parameter is **shared**
  with the caller, and its argument must be a variable of exactly that
  type. Each cell has its own variables; it can't see `main`'s.
- **Types are checked.** Conditions, ranges, indexes, `&&` / `||` and
  `num` variables need a `num` (of any width); arithmetic and comparisons
  take a `num` or a `dec`; a collection can't be used where a number is
  expected, and a `[...]` can only be stored in a collection
  (`ERROR 28`). A `dec` can't go into a `num` without `num(d)`, which
  drops the decimals. An array and a trail can be made from each other.
  What each collection can do is described in
  [language.md](language.md#collections).
- A whole number in the code is a `num` when it fits in 32 bits, and a
  `num(64)` when it is bigger; it must fit in 64 bits. A number with a dot
  (`2.5`) is a `dec`. Stored in a variable, passed to a cell or returned,
  a number written in the code must fit that num's width
  (`num(8) x = 300` is `ERROR 4`); a value computed while the program
  runs wraps around instead. Leading zeros don't count, so `0042` is fine.
- A `flag` is a num that is `0` or `1` (width 1). It only takes values
  that are always 0 or 1: `0`, `1`, a comparison, `&&`, `||`, `!`, a flag
  variable or a cell that gives one, `has`, `startswith`, `endswith`, the
  `is...` text functions, `scan(...)`, `&` `|` `^` of two of those, or
  `flag(x)` (which is `x != 0`). Another number written in the code is
  `ERROR 4`; any other value is `ERROR 28`. `scan` can't read into a flag.
- After `num`, a `(` only starts a size when a number follows it. So in
  `cell num () {` the parser reports the missing name (`ERROR 2`) instead
  of complaining about the size.
- A variable must be declared before it is used or changed.
  `x = 5` without an earlier `num x = ...` is `ERROR 12`.
- A variable declared inside a block (`{ ... }`) only exists until that
  block's `}`. Two separate blocks may each declare their own `t`. But a
  block may not reuse a name that is still in use outside it (`ERROR 13`).
- `if` and `chase` take any expression as the condition: `0` is false,
  anything else is true. Parentheses around it are optional:
  `if x > 0 {` and `if (x > 0) {` mean the same.
- The `{` must be on the same line as `if`, `chase` or `else`, and `else`
  must be on the same line as the `}` before it: `} else {`. A line break
  after `}` ends the `if` (`ERROR 14` if an `else` follows).
- `repeat i in a->b { ... }` counts `i` from `a` to `b`. **Both ends are
  included**, like bash's `{1..10}`. If `a` is bigger than `b` it counts
  down. `by s` sets the step size:

  ```
  repeat i in 1->5 { }          ## 1 2 3 4 5
  repeat i in 5->1 { }          ## 5 4 3 2 1
  repeat i in 0->10 by 4 { }    ## 0 4 8   (stops before passing 10)
  repeat i in 10->0 by 5 { }    ## 10 5 0
  ```

  - The counter `i` is a new variable that only exists inside the loop.
    Its name must not be in use already (`ERROR 13`).
  - `a`, `b` and `s` may be any expressions. They are computed **once**,
    before the first round, in that order; changing a variable used in
    them doesn't change the loop.
  - The **direction is decided when the loop starts**, from `a` and `b`.
    With variables this can surprise: `repeat i in 0->n - 1` with `n` = 0
    runs for `0` and `-1` (it counts down) instead of not at all. Use
    `chase` when the loop may need to run zero times.
  - The loop always runs at least once, because both ends are included.
  - Only the size of `s` counts, not its sign: the arrow sets the
    direction, so `10->0 by -5` and `10->0 by 5` are the same. `by 0`
    written as a number is an error (`ERROR 26`); a step that works out
    to 0 while running counts as 1.
  - The counter may be changed in the body. The next round continues from
    its new value, and the loop ends once it reaches or passes the end.
  - Ranges up to the 32-bit limits work: `0->2147483647` ends normally.
  - `in` and `by` are ordinary names outside a `repeat` header.
- `stop` leaves the innermost `chase` or `repeat` loop. `skip` skips the
  rest of the body and goes on with the next round: in `chase` it checks
  the condition again, in `repeat` it moves to the next number. Both must
  be inside a loop in the same cell (`ERROR 20`); a loop in the caller
  doesn't count.
- A word from another language used like a keyword gets a hint
  (`ERROR 27`): `break` → `stop`, `continue` → `skip`, `while` →
  `chase`, `for` → `repeat`, `def` → `cell`, `int` → `num`, `elif` →
  `else if`. Used as a variable (`num break = 1`) these words are fine.
- `print` always takes parentheses: `print(<expr>)` shows the value (a
  number, or a collection like `[1, 2]`) followed by a line break, and
  `print()` prints an empty line. Without the parentheses, `print x` and
  `print "hi"` are `ERROR 1`, with a hint showing the right form.
- `"text"` is a `text` value, usable anywhere a value is. Inside it,
  `${expr}` inserts a value and `${expr|x}`, `${expr|b}`, `${expr|8}`
  or `${expr|08}` format it. See [Text in language.md](language.md#text) for
  the escapes, options and what text can do (`+`, `*`, comparisons,
  `t[i]`, `t[a:b]`, `len`, `has`, `rev`).
- `t = t + a + b` adds `a` and `b` to `t`'s own text in place
  (`mx_text_append`, whose room doubles as it grows), so building a text
  in a loop takes time in proportion to its length. When `a` or `b` uses
  `t` itself (`t = t + t`), a new text is made instead, so they see the
  old `t`.
- The text functions (`upper`, `strip`, `find`, `count`, `replace`,
  `ord`, `chr`, `isdigit`, `num(t)` ... see
  [language.md](language.md#text-functions)) are in one table,
  `TEXT_FUNCTIONS`: each has its argument types, its result type and the
  runtime function that does the work. `parse_text_function()` checks a
  call against it, and `gen_text_function()` calls the runtime function
  with the arguments, then a bit for each argument that is a temporary
  text (which the runtime frees), then the line for runtime errors.
  `text(x)` is turned into `"${x}"`.
- A `${...}` may hold texts of its own (`"${upper("x")}"`). The lexer's
  `skip_text()` and `skip_value()` find where a text and a value end, and
  each value is lexed into tokens of its own. A text's parts are collected
  first and added to `parts[]` together, so they stay next to each other
  even when a value inside adds parts of its own.
- On text, `+` needs a text on both sides, `*` a text and a num, and a
  comparison two texts; mixing them up is `ERROR 28`. `t[i] = ...` on a
  text, and `push` / `pull` on one, are `ERROR 28` too: a text never
  changes.
- `scan(x)` / `scan(prompt, x)` needs a `num` or `text` variable as its
  last argument (`ERROR 28`) and one or two arguments (`ERROR 16`). It
  gives a num (1 or 0), so it can be used in a condition.
- One statement per line, so a block can't be written on one line:
  `if x { return 1 }` is an error. Put the `}` on its own line. `num x = x + 1` is an error: `x` doesn't exist until its
  declaration is finished.
- At most one comparison per expression: `1 < 2 < 3` is `ERROR 10`. Use
  parentheses if you really mean `(1 < 2) < 3`.
- An expression may continue on the next line after an operator, or
  anywhere inside `( )`. A line break after a number ends the statement,
  so put the operator at the end of the line, not the start of the next.
- The first statement may sit on the same line as `{`. The lexer never puts
  a `NEWLINE` after `{`, so the parser doesn't ask for one.

## Error codes

The first error stops the program with exit code `1`. Every error is printed
on stderr in the same style:

```
[ERROR <code> - Expected <what>, Got <token> on ln <line>]
```

| Code | Stage | Meaning | Example |
|---|---|---|---|
| 1 | parser | A specific keyword or symbol was missing | `Expected }, Got end of file` |
| 2 | parser | A token of the wrong kind (name, number, newline) | `Expected a name, Got 5` |
| 3 | parser | The size in `num(...)` was not 8, 16, 32 or 64, or `dec` or `flag` was given one | `Expected 8, 16, 32 or 64 bits, Got 12` |
| 4 | parser | A number too big for its num (64 bits for a number alone), not 0 or 1 for a flag, or a negative shift count | `Expected a number that fits in num(8) (-128 to 127), Got 300` |
| 5 | parser | Something other than a `cell` or `extern cell` at the top level | `Expected cell or end of file, Got num` |
| 6 | parser | No `cell` called `main` | `Expected a cell called main, Got end of file` |
| 7 | — | No longer used (there was a limit of 64 statements per `cell`) | |
| 8 | lexer | A character Monorax doesn't know | `Expected a valid character, Got ;` |
| 9 | — | No longer used (there was a limit of 1024 tokens) | |
| 10 | parser | Two comparisons in a row | `Expected one comparison at a time, Got <` |
| 11 | — | No longer used (there was a limit on expression nodes) | |
| 12 | parser | A name that isn't a declared variable (in an expression or before `=`) | `Expected a declared variable, Got y` |
| 13 | parser | A variable declared while one with that name is still in use | `Expected a new variable name, Got x` |
| 14 | parser | `else` on the line after `}` | `Expected else on the same line as }, Got else` |
| 15 | parser | A call to a cell that doesn't exist | `Expected a cell that exists, Got foo` |
| 16 | parser | The wrong number of arguments | `Expected 1 argument for f, Got 2 arguments` |
| 17 | parser | Two cells with the same name | `Expected a new cell name, Got f` |
| 18 | parser | More than 6 parameters or arguments | `Expected at most 6 parameters, Got num` |
| 19 | parser | `main` with parameters | `Expected no parameters for main, Got num` |
| 20 | parser | `stop` or `skip` outside a loop | `Expected a chase or repeat loop around it, Got stop` |
| 21 | lexer | Text without a closing `"` on its line | `Expected " to close the text, Got end of line` |
| 22 | parser | A broken `${...}`: no `}`, nothing inside, or more than one value | `Expected } to close ${, Got ${n` |
| 23 | parser | A wrong option after `\|`, with a hint where possible | `Expected x, b or a width (did you mean 'x' instead?), Got hex` |
| 24 | parser | An unknown escape in text | `Expected an escape: \n, \t, \", \\ or \$, Got \q` |
| 25 | — | No longer used (there was a limit on text in `print`) | |
| 26 | parser | `by 0` in a `repeat` | `Expected a step that isn't 0, Got by` |
| 27 | parser | A word from another language used like a keyword, with the Monorax word | `Expected a statement (did you mean 'stop' instead?), Got break` |
| 28 | parser | A value of the wrong type, with what it is | `Expected a num (t is a trail), Got t` |
| 29 | parser | Code nested more than 1000 levels deep, or an expression more than 10000 levels deep | `Expected less nesting (at most 1000 levels deep), Got (` |
| 30 | parser | `fetch`: a file that can't be found, `fetch` after a cell, a file that wasn't fetched, or `math.pi` without `( )` | `Expected a fetched file (write fetch math at the top of the file), Got math` |

Runtime errors (while the program runs) have no number. They are printed
on stderr as `[RUNTIME ERROR - <what> on ln <n>]`, after everything printed
so far, and the program stops with exit code `1`: division by zero (also
of a `dec`), a shift by a negative number, `num(t)` or `dec(t)` of a text that isn't a number, an
index outside an array or trail, pulling from an empty trail, and a
negative array size.

## Generating assembly

With `-o`, the parser writes x86-64 assembly (GNU assembler, AT&T syntax)
instead of printing the tree:

```sh
build/parser main.mx -o build/main.s
gcc build/main.s src/runtime/*.c -lm -o build/main
build/main; echo $?      # prints 42
```

(`monorax` does all of this in one step.)

`generate()` writes each cell in turn. In the assembly, `main` keeps its
name and is the only global symbol; every other cell gets `mxc_` in front
(`fib` becomes `mxc_fib`), so a cell named `printf` or `abs` can't clash
with the C library, and a cell named `get` or `free` can't clash with the
runtime library, whose functions all start with `mx_`. A cell of a
fetched file also gets the file's name and a dot: `math.abs` becomes
`mxc_math.abs`. The assembler allows a dot in a name and Monorax doesn't,
so it can never clash with a cell of the program's own file.

### Fetched files

`load_module()` reads the program's file, lexes it, reads its `fetch`
lines, and loads each fetched file the same way (each file once), into
`modules[]`. It looks for `name.mx` next to the fetching file, then in
the folders given with `--search`, then in the standard library: `--lib`,
or `lib/` next to the compiler's folder (found through
`/proc/self/exe`, so `build/parser` uses the repository's `lib/`). Then
the two passes run over every file: every cell's header first, then the
bodies. Each cell remembers its file (`Function.module`), and a call
`math.abs(x)` looks for `abs` among the cells of the file the current
file fetched as `math`.

The compiler's options:

```sh
build/parser [--lib <folder>] [--search <folder>] program.mx [-o program.s]
```

Without `-o` it only checks the file and prints the tree, and doesn't
require a `main`, so a library like `lib/math.mx` can be checked on its
own. (The VS Code extension does that, with `--search` set to the
folder of the file being edited.)

Each cell starts with its own **stack frame**: it saves `%rbp`, points
`%rbp` at the top of the frame, and moves `%rsp` down to make room for the
variables. Each variable gets an 8-byte slot (room for a collection's
address; a `num` uses the lower 4 bytes): the first is at `-8(%rbp)`, the
second at `-16(%rbp)`, and so on. A cell's busiest `num` variables live in
registers instead (see [Making the code fast](#making-the-code-fast)). The
frame size is rounded up to 16 bytes, as x86-64 expects. Because every call gets a fresh frame, a
recursive cell's variables don't overwrite each other.

The parameters arrive in registers (see calls below) and are stored in the
first slots straight away, so after that a parameter is just a variable.

Then, for each statement:

- `num x = <expr>` and `x = <expr>` compute the value into `%eax` and store
  it in `x`'s slot: `movl %eax, -8(%rbp)`. The right side is computed
  first, so `x = x + 1` reads the old `x`.
- `return <expr>` computes the value into `%eax`, then `leave` (undo the
  frame) and `ret`.
- A name in an expression loads its slot: `movl -8(%rbp), %eax`, or its
  register: `movl %ebx, %eax`.
- `if` and `chase` jump on their condition. In general that is: compute
  it, compare it with 0, and jump; a comparison like `n < 2` becomes one
  `cmpl` and one jump instead (see
  [Making the code fast](#making-the-code-fast)):

  ```
  if <cond> {                  <cond>                .Lchase_top_N:
      <then>                   cmpl $0, %eax             <cond>
  } else {                     je .Lif_else_N            cmpl $0, %eax
      <else>                   <then>                    je .Lchase_end_N
  }                            jmp .Lif_end_N            <body>
                           .Lif_else_N:                  jmp .Lchase_top_N
  chase <cond> {               <else>                .Lchase_end_N:
      <body>               .Lif_end_N:
  }
  ```

  Each `if` and `chase` gets its own number `N`, so labels never clash.
- `repeat i in a->b by s` keeps four values in the frame: the counter
  `i` and three hidden slots (the end, the step size and the direction).
  Hidden slots are variables with an empty name, so no program can see
  them. `a`, `b` and `s` are computed once, then:

  ```
      i = a;  end = b;  size = |s|;  up = (a <= b)
  .Lrepeat_top_N:
      <body>
  .Lrepeat_next_N:         ## skip jumps here
      if up:   done if i >= end, or if end - i < size
               i = i + size
      else:    done if i <= end, or if i - end < size
               i = i - size
      jmp .Lrepeat_top_N
  .Lrepeat_end_N:          ## stop jumps here
  ```

  The distance to the end is compared as an unsigned number *before*
  stepping, so the counter never goes past the end and can't overflow.
  The direction is stored once, so a body that moves `i` past the end
  still ends the loop instead of making it turn around.

- `stop` is a `jmp` to the innermost loop's end label; `skip` is a `jmp`
  to `.Lchase_top_N` (chase) or `.Lrepeat_next_N` (repeat). The generator keeps
  a list of the loops it is inside (`loops[]`) to find the innermost one.
  Jumping out of blocks is safe: variables live in the frame, and nothing
  is left pushed on the stack between statements.
- `print(<expr>)` calls C's `printf("%d\n", value)`. `gcc` links the C
  library in anyway, so nothing extra is needed:

  ```
  movl %eax, %esi                    ## 2nd argument: the value
  leaq .Lprint_format(%rip), %rdi    ## 1st argument: the format "%d\n"
  movl $0, %eax                      ## no floating-point arguments
  call printf@PLT
  ```

- A call `f(a, b)` follows the x86-64 C calling convention: arguments 1
  to 6 go in `%edi`, `%esi`, `%edx`, `%ecx`, `%r8d`, `%r9d`, and the result
  comes back in `%eax`. Each argument is computed and pushed first, then
  they are all popped into their registers, so an argument that contains
  another call can't overwrite one computed before it:

  ```
  add(1, square(2))            movl $1, %eax
                               pushq %rax
                               movl $2, %eax
                               pushq %rax
                               popq %rdi
                               call mxc_square     ## square(2) -> %eax
                               pushq %rax
                               popq %rsi           ## 2nd argument
                               popq %rdi           ## 1st argument
                               call mxc_add
  ```

  A call needs `%rsp` to be a multiple of 16. The code generator counts
  the values an expression has pushed and not yet popped (`push_depth`).
  When that count is odd at a call, it moves `%rsp` 8 bytes further down
  first (`subq $8, %rsp`) and back afterwards.

  For `print`: a call needs `%rsp` to be a multiple of 16. It always is at the start
  of a statement: the frame is rounded up to 16 and every `push` inside an
  expression has been popped again. `printf` may overwrite `%eax`, `%ecx`
  and `%edx`, which is safe because all variables live on the stack. The
  format string is only added to the file when the program uses `print`.
- A `"..."` is split by the parser into **parts**: plain text, with
  escapes already decoded, and values (`${...}`). The expression in a
  value is lexed on its own with `lex_from_line()` and parsed with the
  normal expression parser, after which the parser goes back to where it
  was. The code generator builds the text at run time: it makes an empty
  text (kept in a hidden slot while the values are computed, since they
  may call cells) and adds the parts one by one. Plain parts are stored
  once in the read-only data section (`.Ltext_N`); the runtime formats
  the values (`mx_text_add_num` for a num with its options,
  `mx_text_add_text`, `mx_text_add_coll`). A `"..."` without values is
  made in one call (`mx_text_from`). `print` of a text then writes it out
  with a line break (`mx_text_print`):

  ```
  print("n = ${n|x|4}")      movl $4, %edi              ## an empty text
                             movl $0, %esi
                             movl $0, %edx
                             call mx_new@PLT
                             movq %rax, -16(%rbp)       ## hidden slot
                             movq -16(%rbp), %rdi
                             leaq .Ltext_0(%rip), %rsi  ## "n = "
                             movl $4, %edx
                             call mx_text_add@PLT
                             movl -8(%rbp), %eax        ## n
                             movl %eax, %esi
                             movq -16(%rbp), %rdi
                             movl $16, %edx             ## hex
                             movl $4, %ecx              ## width 4
                             movl $0, %r8d
                             call mx_text_add_num@PLT
                             movq -16(%rbp), %rax
                             movq %rax, %rdi
                             movl $1, %esi              ## free it after
                             call mx_text_print@PLT
  ```

Variables in blocks that are over can reuse each other's slots, so the frame
is only as big as the most variables in use at one time.

The first `return` ends the program, so any after it never run. If no
`return` is reached, the program returns `0`. The file ends with the
`.note.GNU-stack` line, which tells the linker that the program doesn't
need an executable stack. (The `.s` extension is the convention for the
GNU assembler's AT&T syntax; `gcc` recognises it.)

## Collections and the runtime library

### Types in the compiler

Every variable, expression node and cell has a `Type`: `T_NUM`,
`T_NUM64`, `T_DEC`, `T_ARRAY`, `T_TRAIL`, `T_ATLAS` or `T_TEXT`, plus three
kinds for a `[...]` whose collection isn't known yet (`[1, 2]`, `[1: 2]`,
`[]`). What a collection (or `[...]`) holds is added to its type as two
flags, `TEXT_VALUES` (its elements, or an atlas's values, are texts) and
`TEXT_KEYS` (an atlas's keys are texts); `BASE(t)` takes them off, and
`elem_type()` / `key_type()` read them. They have the numbers of the
runtime's `MX_TEXT_VALUES` / `MX_TEXT_KEYS`, so the type still goes to
`mx_new` as it is. A `num(8)`, `num(16)` and `num(32)` are all `T_NUM`: the width is
kept next to the type (`Var.bits`, `Stmt.bits`), since it only matters
when a value is stored. `T_ARRAY` to
`T_TEXT` have the same numbers as the runtime's `MX_ARRAY` to `MX_TEXT`. The parse functions check types
as they build the tree (`need_num()`, `need_fit()`), so a type error is
reported at the line where it happens.

To check a call against the cell it calls, the parser reads the program in
**two passes**. `read_header()` reads every cell's header (name, parameter
types, result type) and skips its body; then `parse_function()` parses the
bodies. So a call to a cell further down the file is checked right away.

### Where collections live

A collection is an `MxColl` on the heap, made and managed by the runtime
library, [`src/runtime/`](../src/runtime/runtime.h), which `monorax`
links into every program. A variable holds its address, so stack slots are 8
bytes (a `num` uses the lower 4). The generated code calls the library for
everything a collection does: `mx_new`, `mx_get`, `mx_set`, `mx_push`,
`mx_pull`, `mx_len`, `mx_has`, `mx_copy`, `mx_print`, `mx_free` and a few
more. Like any call, these need `%rsp` to be a multiple of 16, so
`gen_runtime_call()` lines it up the same way `gen_call()` does.

- An `array` or `trail` is an array of 64-bit places that doubles in size
  when full. A place holds a num, or for a `trail(text)` the address of a
  text that belongs to the collection (NULL is `""`, so `array(text) a[n]`
  costs nothing up front). Freeing or copying the collection frees or
  copies its texts.
- Collections with texts use their own runtime functions
  (`runtime/colltext.c`: `mx_get_any`, `mx_set_any`, `mx_push_any` ...),
  which take a key or value as a 64-bit number or text address, plus a
  flag saying whether a text is temporary (then the collection takes it
  over instead of copying it). A text read from a collection is always a
  new text for the caller. Collections of nums keep calling `mx_get`,
  `mx_set` ..., so their code is the same as before.
- An `atlas` keeps keys and values in two arrays, in the order the keys
  were added, plus a hash table (open addressing) from key to position
  (a text key is hashed and compared by its characters), so
  finding a key is fast however many there are. `pull(a, k)` doesn't move
  the later keys: it marks the key's place as removed, so removing is fast
  too. The removed places are cleared out when the hash table is rebuilt.
- `repeat x in t` asks the runtime for one element per round
  (`mx_walk`). While a loop is going through an atlas, its removed places
  are not cleared out, so every key keeps its place and `pull` inside the
  loop never makes it skip a key. The loop tells the runtime when it ends
  (`mx_walk_end`), also when `return` leaves it early.
- A program that runs out of stack (a cell calling itself too deeply)
  stops with `[RUNTIME ERROR - out of stack space ...]` instead of a bare
  "Segmentation fault", and what it printed before is kept.

### Sharing, copying and freeing

- **The address of a collection variable never changes.** `t = other`
  copies the new elements *into* `t` (`mx_assign`). That is what makes
  sharing safe: a cell that got `t` as a parameter still points at the
  right collection after `t` changes.
- **Each block frees what it made.** While generating code, `owned[]`
  lists the collection variables declared so far, innermost block last.
  At a block's `}`, `gen_block()` frees the ones that block added. `stop`
  and `skip` first free everything made inside the loop's body
  (`Loop.owned_height`), and `return` frees everything the cell made.
- **Handing over.** `return t`, where `t` is the cell's own collection,
  skips freeing `t` and gives its address to the caller, who now owns it.
  Returning a *parameter* returns a copy, because the caller of this cell
  still owns the original. A result that isn't kept (a call used as a
  statement, or printed directly) is freed straight away.
- A `[...]` is built in a hidden slot, element by element, because the
  elements may call cells while it is being built.

`monorax --check-memory` builds a program with AddressSanitizer, which
reports any collection that is never freed, freed twice or used after
being freed.

## Operators

From loosest to tightest. Operators on the same line have the same
precedence.

| Operators | Meaning | Groups |
|---|---|---|
| `\|\|` | or: `1` if either side isn't `0`, else `0` | left to right |
| `&&` | and: `1` if both sides aren't `0`, else `0` | left to right |
| `==` `!=` `<` `>` `<=` `>=` | comparison: `1` if true, `0` if false | only one per side of `&&` / `\|\|` |
| `\|` | bitwise or | left to right |
| `^` | bitwise xor | left to right |
| `&` | bitwise and | left to right |
| `<<` `>>` | shift left, shift right (keeping the sign) | left to right |
| `+` `-` | add, subtract | left to right: `10 - 3 - 2` is `5` |
| `*` `/` `%` | multiply, divide, remainder | left to right: `100 / 10 / 2` is `5` |
| `-` `!` `~` (in front) | negate; "not" (`!0` is `1`, `!x` is `0` for any other `x`); flip every bit | |
| `**` | power | right to left: `2 ** 3 ** 2` is `2 ** 9` |

`**` binds tighter than a `-` in front of it, as in maths and Python:
`-2 ** 2` is `-4`. The exponent may itself be negative: `2 ** -1`.

`&&` and `||` **short-circuit**, as in C and Python: the right side only
runs when it can change the answer. In `b != 0 && a / b > 2` the division
never happens when `b` is `0`, and in `found || search()` the call is
skipped when `found` is already true. Python's `and`, `or` and `not` get a
hint (`ERROR 27`); in Monorax they are `&&`, `||` and `!`. Use `&&` to
combine comparisons: `0 < x && x < 10`.

How the math behaves:

- Two `num`s are worked out as 32-bit signed integers, also when one is a
  `num(8)` or `num(16)`. When a `num(64)` takes part, as 64 bits. When a
  `dec` takes part, as a `dec`: `7 / 2` is `3`, but `7 / 2.0` is `3.5`.
- Results that don't fit **wrap around**: `2147483647 + 1` is
  `-2147483648`. Storing a value in a smaller num keeps the bits that fit,
  so it wraps too: a `num(8)` holding `127` becomes `-128` after `+ 1`.
- `/` is integer division that **rounds toward zero**, as in C: `7 / 2` is
  `3` and `-7 / 2` is `-3`.
- `%` is the remainder of that division. It has the sign of the left side,
  as in C: `17 % 5` is `2`, `-7 % 3` is `-1`, `7 % -3` is `1`. It is
  computed by the same `idivl` instruction as `/`, which leaves the
  remainder in `%edx`.
- **Dividing by zero** (`/ 0` or `% 0`) stops the program with a runtime
  error on stderr and exit code `1`:

  ```
  [RUNTIME ERROR - division by zero on ln 12]
  ```

  Everything printed before it is kept, also when the output goes to a
  file or a pipe. Before each `/` and `%` the generated code checks the
  divisor; on `0` it calls `.Lmx_div_zero`, which flushes the output,
  prints the message with `dprintf` and calls `exit(1)`.
- `-2147483648 / -1` doesn't fit in 32 bits. Like every other overflow it
  wraps around, to `-2147483648`, and `-2147483648 % -1` is `0`. (The
  CPU's divide instruction would crash on it, so a divisor of `-1` is
  handled by negating instead.)
- A negative exponent gives `1 / base ** n` rounded toward zero: `0` for
  most bases, `1` for base `1`, and `1` or `-1` for base `-1`. `0 ** 0` is
  `1`.
- With a `dec`, `%` is C's `fmod` (the sign of the left side, like for
  nums) and `**` is C's `pow`, so programs are linked with `-lm`.
- The bitwise operators `& | ^ << >> ~` take whole numbers only (a `dec`
  or text is `ERROR 28`). They bind tighter than comparisons, as in Python
  and unlike C: `x & 1 == 0` is `(x & 1) == 0`.
- Shifts wrap like everything else: shifting by the width (32, or 64 for a
  `num(64)`) or more gives `0` for `<<` and `0` or `-1` for `>>`. The CPU
  only looks at the lowest 5 or 6 bits of a shift count, so `gen_bitwise()`
  checks bigger counts itself. A negative count is a runtime error
  (`.Lmx_shift_negative`, like `.Lmx_div_zero`), or `ERROR 4` when it is
  written in the code.

### How the assembly works

`gen_expr()` walks the tree and leaves each value in `%eax`: a `num(64)`
in `%rax` and a `dec` in `%xmm0` (see `gen_binary64()` and
`gen_binary_dec()`, and `convert()` for turning one into the other). A
`num(8)` or `num(16)` variable is kept sign-extended to 32 bits, so it is
read like any `num`; storing one first cuts the value down with `movsbl`
or `movswl`. Between cells, a `dec` travels in an ordinary register as the
64 bits of its double. For a binary
operator (`gen_operands()`), a side that is a number or a variable is used
where it is (`$3`, `%ebx`, `-8(%rbp)`). Otherwise the right side is
computed first and pushed on the stack, then the left side, and the right
side is popped into `%ecx`. Numbers alone are worked out while parsing,
so `60 * 60` is `3600`. With `x` in `%ebx` and `y` in `%r12d`:

```
cell num f(num x, num y) {       movq %rbx, -24(%rbp)   ## save the caller's
    return x + y * (x - 3)       movq %r12, -32(%rbp)   ## registers
           + 60 * 60             movl %edi, %ebx        ## x
}                                movl %esi, %r12d       ## y
                                 movl %ebx, %eax
                                 subl $3, %eax          ## x - 3
                                 movl %eax, %ecx
                                 movl %r12d, %eax
                                 imull %ecx, %eax       ## y * (x - 3)
                                 movl %eax, %ecx
                                 movl %ebx, %eax
                                 addl %ecx, %eax        ## x + ...
                                 addl $3600, %eax       ## + 60 * 60
                                 movq -24(%rbp), %rbx   ## put them back
                                 movq -32(%rbp), %r12
                                 leave
                                 ret
```

`**` is a small loop (square-and-multiply) with labels named `.Lpow_*_N`.

A call to an `extern cell` (`gen_extern_call()`) follows C's own rules
instead (the System V x86-64 convention): each argument is computed and
pushed, a text as its C string (`mx_text_chars`); then whole numbers go
into `%rdi`, `%rsi`, `%rdx`, `%rcx`, `%r8`, `%r9` in order and decs into
`%xmm0` ... `%xmm7`, `%al` gets the number of `%xmm` registers used (for
variadic functions like `printf`), and the call goes to the C name through
the PLT. A `dec` comes back in `%xmm0`, a `flag` is turned into 0 or 1, a
text result is copied with `mx_text_from_c`, and texts made only for the
call are freed after it.

### Making the code fast

The code generator stays simple (one value in `%eax` at a time), but
avoids the work that cost the most:

- **Constants are worked out while parsing** (`fold()`): an operator on two
  numbers becomes a number, with the same 32-bit rules as at run time. A
  division by 0 is left for the program, so it still stops with a runtime
  error on the right line.
- **Numbers and variables are used in place** (`gen_operands()`), instead
  of being pushed and popped. The right side is still worked out before
  the left one; a variable is only used in place when the left side can't
  change it (only `scan` can).
- **Dividing by a number never uses `idivl`**, which takes 20–40 cycles:
  by a power of two it is a shift, by any other number a multiplication by
  a "magic number" and a shift (`gen_divide_by_constant()`, from *Hacker's
  Delight*, chapter 10, checked against `idivl` for 40 million pairs). The
  checks for 0 and -1 are only needed when dividing by a variable.
- **Conditions jump directly** (`gen_branch()`): `if n < 2` is `cmpl` and
  `jge`, and `&&`, `||` and `!` become jumps, so a condition never makes a
  1 or 0 first.
- **`x = x + e` and `x = x - e` change `x` where it is**
  (`gen_update_in_place()`): `i = i + 1` is `addl $1, %ebx`.
- **`repeat` steps simply**: without `by` the step is 1, and when both ends
  are numbers the direction is known, so `repeat i in 1->100` steps with
  `cmpl`, `jge` and `incl` on its register.
- **Registers.** While a cell is parsed, every use of a `num` variable is
  counted (`use_slot()`), times 8 for each loop it is in. The five most
  used get `%ebx`, `%r12d`, `%r13d`, `%r14d` and `%r15d`
  (`choose_registers()`). The C calling convention says a function must
  leave these as it found them, so calls never change them; each cell
  saves the ones it uses in its frame and puts them back before `ret`
  (`gen_return()`). A variable can't be in a register when its slot ever
  holds a collection's or text's address, or when the runtime gets its
  address (`scan(x)`, `repeat x in t`).

On the benchmarks these make number-heavy code 1.2 to 2.8 times faster than
the plain code generator, which puts it between `gcc -O0` and `gcc -O2`.
`t[i]` is still a call to the runtime (`mx_get`).

Any change to the code generator should keep what programs do: compile
the same programs with the old and the new compiler and check that they
print exactly the same.

## How it works

The parser is a **recursive descent** parser: one C function per grammar
rule (`parse_program`, `read_header`, `parse_function`, `parse_type`,
`parse_statement`, `parse_block`, `parse_if`, `parse_repeat`, `parse_expr`,
`parse_sum`, `parse_product`, `parse_unary`, `parse_power`,
`parse_primary`, `parse_call`, `parse_list`, ...), each calling the next.

Expression nodes are stored in one fixed array, `nodes[]`, and point to
their children by index, so the parser never calls `malloc`. Each parse
function returns the index of the node it built. Statements work the same
way in `stmts[]`. A block is a chain: each statement holds the index of the
next one in the same block (`next`, `-1` at the end), and `if` / `chase`
hold the index of the first statement of their own blocks.

`main()` reads the file with `read_file()`, lets `lex()` fill the `tokens[]`
array, and then calls `parse_program()`. The tokens point into the source
text, so it is freed only at the very end.

There are no fixed limits on the size of a program. `allocate_tables()`
makes every table (tokens, nodes, statements, variables, arguments, cells,
text parts) as long as the source file has characters, plus a little.
That is always enough, because each entry uses up at least one character
of the source, so the tables never need to grow or be checked. A
20,000-line program compiles in about a tenth of a second.

Helpers that walk through `tokens[]`:

| Helper | What it does |
|---|---|
| `peek()` | Return the current token without moving on |
| `peek_at(n)` | Return the token `n` places ahead, without moving on (stops at `EOF`) |
| `advance()` | Return the current token and move on (stays put at `EOF`) |
| `expect_keyword(text)` / `expect_symbol(text)` | The current token must be that keyword or symbol, both kind and text; otherwise `ERROR 1` |
| `expect_type(kind, description)` | The current token must be of that kind; otherwise `ERROR 2` |
| `skip_newlines()` | Skip any number of `NEWLINE` tokens |

## Known limitations

- Collections hold `num`s or texts, and atlas keys are `num`s or texts.
  No collections inside collections. At most 6 parameters per cell.
- A collection passed to a cell must be a variable; `f([1, 2])` or
  `f(g())` is an error. Store it in a variable first.
- No variables shared between cells (no globals).
- Deep recursion uses stack space: about 100,000 levels deep works, but
  much deeper recursion crashes the program (stack overflow).
- Statements: `return`, `num x = ...`, `text t = ...`, `x = ...`, `if` / `else`,
  `chase`, `repeat`, `stop`, `skip`, `print`, `scan` and calls. No `route`
  (switch) yet.
  No shortcuts like `x += 1` (`+=` isn't a token).
- A runtime error in a fetched file gives the line in that file, but not
  the file's name.
- No `sym` (character) type: `t[i]` of a text gives a one-character text.
- Collections hold `num(32)`s or texts: no collections of `dec`s or `num(64)`s.
  `num(t)` reads a `num(32)`; `scan` can read into a `num(64)`.
- No exponents in numbers written in the code (`1e9`), though `dec(t)` and
  `scan` read them.
- `print` always ends the line; there's no way to print without a line
  break (`scan`'s prompt is the one thing shown without one).

## Suggested next steps

1. Files: reading and writing text files, for example a file's lines as
   a `trail(text)`, now that collections of text exist.
2. Global variables and constants, so a fetched file can keep state and
   offer values like `math.PI`; with a clock, a `random` library (the
   bitwise operators help there). Show the file's name in runtime errors
   from fetched files.
3. `sym`, a separate character type with `'a'` literals (today a
   character is a one-character text, as in Python).
4. `route` (switch).
5. More control over memory: `free x` to free a value early, `keep` for a
   value that is never freed automatically, `mass(x)` for a value's size,
   and an `@memory trace` setting that prints every allocation.
