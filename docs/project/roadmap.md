# Roadmap

What Monorax can't do yet, what is planned next, and ideas that aren't
designed yet. Nothing on this page is final.

## Next steps

In this order, with `x += 1` first:

| # | Change | Effort | What you gain |
|---|---|---|---|
| 1 | **`x += 1`** *(done, and `-=`)* | Small | Less typing everywhere |
| 2 | **Print without a line break** *(done: `emit`)*, **and a left-aligned width** | Small | Easier tables and drawings |
| 3 | **Let `repeat` run zero times** *(done: `[a..b)`)* | Small to medium | Fewer surprising bugs |
| 4 | **Global variables and constants** *(done: `Orbit` and `latch`)* | Medium | No more constants disguised as cells, and `random` becomes possible |
| 5 | **Read and write files** *(done: `scroll`)* | Medium | Programs that keep their data between runs, and real tools |
| 6 | **`route`** (switch) *(done)* | Medium | Replaces long `if / else if` chains |
| 7 | **`shape`** (structs) *(done)* | Large | Much cleaner programs: the biggest step up |

1. **`x += 1`** *(done)*: `x += e`, `x -= e`, `t[k] += e` and
   `t[k] -= e` (see [Assignment](../reference/language.md#assignment)).
   `*=`, `/=` and `%=` still get a hint to write `x = x * e`.
2. **Print without a line break** *(done)*, **and a left-aligned
   width.** [`emit(x)`](../reference/builtins.md#emit) shows a value
   without ending the line. Still to do: the width option (`${t|10}`)
   only pads on the left, so a left-aligned column needs padding written
   by hand.
3. **`repeat` that can run zero times** *(done)*: ranges are written with
   brackets, `[0..len(t))`, that include or leave out each end, and only
   count down with a step below 0. An empty range doesn't run. See
   [repeat over a range](../reference/language.md#repeat-over-a-range).
4. **Global variables and constants** *(done)*: a file's `Orbit`
   holds its global variables, and `latch` makes values that never change
   (see [Orbits and latches](../reference/language.md#orbits-and-latches)).
   Still to do: a `random` library that keeps its state in an orbit, and
   the file's name in runtime errors from fetched files.
5. **Files** *(done)*: a `scroll` is an open file, read and written line
   by line with `push`, `pull`, `has`, `repeat`, `save`, `wipe` and
   `found` (see [Scrolls](../reference/language.md#scrolls-files)). The
   compiler warns about writes that never reach the file. Still to do:
   changing a line in the middle of a file (today: read the lines into a
   trail, `wipe`, push them back), binary files, folders (listing,
   making), and a way to turn a warning off for one line.

   **Design note: a scroll streams.** A scroll is an open file handle
   that lives in memory from its declaration to the end of its block: it
   reads one line at a time and adds lines at the end, and never holds the
   whole file. Whoever writes a program should know that the file stays
   open (and that pushed lines wait in memory, up to 64 KiB, until they
   are written) for as long as the scroll's block runs. The other design
   was a scroll that is a `trail(text)` of the file's lines, read when it
   is opened and written when its block ends: every trail tool (`s[i]`,
   `len`, `rev`) would then work on it, but the whole file would sit in
   memory. If the streaming design turns out to cause too many memory
   problems (open files kept too long, lost or interleaved lines), this
   can be changed to that one, or a second kind of scroll can be added.
6. **`route`** *(done)*: picks one block by an int or text, with values,
   `[a..b]` ranges and `else`; dense small numbers become a jump table (see
   [route](../reference/language.md#route)). Possible later: a route that
   gives a value (`text name = route n { ... }`).
7. **`shape`** *(done)*: values with named fields, collections of them,
   fields as deep as needed (`game.enemies[i].hp`), shapes shared with
   cells and copied by `=` (see [Shapes](../reference/language.md#shapes)).
   Still to do: `none`, for optional fields and a shape that holds one of
   its own kind directly (a linked list); `extern shape`, a shape laid out
   like a C struct, so C functions such as `gettimeofday` and `ioctl` can
   fill one; making a shape without naming the fields (`Point(1, 2)`);
   and a field of a cell's result (`make().x`).

After these:

- **Cells as values** *(done: `cell f64(f64) f`)*. Still to do: text
  parameters (a cell value doesn't know whether the cell copies or lends
  a text), cell values in shapes and collections (event handlers,
  dispatch tables), more than 6 parameters, and cells made inside other
  cells (closures).
- **Sizes in the names of the number types** *(done: `i8`, `i16`, `i32`,
  `i64` and `f64`, instead of `num`, `num(8)` ... and `dec`)*. The old names
  get a hint. *Also done: the unsigned `u8` ... `u64`, the smaller decimals
  `f8`, `f16` and `f32`, and collections of every number type.*
- **Enums** *(done: `enum Status { IDLE, SEA }`, a type of its own, with every
  value checked in a `route`)*. Still to do: values that carry data, turning a
  number into an enum (to read one back from a file), and enums as `Args`
  options.
- **More math** *(done: [algebra](../libraries/algebra.md),
  [calculus](../libraries/calculus.md),
  [linalg](../libraries/linalg.md),
  [complex](../libraries/complex.md),
  [stats](../libraries/stats.md) and
  [plot](../libraries/plot.md))*. Still to do: symbolic
  derivatives of any formula (algebra reads polynomials in `x` only);
  a matrix in a `trail(f64)` instead of a shape for each number
  (`linalg.Entry`), now that collections hold `f64`s; a way for a library to stop with an error of its own
  (today linalg and stats call C's `write` and `exit`); and a real window
  for `plot` (SDL or Tk) instead of a web page, which needs pointers and C
  structs.

- **`sym`**, a character type with `'a'` literals (today a character is a
  one-character text, as in Python).
- **More control over memory**, as planned [below](#memory-handling-planned).


### Done since: command-line options

An `Args` block declares a program's options; `--help` and mistakes show
a generated cheat sheet (see
[Command-line options](../reference/language.md#command-line-options-args)).
Still open there: combined short flags (`-lq`) and options that must be
given.

### Next to design: catching errors

Something like Python's `try` / `except`, so a program can handle a
runtime error (a text that isn't a number, a missing file, dividing by
zero) instead of stopping. The question to answer first is memory: when
an error jumps out of several cells, the texts and collections those
cells made must still be freed, which today happens at the end of each
block. It needs a runtime list of what to free (or another way) before
the syntax is worth fixing.

## Known limitations

- An orbit variable starts with a fixed value (numbers, texts, lists and
  latches); a value that needs a call is set in `main` or a cell.
- Collections hold numbers, texts or shapes: no collections of flags or of
  other collections (a shape with a collection in it works instead:
  `trail(Row)`).
- The index of an element of a collection of shapes, when its fields are
  used (`t[f()].x`), can't call a cell: put it in a variable first.
- At most 32 parameters per cell.
- No shortcuts other than `+=` and `-=`.
- No exponent literals (`1e9`), though `f64(t)` and
  `scan` read exponents.
- A runtime error in a fetched file gives the line, but not the file's
  name.
- Deep recursion uses stack space: about 100,000 levels work; deeper
  stops the program with `out of stack space`.
- Error messages have a line number but no column.

## Language ideas

Not designed yet:

- **Settings**: let a program choose how Monorax behaves, with a settings
  file next to the program or a line at the top of the file, such as
  `define ints = True`. What each setting does is still open.
- **A default base** for showing numbers in a whole program, instead of
  writing `${n|x}` each time.
- **Digit separators** in number literals, like `1_000_000` or
  `0xFF_FF_FF` (hex `0x` and binary `0b` literals exist).

### Decided: signed and unsigned ints, and overflow

**Both kinds exist**: `i8` ... `i64` have a sign, `u8` ... `u64` don't.
`>>` keeps the sign of a signed int, and `${n|x}` shows a negative int's
bits at its width.

**Overflow is decided and done: a runtime error**, with `wrap(...)` for
code that wants wrapping around (hashes, random numbers, checksums). A
result that doesn't fit its int, or a value stored where it doesn't fit,
stops the program on its line; numbers written in the code that don't fit
are `ERROR 4`. The reasons: integer overflow is one of the most common
serious bugs (CWE-190), it stays silent in tests with small numbers, and
for a language people learn with, a mistake should stop with a line
number rather than give a wrong answer. Code that wraps on purpose is
rare and says so where it happens. See
[Overflow](../reference/language.md#overflow),
[Whole numbers](../reference/language.md#whole-numbers) and
[Arithmetic](../reference/language.md#arithmetic).

There were two separate questions.

**1. Signed, unsigned, or both?** *(decided: both; the options that were
weighed:)*

| Option | For | Against |
|---|---|---|
| Signed only (until 2026-12) | one kind of int and no mixing rules; negative numbers just work | bytes 128–255, 32-bit hashes and C's `unsigned` need a bigger int; a value over 2147483647 didn't fit in a collection, which held `i32`s |
| **Unsigned sizes beside the signed ones (chosen: `u8` ... `u64`)** | exact for bytes, hashes, bit masks and C's `unsigned` / `size_t` | needs rules for mixing the two kinds; C's rules are a well-known source of bugs (`-1 < 0u` is false), so Monorax compares by value and stops where a negative number meets a `u64` in arithmetic |
| Signed ints, plus unsigned operations only where they matter | small: for example a shift that fills with zeros, like Java's `>>>` | signed values that are really unsigned show as negative numbers |

**2. What happens when a result doesn't fit?** *(decided: a runtime
error, with `wrap(...)`; the options that were weighed:)*

| Option | Like | For | Against |
|---|---|---|---|
| Wrap around (until 2026-12) | C (unsigned), Go, Java | fast; hashes and random numbers rely on it | mistakes stay silent: `math.factorial(13)` is just wrong |
| **A runtime error (chosen)** | Swift; Rust in debug builds | catches the mistake with a line number, like an index outside a trail | a check after every operation; code that wants wrapping (hashes, random) needs a way to ask for it |
| Stop at the largest/smallest value (saturate) | DSP, graphics | right for colors and sound levels | surprising for ordinary arithmetic |
| Grow into a bigger number | Python | no overflow at all | the sizes `i8` ... `i64` stop meaning anything; slower, and needs memory for big numbers |

**What the decision touches:** arithmetic and comparisons, `/`, `%` and
`>>`, the `x` and `b` format options, `i32(t)` and `scan` range checks,
the compiler's constant folding (it must give the same results as the
running program), how ints are passed to C, what collections can hold,
`lib/math.rax`, and the tests.

A per-program setting (see **Settings** above) could choose between
these. That would mean the same line of code computes different results
depending on a line far away, the reason the
[memory plan](#memory-handling-planned) decides per value instead of
per file.

**Where it shows up:** a 32-bit hash needs an `i64` and
`% 4294967296` today, and `2147483647 + 1` gives `-2147483648` without
any warning.

## Libraries (brought in with `fetch`)

| Library | How it works underneath (Linux) | Monorax needs first | Difficulty |
|---|---|---|---|
| Basic math | `abs`, `min`, `max`, integer power and square root | functions, loops | Easy *(done: [`lib/math.rax`](../../lib/math.rax))* |
| Random numbers | a formula such as xorshift, plus a seed | global variables *(done: `Orbit`)* for its state, a seed such as the clock (`time` through `extern cell`); `^` and shifts help | Easy |
| Text coloring | ANSI escape codes | an escape for the ESC character in text (`\e`) | Easy *(done: [`lib/color.rax`](../../lib/color.rax))* |
| File handling | C functions such as `fopen` | collections of text *(done)*, C calls *(done)* | Medium (step 5 of the next steps) |
| Interactive menus | `termios` for key presses, escape codes for redraw | collections of text | Medium *(done: the built-in `menu(options)`)* |
| Keyboard input for games | `termios` key mode and `poll`, in the runtime | C calls | Medium *(done: [keys](../libraries/keys.md))*. Still to do: a screen library (drawing at a place, hiding the cursor, the terminal's size) |
| Advanced math | C's math library (`libm`) | floats *(done: `f64`)*, C calls | Medium *(done: `algebra`, `calculus`, `linalg`, `complex`, `stats`)* |
| Graphs | braille characters in the terminal; an SVG / web page opened with `xdg-open` | UTF-8 text, C's `system` | Medium *(done: [`lib/plot.rax`](../../lib/plot.rax))* |
| Windows and graphics | an external library such as SDL | pointers, C-compatible `shape`, C calls | Hard |

### Build order

- Functions and `fetch`, then basic math *(done)*
- Global variables *(done)* and a clock, then random numbers
- An ESC escape in text, then colors *(done)*
- Calling C with numbers and texts *(done: `extern cell`)*; pointers and
  C structs later
- Calling C, then colors and files, then menus
- Calling C, then graphics
- Floats *(done: `f64`)* and calling C, then advanced math

### Design notes

- `fetch` works like Python's `import`: `fetch math`, then `math.abs(x)`
  (see [fetch](../reference/language.md#fetch)). The standard
  library lives in `lib/`.
- Split each library into **logic** and a small **platform part**, so only the
  platform part needs rewriting for another system.
- Follow the platform's calling convention so Monorax can call C.

`color` is built as cells that wrap a text (`color.red("Server is down")`),
so it needs no constants. A form with constants, like
`color.print(color.RED, ...)`, is possible now with latches in its orbit.

## The compiler (planned)

**An intermediate form between the parser and the code generator.** Today
`gen_*.c` writes x86-64 assembly straight from the syntax tree. A small
intermediate form in between (simple instructions on numbered values,
like `t3 = add t1, t2`) would make two things much easier:

- **Faster code**: building a constant `[...]` once instead of at every
  call, inlining small cells, and
  leaving out index checks that can never fail (`t[i]` in
  `repeat i in [0..len(t))`). These are hard to do on the tree, and
  natural on simple instructions.
- **Other processors**: ARM64 (a Mac, a Raspberry Pi) would be a new back
  end that turns the intermediate form into its instructions, instead of
  a second copy of every `gen_*.c` file.

It is a large change: the parser stays, and the code generator is split
into "tree → intermediate form" and "intermediate form → assembly". It
would come after the language changes in [Next steps](#next-steps), with
the old and new compiler compared on the same programs.

## Memory handling (planned)

Today every collection is freed automatically at the end of the block that
made it (see [Memory](../reference/language.md#memory)). `hold` and `dump`
are the Monorax words for allocating and freeing by hand. This is the
agreed plan for giving more control; what is left is built when a real
program needs it.

**The idea: decide per value, not per region.** A switch that changes how
memory works for a whole file or block would make the same code mean
different things depending on a line far away. So control is chosen for
one value, where it is made:

| Want | How | Example |
|---|---|---|
| A value that outlives its block | Return it, or assign it to an outer variable: it is handed over, not freed | `return numbers` (works today) |
| Free memory early | `dump x`; using `x` afterwards is a compile error, until it gets a new value | `dump buffer` (works today) |
| Full control over one value | `hold`: never freed automatically, only by `dump`; the compiler warns if it may never be dumped | `hold trail cache = []` (works today) |

**File settings with their own syntax**: `@` is used for nothing else, so
a setting can't be confused with a variable. They don't change what the
code means:

```
@memory trace       ## print every allocation and free while the program runs (done)
@memory manual      ## practice mode: nothing is freed automatically, and the
                    ## compiler lists every value that is never freed
```

**`mass`** (already a keyword, like `sizeof`) shows the size of a value in
bytes: `mass(x)` is `4` for an `i32`, more for a collection.

### Build order

1. Automatic freeing at the end of the block, returning hands a value
   over, `=` copies. *(done, with the collections)*
2. `@memory trace`: every allocation and free, with its line. *(done, see
   [@memory trace](../reference/language.md#memory-trace))*
3. `mass(x)`.
4. `dump x` and `hold`. *(done, see [dump and
   hold](../reference/language.md#dump-and-hold))*
5. `@memory manual`, only if needed.

