# Commands

Every command runs from the top folder of the repository.

## monorax

[`bin/monorax`](../../bin/monorax) compiles a program into an executable in
one step.

```text
monorax [-v] [--stats] [--check-memory] [--] <program.rax> [output]
```

| Argument | Does |
|---|---|
| `program.rax` | the program to compile |
| `output` | the executable to create; by default the program's name without `.rax` (`fib.rax` makes `./fib`) |
| `-v` | verbose: show each step, the syntax tree, the assembly and the commands run, and end with a [summary](#the-summary-and---stats) |
| `--stats` | show the [summary](#the-summary-and---stats), then run the program and show what it used; `monorax` then exits with the program's exit code |
| `--check-memory` | build with AddressSanitizer: the program then reports memory that is never freed, freed twice or used after being freed (slower; for testing the compiler) |
| `--` | the arguments after it are file names, even when they start with `-` |

It runs these steps:

1. Rebuild the compiler (`build/parser`) when a file in `src/compiler/`
   changed, and the runtime library (`build/runtime.o`) when a file in
   `src/runtime/` changed.
2. Compile the program to assembly (`build/parser program.rax -o
   program.s`), in a temporary folder that is removed afterwards. Use
   `-v`, or run `build/parser` by hand, to see it.
3. Assemble and link it with `gcc`, the runtime library and C's math
   library (`-lm`).

The executable needs nothing else to run. Its exit code is what `main`
returns.

### The summary and --stats

With `-v` or `--stats`, `monorax` ends with a summary of the build:

```text
monorax: summary
    monorax -> asm    1.1 ms     (previous: 1.3 ms, -15.4%)
    assemble + link   23.0 ms    (previous: 22.8 ms, +0.9%)
    total             41.3 ms    (previous: 40.2 ms, +2.7%)
    memory            1.8 MB     peak of the compiler; gcc and its tools: 10.9 MB
    program size      59.1 KB    code 33.5 KB, data 1.0 KB, bss 68.3 KB
    assembly          245 lines
    output            ./coll
```

| Line | Shows |
|---|---|
| `monorax -> asm` | how long the compiler (`build/parser`) took to make the assembly |
| `assemble + link` | how long `gcc` took to assemble and link it |
| `total` | the whole build, without the time spent showing the tree and the assembly; it says so when it includes rebuilding the compiler or the runtime, and isn't compared then |
| `memory` | the most memory the compiler used, and gcc with the tools it runs (`as`, `ld`) |
| `program size` | the executable's size on disk, and its code, data and bss (memory that starts as zeros) |
| `assembly` | the number of lines of assembly the compiler wrote |
| `output` | the program that was made |

`(previous: ...)` compares with the last build of the same file, kept in
`build/stats/` (a `--check-memory` build is kept apart). On a terminal a
change of more than 5% is green when it got faster or smaller and red
when it got slower or bigger; smaller changes are usually noise. Colors
are left out when the output isn't a terminal or `NO_COLOR` is set.

`--stats` then runs the program (it can read input as usual) and shows
what it used:

```text
monorax: running ./coll
100 50 53 [0, 0, 0]
monorax: run stats
    run time          1.1 ms     (previous: 1.2 ms, -12.2%)
    cpu time          954 µs     0 µs user, 954 µs system
    peak memory       1.8 MB     (previous: 2.1 MB, -13.9%)
    exit code         3
    collections       3 made     1 array, 1 trail, 1 atlas
    texts             52 made
    most alive        5          collections, texts and shapes at one time
    grown             66 times   a collection or text made bigger
    freed             55         all freed
```

The time and memory are measured by `build/measure`
([`src/tools/measure.c`](../../src/tools/measure.c)), and peak memory is
the largest resident set size, C library included. The last five lines
come from counters in the [runtime library](../development/runtime.md#counters-for---stats);
a program that makes shapes gets a `shapes` line too.
When `main` returns, every collection, text and shape should be freed; `never
freed` in red means a bug in the compiler. After a runtime error, what
was still in use is shown without a color, and a program stopped by a
signal has no counters.

## The compiler: build/parser

The compiler can also be run by hand:

```sh
mkdir -p build
gcc -Wall -Wextra -o build/parser src/compiler/*.c
build/parser program.rax                     # check it, print the syntax tree
build/parser program.rax -o program.s        # write the assembly
gcc program.s src/runtime/*.c -lm -o program # assemble and link
```

```text
build/parser [--lib <folder>] [--search <folder>] <program.rax> [-o <program.s>]
```

| Option | Does |
|---|---|
| `-o file.s` | write x86-64 assembly (GNU assembler, AT&T syntax) instead of printing the tree |
| `--lib folder` | the standard library to `fetch` from (default: `lib/` next to the compiler's folder) |
| `--search folder` | another folder to look for fetched files in, before the standard library (up to 16) |

Without `-o` the compiler checks the file and prints its syntax tree, and
doesn't require a `main`, so a library can be checked on its own
(`build/parser lib/math.rax`). It exits with `0`, or `1` after an
[error](errors.md).

## The lexer on its own

The lexer can be built as a separate program that prints one line per
token:

```sh
gcc -Wall -Wextra -DLEXER_MAIN -o build/lexer src/compiler/lexer.c
build/lexer program.rax
```

See [Lexer](../development/lexer.md) for its output.

