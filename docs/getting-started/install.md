# Install Monorax

This page takes you from an empty computer to a running Monorax program
in about five minutes. You copy the Monorax folder onto your computer and
run it from there. There is no installer, and nothing outside that folder
changes, except an optional shortcut in step 4.

| Step | What you do | Time |
|---|---|---|
| [1. Check your computer](#1-check-your-computer) | make sure Monorax runs on it | 1 minute |
| [2. Install gcc](#2-install-gcc) | the C compiler Monorax builds programs with | 2 minutes |
| [3. Get Monorax](#3-get-monorax) | download the Monorax folder | 1 minute |
| [4. Run your first program](#4-run-your-first-program) | write, compile and run `hello.rax` | 1 minute |
| [5. Use monorax from any folder](#5-use-monorax-from-any-folder) | optional: type `monorax` anywhere | 1 minute |

Something went wrong? See [Troubleshooting](#troubleshooting) at the end.

## 1. Check your computer

Monorax makes programs for **Linux on a 64-bit Intel or AMD processor**
(x86-64). Open a terminal and type:

```sh
uname -sm
```

| It says | What to do |
|---|---|
| `Linux x86_64` | You're ready: go on with step 2. |
| You're on **Windows** | Install [WSL](https://learn.microsoft.com/windows/wsl/install) (in PowerShell: `wsl --install`), open the **Ubuntu** app it adds, and follow this page in it. |
| `Darwin ...` (a Mac), or `aarch64` / `arm64` (a Raspberry Pi, a Mac with Apple silicon) | Not supported yet: the compiler writes x86-64 Linux code only. A Linux virtual machine or a Linux server works. |

## 2. Install gcc

Monorax needs `gcc`, the GNU C compiler. It builds the Monorax compiler
the first time, and then it builds every program you write. You also
need `git` to download Monorax (or use the ZIP in step 3). Run the line
for your Linux:

| Linux | Command |
|---|---|
| Ubuntu, Debian, Linux Mint, WSL | `sudo apt update && sudo apt install build-essential git` |
| Fedora | `sudo dnf install gcc git` |
| Arch, Manjaro | `sudo pacman -S gcc git` |
| openSUSE | `sudo zypper install gcc git` |

`sudo` asks for your password. Check that it worked:

```sh
gcc --version              # the first line is something like: gcc (GCC) 14.2.1
```

## 3. Get Monorax

Choose where the Monorax folder goes, for example your home folder, and
download it there. Either way gives the same `monorax` folder.

**With git** (recommended: `git pull` updates it later).

On the project's GitHub page, click the green **Code** button and copy
the HTTPS address it shows (it ends in `.git`). Then, in the terminal:

```sh
cd ~
git clone <the address you copied> monorax
cd monorax
```

**Without git:** on the GitHub page, click **Code**, then **Download ZIP**.
Unpack it, rename the folder to `monorax`, and open a terminal in it
(`cd ~/Downloads/monorax`, or wherever you put it).

You are now in the Monorax folder. `ls` shows `bin`, `docs`, `lib`, `src`
and more.

## 4. Run your first program

Make a file called `hello.rax` in the Monorax folder, with any text
editor, and put this in it:

```
cell i32 main() {
    print("Hello, world!");
}
```

```output
Hello, world!
```

Or make it from the terminal in one go:

```sh
printf 'cell i32 main() {\n    print("Hello, world!");\n}\n' > hello.rax
```

Now compile it and run it:

```sh
bin/monorax hello.rax      # compile: makes a program called hello
./hello                    # run it: prints Hello, world!
```

The first time takes a few seconds, since `bin/monorax` builds the
compiler itself (into the `build/` folder). After that it rebuilds only
what changed, so compiling takes a fraction of a second.

What the lines mean:

- `cell i32 main()` is the program's start. A `cell` is a function, and
  every program has one called `main`.
- `print(...)` shows a value and ends the line.
- `hello` is an ordinary Linux program. You can copy it to another Linux
  computer and run it there, without Monorax.

You're done. The [tour](tour.md) goes on from here, one small program at
a time.

## 5. Use monorax from any folder

So far `bin/monorax` works inside the Monorax folder. To write your
programs somewhere else, and type just `monorax`, put a link to it in
`~/.local/bin`, a folder for your own commands. Run this in the Monorax
folder:

```sh
mkdir -p ~/.local/bin
ln -sf "$PWD/bin/monorax" ~/.local/bin/monorax
```

Then open a **new** terminal and check:

```sh
monorax --help             # prints: usage: monorax [-v] [--stats] ...
```

If it says `monorax: command not found`, your Linux doesn't look in
`~/.local/bin` yet. Add it, then open a new terminal again:

```sh
echo 'export PATH="$HOME/.local/bin:$PATH"' >> ~/.bashrc
```

(If your terminal uses zsh, as on some systems, write `~/.zshrc` instead
of `~/.bashrc`.)

Now this works in any folder:

```sh
mkdir -p ~/code && cd ~/code
monorax hello.rax          # makes ./hello here
```

Libraries such as `fetch math` keep working from any folder: `monorax`
finds them in the Monorax folder through the link. So don't move or
delete the Monorax folder.

## The monorax command

```sh
monorax program.rax                 # makes ./program
monorax program.rax app             # makes ./app
monorax -v program.rax              # also shows each step, the syntax tree and the assembly
monorax --stats program.rax         # build, run, and show times, memory and counters
monorax --check-memory program.rax  # build with AddressSanitizer
./program; echo $?                  # the number main returned (0 when it returns nothing)
```

All the options, and the compiler's own command line, are in
[Commands](../reference/commands.md).

## Editor support

The VS Code / VSCodium extension in `editors/vscode/` adds colors, a file
icon and live error checking while you type. See
[Set up VS Code](../../editors/vscode/README.md).

## Updating and removing

- **Update** (with git): `cd ~/monorax && git pull`. The next compile
  rebuilds the compiler by itself. With a ZIP, download it again and
  replace the folder.
- **Remove:** delete the Monorax folder, and the link if you made one
  (`rm ~/.local/bin/monorax`). Programs you already built keep working.


## Troubleshooting

| You see | What it means | What to do |
|---|---|---|
| `monorax: gcc isn't installed` | gcc is missing | [Step 2](#2-install-gcc) |
| `monorax: Monorax makes programs for Linux on x86-64, and this computer is ...` | the computer isn't Linux on x86-64 | [Step 1](#1-check-your-computer): use WSL on Windows |
| `bin/monorax: No such file or directory` | the terminal isn't in the Monorax folder | `cd ~/monorax` (or where you put it), or use `monorax` after step 5 |
| `bash: bin/monorax: Permission denied` | the ZIP lost the "can be run" mark | `chmod +x bin/monorax` |
| `monorax: command not found` | the link from step 5 is missing, or `~/.local/bin` isn't searched | Do step 5 again, including the `~/.bashrc` line, and open a new terminal |
| `monorax: can't find hello.rax` | the file isn't in this folder | `ls` to see the files; `cd` to the folder that has it |
| `monorax: Monorax files now end in .rax` | the file has the old ending `.mx`, used until December 2026 | rename it: `mv hello.mx hello.rax` |
| `cannot find -lm`, `crt1.o: No such file`, or `stdio.h: No such file` | gcc is there, but not the C library's files | Ubuntu, Debian: `sudo apt install build-essential`; Fedora: `sudo dnf install glibc-devel` |
| `./hello: No such file or directory` | the program has another name, or is in another folder | `ls`: it's named after the `.rax` file, in the folder where you ran `monorax` |
| `[ERROR 6 - Expected a cell called main ...]` | the program has no `main` | every program needs `cell i32 main() { ... }` |
| `[ERROR n - ...]`, other numbers | a mistake in the program, with its line number | [Errors](../reference/errors.md) explains each number |

## Next steps

- [A tour of Monorax](tour.md): the language through complete programs.
- [How Monorax works](../concepts/overview.md): the ideas behind it.
- [Language specification](../reference/language.md): every rule.
