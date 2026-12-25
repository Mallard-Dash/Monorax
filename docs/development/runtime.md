# Runtime library

Source: [`src/runtime/`](../../src/runtime/runtime.h)

The runtime library is the C code linked into every Monorax program. It
does what is easier to write once in C than to generate each time: texts,
collections, reading input, the menu, showing decimals and runtime
errors. The [code generator](codegen.md) calls its functions like any C
library; all their names start with `mx_`.

## Files and building

| File | Holds |
|---|---|
| [`runtime.h`](../../src/runtime/runtime.h) | `MxColl`, the kinds, and every function the generated code calls |
| [`collections.c`](../../src/runtime/collections.c) | making, copying and freeing collections; array, trail and atlas of ints; the hash table; walking |
| [`colltext.c`](../../src/runtime/colltext.c) | collections with texts in them; `split` and `join` |
| [`shape.c`](../../src/runtime/shape.c) | shapes: making, copying, assigning, freeing, comparing, showing; collections of shapes |
| [`borrow.c`](../../src/runtime/borrow.c) | keeping an element alive while a cell or a loop uses it |
| [`text.c`](../../src/runtime/text.c) | texts: making, joining, comparing, indexing, slicing; building `"${...}"` |
| [`textfn.c`](../../src/runtime/textfn.c) | the text functions (`upper`, `find`, `replace`, `i32(t)` ...) |
| [`io.c`](../../src/runtime/io.c) | `print` and `emit` of texts and collections, `scan`, showing decimals |
| [`scroll.c`](../../src/runtime/scroll.c) | scrolls (files): open, push, pull, has, save, wipe, found; writing what waits at exit and on signals |
| [`menu.c`](../../src/runtime/menu.c) | the built-in `menu` |
| [`keys.c`](../../src/runtime/keys.c) | single key presses for [`lib/keys.rax`](../../lib/keys.rax) |
| [`args.c`](../../src/runtime/args.c) | the command line of a program with `Args`: `mx_args`, the cheat sheet, "did you mean" |
| [`errors.c`](../../src/runtime/errors.c) | runtime errors and the crash handler |
| [`stats.c`](../../src/runtime/stats.c) | the counters `monorax --stats` shows |
| [`trace.c`](../../src/runtime/trace.c) | the lines of `@memory trace` |

`bin/monorax` compiles each file and joins them into one object,
`build/runtime.o`, with `ld -r` (not into an archive, so every part is
always linked in, including the crash handler that nothing calls
directly). Programs are linked with it, the C library and `-lm`.

## How the generated code calls it

The functions use the normal C calling convention. Two conventions run
through them:

- **Temporary texts.** A function that takes texts also takes a flag (or a
  bit per argument) saying which of them are temporary: made only for this
  call, like the result of `upper(t)` or of `"${n}"`. The function frees
  those when it is done (`drop(t, free_it)`), so the generated code never
  has to. A variable's own text is passed with the flag off.
- **Line numbers.** A function that can fail takes the line of the code
  that called it, for its error message.

```c
MxColl *mx_text_upper(MxColl *t, int flags, int line);    /* upper(t) */
int mx_get(MxColl *c, int i, int line);                   /* t[i]     */
```

## MxColl

Every text and collection is an `MxColl` on the heap; a variable holds its
address. The same struct serves all kinds:

```c
typedef struct {
    int kind;            /* MX_ARRAY, MX_TRAIL, MX_ATLAS or MX_TEXT     */
    int len;             /* elements, keys or characters                */
    int cap;             /* room                                         */
    long long *values;   /* elements, or an atlas's values               */
    long long *keys;     /* an atlas's keys                              */
    int text_values;     /* the elements (values) are texts              */
    int text_keys;       /* the keys are texts                           */
    unsigned char *dead; /* atlas: places of pulled keys                 */
    int used;            /* atlas: places taken, dead ones included      */
    int *slots;          /* atlas: the hash table                        */
    int slot_count, slot_fill;
    int walking;         /* repeat loops going through it right now      */
    char *chars;         /* text: the characters, then a '\0'            */
} MxColl;
```

`mx_new(kind, len, line)` makes one. The kind is the compiler's `Type`, so
`MX_TEXT_VALUES` and `MX_TEXT_KEYS` arrive as part of it.

## Texts

A text is `chars[0..len)`, always followed by a `'\0'` so C functions can
read it. A text never changes once made: `upper(t)` makes a new one. The
two exceptions work on a variable's own copy, never on a shared one:

- `t = value` (`mx_text_set`) moves the new characters into `t`'s
  `MxColl`, so the variable keeps its address.
- `t = t + more` (`mx_text_append`) adds to `t` in place. Its room doubles
  as it grows, so building a text piece by piece takes time in proportion
  to its length.

Because nothing else changes a text, a cell that only reads a text
parameter is lent the caller's text instead of a copy (see
[Calls](codegen.md#calls)).

Characters are bytes. `t[-1]` counts from the end; a slice's ends are moved
to the edges of the text, so a slice is never an error.

`mx_route_text(t, values, count, free_t)` is the dispatch of a `route` on
a text: `values` is a table the compiler writes (`MxRouteText`: the
characters and the length of each value), and the result is the place
of the value equal to `t`, or `-1`. It frees `t` when it was made for the
route.

## Arrays and trails

An array or trail is `values[0..len)`, an array of 64-bit places. A place
holds an int, or for a collection of texts the address of a text that
belongs to the collection; `NULL` means `""`, so `array(text) a[1000000]`
costs only zeroed memory (made with `calloc`). When a trail is full, its
room doubles (`reserve()`). Every index is checked (`check_index()`), so a
wrong one is a runtime error, never a crash.

## Atlas

An atlas keeps its keys and values in two arrays, `keys[]` and
`values[]`, **in the order the keys were added**, like a Python dict, plus
a hash table to find a key quickly:

- **The hash table** (`slots[]`) has a power-of-two size and is at most
  half full. Each slot holds a key's position plus one, `0` for empty.
  Lookups probe slot after slot from the key's hash (open addressing). A
  int key is hashed by mixing its bits; a text key with FNV-1a over its
  characters, and compared by its characters.
- **Pulling a key** doesn't move the others: its place is marked dead
  (`dead[]`) and its slot set to `-1` (so probing goes on past it). This
  keeps pulling fast, and keeps every other key in its place.
- **Rebuilding** (`rebuild()`) makes a new table when the old one gets too
  full, and clears out the dead places, but only when no loop is going
  through the atlas.
- **Walking.** `repeat k in a` calls `mx_walk_start()` (which counts up
  `walking`), then `mx_walk()` each round, then `mx_walk_end()`. While
  `walking` is above zero, dead places stay, so a `pull` inside the loop
  never makes it skip a key, and keys added in the loop are visited too.

A missing key reads as `0` (or `""`), which makes counting easy:
`counts[x] = counts[x] + 1`.

## Collections of text

Collections with texts in them use the same struct and table, but their
own functions in [`colltext.c`](../../src/runtime/colltext.c):
`mx_get_any`, `mx_set_any`, `mx_push_any`, `mx_pull_any`,
`mx_pull_key_any`, `mx_has_any` and `mx_walk_any`. A key or value travels
as a `long long`: an int, or a text's address. The rules for who owns a
text:

- **A text going in** is copied, unless it is temporary: then the
  collection takes it over, which saves a copy. A flag says which.
- **A text coming out** (`t[i]`, `pull`) is always a new text for the
  caller, never one the collection keeps. So changing or freeing it is
  always safe.
- **Freeing or copying** the collection frees or copies its texts.

Collections of ints keep their own functions (`mx_get`, `mx_set` ...), so
adding texts didn't slow them down.

## Shapes

A shape is an `MxShape`: `kind` (`MX_SHAPE`, in the same place as a
`MxColl`'s, so `mx_free()` can tell them apart), its `MxShapeInfo` (the
compiler writes one per shape: its name and an `MxField` per field, with
the field's kind and start value), then one 64-bit place per field. A
text, collection or shape field always holds one of the shape's own,
never NULL, so the generated code can use it like a variable.

- `mx_shape_new(info)` makes one with every field at its start value,
  `mx_shape_copy()` copies it with everything in it, and freeing frees
  everything in it.
- `mx_shape_assign(dst, src)` is `=`: a copy of `src` is moved into `dst`
  field by field, keeping `dst`'s texts, collections and shapes the same
  objects (`mx_text_set`, `mx_assign`), so whoever shares one of them
  still has the right one. Copying first makes `e = e.next` safe.
- `same_shape()` compares field by field (`==`, and `has` on a collection
  of shapes); `text_add_shape()` writes `Point(x: 1, y: 2)`.

A collection of shapes is an ordinary `MxColl` whose `shape` points at
the shapes' `MxShapeInfo` (`mx_shapes_of()` sets it, and makes an array's
elements). Its elements are shapes of its own, kept as addresses: going
in they are copied unless temporary, as for texts, but coming out they
are **not** copied. `mx_place()` gives the address of an element's place,
which the generated code reads right away, so `t[i].x = 1` changes the
shape in the trail, and `mx_walk_shape()` gives `repeat` the element
itself. That is why pulling from a collection of shapes, or giving it a
new value, while a loop goes through it is a runtime error: it would free
the loop's shape.

### Borrowed elements

A cell called with an element (`f(t[i])`, `f(t[i].path)`) may take that
element out of `t` while it uses it, and so may the body of
`repeat x in t[i].path`. The generated code therefore calls `mx_borrow()`
on the value first and `mx_give_back()` afterwards
([`borrow.c`](../../src/runtime/borrow.c)). `mx_free` doesn't free a
borrowed value: it sets the lowest bit of its `borrows` (the borrows are
counted in steps of 2), and the last `mx_give_back()` frees it. When
`pull` takes out a shape that is borrowed, or has something borrowed in
it, `own_pulled()` gives the new owner a copy, so its changes don't show
in the borrowed one. Everything else has one owner and needs no count.

## Print and scan

- **Numbers** are formatted by `text_add_number()`: decimal, hex or binary,
  with a width and zero padding, showing a negative number's bits at its
  own width (`${-1|x}` is `ffffffff` for an int, `ff` for an `i8`).
- **Decimals** are shown like Python shows a float (`format_dec()`): the
  fewest digits that read back as exactly the same number, always with a
  dot, and with an exponent below `1e-4` or from `1e16`. It tries 1 to 17
  significant digits until `strtod` gives the number back.
- **Collections** print as `[1, 2]`, `[1: 30]` or `["a", "b"]`
  (`text_add_collection()`).
- **`scan`** reads one line with `getline` (any length), removes the line
  break, and parses it with the same functions as `i32(t)` and `f64(t)`.
  It gives `0`, and leaves the variable alone, when the line isn't a
  valid number or the input has ended.

The generated code prints a plain number with `printf` directly; the
runtime and `printf` share C's output buffer, so everything appears in
order. The runtime's print functions (`mx_text_print`, `mx_print_dec`,
`mx_print` ...) never end the line themselves: for `print` the generated
code adds the `'\n'` with `putchar`, and for `emit` it calls
`mx_emit_end()`, which flushes the buffer when the output is a terminal
(`isatty(1)`, checked once).

## The menu

[`menu.c`](../../src/runtime/menu.c) has two ways to pick an option:

- **On a terminal** (`isatty` on input and output), it puts the terminal
  in raw mode with `termios` (keys arrive one at a time, not echoed), hides
  the cursor, and draws the options with the chosen one inverted. Each key
  redraws the menu in place: the cursor moves up over it (`\e[nA`) and each
  line is cleared and written again (`\e[2K`). Arrow keys arrive as
  `ESC [ A` ...; a lone Esc is told apart by waiting 50 ms (`poll`) for
  the rest. The terminal is always put back: after a pick, at `exit`
  (`atexit`), and on Ctrl+C, which restores it and then ends the program
  with the usual `SIGINT`.
- **Otherwise** (a pipe, a file, a test) it prints a numbered list and
  reads numbers until one is valid.

## Keys

[`keys.c`](../../src/runtime/keys.c) is called by
[`lib/keys.rax`](../../lib/keys.rax) through extern cells
(`mx_key_read(wait)`, `mx_keys_stop()`), not by generated code: the
library is ordinary Monorax, and the runtime is linked into every program.

- **Key mode.** The first read on a terminal turns off `ICANON` and `ECHO`
  (and `IXON`, `ICRNL`) with `termios`. `ISIG` stays on, so Ctrl-C still
  sends `SIGINT` even when the program is busy elsewhere. The terminal is
  put back by `mx_keys_stop()`: at exit (`atexit`), in the handler for
  `SIGINT`, `SIGTERM` and `SIGHUP` (which also writes waiting scroll lines
  with `mx_scroll_rescue`, then ends the program with the signal), and in
  `scan` before it reads a line.
- **Reading.** `poll` waits up to `wait` ms (-1: no limit) for a byte. An
  escape sequence's bytes come together, so after ESC it waits 30 ms for
  `[` or `O`; anything else is kept for the next read and the key is
  `"esc"`. Bytes that `scan` already read into `stdin`'s buffer are taken
  from there first (glibc's `_IO_read_ptr`), so keys and scan can be mixed
  on a pipe too. A UTF-8 character's bytes are read together.
- **The name** is returned in a static buffer; the extern call copies it
  into a Monorax text.

## Scrolls

[`scroll.c`](../../src/runtime/scroll.c) keeps a `MxScroll` per open file.
It starts with `kind` (`MX_SCROLL`, 11) like a `MxColl`, so `mx_free`
closes it (`scroll_close`) when the scroll's block ends.

- **Two sides.** Reading goes through a `FILE` opened at the first read
  (`ready_to_read`), so it keeps its place; writing through a file
  descriptor opened with `O_APPEND` at the first `push`, so a file that
  can't be written is reported at that `push`. A file that isn't there
  reads as empty; `clearerr` before each read lets lines added after the
  end be read.
- **Waiting lines.** `push` copies the line and its `\n` into the
  scroll's 64 KiB buffer; a longer line goes straight to the file. The
  buffer is written when it is full, before any read, at `save` and
  `wipe`, and at `scroll_close`. A write that fails is a runtime error;
  nothing is dropped without one.
- **Order between scrolls.** Every open scroll is in a list.
  `others_first` writes the waiting lines of the other scrolls on the
  same path before one pushes or reads, so their lines stay in order.
- **The end of the program.** The first `scroll(...)` installs an
  `atexit` handler (main returned, or a runtime error) and handlers for
  `SIGINT`, `SIGTERM` and `SIGHUP` (unless the signal is ignored, as under
  `nohup`); the crash handler in `errors.c` calls the same
  `mx_scroll_rescue`. It writes every buffer with only `open` and
  `write`, which are safe in a signal handler, then the signal ends the
  program as it would have. `push` grows `used` only after the bytes are
  copied, so a signal never writes half a line.

## Command-line options

`mx_args(argc, argv, spec)` runs before `main` in a program with an `Args`
block. `spec` (`MxArgs`, with one `MxOption` per option) is a table the
compiler writes, so its layout must not change on its own. Each option
points at its variable's 8 bytes: a flag or int is stored as an `int` (a
`long long` for `i64`) after `parse_int` checks it fits, a float with
`parse_dec`, and a text option's text gets the new characters. The other
arguments are pushed to the rest trail. The cheat sheet shows each
option's default as it was before the command line was read. `--help`
and a mistake call the program's `mx_orbits_end` before `exit`, so even
those runs free everything. "Did you mean" picks the name with the
smallest Levenshtein distance, if it is at most 2 and under half the
length of what was typed.

## Runtime errors and crashes

`runtime_error(line, format, ...)` flushes what the program printed,
writes `[RUNTIME ERROR - ... on ln N]` to stderr and exits with `1`.
`fatal()` is the same without a line, for running out of memory.

Every index is checked, so the one way a Monorax program can still crash
is running out of stack, in a cell that calls itself too deeply. A
constructor in [`errors.c`](../../src/runtime/errors.c), run before
`main`, installs a `SIGSEGV` handler on a separate small stack
(`sigaltstack`), because the normal stack is full when it happens. It
prints `out of stack space` instead of a bare "Segmentation fault", after
flushing the output. Under AddressSanitizer the handler is left out,
since the sanitizer explains crashes better.

## Counters for --stats

`mx_stats` ([`stats.c`](../../src/runtime/stats.c)) counts what a program
does with its memory: `mx_new` adds one to `made[kind]` and to `alive`
(keeping the highest in `peak_alive`; `mx_shape_new` and `mx_shape_copy`
count `made[MX_SHAPE]`), `mx_free` adds one to `freed`, and
`reserve` and text growth add one to `grown`. These are a few additions,
so they stay on in every program. A constructor reads the environment
variable `MONORAX_STATS_FILE` (and removes it, so programs this one starts
don't inherit it); when it names a file, a destructor writes the counters
there as `name number` lines when the program ends, by returning from
`main` or by a runtime error. `bin/monorax --stats` sets it and shows the
numbers.

A collection made or freed without `mx_new` / `mx_free` must keep the
counts even, like `mx_assign` does: its copy is counted as made and the
old elements (`gone`) as freed.

## The trace

With `@memory trace`, `main` sets `mx_tracing`, and the generated code
stores the line and the cell's name in `mx_trace_line` and
`mx_trace_cell` before every statement and after every call. Wherever the
runtime makes, grows or frees a value it calls `trace_made()`,
`trace_grew()` or `trace_freed()`, only when `mx_tracing` is set.
[`trace.c`](../../src/runtime/trace.c) gives every value a number and
finds it again by its address in a hash table. `=` moves contents between
two addresses, and there `trace_swap()` moves the numbers along. While
`print` writes a value the lines wait (`trace_pause()`), so they come
after the line break. New code that makes or frees a value without
`mx_new` / `mx_free` must call these too.

## Changing the runtime

- Put a function in the file whose topic it is, declare it in
  `runtime.h`, and keep helpers that only one file uses `static`.
- The generated code relies on the exact names and arguments of the
  `mx_*` functions: change them together with the code generator.
- Build programs with `monorax --check-memory` after any change to how
  memory is used.
