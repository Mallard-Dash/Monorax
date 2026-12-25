# Monorax in pictures

Five maps of how Monorax is put together. Each color stands for the same
part in every picture:

| Color | Part |
|---|---|
| pink | your program and the standard library (`.rax` files) |
| amber | the lexer (stage 1) |
| blue | the parser and type checker (stage 2) |
| teal | what every stage of the compiler shares |
| violet | the code generator (stage 3) |
| green | the runtime library |
| slate | tools around the compiler |
| gray | gcc, the C library and temporary files |

Read them in order: first how Monorax itself is built, then what the
compiler does inside, then the whole trip from a `.rax` file to a running
program. The last two are for working on Monorax: which file holds what,
and which files a change touches. The words are explained in
[The compiler pipeline](compiler.md), which follows one program through
every stage.

## 1. Building Monorax

Monorax is two things built from C: the **compiler** (`build/parser`, from
`src/compiler/`) and the **runtime library** (`build/runtime.o`, from
`src/runtime/`), which every Monorax program is linked with. You never
have to build them yourself: [`bin/monorax`](../reference/commands.md#monorax)
checks before each compile and rebuilds a part when a file in its folder
has changed.

![Building Monorax: src/compiler becomes build/parser, src/runtime becomes build/runtime.o](../images/build-monorax.svg)

A part is built under a temporary name and moved into place only when the
build worked, so a failed build never leaves half a compiler behind. The
runtime's files are joined into one object with `ld -r` instead of an
archive, so all of it is linked in, including the crash handler in
`errors.c` that no program calls directly.

## 2. Inside the compiler

`build/parser` turns source text into assembly in three stages. Each one
takes the program in one form and hands the next stage a new form of it:
text, then tokens, then a syntax tree, then assembly.

![The compiler pipeline: lexer, parser and type checker, code generator](../images/compiler-pipeline.svg)

All the checking happens in stage 2. The code generator never reports an
error: if the parser built a tree, the program is valid. See
[Lexer](../development/lexer.md), [Parser](../development/parser.md) and
[Code generator](../development/codegen.md) for each stage in detail.

## 3. Compiling your program

`bin/monorax prog.rax prog` runs the compiler, then hands its assembly to
`gcc`, which links it with the runtime library and the C libraries into
an ordinary Linux program.

![Compiling a Monorax program: bin/monorax runs build/parser, then gcc links the assembly with build/runtime.o](../images/compile-program.svg)

A mistake in the code stops at the compiler with an `[ERROR n - ...]`
message (see [Errors](../reference/errors.md)). A problem that only shows
while the program runs, such as an index past the end, is a
`[RUNTIME ERROR - ...]` from the runtime library. The VS Code extension
runs the same compiler while you type, which is how it underlines errors.

## 4. Which file does what

Every source file holds one topic and starts with a comment saying what
it is for. The compiler's files share their types and functions through
`monorax.h`; the runtime's through `runtime.h`.

![Source map: the compiler's files by stage, the runtime's files, and the tools around them](../images/source-map.svg)

The [Source map](compiler.md#source-map) table has the same files with a
longer description of each.

## 5. Where a change goes

Most changes follow the stages: the lexer learns the spelling, the parser
reads and checks it, the code generator writes the assembly, and the
runtime does what is easier to write in C.

![Recipes: which files to change for a new keyword, statement, operator, built-in, text function, compile error or library](../images/change-recipes.svg)

Whatever you change, also:

- update the docs: language.md, builtins.md or errors.md under
  docs/reference/, and the Source map in docs/concepts/compiler.md when
  files are added or split;
- compile a small program that uses the change, with bin/monorax -v to
  see the tree and the assembly it gives.

