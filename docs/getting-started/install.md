# Install Monorax

This page gets the compiler running and builds a first program. It takes a
few minutes and needs nothing but a C compiler.

## Requirements

- **Linux on x86-64.** The compiler writes x86-64 assembly for Linux.
- **`gcc`**, or another C compiler with the GNU assembler. It builds the
  compiler, and it assembles and links every Monorax program.
- **`python3`**, only to run the documentation checks in the test suite.

On Fedora: `sudo dnf install gcc`. On Debian or Ubuntu:
`sudo apt install gcc`.

## Get the source

Monorax is built from its repository; there is nothing to install
system-wide.

```sh
git clone <repository-url> monorax
cd monorax
```

## Compile a first program

Save this as `hello.mx`:

```
cell num main() {
    print("Hello, world!");
}
```

```output
Hello, world!
```

Then compile and run it with [`bin/monorax`](../../bin/monorax):

```sh
bin/monorax hello.mx        # creates ./hello
./hello
```

The first run builds the compiler and the runtime library into `build/`;
later runs rebuild them only when their source has changed. The program
that comes out is an ordinary Linux executable: it needs neither Monorax
nor the repository to run.

Every program has a `cell` (a function) called `main`. The number it
returns is the program's exit code, `0` when it returns nothing:

```sh
./hello; echo $?            # 0
```

## Put `monorax` on your PATH

To use `monorax` from any folder, link it into a folder on your `PATH`
(on Fedora, `~/.local/bin` is one):

```sh
ln -s "$PWD/bin/monorax" ~/.local/bin/monorax
monorax hello.mx
```

## The `monorax` command

```sh
monorax program.mx            # creates ./program
monorax program.mx app        # creates ./app
monorax -v program.mx         # also shows each step, the syntax tree and the assembly
monorax --stats program.mx    # build, run, and show times, memory and counters
monorax --check-memory program.mx   # builds with AddressSanitizer
```

All the options, and the compiler's own command line, are in
[Commands](../reference/commands.md).

## Editor support

The VS Code / VSCodium extension in `editors/vscode/` adds highlighting, a
file icon and live error checking while you type. See
[Set up VS Code](../../editors/vscode/README.md).


## Next steps

- [A tour of Monorax](tour.md): the language through complete programs.
- [How Monorax works](../concepts/overview.md): the ideas behind it.
- [Language specification](../reference/language.md): every rule.
