# Inspect and debug a program

This guide shows how to find out what a program does wrong, and how to see
what the compiler made of it: the tokens, the syntax tree and the
assembly. Looking at those is also the quickest way to learn how the
compiler works.

## Read the error

A compile error names the line, what the compiler expected, and what it
found instead, often with a hint:

```text
[ERROR 12 - Expected a declared variable, Got totl on ln 7]
```

- **Expected** is what would have been valid at that point.
- **Got** is the token that wasn't: here a misspelled name.
- The code (`12`) is explained in [Errors](../reference/errors.md), with
  an example for each.

The compiler stops at the first error, so fix it and compile again. In VS
Code, the [extension](../../editors/vscode/README.md) shows the error under
the line while you type.

## Runtime errors and exit codes

A runtime error stops the program after everything it printed so far, and
says what went wrong and on which line:

```text
[RUNTIME ERROR - index 5 is outside the trail (indexes 0 to 2) on ln 3]
```

The program then ends with exit code `1`. Otherwise its exit code is what
`main` returns, which is handy for checking a program from a script:

```sh
./program; echo $?
```

## Print values

The quickest way to look inside a running program is `print` with a text
that names what it shows:

```
print("i=${i} total=${total} t=${t}");
print("bits of x: ${x|032|b}");
```

Collections print whole (`[1, 2, 3]`, `["a": 1]`), and `|x` and `|b` show
a number's bits.

## See what the compiler made

`monorax -v` shows every step: whether the compiler was rebuilt, the
syntax tree, the assembly, and the commands it ran.

```text
$ monorax -v double.rax
monorax: compiler is up to date (build/parser)
monorax: syntax tree of double.rax:
    Function double(n)
      Return
        Binary *
          Variable n
          Number 2
    Function main()
      Print
        Call double
          Number 21
monorax: generating assembly
monorax: assembly (36 lines):
        .text
    mxc_double:
        pushq %rbp
        ...
```

Each stage can also be run on its own:

| To see | Run |
|---|---|
| the tokens | `gcc -DLEXER_MAIN -o build/lexer src/compiler/lexer.c`, then `build/lexer program.rax` |
| the syntax tree | `build/parser program.rax` |
| the assembly | `build/parser program.rax -o program.s` |

The tree shows how an expression was grouped, which answers most
precedence questions. For `print(a + 2 << 3)`:

```text
Print
  Binary <<
    Binary +
      Variable a
      Number 2
    Number 3
```

so `+` binds tighter than `<<`. (An expression of numbers alone, like
`1 + 2 << 3`, shows up as its result, `Number 24`: the compiler works it
out before the program runs.) What each stage does is explained in
[The compiler pipeline](../concepts/compiler.md).

## Check memory

`monorax --check-memory program.rax` builds the program with
AddressSanitizer. When it runs, it reports memory that is never freed,
freed twice, or used after it was freed, with the C function where it
happened. A correct Monorax program never has any of these, so a report
points at a bug in the compiler or the runtime library.

## See what is made and freed

Put `@memory trace` at the top of the program to see every text,
collection and shape it makes and frees, with the line and the cell where
that happens:

```text
[memory] ln 13 in squares: made trail #3
[memory] ln 26 in main: freed trail #3, made on ln 13 in squares (5 elements)
```

The lines go to stderr, so `./program 2>memory.txt` keeps them apart from
what the program prints. See [@memory
trace](../reference/language.md#memory-trace).

## Measure time and memory

`monorax --stats program.rax` builds the program, runs it and shows how
long each step took, the peak memory, and how many collections and texts
the program made and freed, compared with the last time:

```text
$ monorax --stats coll.rax
...
monorax: run stats
    run time          1.1 ms     (previous: 1.2 ms, -12.2%)
    peak memory       1.8 MB     (previous: 2.1 MB, -13.9%)
    ...
    freed             55         all freed
```

Run it before and after a change to the compiler to see whether the
change made compiling or the program faster. See
[the summary and --stats](../reference/commands.md#the-summary-and---stats)
for every line.

## Debug with gdb

The program is ordinary machine code, so `gdb` works on it. Keep the
assembly so you can match it up:

```sh
build/parser program.rax -o program.s
gcc -g program.s src/runtime/*.c -lm -o program
gdb ./program
(gdb) break mxc_fib         # a cell called fib
(gdb) run
(gdb) info registers
```

A cell `name` of the program's file is the symbol `mxc_name`; a cell of a
fetched file is `mxc_file.name`; `main` stays `main`.
