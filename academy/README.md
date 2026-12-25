# Monorax Academy

A browser game that teaches Monorax, from the first `print` to a small
interpreter. You work the night shift in a 1970s mainframe room: each of the
twelve levels breaks a machine, and the Monorax code you write repairs it. The
game compiles that code with the real compiler, runs it, and shows what it
printed or the compiler's error at its line.

No earlier Monorax is needed. The game's server is a Monorax program too, so
its source also works as a larger example.

## Set it up

You need what Monorax itself needs (Linux on x86-64 or WSL, and `gcc`; see
[Install Monorax](../docs/getting-started/install.md)), and a web browser.
There is nothing else to install. From the top folder of the repository:

```sh
cd academy
../bin/monorax academy.rax      # makes ./academy (the first run also builds the compiler)
./academy
```

Then open <http://localhost:8080>. Ctrl+C in the terminal stops the game. If
the port is taken, choose another one with `./academy --port 8081`.

| Option | Does |
|---|---|
| `-p, --port` | the port (default 8080) |
| `-c, --compiler` | the `monorax` to use (default: this repository's `bin/monorax`, then the one on your PATH) |
| `-u, --unlock` | opens all twelve levels at once |
| `-k, --check` | grades every level's solution and starter code, then stops |

## Play

- **Mission** says what to do, **Field notes** shows the syntax, **Test tape**
  shows a sample input and the output it must give, and **Hint** helps in steps.
- **COMPILE & RUN**, or Ctrl+Enter, tests your code. Passing opens the next level.
- After level 12, the interpreter you wrote drives the rover with scripts of
  your own.
- Finished levels are kept in `academy_progress.txt`, and unfinished code in the
  browser. **Start over** clears both.

| Levels | Teach |
|---|---|
| 1 to 3 | `print`, `emit` and `${...}`; overflow and `wrap`; `route` |
| 4 to 6 | `repeat`, `skip` and `stop`; `chase`; `shape` |
| 7 to 9 | `atlas` and `trail`; files with `scroll`; cells as values |
| 10 to 12 | a tokenizer, an evaluator, and a scripting language for a rover |

The solutions are in `levels/`, in each level's `solution.rax`.

## Safety

The code you write in the game runs as your own user, like any program you
compile. Each run gets 3 seconds, 1 GB of memory and 256 KB of output, but it
is not a sandbox, so only run code you trust. The server listens on 127.0.0.1
only and refuses requests that don't come from its own page. Don't make it
reachable from other computers.

## How it is built

| File | What it does |
|---|---|
| `academy.rax` | options, routes, main loop |
| `net.rax` | HTTP server on libc sockets |
| `grader.rax` | compiles, runs and compares the player's code, in `build/` |
| `levels.rax` | reads `levels/01` to `levels/12` |
| `progress.rax` | finished levels and rank |
| `page.rax` | joins the files in `client/` into one page |
| `files.rax` | whole files through scrolls, and JSON texts |

Changes in `client/` show after a reload. Changes in `levels/` need a restart.

A level is a folder with `info.txt` (the texts), `starter.rax`, `solution.rax`
and tests: `1.in` is what the program reads, `1.out` what it must print. Test 1
is the one players see, and the last test drives the animation. `@needs` lists
words the code must use. After a change, run `./academy --check`.
