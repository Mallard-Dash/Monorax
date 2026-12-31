# Errors

Monorax reports two kinds of errors: **compile errors**, found before the
program runs, and **runtime errors**, which stop a running program. Both
are printed on stderr, and the program (or the compiler) ends with exit
code `1`.

## Compile errors

The compiler stops at the first error. Every error has the same form:

```text
[ERROR <code> - Expected <what>, Got <token> on ln <line>]
[ERROR <code> - Expected <what>, Got <token> on ln <line> in <file>.rax]
```

The second form is for an error in a fetched file. *What* says what the
compiler was looking for, often with a hint in brackets; *token* is what it
found instead. The codes are stable: tools like the
[VS Code extension](../../editors/vscode/README.md) rely on them.

| Code | Meaning | Example |
|---|---|---|
| 1 | A specific keyword or symbol is missing | `Expected }, Got end of file` |
| 2 | A token of the wrong kind (a name, a number, a line break) | `Expected a name, Got 5` |
| 3 | A size after a type: the size is part of the name (`i8` ... `u64`, `f8` ... `f64`), and a `flag` has none | `Expected a name (the size is part of the type: i32, u8, f64 ...), Got (` |
| 4 | A number written in the code doesn't fit where it goes: too big for its int, not `0` or `1` for a flag, or a negative shift; or arithmetic on such numbers whose result doesn't fit its int (`2147483647 + 1`, `10 ** 12`) | `Expected a number that fits in i8 (-128 to 127), Got 300` |
| 5 | Something other than a `cell`, `extern cell`, `shape`, `enum`, `Orbit` or `Args` at the top level | `Expected cell, shape, enum, Orbit, Args or end of file, Got i32` |
| 6 | No `cell` called `main` | `Expected a cell called main, Got end of file` |
| 8 | A character Monorax doesn't know (the lexer), or a `.` where it can't go (a method call, a field of a cell's result) | `Expected a valid character, Got $` |
| 10 | Two comparisons in a row | `Expected one comparison at a time (join them with &&), Got <` |
| 12 | A name that isn't a declared variable | `Expected a declared variable, Got y` |
| 13 | A variable or parameter declared while its name is still in use, also by an orbit variable | `Expected a new variable name, Got x` |
| 14 | `else` on the line after `}` | `Expected else on the same line as }, Got else` |
| 15 | A call to a cell that doesn't exist, with a hint for well-known names | `Expected a cell that exists (did you mean 'push' instead?), Got append` |
| 16 | The wrong number of arguments | `Expected 1 argument for f, Got 2 arguments` |
| 17 | Two cells with the same name, or a cell named like a built-in, a shape or an enum | `Expected a new cell name (this one is built in), Got len` |
| 18 | More than 32 parameters or arguments | `Expected at most 32 parameters, Got i32` |
| 19 | `main` with parameters | `Expected no parameters for main, Got i32` |
| 20 | `stop` or `skip` outside a loop | `Expected a chase or repeat loop around it, Got stop` |
| 21 | Text without a closing `"` on its line (the lexer) | `Expected " to close the text, Got end of line` |
| 22 | A broken `${...}`: no `}`, nothing inside, or more than one value | `Expected } to close ${, Got ${n` |
| 23 | A wrong format option, with a hint where possible | `Expected x, b or a width (did you mean 'x' instead?), Got hex` |
| 24 | An unknown escape in text | `Expected an escape: \n, \t, \r, \e, \", \\ or \$, Got \q` |
| 26 | `by 0` in a `repeat`, or a range written against its direction (`[5..1]` without `by -1`) | `Expected a step that isn't 0, Got by` |
| 27 | A word or form from another language, with the Monorax one | `Expected a statement (did you mean 'stop' instead?), Got break` |
| 28 | A value of the wrong type, with what it is | `Expected an i32 (t is a trail), Got t` |
| 29 | Code nested more than 1000 levels, or an expression more than 10000 levels deep | `Expected less nesting (at most 1000 levels deep), Got (` |
| 30 | `fetch` problems: a file that can't be found, `fetch` after a cell, a file that wasn't fetched, or a name the file has neither as a cell nor in its orbit (`math.pi`) | `Expected a fetched file (write fetch math at the top of the file), Got math` |
| 31 | [Orbit and latch](language.md#orbits-and-latches) rules: changing a latch, changing another file's orbit variable (also with `scan`, `push`, `pull` or by passing its collection to a cell), a second `Orbit` in a file, something other than a declaration in an orbit, or a start value (also an option's default) that isn't fixed | `Expected a variable that can change (MAX is a latch: its value is set once, where it is declared), Got MAX` |
| 32 | [Args](language.md#command-line-options-args) rules: `Args` in a fetched file or twice, an option name that isn't `-x` or `--word` or is used twice, `-h`/`--help` (built in), a flag with a default, a missing help line, `${...}` in its texts, a second `trail(text)` or another collection | `Expected names no other option has (each -x and --word once), Got "-v"` |
| 33 | [Shape](language.md#shapes) rules: a shape name without a capital letter or used twice in a file, two fields with one name, a field that doesn't exist (the message lists the fields), a field named twice or not named in `Point(...)`, a latch field, a start value that isn't a number or text written out (or one for a collection or shape field), a shape that holds itself | `Expected a field of Point (x, y), Got z` |
| 34 | [route](language.md#route) rules: a value that isn't fixed (not a number or text written out, a constant expression or a latch), a value in two arms (also through a range), a range from high to low, a range in a text or enum route, a route on an enum that misses a value and has no `else`, an arm after `else` | `Expected a value that no other arm of this route has (...), Got 2` |
| 35 | [Scroll](language.md#scrolls-files) rules: a `scroll` declared without `= scroll(...)`, copied (`scroll b = a`), given a new value, kept in an orbit, a shape, a collection or a latch, returned by a cell or passed to an extern cell, or `scroll(...)` used where a scroll variable is needed | `Expected scroll("file name") (a scroll can't be copied; pass it to a cell, which shares it), Got a` |
| 36 | [Cell value](language.md#cells-as-values) rules: a cell variable without `= cell`, a cell type with a text parameter or more than 6 parameters, a cell with a text parameter passed as a value, a cell value in a shape, a collection, `Args` or an extern cell | `Expected a cell without text parameters (only those can be passed as a value, for now), Got size` |
| 37 | [Settings](language.md#memory-trace): one that isn't `@memory trace`, one below the top of the file or written twice, or one in a fetched file | `Expected @memory trace (the only setting there is), Got speed` |
| 38 | [dump and hold](language.md#dump-and-hold) rules: using a variable that was or may have been dumped, `dump` of a parameter, loop variable, latch, orbit variable, number, field or element, `dump` of a collection a `repeat` is going through, `hold` of something with nothing to free or in an orbit | `Expected a variable that has a value (t was dumped on ln 3; give it a new value first), Got t` |
| 39 | [Enum](language.md#enums) rules: a name without a capital letter or used twice in a file, no values, two with one name, more than 256, a value given a number, a value the enum doesn't have (the message lists them), `Status(1)`, an enum inside a cell | `Expected a value of Status (IDLE, LOADING, SEA), Got PORT` |

Codes 7, 9, 11 and 25 are no longer used (they were for size limits that
are gone).

### Hints for other languages

Code that looks like another language gets the Monorax way in the message:

| Written | Hint |
|---|---|
| `break`, `continue`, `while`, `for`, `def`, `elif` | `stop`, `skip`, `chase`, `repeat`, `cell`, `else if` (`ERROR 27`) |
| `num`, `dec` (the names before `i32` and `f64`) | `i32`, `f64` (`ERROR 27`; `ERROR 1` in a parameter) |
| `1->10` (how ranges were written before), `[1..=10]` | `[1..10]` (`ERROR 27`) |
| `unsigned`, `uint`, `byte` | `u32`, `u32`, `u8` (`ERROR 27`) |
| `int`, `float`, `bool`, `string`, `list`, `dict` | `i32`, `f64`, `flag`, `text`, `trail`, `atlas` (`ERROR 27`) |
| `and`, `or`, `not`, `true`, `false` | `&&`, `\|\|`, `!`, `1`, `0` (`ERROR 27`) |
| `const`, `final`, `global`, `static` | `latch`, `latch`, `Orbit`, `Orbit` (`ERROR 27`) |
| `free`, `delete`, `del`, `keep` | `dump`, `dump`, `dump`, `hold` (`ERROR 27`) |
| `orbit { ... }` (any spelling but `Orbit`) | `Orbit`, always with a capital O (`ERROR 27`) |
| `args { ... }` (any spelling but `Args`) | `Args`, always with a capital A (`ERROR 27`) |
| `x *= 2`, `x /= 2`, `x %= 2` | `x = x * 2` ... (`ERROR 27`; `+=` and `-=` exist) |
| `if x = 1 {` | `==` (`ERROR 27`) |
| `t.upper()`, `t.push(5)` | `upper(t)`, `push(t, 5)` (`ERROR 8`) |
| `open`, `write`, `readline`, `exists`, `flush`, `truncate` | `scroll`, `push`, `pull`, `found`, `save`, `wipe` (`ERROR 15`) |
| `file`, `with` | `scroll` (`ERROR 27`) |
| `append`, `pop`, `length`, `input`, `int(...)` ... | `push`, `pull`, `len`, `scan`, `i32(...)` (`ERROR 15`) |
| `print x` | `print(x)` (`ERROR 1`) |

## Warnings

A warning is something that compiles but probably doesn't do what was
meant. It doesn't stop the compiler: the program is built and runs. The
warnings are printed after the whole program has been read (and not at
all when there is an error), in the same form as an error:

```text
[WARNING - <what> on ln <line>]
[WARNING - <what> on ln <line> in <file>.rax]
```

Each says what will happen, and ends with "(ignore this if it is what you
meant)". The VS Code extension shows them as warnings.

| Warning | When |
|---|---|
| `scroll log is opened but never used: nothing is read from or written to log.txt` | a scroll that nothing reads, pushes to, saves or wipes |
| `wipe(log) erases the lines pushed to it since ln 4 before anything reads or saves them, so they never reach the file` | `push(log, ...)` lines, then `wipe(log)` with nothing using `log` between |
| `pushing to log while repeat reads it: the loop also reads the lines pushed, so it may never end` | a `push` to a scroll inside `repeat line in` that same scroll |
| `cache is held but may never be dumped, so it stays in memory until the program ends: dump it on every way out of its block` | a `hold` that some way out of its block (its `}`, `stop`, `skip`, `return`) doesn't `dump` |

## Runtime errors

A runtime error stops the program. Everything it printed before is written
out first, even to a file or pipe, and then the error goes to stderr:

```text
[RUNTIME ERROR - <what> on ln <line>]
```

| Error | Cause |
|---|---|
| `division by zero` | `/` or `%` by `0` or `0.0` |
| `shift by a negative number` | `x << n` or `x >> n` with a negative `n` |
| `a whole number doesn't fit its int (it would wrap around; write wrap(...) if it should)` | a result too big or too small for its int (`+ - * ** -x`, `+=`, `-=`), or a value stored where it doesn't fit (`i8`, an `i64` into an `i32` or a collection, `i32(d)` of a huge `f64`); see [Overflow](language.md#overflow) |
| `index 5 is outside the trail (indexes 0 to 2)` | `t[i]` or `t[i] = v` outside an array or trail (or `(it is empty)`) |
| `index 9 is outside the text (indexes 0 to 2, or -3 to -1 from the end)` | `t[i]` outside a text |
| `can't pull from an empty trail` | `pull(t)` on an empty trail |
| `an array can't have a negative size (-2)` | `array a[n]` with a negative `n` |
| `can't turn "abc" into an i32 (a whole number that fits in 32 bits)` | `i32(t)` of a text without a number |
| `can't turn "abc" into an f64 (a number like 3.14)` | `f64(t)` of a text without a number |
| `ord needs a text of 1 character, not 3` | `ord(t)` of a longer or empty text |
| `chr needs a code from 0 to 255, not 300` | `chr(n)` outside 0–255 |
| `split needs a separator that isn't empty` | `split(t, "")` |
| `a menu needs at least one option` | `menu(t)` with an empty `t` |
| `log.txt is a folder, not a file` | `scroll(path)` of a folder |
| `a file name for scroll (it got "")` | `scroll("")` |
| `can't write to log.txt (Permission denied)` | `push`, `save` or `wipe` on a file that can't be written (or a full disk), also when the scroll's block ends |
| `can't read log.txt (Permission denied)` | `pull`, `has` or `repeat` on a file that can't be read |
| `out of stack space (does a cell call itself too deeply?)` | recursion deeper than about 100,000 levels (no line number) |
| `out of memory` | the computer has no memory left (no line number) |

A runtime error in a fetched file gives the line in that file, but not yet
the file's name.

Every index is checked, so a Monorax program doesn't crash with a bare
"Segmentation fault". To find memory mistakes in the compiler or runtime,
build with `monorax --check-memory`: see
[Inspect and debug a program](../tasks/debugging.md).
