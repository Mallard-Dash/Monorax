# Parser and type checker

Source: [`src/compiler/`](../../src/compiler/monorax.h): `program.c`,
`parse_*.c`, `types.c`, `tables.c`

The parser is the second stage of the compiler (see
[The compiler pipeline](../concepts/compiler.md)). It reads the tokens the
[lexer](lexer.md) made, checks that they form a valid program, checks every
type, and builds the **syntax tree** that the
[code generator](codegen.md) turns into assembly. Every compile error
except the lexer's three (`8`, `9`, `21`) comes from here; once the tree
is built, the program is known to be valid.

## Running it

```sh
gcc -Wall -Wextra -o build/parser src/compiler/*.c
build/parser program.rax                # check the file and print its tree
```

```text
Function main()
  Return
    Number 42
```

Without `-o`, the compiler stops after this stage and prints the tree
(`tree.c`). That is the quickest way to see how the parser understood a
piece of code.

## Recursive descent

The parser is a **recursive descent** parser: one C function per rule of
the [grammar](../reference/grammar.md), each calling the functions of the
rules inside it. `parse_statement()` looks at the first token and calls
`parse_declare()`, `parse_if()`, `parse_repeat()` ...; `parse_if()` calls
`parse_expr()` for the condition and `parse_block()` for each block.

Expressions have one function per precedence level, from the loosest
(`parse_expr`, for `||`) down to the tightest (`parse_primary`), in
[`parse_expr.c`](../../src/compiler/parse_expr.c):

```text
parse_expr → parse_and → parse_compare → parse_bit_or → parse_bit_xor
  → parse_bit_and → parse_shift → parse_sum → parse_product → parse_unary
  → parse_power → parse_primary
```

A tighter level is parsed first, so in `2 + 3 * 4` the `3 * 4` is grouped
before the `+`. A loop in each level makes operators group left to right
(`10 - 3 - 2` is `(10 - 3) - 2`), and `parse_power` calls `parse_unary`
for its right side, which makes `**` group right to left.

The functions move through the tokens with a few helpers from
[`tables.c`](../../src/compiler/tables.c):

| Helper | Does |
|---|---|
| `peek()`, `peek_at(n)` | the current token, or the one `n` places ahead, without moving on |
| `advance()` | the current token, and move on (stays at `EOF`) |
| `expect_keyword(text)`, `expect_symbol(text)` | the current token must be that keyword or symbol (`ERROR 1`) |
| `expect_type(kind, what)` | the current token must be of that kind (`ERROR 2`) |
| `skip_newlines()` | skip any `NEWLINE` tokens |
| `fail(code, expected, got)` | print `[ERROR code - Expected ..., Got ... on ln N]` and stop |

## The tree

The tree lives in fixed tables declared in
[`monorax.h`](../../src/compiler/monorax.h), and nodes point to each other
by **index**, not by pointer:

- `nodes[]` holds expressions (`Expr`): its kind (`EXPR_NUMBER`,
  `EXPR_BINARY`, `EXPR_CALL` ...), its type, its token (for errors and
  names) and up to three numbers (`value`, `left`, `right`) whose meaning
  depends on the kind. `2 + 3` is an `EXPR_BINARY` whose `left` and
  `right` are the indexes of two `EXPR_NUMBER` nodes. Each parse function
  returns the index of the node it built.
- `stmts[]` holds statements (`Stmt`). A block is a chain: each statement
  holds the index of the next one (`next`, `-1` at the end), and `if`,
  `chase` and `repeat` hold the index of the first statement of their
  blocks. A `route` holds its first arm (`STMT_ARM`, chained by `next`);
  the arms' values are in `route_items[]` (`RouteItem`: a number or
  range, or a text's part).
- `args[]` holds the arguments of calls and the elements of `[...]`, as
  runs of node indexes; `parts[]` the pieces of texts.

`allocate_tables()` makes each table as long as the source file has
characters, plus a little. Every entry uses up at least one character of
source, so the tables never fill up, and the parser never calls `malloc`
or checks for room.

## Two passes and fetched files

[`program.c`](../../src/compiler/program.c) drives the whole compiler:

1. **Load the files.** `load_module()` reads the program's file, lexes
   it, reads its `fetch` lines, and loads each fetched file the same way
   (each one once) into `modules[]`. It looks for `name.rax` next to the
   fetching file, then in the `--search` folders, then in the standard
   library (`--lib`, or `lib/` next to the compiler's own folder, found
   through `/proc/self/exe`).
2. **First pass: headers.** `read_header()` reads every cell's header in
   every file (name, parameter types, result type) into `funcs[]` and skips
   its body by counting braces.
2b. **Orbits.** The first pass only notes where each file's `Orbit` is
   (`Module.orbit_pos`) and skips it. `parse_orbits()` then reads every
   orbit, the files a file fetches first (`parse_orbit()` follows
   `Module.fetched`), so `latch f64 TAU = math.PI * 2` finds `math.PI`.
   Its declarations become the body of a hidden cell
   (`Function.orbit_start`, `orbit_cell`) that the program runs before
   `main`. A start value must pass `is_fixed()` (`ERROR 31`). The
   program's `Args` block is noted the same way (`Module.args_pos`) and
   read by `parse_args()` after the orbits, so a default can be a latch:
   each option is an orbit variable of the program's file, its default a
   statement of the start cell, and its names and help line go in
   `options[]` (`Option`). Both blocks are in
   [`parse_orbit.c`](../../src/compiler/parse_orbit.c).
3. **Second pass: bodies.** `parse_function()` parses each body. Because
   every header is already known, a call can be checked as soon as it is
   read, even to a cell further down the file.
4. **Registers.** After each body, `choose_registers()` picks the cell's
   busiest int variables for registers (see [Code generation](codegen.md#registers)).
5. **Output.** Print the tree, or call `generate()`.

Each cell remembers its file (`Function.module`). A call `math.abs(x)`
looks for `abs` among the cells of the file the current file fetched as
`math` (`find_func(module, name)`). An `extern cell` is read in the first
pass like any header, but has no body (`Function.external`).

## Types in the compiler

Every node, variable and cell has a `Type`:

| Type | Is |
|---|---|
| `T_NUM` | a whole number of 8, 16 or 32 bits, or a flag |
| `T_NUM64` | an `i64` |
| `T_DEC` | an `f64` |
| `T_TEXT` | a text |
| `T_ARRAY`, `T_TRAIL`, `T_ATLAS` | the collections |
| `T_LITERAL_LIST`, `T_LITERAL_PAIRS`, `T_LITERAL_EMPTY` | a `[...]` before it is known which collection it becomes |
| `T_ENUM` | an enum, with its number added as `ELEM_BITS(ENUM_CODE + id)`; `lower_enums()` turns it into `T_NUM` before any code is made |
| `T_SHAPE` | a shape, with its number in `shapes[]` added as `SHAPE_BITS(id)` |

Three details:

- **Widths are kept next to the type.** `i8`, `i16`, `i32`, `u8`, `u16`
  and `flag` are all `T_NUM`; `i64` and `u32` are `T_NUM64`, `u64` is
  `T_UNUM64`, and `f8` ... `f64` are `T_DEC`. The table `NUMBERS` in
  `numbers.c` lists them. Their width (8, 16, 32, or 1 for a flag; negative
  for an unsigned int, a code for a small float) is
  in `Var.bits`, `Stmt.bits` and `Function.bits`, because it only matters
  when a value is stored (it is cut to that width) and when it is checked.
- **What a collection holds is added to its type** as flags:
  `TEXT_VALUES` (its elements, or an atlas's values, are texts) and
  `TEXT_KEYS` (an atlas's keys are texts). `BASE(t)` removes them,
  Numbers other than `i32`s add their place in `NUMBERS` (`ELEM_BITS`).
  `elem_type(t)`, `elem_bits(t)` and `key_type(t)` read them, and `type_name(t)` prints
  `trail(text)` or `atlas(text: i32)`.
- **Shapes are numbered.** A shape's type is `T_SHAPE | SHAPE_BITS(id)`,
  and a collection of shapes adds the same bits to its kind
  (`T_TRAIL | SHAPE_BITS(id)`), the way `TEXT_VALUES` says it holds texts.
  `SHAPE_ID(t)` gives the number back (or -1), `IS_SHAPE(t)` tests for a
  shape, `ANY_FLAGS` / `VALUE_FLAGS` cover texts and shapes together, and
  `RUNTIME_KIND(t)` cuts the shape bits off before a kind goes to the
  runtime.
- **Types are the runtime's kinds.** `T_ARRAY` to `T_TEXT` and the two
  flags have the same numbers as the runtime's `MX_ARRAY` ... `MX_TEXT`
  and `MX_TEXT_VALUES` / `MX_TEXT_KEYS`, so a type goes to `mx_new()` as
  it is.

## Type checks

The parse functions check types as soon as they build a node, so each
error is reported on the line where it happens. The checks are in
[`types.c`](../../src/compiler/types.c):

| Check | Requires |
|---|---|
| `need_num(n)` | a whole number of any width (conditions, indexes, `&&`, bitwise operators) |
| `need_number(n)` | a whole number or an `f64` (arithmetic, comparisons) |
| `need_fit(type, n)` | a value that can be stored in a variable of `type` (an array and a trail fit each other; a `[...]` fits a collection that holds the same kind) |
| `need_fit_bits(type, bits, n)` | `need_fit`, plus a number written in the code must fit the width (`ERROR 4`), and a flag gets only 0/1 values (`need_flag`) |
| `need_flag(n)` | a value that is always 0 or 1 (`is_flag_value`): a comparison, `!`, a flag, a yes/no built-in ... |
| `need_collection_var(n)` | a collection variable, not a `[...]` or a result (the built-ins and cells share it) |
| `need_printable(n)` | anything but a bare `[...]` |

Every store goes through `need_fit_bits`: declarations, assignments,
arguments and `return`. A declaration without brackets
(`trail t = ["a"]`) first takes the value's text flags (`type_given` says
whether brackets were written).

## Variables and scopes

`vars[]` holds the variables in scope, and `add_var()` / `find_var()` add
and look them up. A block remembers `var_count` when it starts and puts it
back at its `}`, which ends its variables and lets later blocks reuse
their places. A cell's parameters are its first variables.

The index of a variable is also its **stack slot**: variable `i` lives at
`-8*(i+1)(%rbp)`. So two blocks that never run at the same time share
slots, and a cell's frame is only as big as the most variables alive at
once (`Function.frame_vars`). Values the program needs but the user can't
name (the end of a `repeat` range, a `[...]` being built) are **hidden
variables**, with an empty name (`new_hidden_var()`).

While parsing, every use of an int variable is counted in `slot_uses[]`
(times 8 inside a loop, `use_slot()`), and a slot whose address is taken
(`scan(x)`, `repeat x in t`) is banned from registers (`ban_slot()`).

**Orbit variables** live in the second half of `vars[]`, from
`global_base` on (`is_global(v)`), so `vars[v].type` works for them like
for any variable; `add_var()` puts a variable there while
`declaring_orbit` is set. `find_var()` looks at the cell's variables
first, then the current file's orbit (`find_global()`); `file.name` finds
another file's. They are never reused, never get a register, and are
read-only outside their file: `need_changeable()` checks every `=`,
`scan`, `push`, `pull` and shared argument, and stops a change to a latch
(`Var.latch`) too.

A **latch** whose value folds to a number (`Var.start` is an
`EXPR_NUMBER` of the latch's own type) is replaced by that number in
`parse_primary()`, so it takes part in constant folding and range checks.
An orbit latch like that needs no storage at all (`Var.folded`).

## Shapes and fields

[`parse_shape.c`](../../src/compiler/parse_shape.c) reads shapes before
anything else: `find_shapes()` notes every `shape Name` at the top level
of every file, so a type can name one declared further down or in a
fetched file, then `parse_shapes()` reads their fields into `shapes[]`
(`Shape`, `Field`) and checks that no shape holds itself. `parse_type()`
knows shape names through `shape_type_at()`, and `Point(x: 1)` becomes an
`EXPR_NEW` node (`parse_new()`): `left` is its (field, value) pairs in
`args[]`, `value` a hidden slot for the shape while it is made.

**A field is a variable of its own: a path.** `parse_postfix()` turns
`e.x`, `e.pos.x`, `t[i].x` and `game.enemies[i].hp` into an
`EXPR_VARIABLE` whose variable lives in the third part of `vars[]`, from
`path_base` on (`is_path(v)`), never reused. It keeps the variable it
starts from (`Var.root`, see `root_of()`) and its steps in `steps[]`:
for each, the field's number (or -1 for an element of a collection of
shapes), the key's node, and the type the step starts from. Because a
path is an ordinary variable to the rest of the parser, every rule for
variables works for fields with no extra code: `=`, `+=`, `-=`, `scan`,
`push`, `t[i]`, `repeat`, passing to a cell, `need_changeable()` (which
checks the root). A path has no slot: `use_slot()` and `ban_slot()`
ignore it, and the code generator finds its place when it is used (see
[Code generation](codegen.md#shapes-and-fields)).

An index inside a path can't call anything (`has_call()`), because the
path's place is worked out at each use.

> Because places in `vars[]` are reused, the code generator, which runs
> after all parsing, must not read a variable's type from `vars[]`: by
> then the place may belong to a later variable. Whatever the code
> generator needs is stored in the node or statement instead (for
> example, `t[i]` keeps the collection's type in `Expr.value`).

## Constant folding

`new_binary()` builds an operator node, and when both sides are numbers
written in the code it works the result out at once (`fold()`), with the
same rules the program would use: 32 or 64 bits, division toward zero.
`60 * 60` becomes the number `3600`, and `i8 x = 100 + 100` is caught
as `ERROR 4`. A division by zero, and anything with an `f64`, is left for
the program.

Folding lives in [`fold.c`](../../src/compiler/fold.c). Before folding,
`need_no_overflow()` works out the exact result of
`+ - * / **` (with the compiler's overflow builtins, and
`power_overflows()` for `**`) and stops with `ERROR 4` when it doesn't
fit 32 bits (two ints) or 64 bits (an `i64` taking part). Unary `-`
is checked the same way, as `0 - v`. So a constant never wraps around
silently: `10 ** 12` is an error instead of `-727379968`. Shifts and
`& | ^ ~` are about bits and keep wrapping. The running program checks
the same at run time (see the code generator's overflow checks).

`wrap(e)` (`parse_wrap()` in `fold.c`) raises `wrap_depth` while `e` is
parsed, so `need_no_overflow()` lets constants wrap there, and makes an
`EXPR_WRAP` node around `e` for the code generator, also when `e` folded
to a number, so `i8 b = wrap(-129)` stores `127` instead of being
`ERROR 4`.

## Text and `${...}`

[`parse_text.c`](../../src/compiler/parse_text.c) splits a `STRING` token
into **parts**: plain text (with escapes decoded) and values. The
expression inside a `${...}` is lexed on its own with `lex_from_line()`
(so its errors show the right line), parsed with `parse_expr()`, and then
the parser goes back to where it was. The options after `|` are read into
the part (`base`, `width`, `zero_pad`, `decimals`, `asc`). A text's parts
are collected first and added to `parts[]` together, so they stay next to
each other even when a value inside adds parts of its own.

## Built-in functions

[`parse_call.c`](../../src/compiler/parse_call.c) handles every call:

- **Cells** are looked up with `find_func()`; arguments are checked
  against the header (`ERROR 16`, `ERROR 28`).
- **Collection built-ins** (`push`, `pull`, `len`, `has`, `menu`) are in
  `BUILTINS[]` and become `EXPR_BUILTIN` nodes, checked by
  `parse_builtin()`.
- **Scrolls** (files): `scroll(path)` (`parse_open`), `save`, `wipe`,
  `found`, and `push` / `pull` / `has` on a scroll are `EXPR_BUILTIN`
  nodes too (`B_OPEN` ... `B_FOUND`), checked in
  [`parse_scroll.c`](../../src/compiler/parse_scroll.c). It also has
  `need_no_scroll` (`ERROR 35`: where a scroll can't go) and
  `scroll_warnings`, which looks over each cell's statements right after
  it is parsed and calls `warn()` (tables.c). The warnings are printed
  by `print_warnings()` once the whole program is read, so a program
  with an error shows only the error.
- **`hold` and `dump`** are in
  [`parse_dump.c`](../../src/compiler/parse_dump.c). `check_dumps()` runs
  after a cell with one of them is parsed. It walks the statements the way
  the program would run them, with two marks per variable: it may have its
  value, it may be dumped. Where ways come together (after an `if` or
  `route`, at `stop` and `skip`) the marks are joined, and a loop's body is
  walked again until its start has no new marks. Using a variable marked as
  dumped is `ERROR 38`; a `hold` that still may have its value at the end
  of its block, a `stop`, `skip` or `return` gets a warning. The check also
  notes on `x = value` whether `x` was dumped before (`Stmt.renew`), for the
  code generator.
- **Text functions** (`upper`, `find`, `split`, `join`, `i32(t)` ...) are
  rows of the `TEXT_FUNCTIONS` table: name, runtime function, argument
  types and result type. One function, `text_function_node()`, checks
  them all, and one function in the code generator calls them all.
  Adding a text function is one row here plus its C function in
  `runtime/textfn.c`.
- An unknown cell with a well-known name from another language gets a hint
  (`hint_unknown_cell()`: `append` → `push`).

## Limits

- Code may be nested 1000 levels deep and an expression 10000 levels
  (`ERROR 29`), because both the parser and the code generator call
  themselves once per level (`enter()` / `leave()` count it).
- At most 32 parameters per cell (`MAX_PARAMS`, the size of the arrays in
  `Function`); the first 6 travel in registers, the rest on the stack.
- Error messages have a line number but no column.
