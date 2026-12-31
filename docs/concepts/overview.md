# How Monorax works

This page explains the ideas behind Monorax: what kind of language it is,
what happens to a program before it runs, and how values and memory
behave. It is the background for everything else; the exact rules are in
the [Language specification](../reference/language.md).

## A compiled language

Monorax is **compiled ahead of time**, like C and Go. The compiler reads a
`.rax` file, checks it, and translates it into x86-64 assembly. `gcc` then
assembles that and links it with Monorax's small **runtime library** into
an ordinary Linux executable:

```text
  hello.rax ──► compiler ──► hello.s ──► gcc ──► hello
                              ▲                  (a native program)
                 runtime library + libc + libm
```

So a Monorax program runs at native speed, needs no interpreter or virtual
machine, and starts instantly. [`monorax`](../reference/commands.md) runs
all the steps at once. How the compiler is built is the subject of
[The compiler pipeline](compiler.md).

The language borrows from two families:

- **From C:** the shape of the code (braces, parentheses), whole numbers
  of fixed sizes, and compiling to machine code. Unlike C, a whole number
  that overflows stops the program instead of wrapping around silently
  (`wrap(...)` asks for wrapping). Monorax
  can also [call C functions](../tasks/c-functions.md) directly.
- **From Python:** how text and collections behave (`t[1:3]`, `upper(t)`,
  lists and dictionaries that grow), and that a line break ends a
  statement.

Its keywords are its own: a function is a `cell`, a while loop is `chase`,
a switch is a `route`, a list is a `trail`. Words from other languages get a hint when used by
mistake.

## Checked before it runs

Every variable, parameter and expression has a **type**, and the compiler
checks them all before the program runs. Mistakes like adding a number to
a text, calling a cell with the wrong number of arguments, or storing `300`
in an `i8` are reported with an error code and a line number, and no
program is made:

```text
[ERROR 28 - Expected a text on both sides of + (put an int into text with "${...}", like "${n}"), Got 5 on ln 3]
```

What can only go wrong while the program runs (dividing by a variable that
is zero, an index past the end of a list) is checked at that moment and
stops the program with a **runtime error**, never with a crash. Both kinds
are listed in [Errors](../reference/errors.md).

The types are few on purpose:

| Kind | Types |
|---|---|
| Numbers | `i8`, `i16`, `i32` (32 bits), `i64`; `u8` ... `u64` (never negative); `f64` (decimals), `f32`, `f16`, `f8`; `flag` (0 or 1) |
| Text | `text` |
| Collections | `array`, `trail`, `atlas`, each holding numbers, texts, shapes or enums |
| Your own | `shape` (named fields), `enum` (a few named values) |

There is no `null`, no implicit conversion between text and numbers, and
no class or method syntax.

## A program is a set of cells

A program is a list of **cells** (functions). Running it runs `main`, and
the number `main` returns is the exit code. A cell can call any other cell,
in any order, and itself. Each cell has its own variables, and a file can
keep global variables in one `Orbit { ... }` block, which every cell of
the file uses; other files can read them, but not change them. A `latch`
is a value that never changes. See
[Orbits and latches](../reference/language.md#orbits-and-latches).

Other files are brought in with `fetch`, which gives their cells under the
file's name (`math.gcd(12, 18)`). The [standard library](../reference/library.md)
is a folder of such files, written in Monorax.

## Statements end at the line

A statement ends with a `;`, as in C, and that is how the examples in
these docs are written. The `;` is optional, like in Go: a line break
works the same way, so `x = 1` on a line of its own is fine too. A line
break ends a statement when the line could be complete; otherwise (after
an operator, a comma, inside brackets) the statement continues. That is
why a block's `{` stays on the line of its `if`, and `} else {` is written
on one line. Several statements fit on one line: `x = 1; y = 2;`. The
exact rule is in
[Line breaks end statements](../reference/language.md#line-breaks-end-statements).

## Values, copies and sharing

What `=` and passing to a cell do depends on the kind of value:

| Value | `b = a` | Passing to a cell |
|---|---|---|
| a number | copies it | copies it |
| a text | copies it (a text never changes anyway) | copies it (a cell that only reads it reads the caller's, which works the same and is faster) |
| a collection | copies all its elements into `b` | **shares** it: the cell works on the caller's collection |
| a [shape](../reference/language.md#shapes) | copies every field (and the texts, collections and shapes in it) into `b` | **shares** it, like a collection |

Sharing collections is what makes a cell like `add_item(trail(text) cart)`
useful: changes made in the cell are seen by the caller, as with lists in
Python. Copying on `=` means two variables never surprise you by being the
same collection.

```
cell i32 add(trail t, i32 x) {
    push(t, x);
    return len(t);
}

cell i32 main() {
    trail a = [1, 2];
    trail b = a;             ## a copy
    add(a, 3);               ## shared: a changes
    print("${a} ${b}");
}
```

```output
[1, 2, 3] [1, 2]
```

## Memory without a garbage collector

Numbers live in the cell's stack frame. Texts and collections live on the
heap, and Monorax frees them for you, **at a moment that is known when the
program is compiled**: each one when the block that made it ends (also
when `stop`, `skip` or `return` leave the block early). A text or
collection that a cell returns is handed over to the caller instead.

There is no garbage collector, so a program never pauses to clean up, and
nothing has to be freed by hand; [`dump`](../reference/language.md#dump-and-hold)
frees a value earlier when that helps. (One case is decided while the program
runs: an element that is taken out of its collection while a cell still
uses it is freed when that cell is done.) The price
is the rule above: a collection belongs to exactly one variable, and
others get copies or borrow it as a parameter. How the compiler keeps track
is explained in [Code generation](../development/codegen.md#freeing-texts-and-collections).

To watch it happen, put [`@memory
trace`](../reference/language.md#memory-trace) at the top of a program.

## Talking to the world

| To | Use |
|---|---|
| show something | [`print`](../reference/builtins.md#print), with values and formatting in text: `"${n|x}"` |
| read a line | [`scan`](../reference/builtins.md#scan) |
| let the user pick | [`menu`](../reference/builtins.md#menu), with the arrow keys |
| color the output | [`lib/color.rax`](../libraries/color.md) |
| use anything in the C library | [`extern cell`](../tasks/c-functions.md) |
| take options on the command line | [`Args`](../reference/language.md#command-line-options-args), with `--help` made for you |

## Where to go next

- [A tour of Monorax](../getting-started/tour.md): the language through
  complete programs.
- [Monorax in pictures](maps.md): colored maps of the build, the
  compiler's stages and which file does what.
- [The compiler pipeline](compiler.md): how a `.rax` file becomes a
  program.
- [Language specification](../reference/language.md): every rule.
