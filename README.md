<p align="center">
  <img src="media/monorax-flat.svg" alt="Monorax logo" width="300">
</p>

# Monorax

Monorax is a small compiled programming language. Its programs use a
C-style structure (braces and parentheses) with keywords of their own, and
text and collections that behave much like Python's. The compiler, written
in C, translates a `.rax` source file into x86-64 assembly, which `gcc`
assembles and links with a small runtime library into a native executable.

> **Status:** early development. The language may change at any time.

## Example

```
## Prints the first 20 Fibonacci numbers.
cell i32 fib(i32 n) {
    if n < 2 {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

cell i32 main() {
    repeat i in [0..19] {
        print("fib(${i}) = ${fib(i)}");
    }
}
```

A comment starts with `##`. A statement ends with `;`, as in C; the `;`
is optional, since a line break ends a statement too.

## Install

Monorax runs on Linux on x86-64 (on Windows, inside WSL). There is no
installer: you download the folder and run `bin/monorax` from it.

1. Install gcc and git. Ubuntu, Debian, WSL:
   `sudo apt install build-essential git`; Fedora: `sudo dnf install gcc git`.
2. Download Monorax: copy the address from the green **Code** button on
   this page, then `git clone <address> monorax` and `cd monorax`. Or
   use **Download ZIP** from the same button.
3. Save the example at the top of this page as `fib.rax` in the
   `monorax` folder, then compile and run it:

   ```sh
   bin/monorax fib.rax      # the first run builds the compiler (a few seconds)
   ./fib
   ```

4. Optional: `mkdir -p ~/.local/bin && ln -sf "$PWD/bin/monorax" ~/.local/bin/monorax`
   lets you type `monorax` in any folder.

[Install Monorax](docs/getting-started/install.md) has every step in
detail, the commands for other Linux systems, and a troubleshooting
table.

## Learn by playing: Monorax Academy

The repository comes with a browser game that teaches the language in twelve
levels, from the first `print` to a small interpreter. The Monorax code you
write repairs the machines of a 1970s mainframe room, and the real compiler
checks it. It needs only what Monorax needs, plus a web browser:

```sh
cd academy
../bin/monorax academy.rax
./academy
```

Then open <http://localhost:8080> (if that port is taken, start it with
`./academy --port 8081`). [Monorax Academy](academy/README.md) has the options,
the list of levels and how the game is built.

## Features

- Functions (`cell`) with parameters, recursion and return values
- Whole numbers of 8, 16, 32 and 64 bits, signed (`i8` ... `i64`) and
  unsigned (`u8` ... `u64`), written in decimal, hex (`0xFF`) or binary
  (`0b101`), decimal numbers (`f64`, and smaller `f32`, `f16`, `f8`) and yes/no values (`flag`, 0 or 1)
- Arithmetic, comparison, logical and bitwise operators (`& | ^ << >> ~`),
  and `x += e` / `x -= e`
- Overflow checks: a result that doesn't fit its number is a runtime
  error instead of a silent wrap-around; `wrap(...)` asks for one
- `if` / `else`, `chase` (while) and `repeat` (counting) loops, with `stop`
  and `skip` (break and continue)
- `route` (switch) on a number or text, with ranges (`[90..100]`) and
  `else`; dense numbers compile to a jump table
- Text (`text`) with formatted values (`"${n|x}"`) and Python-like text
  functions
- Collections: `array`, `trail` (a growable list) and `atlas` (a
  dictionary) of numbers of any type, text or shapes (`trail(text)`,
  `trail(f64)`, `atlas(text: i32)`, `trail(Enemy)`), freed automatically, with `split`
  and `join` for text
- Enums: `enum Status { IDLE, SEA }` is a type of its own that prints its
  names, and `route` checks that every value is handled
- Shapes (structs): `shape Point { ... }` declares named fields,
  `Point(x: 1, y: 2)` makes one, fields go as deep as needed
  (`game.enemies[i].hp`), `=` copies and passing to a cell shares
- A built-in arrow-key menu: `i32 pick = menu(["Status", "Exit"])`
- Console input and output with `scan`, `print` and `emit` (print without a line break)
- Files (`scroll`), read and written line by line:
  `scroll log = scroll("log.txt")`, `push(log, "started")`,
  `repeat line in log { ... }`; pushed lines are written even when the
  program stops with an error or Ctrl-C
- Other files and a standard library through `fetch`: `math` (whole
  numbers, trigonometry, logarithms, the pq-formula and second-degree
  equations), `algebra` (polynomials with exact derivatives and
  integrals; slopes, zeros and areas of any function), `calculus`
  (integrals, limits, extremes, differential equations), `linalg`
  (matrices, systems of equations, eigenvalues), `complex`, `stats`
  (descriptive statistics, regression, distributions, random numbers),
  `plot` (graphs in the terminal, in a browser window or as SVG), `keys`
  (single key presses, for games) and `color` (colored terminal text)
- Cells as values: `cell f64 slope(cell f64(f64) f, f64 x)` takes any
  cell passed by name, such as `slope(square, 3.0)` or
  `slope(math.sin, 0.0)`
- Global variables in a file's `Orbit { ... }` block, readable from
  other files (`game.score`), and constants with `latch` (`math.PI`)
- Command-line options declared in an `Args { ... }` block, with a
  generated `--help` cheat sheet and "did you mean" for misspelled options
- Calls to C functions from libc with `extern cell`
- Compile-time type checking with numbered error messages, and warnings
  for code that compiles but probably does not do what was meant

## Building and running

`bin/monorax` compiles a program in one step. It builds the compiler and
the runtime library into `build/` when they are missing or out of date.

```sh
bin/monorax program.rax           # creates ./program
bin/monorax program.rax my-program # creates ./my-program
bin/monorax -v program.rax        # shows each step, the syntax tree and the assembly
bin/monorax --stats program.rax   # builds, runs, and shows build and run statistics
bin/monorax --check-memory program.rax   # builds with AddressSanitizer
./program; echo $?                # the exit code is the value main returns
```

The same steps by hand:

```sh
mkdir -p build
gcc -Wall -Wextra -o build/parser src/compiler/*.c   # the compiler
build/parser program.rax                             # print the syntax tree
build/parser program.rax -o build/program.s          # write the assembly
gcc build/program.s src/runtime/*.c -lm -o program   # assemble and link
```

## Documentation

| Section | Pages |
|---|---|
| Getting started | [Install Monorax](docs/getting-started/install.md), [A tour of Monorax](docs/getting-started/tour.md), [Monorax Academy](academy/README.md) (a game) |
| Concepts | [How Monorax works](docs/concepts/overview.md), [Monorax in pictures](docs/concepts/maps.md), [The compiler pipeline](docs/concepts/compiler.md) |
| Tasks | [Build an interactive program](docs/tasks/interactive.md), [Use and write libraries](docs/tasks/libraries.md), [Call C functions](docs/tasks/c-functions.md), [Inspect and debug a program](docs/tasks/debugging.md) |
| Reference | [Language specification](docs/reference/language.md), [Built-in functions](docs/reference/builtins.md), [Standard library](docs/reference/library.md), [Errors](docs/reference/errors.md), [Grammar](docs/reference/grammar.md), [Commands](docs/reference/commands.md) |
| Libraries | [math](docs/libraries/math.md), [algebra](docs/libraries/algebra.md), [calculus](docs/libraries/calculus.md), [linalg](docs/libraries/linalg.md), [complex](docs/libraries/complex.md), [stats](docs/libraries/stats.md), [plot](docs/libraries/plot.md), [keys](docs/libraries/keys.md), [color](docs/libraries/color.md): a short description, a cheat sheet and the reference for each |
| Development | [Lexer](docs/development/lexer.md), [Parser and type checker](docs/development/parser.md), [Code generation](docs/development/codegen.md), [Runtime library](docs/development/runtime.md) |
| Project | [Roadmap](docs/project/roadmap.md), [First design notes](docs/project/history.md) |
| Editor | [VS Code / VSCodium extension](editors/vscode/README.md): highlighting and live error checking |

## Repository layout

```
bin/monorax       Compiles a .rax file into an executable in one step
src/compiler/     The compiler: lexer, parser, type checks, code generator
src/runtime/      The runtime library linked into every program
src/tools/        The measuring tool behind -v and --stats
lib/              The standard library (.rax files programs can fetch)
docs/             Documentation
academy/          Monorax Academy, a browser game that teaches the language
editors/vscode/   Editor extension for .rax files
media/            The Monorax logo
```

## License

Monorax is released under the MIT License. See [LICENSE](LICENSE).
